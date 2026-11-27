#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr float kSpeedOfSoundMetersPerSec = 343.0f;
constexpr float kMinListenerDistanceMeters = 2.0f;
constexpr float kMaxPathHalfWidthMeters = 18.0f;
constexpr float kBaseDelaySeconds = 0.002f; // 2 ms safety floor for cubic interpolation
} // namespace

DopplerSpaceAudioProcessor::DopplerSpaceAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    modeParam           = apvts.getRawParameterValue ("mode");
    rateParam           = apvts.getRawParameterValue ("rate");
    positionParam       = apvts.getRawParameterValue ("position");
    depthParam          = apvts.getRawParameterValue ("depth");
    pan3dParam          = apvts.getRawParameterValue ("pan3d");
    maxDopplerDistParam = apvts.getRawParameterValue ("maxDopplerDistance");
    spaceSizeParam      = apvts.getRawParameterValue ("spaceSize");
    spaceMixParam       = apvts.getRawParameterValue ("spaceMix");
    outputGainParam     = apvts.getRawParameterValue ("outputGain");
}

juce::AudioProcessorValueTreeState::ParameterLayout DopplerSpaceAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 },
        "Motion Mode",
        juce::StringArray { "Auto", "Manual" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "rate", 1 },
        "Sweep Rate",
        juce::NormalisableRange<float> (0.05f, 4.0f, 0.001f, 0.45f),
        0.35f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "position", 1 },
        "Position",
        juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "depth", 1 },
        "Doppler Depth",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.65f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "pan3d", 1 },
        "3D Pan",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 10.0f),
        0.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                const int r = juce::roundToInt (v);
                if (r == 0)
                    return juce::String ("Off");

                return (r < 0 ? "L " : "R ") + juce::String (std::abs (r)) + "%";
            })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "maxDopplerDistance", 1 },
        "Max Doppler Distance",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "spaceSize", 1 },
        "Space Size",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.35f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "spaceMix", 1 },
        "Space Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.30f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGain", 1 },
        "Output",
        juce::NormalisableRange<float> (-18.0f, 12.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return { params.begin(), params.end() };
}

const juce::String DopplerSpaceAudioProcessor::getName() const { return JucePlugin_Name; }
bool DopplerSpaceAudioProcessor::acceptsMidi() const { return false; }
bool DopplerSpaceAudioProcessor::producesMidi() const { return false; }
bool DopplerSpaceAudioProcessor::isMidiEffect() const { return false; }
double DopplerSpaceAudioProcessor::getTailLengthSeconds() const { return 3.0; }

int DopplerSpaceAudioProcessor::getNumPrograms() { return 1; }
int DopplerSpaceAudioProcessor::getCurrentProgram() { return 0; }
void DopplerSpaceAudioProcessor::setCurrentProgram (int) {}
const juce::String DopplerSpaceAudioProcessor::getProgramName (int) { return {}; }
void DopplerSpaceAudioProcessor::changeProgramName (int, const juce::String&) {}

void DopplerSpaceAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const auto totalNumChannels = static_cast<juce::uint32> (juce::jmax (1, getTotalNumOutputChannels()));

    juce::dsp::ProcessSpec spec { currentSampleRate, static_cast<juce::uint32> (samplesPerBlock), totalNumChannels };

    // Up to ~150 ms of delay capacity across high sample rates
    const int maxDelaySamples = static_cast<int> (std::ceil (currentSampleRate * 0.25)) + 16;

    dopplerDelay = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> (maxDelaySamples);
    dopplerDelay.prepare (spec);
    dopplerDelay.reset();

    airAbsorptionFilter.prepare (spec);
    airAbsorptionFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    airAbsorptionFilter.setCutoffFrequency (18000.0f);
    airAbsorptionFilter.reset();

    spacePreDelay = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> (maxDelaySamples);
    spacePreDelay.prepare (spec);
    spacePreDelay.reset();

    spaceReverb.prepare (spec);
    spaceReverb.reset();

    dryBuffer.setSize (static_cast<int> (totalNumChannels), samplesPerBlock);
    dryBuffer.clear();
    mixBuffer.assign (static_cast<size_t> (juce::jmax (1, samplesPerBlock)), spaceMixParam->load());

    smoothedPos.reset (currentSampleRate, 0.025);
    smoothedDepth.reset (currentSampleRate, 0.025);
    smoothedPan3d.reset (currentSampleRate, 0.025);
    smoothedMaxDopplerDist.reset (currentSampleRate, 0.025);
    smoothedSpaceSize.reset (currentSampleRate, 0.040);
    smoothedSpaceMix.reset (currentSampleRate, 0.025);
    smoothedOutputGain.reset (currentSampleRate, 0.020);

    smoothedPos.setCurrentAndTargetValue (positionParam->load());
    smoothedDepth.setCurrentAndTargetValue (depthParam->load());
    smoothedPan3d.setCurrentAndTargetValue (pan3dParam->load());
    smoothedMaxDopplerDist.setCurrentAndTargetValue (maxDopplerDistParam->load());
    smoothedSpaceSize.setCurrentAndTargetValue (spaceSizeParam->load());
    smoothedSpaceMix.setCurrentAndTargetValue (spaceMixParam->load());
    smoothedOutputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputGainParam->load()));

    lfoPhase = 0.0;
}

void DopplerSpaceAudioProcessor::releaseResources()
{
    dryBuffer.setSize (0, 0);
    mixBuffer.clear();
}

bool DopplerSpaceAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono()
        && mainOut != juce::AudioChannelSet::stereo())
        return false;

    // Allow mono->mono, mono->stereo, and stereo->stereo
    if (mainIn == mainOut)
        return true;

    return mainIn == juce::AudioChannelSet::mono()
        && mainOut == juce::AudioChannelSet::stereo();
}

void DopplerSpaceAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numInputChannels  = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples        = buffer.getNumSamples();

    if (numSamples == 0 || numOutputChannels == 0)
        return;

    // Clear unused output channels, or duplicate mono input into right channel for mono->stereo
    if (numInputChannels == 1 && numOutputChannels == 2)
    {
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
    }
    else
    {
        for (int ch = numInputChannels; ch < numOutputChannels; ++ch)
            buffer.clear (ch, 0, numSamples);
    }

    const bool isManualMode = modeParam->load() >= 0.5f;
    const float rateHz      = rateParam->load();
    const float manualPos   = positionParam->load();

    smoothedDepth.setTargetValue (depthParam->load());
    smoothedPan3d.setTargetValue (pan3dParam->load());
    smoothedMaxDopplerDist.setTargetValue (maxDopplerDistParam->load());
    smoothedSpaceSize.setTargetValue (spaceSizeParam->load());
    smoothedSpaceMix.setTargetValue (spaceMixParam->load());
    smoothedOutputGain.setTargetValue (juce::Decibels::decibelsToGain (outputGainParam->load()));

    if (isManualMode)
        smoothedPos.setTargetValue (manualPos);

    if (mixBuffer.size() < static_cast<size_t> (numSamples))
        mixBuffer.resize (static_cast<size_t> (numSamples), 0.0f);

    const double phaseIncrement = juce::MathConstants<double>::twoPi * static_cast<double> (rateHz) / currentSampleRate;
    const bool isStereo = numOutputChannels >= 2;

    float* leftData  = buffer.getWritePointer (0);
    float* rightData = isStereo ? buffer.getWritePointer (1) : nullptr;

    float lastVisualPos = 0.0f;
    float lastSpaceSize = spaceSizeParam->load();

    // 1. Doppler Stage (modulated delay + distance gain + air absorption + stereo pan + 3D wetness curve)
    for (int i = 0; i < numSamples; ++i)
    {
        float pos = 0.0f;
        if (isManualMode)
        {
            pos = smoothedPos.getNextValue();
        }
        else
        {
            const float lfoPos = static_cast<float> (std::sin (lfoPhase));
            lfoPhase += phaseIncrement;
            if (lfoPhase >= juce::MathConstants<double>::twoPi)
                lfoPhase -= juce::MathConstants<double>::twoPi;

            // Keep smoothedPos synced so switching Auto -> Manual is click-free
            smoothedPos.setTargetValue (lfoPos);
            pos = smoothedPos.getNextValue();
        }

        const float depth     = smoothedDepth.getNextValue();
        const float pan3dNorm = juce::jlimit (-1.0f, 1.0f, smoothedPan3d.getNextValue() * 0.01f);
        const float amt3d     = std::abs (pan3dNorm);
        const float maxDist   = smoothedMaxDopplerDist.getNextValue();
        const float spaceSize = smoothedSpaceSize.getNextValue();
        const float manualMix = smoothedSpaceMix.getNextValue();
        lastSpaceSize = spaceSize;

        const float panCenter = 0.5f * pan3dNorm;
        const float panHalfWidth = 1.0f - 0.5f * amt3d;

        lastVisualPos = panCenter + panHalfWidth * pos;

        // Lateral pass-by physics (used at 3D Pan = Off and blended smoothly by |3D Pan|)
        const float xMetersLat = pos * depth * kMaxPathHalfWidthMeters;
        const float distanceMetersLat = std::sqrt (xMetersLat * xMetersLat + kMinListenerDistanceMeters * kMinListenerDistanceMeters);
        const float extraDistLat = distanceMetersLat - kMinListenerDistanceMeters;

        // 3D depth trajectory: 0 = hard L/R (closest, 5% wet), 1 = 0% center (farthest, NN% wet)
        const float dirSign = pan3dNorm < 0.0f ? 1.0f : -1.0f;
        const float t3d = amt3d > 0.0f
                              ? juce::jlimit (0.0f, 1.0f, 0.5f * (1.0f + dirSign * pos))
                              : 0.0f;
        const float extraDist3d = t3d * depth * maxDist * kMaxPathHalfWidthMeters;

        const float extraDistanceMeters = (1.0f - amt3d) * extraDistLat + amt3d * extraDist3d;

        const float nn = juce::jmax (0.05f, maxDist * spaceSize);
        const float wet3d = 0.05f + t3d * (nn - 0.05f);
        mixBuffer[static_cast<size_t> (i)] = (1.0f - amt3d) * manualMix + amt3d * wet3d;

        const float delaySeconds = kBaseDelaySeconds + (extraDistanceMeters / kSpeedOfSoundMetersPerSec);
        const float delaySamples = delaySeconds * static_cast<float> (currentSampleRate);

        const float distGain = kMinListenerDistanceMeters / (kMinListenerDistanceMeters + 0.35f * extraDistanceMeters);
        const float airCutoffHz = juce::jlimit (2200.0f, 18500.0f, 18500.0f / (1.0f + 0.35f * extraDistanceMeters));

        // Update filter cutoff every 16 samples to keep CPU tiny while staying smooth
        if ((i & 15) == 0)
            airAbsorptionFilter.setCutoffFrequency (airCutoffHz);

        if (isStereo)
        {
            const float inL = leftData[i];
            const float inR = rightData[i];

            dopplerDelay.pushSample (0, inL);
            dopplerDelay.pushSample (1, inR);

            float delL = dopplerDelay.popSample (0, delaySamples, true);
            float delR = dopplerDelay.popSample (1, delaySamples, true);

            delL = airAbsorptionFilter.processSample (0, delL) * distGain;
            delR = airAbsorptionFilter.processSample (1, delR) * distGain;

            // Azimuth pan in [-1, 1] scaled smoothly by depth, then mapped by 3D Pan:
            // Off (0): [-1, 1], L 100 (-100): [-1, 0], R 100 (+100): [0, 1]
            const float rawPan = juce::jlimit (-1.0f, 1.0f, xMetersLat / distanceMetersLat);
            const float pan = juce::jlimit (-1.0f, 1.0f, panCenter + panHalfWidth * rawPan);
            float outL = delL;
            float outR = delR;

            if (pan < 0.0f)
            {
                const float amt = -pan;
                outL = delL + delR * (0.65f * amt);
                outR = delR * (1.0f - amt);
            }
            else if (pan > 0.0f)
            {
                const float amt = pan;
                outR = delR + delL * (0.65f * amt);
                outL = delL * (1.0f - amt);
            }

            leftData[i]  = outL;
            rightData[i] = outR;
        }
        else
        {
            const float inM = leftData[i];
            dopplerDelay.pushSample (0, inM);
            float delM = dopplerDelay.popSample (0, delaySamples, true);
            delM = airAbsorptionFilter.processSample (0, delM) * distGain;
            leftData[i] = delM;
        }
    }

    livePosition.store (lastVisualPos, std::memory_order_relaxed);

    // 2. Acoustic Space Stage (continuous morph from tight booth to large hall)
    if (dryBuffer.getNumSamples() < numSamples || dryBuffer.getNumChannels() < numOutputChannels)
        dryBuffer.setSize (numOutputChannels, numSamples, false, false, true);

    for (int ch = 0; ch < numOutputChannels; ++ch)
        dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    const float spaceSize = lastSpaceSize;

    // Pre-delay scales smoothly from 2 ms (small booth) up to 38 ms (large hall)
    const float preDelayMs = 2.0f + 36.0f * (spaceSize * spaceSize);
    const float preDelaySamples = (preDelayMs * 0.001f) * static_cast<float> (currentSampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            spacePreDelay.pushSample (ch, data[i]);
            data[i] = spacePreDelay.popSample (ch, preDelaySamples, true);
        }
    }

    juce::Reverb::Parameters revParams;
    revParams.roomSize   = 0.14f + 0.82f * spaceSize;
    revParams.damping    = 0.68f - 0.38f * spaceSize;
    revParams.wetLevel   = 1.0f;
    revParams.dryLevel   = 0.0f;
    revParams.width      = 0.35f + 0.65f * spaceSize;
    revParams.freezeMode = 0.0f;
    spaceReverb.setParameters (revParams);

    juce::dsp::AudioBlock<float> wetBlock (buffer);
    juce::dsp::ProcessContextReplacing<float> revContext (wetBlock);
    spaceReverb.process (revContext);

    // 3. Equal-power Space Wet/Dry Mix + Output Trim
    for (int i = 0; i < numSamples; ++i)
    {
        const float mix = mixBuffer[static_cast<size_t> (i)];
        const float outGain = smoothedOutputGain.getNextValue();

        const float dryWeight = std::cos (mix * juce::MathConstants<float>::halfPi);
        const float wetWeight = std::sin (mix * juce::MathConstants<float>::halfPi);

        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            const float dry = dryBuffer.getSample (ch, i);
            const float wet = buffer.getSample (ch, i);
            buffer.setSample (ch, i, (dry * dryWeight + wet * wetWeight) * outGain);
        }
    }
}

bool DopplerSpaceAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* DopplerSpaceAudioProcessor::createEditor()
{
    return new DopplerSpaceAudioProcessorEditor (*this);
}

void DopplerSpaceAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void DopplerSpaceAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DopplerSpaceAudioProcessor();
}

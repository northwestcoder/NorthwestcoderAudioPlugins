#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

SyrinxAudioProcessor::SyrinxAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    syrinxParam      = apvts.getRawParameterValue ("syrinx");
    chirpParam       = apvts.getRawParameterValue ("chirp");
    trillRateParam   = apvts.getRawParameterValue ("trillRate");
    wildnessParam    = apvts.getRawParameterValue ("wildness");
    birdLevelParam   = apvts.getRawParameterValue ("birdLevel");
    morphParam       = apvts.getRawParameterValue ("morph");
    intervalParam    = apvts.getRawParameterValue ("interval");
    flockParam       = apvts.getRawParameterValue ("flock");
    canopyParam      = apvts.getRawParameterValue ("canopy");
    mixParam         = apvts.getRawParameterValue ("mix");
    outputGainParam  = apvts.getRawParameterValue ("outputGain");
    pitchLockParam   = apvts.getRawParameterValue ("pitchLock");
    tempoSyncParam   = apvts.getRawParameterValue ("tempoSync");
    triggerModeParam = apvts.getRawParameterValue ("triggerMode");
    birdPresetParam  = apvts.getRawParameterValue ("birdPreset");

    apvts.addParameterListener ("birdPreset", this);
}

SyrinxAudioProcessor::~SyrinxAudioProcessor()
{
    apvts.removeParameterListener ("birdPreset", this);
}

juce::AudioProcessorValueTreeState::ParameterLayout SyrinxAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "syrinx", 1 }, "Syrinx Transform",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.40f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "chirp", 1 }, "Chirp & Trill",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.45f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "trillRate", 1 }, "Trill Rate",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.50f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "wildness", 1 }, "Wildness",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.30f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "birdLevel", 1 }, "Bird Layer",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.50f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "morph", 1 }, "Spectral Morph",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "interval", 1 }, "Bird Interval",
        juce::StringArray { "-1 Oct", "-5th", "Unison", "+5th", "+1 Oct", "Natural" },
        2));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "flock", 1 }, "Flock Scatter",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "canopy", 1 }, "Canopy Space",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.28f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mix", 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.80f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGain", 1 }, "Output",
        juce::NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "pitchLock", 1 }, "Pitch Lock", true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "tempoSync", 1 }, "Tempo Sync", true));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "triggerMode", 1 }, "Trigger Mode",
        juce::StringArray { "Follow", "Call & Resp", "Flock" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "birdPreset", 1 }, "Bird Source",
        BirdLibrary::getPresetNames(),
        0));

    return { params.begin(), params.end() };
}

void SyrinxAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == "birdPreset")
        birdLibrary.selectBuiltinPreset (juce::roundToInt (newValue));
}

juce::String SyrinxAudioProcessor::loadCustomBirdFile (const juce::File& file)
{
    const juce::String error = birdLibrary.loadAudioFile (file);
    if (error.isEmpty())
    {
        customBirdFilePath = file.getFullPathName();
        if (auto* param = apvts.getParameter ("birdPreset"))
        {
            const float norm = param->convertTo0to1 (static_cast<float> (BirdLibrary::CustomFile));
            param->beginChangeGesture();
            param->setValueNotifyingHost (norm);
            param->endChangeGesture();
        }
    }
    return error;
}

const juce::String SyrinxAudioProcessor::getName() const { return JucePlugin_Name; }
bool SyrinxAudioProcessor::acceptsMidi() const { return false; }
bool SyrinxAudioProcessor::producesMidi() const { return false; }
bool SyrinxAudioProcessor::isMidiEffect() const { return false; }
double SyrinxAudioProcessor::getTailLengthSeconds() const { return 2.5; }

int SyrinxAudioProcessor::getNumPrograms() { return 1; }
int SyrinxAudioProcessor::getCurrentProgram() { return 0; }
void SyrinxAudioProcessor::setCurrentProgram (int) {}
const juce::String SyrinxAudioProcessor::getProgramName (int) { return {}; }
void SyrinxAudioProcessor::changeProgramName (int, const juce::String&) {}

void SyrinxAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int numOutCh = juce::jmax (1, getTotalNumOutputChannels());
    const juce::dsp::ProcessSpec spec { currentSampleRate, static_cast<juce::uint32> (samplesPerBlock), static_cast<juce::uint32> (numOutCh) };

    inputTracker.prepare (currentSampleRate);
    syrinxEngine.prepare (currentSampleRate, numOutCh);
    birdSampler.prepare (currentSampleRate);
    spectralMorph.prepare (currentSampleRate, numOutCh);

    canopyReverb.prepare (spec);
    canopyReverb.reset();

    canopyPreDamp.prepare (spec);
    canopyPreDamp.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    canopyPreDamp.setCutoffFrequency (6500.0f);
    canopyPreDamp.reset();

    // Latency alignment buffer for dry signal to match SpectralMorphEngine's STFT overlap-add delay
    dryDelayBuffer.setSize (2, SpectralMorphEngine::kFftSize);
    dryDelayBuffer.clear();
    dryDelayWritePos = 0;

    wetMixBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    wetMixBuffer.clear();

    setLatencySamples (SpectralMorphEngine::kFftSize);

    smoothedSyrinx.reset (currentSampleRate, 0.025);
    smoothedChirp.reset (currentSampleRate, 0.025);
    smoothedWildness.reset (currentSampleRate, 0.025);
    smoothedBirdLevel.reset (currentSampleRate, 0.025);
    smoothedMorph.reset (currentSampleRate, 0.025);
    smoothedFlock.reset (currentSampleRate, 0.025);
    smoothedCanopy.reset (currentSampleRate, 0.040);
    smoothedMix.reset (currentSampleRate, 0.025);
    smoothedOutputGain.reset (currentSampleRate, 0.020);

    smoothedSyrinx.setCurrentAndTargetValue (syrinxParam->load());
    smoothedChirp.setCurrentAndTargetValue (chirpParam->load());
    smoothedWildness.setCurrentAndTargetValue (wildnessParam->load());
    smoothedBirdLevel.setCurrentAndTargetValue (birdLevelParam->load());
    smoothedMorph.setCurrentAndTargetValue (morphParam->load());
    smoothedFlock.setCurrentAndTargetValue (flockParam->load());
    smoothedCanopy.setCurrentAndTargetValue (canopyParam->load());
    smoothedMix.setCurrentAndTargetValue (mixParam->load());
    smoothedOutputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputGainParam->load()));
}

void SyrinxAudioProcessor::releaseResources()
{
    dryDelayBuffer.setSize (0, 0);
    wetMixBuffer.setSize (0, 0);
}

bool SyrinxAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono()
        && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn == mainOut)
        return true;

    return mainIn == juce::AudioChannelSet::mono()
        && mainOut == juce::AudioChannelSet::stereo();
}

void SyrinxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numInputChannels  = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples        = buffer.getNumSamples();

    if (numSamples == 0 || numOutputChannels == 0)
        return;

    if (numInputChannels == 1 && numOutputChannels == 2)
    {
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
    }
    else
    {
        for (int ch = numInputChannels; ch < numOutputChannels; ++ch)
            buffer.clear (ch, 0, numSamples);
    }

    // Read host BPM cleanly for Tempo Sync mode
    double hostBpm = 120.0;
    if (auto* ph = getPlayHead())
    {
        if (auto posInfo = ph->getPosition())
        {
            if (auto bpm = posInfo->getBpm())
                hostBpm = juce::jlimit (40.0, 240.0, *bpm);
        }
    }
    liveHostBpm.store (hostBpm, std::memory_order_relaxed);

    const bool isStereo = numOutputChannels >= 2;
    const bool pitchLock = pitchLockParam->load() >= 0.5f;
    const bool tempoSync = tempoSyncParam->load() >= 0.5f;
    const int triggerMode = juce::roundToInt (triggerModeParam->load());
    const int intervalMode = juce::roundToInt (intervalParam->load());
    const float trillRateNorm = trillRateParam->load();

    smoothedSyrinx.setTargetValue (syrinxParam->load());
    smoothedChirp.setTargetValue (chirpParam->load());
    smoothedWildness.setTargetValue (wildnessParam->load());
    smoothedBirdLevel.setTargetValue (birdLevelParam->load());
    smoothedMorph.setTargetValue (morphParam->load());
    smoothedFlock.setTargetValue (flockParam->load());
    smoothedCanopy.setTargetValue (canopyParam->load());
    smoothedMix.setTargetValue (mixParam->load());
    smoothedOutputGain.setTargetValue (juce::Decibels::decibelsToGain (outputGainParam->load()));

    if (wetMixBuffer.getNumSamples() < numSamples)
        wetMixBuffer.setSize (2, numSamples, false, false, true);

    const BirdClip* activeClip = birdLibrary.getActiveClip();

    float* leftPtr  = buffer.getWritePointer (0);
    float* rightPtr = isStereo ? buffer.getWritePointer (1) : nullptr;
    float* wetL = wetMixBuffer.getWritePointer (0);
    float* wetR = wetMixBuffer.getWritePointer (1);

    float lastHz = 0.0f;
    float lastConf = 0.0f;
    bool lastSinging = false;
    float lastCanopy = canopyParam->load();

    // Per-sample tracking, Syrinx track-transform, STFT spectral morph, and Bird Sampler
    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = leftPtr[i];
        const float inR = isStereo ? rightPtr[i] : inL;
        const float monoIn = 0.5f * (inL + inR);

        // Store dry input in latency-aligned circular buffer (read delayed by kFftSize samples)
        const float alignedDryL = dryDelayBuffer.getSample (0, dryDelayWritePos);
        const float alignedDryR = dryDelayBuffer.getSample (1, dryDelayWritePos);
        dryDelayBuffer.setSample (0, dryDelayWritePos, inL);
        dryDelayBuffer.setSample (1, dryDelayWritePos, inR);
        dryDelayWritePos = (dryDelayWritePos + 1) % SpectralMorphEngine::kFftSize;

        // 1. Track pitch, transients & phrase gaps
        const TrackerFrame tracker = inputTracker.processSample (monoIn);
        lastHz = tracker.smoothedHz;
        lastConf = tracker.pitchConfidence;
        lastSinging = tracker.isSinging;

        const float syrinxAmt = smoothedSyrinx.getNextValue();
        const float chirpAmt  = smoothedChirp.getNextValue();
        const float wildness  = smoothedWildness.getNextValue();
        const float birdLvl   = smoothedBirdLevel.getNextValue();
        const float morphAmt  = smoothedMorph.getNextValue();
        const float flockAmt  = smoothedFlock.getNextValue();
        lastCanopy            = smoothedCanopy.getNextValue();

        // 2. Track -> Bird transformation (Syrinx resonator, onset chirp scoop, tempo/free trill)
        float procL = inL;
        float procR = inR;
        SyrinxEngine::Params syrinxParams;
        syrinxParams.syrinxAmount = syrinxAmt;
        syrinxParams.chirpAmount = chirpAmt;
        syrinxParams.trillRateNorm = trillRateNorm;
        syrinxParams.wildness = wildness;
        syrinxParams.pitchLock = pitchLock;
        syrinxParams.tempoSync = tempoSync;
        syrinxParams.hostBpm = hostBpm;
        syrinxEngine.processSample (procL, procR, isStereo, tracker, syrinxParams);

        // 3. STFT Spectral Morph (cross-synthesizes track with bird clip's spectrum)
        spectralMorph.processSample (activeClip, morphAmt, wildness, procL, procR, isStereo);

        // 4. Pitch-locked / Call-and-Response Bird Sampler Layer
        float birdL = 0.0f;
        float birdR = 0.0f;
        BirdSamplerEngine::Params samplerParams;
        samplerParams.level = birdLvl;
        samplerParams.flockAmount = flockAmt;
        samplerParams.wildness = wildness;
        samplerParams.triggerMode = triggerMode;
        samplerParams.intervalMode = intervalMode;
        samplerParams.pitchLock = pitchLock;
        samplerParams.tempoSync = tempoSync;
        samplerParams.hostBpm = hostBpm;
        birdSampler.processSample (activeClip, tracker, samplerParams, birdL, birdR);

        // Sum transformed track + bird audio layer into wet buffer; keep aligned dry in main buffer
        wetL[i] = procL + birdL * 0.72f;
        wetR[i] = procR + birdR * 0.72f;

        leftPtr[i] = alignedDryL;
        if (isStereo)
            rightPtr[i] = alignedDryR;
    }

    liveDetectedHz.store (lastHz, std::memory_order_relaxed);
    livePitchConfidence.store (lastConf, std::memory_order_relaxed);
    liveIsSinging.store (lastSinging, std::memory_order_relaxed);

    // 5. Canopy Forest Ambience on wet signal (subtle foliage-damped stereo space)
    if (lastCanopy > 0.002f)
    {
        // Keep a pre-reverb copy in dryDelayScratch? Wait - simpler: process reverb in-place on a small blend
        // using canopyReverb's built-in wetLevel + dryLevel!
        for (int i = 0; i < numSamples; ++i)
        {
            wetL[i] = canopyPreDamp.processSample (0, wetL[i]) * lastCanopy + wetL[i] * (1.0f - lastCanopy);
            if (isStereo)
                wetR[i] = canopyPreDamp.processSample (1, wetR[i]) * lastCanopy + wetR[i] * (1.0f - lastCanopy);
        }

        juce::Reverb::Parameters revParams;
        revParams.roomSize   = 0.35f + 0.55f * lastCanopy;
        revParams.damping    = 0.72f - 0.25f * lastCanopy;
        revParams.wetLevel   = 0.55f * lastCanopy;
        revParams.dryLevel   = 1.0f - 0.22f * lastCanopy;
        revParams.width      = 0.65f + 0.35f * lastCanopy;
        revParams.freezeMode = 0.0f;
        canopyReverb.setParameters (revParams);

        juce::dsp::AudioBlock<float> wetBlock (wetMixBuffer.getArrayOfWritePointers(),
                                               static_cast<size_t> (isStereo ? 2 : 1),
                                               static_cast<size_t> (numSamples));
        juce::dsp::ProcessContextReplacing<float> revCtx (wetBlock);
        canopyReverb.process (revCtx);
    }

    // 6. Global Equal-Power Dry/Wet Mix + Output Trim
    for (int i = 0; i < numSamples; ++i)
    {
        const float mix = smoothedMix.getNextValue();
        const float outGain = smoothedOutputGain.getNextValue();

        const float dryWeight = std::cos (mix * juce::MathConstants<float>::halfPi);
        const float wetWeight = std::sin (mix * juce::MathConstants<float>::halfPi);

        leftPtr[i] = (leftPtr[i] * dryWeight + wetL[i] * wetWeight) * outGain;
        if (isStereo)
            rightPtr[i] = (rightPtr[i] * dryWeight + wetR[i] * wetWeight) * outGain;
    }
}

bool SyrinxAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* SyrinxAudioProcessor::createEditor()
{
    return new SyrinxAudioProcessorEditor (*this);
}

void SyrinxAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (customBirdFilePath.isNotEmpty())
        xml->setAttribute ("birdFilePath", customBirdFilePath);
    copyXmlToBinary (*xml, destData);
}

void SyrinxAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        customBirdFilePath = xmlState->getStringAttribute ("birdFilePath", {});
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));

        const int presetIdx = juce::roundToInt (birdPresetParam->load());
        if (presetIdx == BirdLibrary::CustomFile && customBirdFilePath.isNotEmpty())
        {
            juce::File f (customBirdFilePath);
            if (f.existsAsFile())
                birdLibrary.loadAudioFile (f);
        }
        else
        {
            birdLibrary.selectBuiltinPreset (presetIdx);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SyrinxAudioProcessor();
}

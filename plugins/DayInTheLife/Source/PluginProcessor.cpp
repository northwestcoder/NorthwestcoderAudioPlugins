#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

DayInTheLifeAudioProcessor::DayInTheLifeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    durationParam    = apvts.getRawParameterValue ("duration");
    musicalKeyParam  = apvts.getRawParameterValue ("musicalKey");
    chaosParam       = apvts.getRawParameterValue ("chaos");
    densityParam     = apvts.getRawParameterValue ("density");
    inputFollowParam = apvts.getRawParameterValue ("inputFollow");
    tapeSpaceParam   = apvts.getRawParameterValue ("tapeSpace");
    chordDecayParam  = apvts.getRawParameterValue ("chordDecay");
    mixParam         = apvts.getRawParameterValue ("mix");
    climaxModeParam  = apvts.getRawParameterValue ("climaxMode");
    triggerModeParam = apvts.getRawParameterValue ("triggerMode");
    outputGainParam  = apvts.getRawParameterValue ("outputGain");
}

juce::AudioProcessorValueTreeState::ParameterLayout DayInTheLifeAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "duration", 1 },
        "Build Time",
        juce::NormalisableRange<float> (10.0f, 120.0f, 0.5f),
        24.0f,
        juce::AudioParameterFloatAttributes().withLabel ("s")));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "musicalKey", 1 },
        "Main Key",
        juce::StringArray {
            "Auto (Input)",
            "C Major",  "Db Major", "D Major",  "Eb Major", "E Major",  "F Major",
            "F# Major", "G Major",  "Ab Major", "A Major",  "Bb Major", "B Major",
            "C Minor",  "C# Minor", "D Minor",  "Eb Minor", "E Minor",  "F Minor",
            "F# Minor", "G Minor",  "Ab Minor", "A Minor",  "Bb Minor", "B Minor"
        },
        5)); // Default: E Major

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "chaos", 1 },
        "Chaos / Gliss",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.35f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "density", 1 },
        "Ensemble Size",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.85f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "inputFollow", 1 },
        "Input Follow",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.60f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tapeSpace", 1 },
        "67 Tape & Room",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.55f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "chordDecay", 1 },
        "Chord Decay",
        juce::NormalisableRange<float> (2.0f, 30.0f, 0.5f),
        8.0f,
        juce::AudioParameterFloatAttributes().withLabel ("s")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mix", 1 },
        "Orchestra Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.75f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "climaxMode", 1 },
        "Climax Behavior",
        juce::StringArray { "Final Chord", "Sustain Peak", "Loop Build" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "triggerMode", 1 },
        "Trigger Mode",
        juce::StringArray { "Auto Input", "Host Play", "Manual" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGain", 1 },
        "Output",
        juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return { params.begin(), params.end() };
}

const juce::String DayInTheLifeAudioProcessor::getName() const { return JucePlugin_Name; }
bool DayInTheLifeAudioProcessor::acceptsMidi() const { return false; }
bool DayInTheLifeAudioProcessor::producesMidi() const { return false; }
bool DayInTheLifeAudioProcessor::isMidiEffect() const { return false; }
double DayInTheLifeAudioProcessor::getTailLengthSeconds() const { return 12.0; }

int DayInTheLifeAudioProcessor::getNumPrograms() { return 1; }
int DayInTheLifeAudioProcessor::getCurrentProgram() { return 0; }
void DayInTheLifeAudioProcessor::setCurrentProgram (int) {}
const juce::String DayInTheLifeAudioProcessor::getProgramName (int) { return {}; }
void DayInTheLifeAudioProcessor::changeProgramName (int, const juce::String&) {}

void DayInTheLifeAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const auto totalNumChannels = static_cast<juce::uint32> (juce::jmax (1, getTotalNumOutputChannels()));

    inputAnalyzer.prepare (currentSampleRate);
    for (int i = 0; i < ditl::kNumInstruments; ++i)
        voices[static_cast<size_t> (i)].prepare (currentSampleRate, 0x9e3779b9u ^ static_cast<uint32_t> (i * 7919 + 17));

    finalChord.prepare (currentSampleRate);

    juce::dsp::ProcessSpec spec { currentSampleRate, static_cast<juce::uint32> (samplesPerBlock), totalNumChannels };
    studioReverb.prepare (spec);
    studioReverb.reset();

    wetBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    wetBuffer.clear();

    smoothedChaos.reset (currentSampleRate, 0.03);
    smoothedDensity.reset (currentSampleRate, 0.03);
    smoothedInputFollow.reset (currentSampleRate, 0.03);
    smoothedTapeSpace.reset (currentSampleRate, 0.04);
    smoothedMix.reset (currentSampleRate, 0.025);
    smoothedOutputGain.reset (currentSampleRate, 0.02);

    smoothedChaos.setCurrentAndTargetValue (chaosParam->load());
    smoothedDensity.setCurrentAndTargetValue (densityParam->load());
    smoothedInputFollow.setCurrentAndTargetValue (inputFollowParam->load());
    smoothedTapeSpace.setCurrentAndTargetValue (tapeSpaceParam->load());
    smoothedMix.setCurrentAndTargetValue (mixParam->load());
    smoothedOutputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputGainParam->load()));

    resetBuildState();
}

void DayInTheLifeAudioProcessor::releaseResources()
{
    wetBuffer.setSize (0, 0);
}

void DayInTheLifeAudioProcessor::resetBuildState() noexcept
{
    buildState = BuildState::Idle;
    elapsedSeconds = 0.0;
    autoTriggerArmed = true;
    finalChord.reset();
    for (auto& v : voices)
        v.reset();
}

bool DayInTheLifeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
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

void DayInTheLifeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numInputChannels  = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples        = buffer.getNumSamples();

    if (numSamples == 0 || numOutputChannels == 0)
        return;

    if (numInputChannels == 1 && numOutputChannels == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
    else
        for (int ch = numInputChannels; ch < numOutputChannels; ++ch)
            buffer.clear (ch, 0, numSamples);

    if (wetBuffer.getNumSamples() < numSamples)
        wetBuffer.setSize (2, numSamples, false, false, true);
    wetBuffer.clear();

    // Handle UI lock-free actions
    if (pendingReset.exchange (false, std::memory_order_acq_rel))
        resetBuildState();

    if (pendingIgnite.exchange (false, std::memory_order_acq_rel))
    {
        finalChord.reset();
        buildState = BuildState::Building;
        elapsedSeconds = 0.0;
        autoTriggerArmed = false;
    }

    const float targetDuration = juce::jlimit (10.0f, 120.0f, durationParam->load());
    const int keyChoiceIdx     = juce::roundToInt (musicalKeyParam->load());
    const int climaxMode       = juce::roundToInt (climaxModeParam->load());
    const int triggerMode      = juce::roundToInt (triggerModeParam->load());

    // Host Transport tracking for Host Play mode (triggerMode == 1)
    bool hostPlaying = false;
    if (auto* playHead = getPlayHead())
    {
        if (auto posInfo = playHead->getPosition())
            hostPlaying = posInfo->getIsPlaying();
    }

    if (triggerMode == 1)
    {
        if (hostPlaying && ! wasHostPlaying)
        {
            finalChord.reset();
            buildState = BuildState::Building;
            elapsedSeconds = 0.0;
        }
        else if (! hostPlaying && wasHostPlaying)
        {
            resetBuildState();
        }
    }
    wasHostPlaying = hostPlaying;

    smoothedChaos.setTargetValue (chaosParam->load());
    smoothedDensity.setTargetValue (densityParam->load());
    smoothedInputFollow.setTargetValue (inputFollowParam->load());
    smoothedTapeSpace.setTargetValue (tapeSpaceParam->load());
    smoothedMix.setTargetValue (mixParam->load());
    smoothedOutputGain.setTargetValue (juce::Decibels::decibelsToGain (outputGainParam->load()));

    const auto& specs = ditl::getInstrumentSpecs();
    const bool isStereo = numOutputChannels >= 2;

    float* leftData  = buffer.getWritePointer (0);
    float* rightData = isStereo ? buffer.getWritePointer (1) : nullptr;
    float* wetL      = wetBuffer.getWritePointer (0);
    float* wetR      = wetBuffer.getWritePointer (1);

    const double dtSec = 1.0 / currentSampleRate;
    float lastTapeSpace = tapeSpaceParam->load();
    int activeKeyRootPc = 4;
    bool activeKeyIsMinor = false;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = leftData[i];
        const float dryR = isStereo ? rightData[i] : dryL;

        const float chaos       = smoothedChaos.getNextValue();
        const float density     = smoothedDensity.getNextValue();
        const float inputFollow = smoothedInputFollow.getNextValue();
        const float tapeSpace   = smoothedTapeSpace.getNextValue();
        lastTapeSpace = tapeSpace;

        float currentProgress = 0.0f;
        if (buildState == BuildState::Building)
            currentProgress = juce::jlimit (0.0f, 1.0f, static_cast<float> (elapsedSeconds / static_cast<double> (targetDuration)));
        else if (buildState == BuildState::SustainingPeak)
            currentProgress = 1.0f;

        // Analyze live audio input & generate Abbey Road ADT + varispeed wash
        float inputWashL = 0.0f;
        float inputWashR = 0.0f;
        inputAnalyzer.processSample (dryL, dryR, currentProgress, inputWashL, inputWashR);

        const float fastEnv = inputAnalyzer.getFastEnv();
        const float slowEnv = inputAnalyzer.getSlowEnv();

        // Resolve effective Key (Auto Input vs explicit Major/Minor key)
        if (keyChoiceIdx <= 0)
        {
            activeKeyRootPc = inputAnalyzer.getDetectedPitchClass();
            activeKeyIsMinor = false;
        }
        else if (keyChoiceIdx <= 12)
        {
            activeKeyRootPc = keyChoiceIdx - 1;
            activeKeyIsMinor = false;
        }
        else
        {
            activeKeyRootPc = (keyChoiceIdx - 13) % 12;
            activeKeyIsMinor = true;
        }

        // Auto-input triggering (triggerMode == 0)
        if (triggerMode == 0 && buildState == BuildState::Idle)
        {
            if (autoTriggerArmed && fastEnv > 0.004f)
            {
                finalChord.reset();
                buildState = BuildState::Building;
                elapsedSeconds = 0.0;
                autoTriggerArmed = false;
            }
            else if (! autoTriggerArmed && fastEnv < 0.0015f)
            {
                autoTriggerArmed = true;
            }
        }

        // Advance crescendo timeline
        if (buildState == BuildState::Building)
        {
            elapsedSeconds += dtSec;
            if (elapsedSeconds >= static_cast<double> (targetDuration))
            {
                if (climaxMode == 0) // Final Chord
                {
                    elapsedSeconds = static_cast<double> (targetDuration);
                    buildState = BuildState::ClimaxChord;
                    finalChord.trigger (activeKeyRootPc, activeKeyIsMinor, chordDecayParam->load());
                }
                else if (climaxMode == 1) // Sustain Peak
                {
                    elapsedSeconds = static_cast<double> (targetDuration);
                    buildState = BuildState::SustainingPeak;
                }
                else // Loop Build
                {
                    elapsedSeconds = 0.0;
                }
            }
        }
        else if (buildState == BuildState::ClimaxChord)
        {
            if (! finalChord.isActive())
            {
                buildState = BuildState::Idle;
                elapsedSeconds = 0.0;
            }
        }

        // Compute normalized input envelope & brightness for the orchestra
        const float envNorm = juce::jlimit (0.0f, 1.5f, (0.55f * fastEnv + 0.45f * slowEnv) * 4.5f);
        const float bright   = inputAnalyzer.getBrightness();

        float orchL = 0.0f;
        float orchR = 0.0f;

        // Render all 12 orchestral sections in the active Key
        for (int v = 0; v < ditl::kNumInstruments; ++v)
        {
            voices[static_cast<size_t> (v)].process (specs[static_cast<size_t> (v)],
                                                     currentProgress,
                                                     density,
                                                     chaos,
                                                     activeKeyRootPc,
                                                     activeKeyIsMinor,
                                                     envNorm,
                                                     bright,
                                                     inputFollow,
                                                     i,
                                                     orchL,
                                                     orchR);
        }

        // Scale down multi-voice accumulation cleanly + blend input ADT wash
        const float orchScale = 0.34f / (1.0f + 0.35f * density);
        const float washBlend = (0.12f + 0.38f * currentProgress) * (buildState == BuildState::Idle ? 0.0f : 1.0f);

        float stageL = orchL * orchScale + inputWashL * washBlend;
        float stageR = orchR * orchScale + inputWashR * washBlend;

        // Render Abbey Road Final Chord bank if triggered
        finalChord.process (stageL, stageR);

        // '67 Tape Saturation (warm EMI REDD console soft clipping, intensifies with progress)
        const float tapeDrive = 1.0f + tapeSpace * (0.9f + 1.6f * currentProgress);
        stageL = std::tanh (stageL * tapeDrive) / (0.85f + 0.15f * tapeDrive);
        stageR = std::tanh (stageR * tapeDrive) / (0.85f + 0.15f * tapeDrive);

        wetL[i] = stageL;
        wetR[i] = stageR;
    }

    // Abbey Road Studio One Room Reverb on the orchestral bus
    if (lastTapeSpace > 0.01f)
    {
        juce::Reverb::Parameters revParams;
        revParams.roomSize   = 0.48f + 0.48f * lastTapeSpace;
        revParams.damping    = 0.58f - 0.30f * lastTapeSpace;
        revParams.wetLevel   = 0.25f + 0.50f * lastTapeSpace;
        revParams.dryLevel   = 0.88f - 0.22f * lastTapeSpace;
        revParams.width      = 0.85f;
        revParams.freezeMode = 0.0f;
        studioReverb.setParameters (revParams);

        juce::dsp::AudioBlock<float> wetBlock (wetBuffer);
        juce::dsp::ProcessContextReplacing<float> revContext (wetBlock);
        studioReverb.process (revContext);
    }

    // Equal-power / additive-friendly Wet-Dry Mix + Master Soft Limiter
    for (int i = 0; i < numSamples; ++i)
    {
        const float mix = smoothedMix.getNextValue();
        const float outGain = smoothedOutputGain.getNextValue();

        const float dryWeight = std::cos (mix * juce::MathConstants<float>::halfPi * 0.65f);
        const float wetWeight = std::sin (mix * juce::MathConstants<float>::halfPi);

        const float dryL = leftData[i];
        const float dryR = isStereo ? rightData[i] : dryL;

        float outL = (dryL * dryWeight + wetL[i] * wetWeight) * outGain;
        float outR = (dryR * dryWeight + wetR[i] * wetWeight) * outGain;

        // Safety soft limiter ceiling at ~ -0.3 dBFS
        outL = std::tanh (outL * 0.92f) * 0.96f;
        outR = std::tanh (outR * 0.92f) * 0.96f;

        leftData[i] = isStereo ? outL : 0.5f * (outL + outR);
        if (isStereo)
            rightData[i] = outR;
    }

    // Update UI telemetry atomics once per block
    const float blockProgress = (buildState == BuildState::Building)
                                    ? juce::jlimit (0.0f, 1.0f, static_cast<float> (elapsedSeconds / static_cast<double> (targetDuration)))
                                    : (buildState == BuildState::SustainingPeak ? 1.0f : 0.0f);

    liveProgress.store (blockProgress, std::memory_order_relaxed);
    liveElapsedSeconds.store (static_cast<float> (elapsedSeconds), std::memory_order_relaxed);
    liveBuildState.store (static_cast<int> (buildState), std::memory_order_relaxed);
    liveDetectedPitchClass.store (activeKeyRootPc, std::memory_order_relaxed);
    liveKeyIsMinor.store (activeKeyIsMinor, std::memory_order_relaxed);
    liveChordLevel.store (finalChord.getLiveLevel(), std::memory_order_relaxed);
    liveInputLevel.store (juce::jlimit (0.0f, 1.0f, inputAnalyzer.getFastEnv() * 3.0f), std::memory_order_relaxed);

    for (int v = 0; v < ditl::kNumInstruments; ++v)
    {
        voiceLevels[static_cast<size_t> (v)].store (voices[static_cast<size_t> (v)].getLiveLevel(), std::memory_order_relaxed);
        voicePitches[static_cast<size_t> (v)].store (voices[static_cast<size_t> (v)].getLivePitchNorm(), std::memory_order_relaxed);
    }
}

bool DayInTheLifeAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* DayInTheLifeAudioProcessor::createEditor()
{
    return new DayInTheLifeAudioProcessorEditor (*this);
}

void DayInTheLifeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void DayInTheLifeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DayInTheLifeAudioProcessor();
}

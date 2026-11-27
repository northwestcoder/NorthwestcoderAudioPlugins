#pragma once

#include <array>
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "InputAnalyzer.h"
#include "OrchestraEngine.h"

class DayInTheLifeAudioProcessor final : public juce::AudioProcessor
{
public:
    enum class BuildState
    {
        Idle = 0,
        Building = 1,
        ClimaxChord = 2,
        SustainingPeak = 3
    };

    DayInTheLifeAudioProcessor();
    ~DayInTheLifeAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // UI action triggers (lock-free)
    void triggerIgnite() noexcept { pendingIgnite.store (true, std::memory_order_release); }
    void triggerReset() noexcept  { pendingReset.store (true, std::memory_order_release); }

    // Live telemetry for Editor visualization
    float getLiveProgress() const noexcept { return liveProgress.load (std::memory_order_relaxed); }
    float getLiveElapsedSeconds() const noexcept { return liveElapsedSeconds.load (std::memory_order_relaxed); }
    BuildState getLiveBuildState() const noexcept { return static_cast<BuildState> (liveBuildState.load (std::memory_order_relaxed)); }
    int getLiveDetectedPitchClass() const noexcept { return liveDetectedPitchClass.load (std::memory_order_relaxed); }
    bool getLiveKeyIsMinor() const noexcept { return liveKeyIsMinor.load (std::memory_order_relaxed); }
    float getLiveChordLevel() const noexcept { return liveChordLevel.load (std::memory_order_relaxed); }
    float getLiveInputLevel() const noexcept { return liveInputLevel.load (std::memory_order_relaxed); }
    float getLiveVoiceLevel (int idx) const noexcept { return voiceLevels[static_cast<size_t> (idx)].load (std::memory_order_relaxed); }
    float getLiveVoicePitch (int idx) const noexcept { return voicePitches[static_cast<size_t> (idx)].load (std::memory_order_relaxed); }

private:
    void resetBuildState() noexcept;

    juce::AudioProcessorValueTreeState apvts;

    ditl::InputAnalyzer inputAnalyzer;
    std::array<ditl::InstrumentVoice, ditl::kNumInstruments> voices;
    ditl::FinalChordBank finalChord;

    // Abbey Road Studio One Space + 1967 Tape Saturation
    juce::dsp::Reverb studioReverb;
    juce::AudioBuffer<float> wetBuffer;

    // Smoothed controls
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedChaos;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedDensity;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedInputFollow;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedTapeSpace;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedOutputGain;

    double currentSampleRate = 44100.0;
    double elapsedSeconds = 0.0;
    BuildState buildState = BuildState::Idle;
    bool wasHostPlaying = false;
    bool autoTriggerArmed = true;

    std::atomic<bool> pendingIgnite { false };
    std::atomic<bool> pendingReset { false };

    // Telemetry
    std::atomic<float> liveProgress { 0.0f };
    std::atomic<float> liveElapsedSeconds { 0.0f };
    std::atomic<int> liveBuildState { 0 };
    std::atomic<int> liveDetectedPitchClass { 4 };
    std::atomic<bool> liveKeyIsMinor { false };
    std::atomic<float> liveChordLevel { 0.0f };
    std::atomic<float> liveInputLevel { 0.0f };
    std::array<std::atomic<float>, ditl::kNumInstruments> voiceLevels {};
    std::array<std::atomic<float>, ditl::kNumInstruments> voicePitches {};

    // Cached parameter pointers
    std::atomic<float>* durationParam    = nullptr;
    std::atomic<float>* musicalKeyParam  = nullptr;
    std::atomic<float>* chaosParam       = nullptr;
    std::atomic<float>* densityParam     = nullptr;
    std::atomic<float>* inputFollowParam = nullptr;
    std::atomic<float>* tapeSpaceParam   = nullptr;
    std::atomic<float>* chordDecayParam  = nullptr;
    std::atomic<float>* mixParam         = nullptr;
    std::atomic<float>* climaxModeParam  = nullptr;
    std::atomic<float>* triggerModeParam = nullptr;
    std::atomic<float>* outputGainParam  = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DayInTheLifeAudioProcessor)
};

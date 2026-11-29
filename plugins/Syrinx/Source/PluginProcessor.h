#pragma once

#include <atomic>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "BirdLibrary.h"
#include "BirdSamplerEngine.h"
#include "InputTracker.h"
#include "SpectralMorphEngine.h"
#include "SyrinxEngine.h"

class SyrinxAudioProcessor final : public juce::AudioProcessor,
                                   private juce::AudioProcessorValueTreeState::Listener
{
public:
    SyrinxAudioProcessor();
    ~SyrinxAudioProcessor() override;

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
    BirdLibrary& getBirdLibrary() { return birdLibrary; }

    /** Loads a user bird audio file and updates APVTS preset parameter. Returns empty string on success. */
    juce::String loadCustomBirdFile (const juce::File& file);

    // Live UI telemetry (atomics)
    float getLiveDetectedHz() const noexcept { return liveDetectedHz.load (std::memory_order_relaxed); }
    float getLivePitchConfidence() const noexcept { return livePitchConfidence.load (std::memory_order_relaxed); }
    bool getLiveIsSinging() const noexcept { return liveIsSinging.load (std::memory_order_relaxed); }
    double getLiveHostBpm() const noexcept { return liveHostBpm.load (std::memory_order_relaxed); }
    float getLiveBirdPlayhead() const noexcept { return birdSampler.getLivePlayheadNormalized(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    juce::AudioProcessorValueTreeState apvts;
    BirdLibrary birdLibrary;

    InputTracker inputTracker;
    SyrinxEngine syrinxEngine;
    BirdSamplerEngine birdSampler;
    SpectralMorphEngine spectralMorph;

    // Canopy outdoor foliage reverb + dry latency alignment delay
    juce::dsp::Reverb canopyReverb;
    juce::dsp::StateVariableTPTFilter<float> canopyPreDamp;
    juce::AudioBuffer<float> dryDelayBuffer;
    int dryDelayWritePos = 0;

    juce::AudioBuffer<float> wetMixBuffer;

    // Smoothed parameters
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedSyrinx;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedChirp;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedWildness;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedBirdLevel;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMorph;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedFlock;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedCanopy;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedOutputGain;

    std::atomic<float>* syrinxParam = nullptr;
    std::atomic<float>* chirpParam = nullptr;
    std::atomic<float>* trillRateParam = nullptr;
    std::atomic<float>* wildnessParam = nullptr;
    std::atomic<float>* birdLevelParam = nullptr;
    std::atomic<float>* morphParam = nullptr;
    std::atomic<float>* intervalParam = nullptr;
    std::atomic<float>* flockParam = nullptr;
    std::atomic<float>* canopyParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* outputGainParam = nullptr;
    std::atomic<float>* pitchLockParam = nullptr;
    std::atomic<float>* tempoSyncParam = nullptr;
    std::atomic<float>* triggerModeParam = nullptr;
    std::atomic<float>* birdPresetParam = nullptr;

    std::atomic<float> liveDetectedHz { 0.0f };
    std::atomic<float> livePitchConfidence { 0.0f };
    std::atomic<bool> liveIsSinging { false };
    std::atomic<double> liveHostBpm { 120.0 };

    double currentSampleRate = 44100.0;
    juce::String customBirdFilePath;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SyrinxAudioProcessor)
};

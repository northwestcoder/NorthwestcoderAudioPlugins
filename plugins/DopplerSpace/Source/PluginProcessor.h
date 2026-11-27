#pragma once

#include <atomic>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class DopplerSpaceAudioProcessor final : public juce::AudioProcessor
{
public:
    DopplerSpaceAudioProcessor();
    ~DopplerSpaceAudioProcessor() override = default;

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
    float getLiveNormalizedPosition() const noexcept { return livePosition.load (std::memory_order_relaxed); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts;

    // Doppler DSP
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> dopplerDelay { 19200 };
    juce::dsp::StateVariableTPTFilter<float> airAbsorptionFilter;

    // Acoustic Space DSP (pre-delay + stereo reverb)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> spacePreDelay { 19200 };
    juce::dsp::Reverb spaceReverb;
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float> mixBuffer;

    // Smoothed controls to prevent zipper noise on real-time automation/drags
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedPos;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedDepth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedPan3d;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMaxDopplerDist;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedSpaceSize;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedSpaceMix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedOutputGain;

    double currentSampleRate = 44100.0;
    double lfoPhase = 0.0;

    std::atomic<float> livePosition { 0.0f };

    // Cached atomic parameter pointers
    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* positionParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* pan3dParam = nullptr;
    std::atomic<float>* maxDopplerDistParam = nullptr;
    std::atomic<float>* spaceSizeParam = nullptr;
    std::atomic<float>* spaceMixParam = nullptr;
    std::atomic<float>* outputGainParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DopplerSpaceAudioProcessor)
};

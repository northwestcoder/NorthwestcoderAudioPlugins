#pragma once

#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class AbbeyLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    AbbeyLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;
};

class DayInTheLifeAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit DayInTheLifeAudioProcessorEditor (DayInTheLifeAudioProcessor&);
    ~DayInTheLifeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void configureKnob (juce::Slider& slider, juce::Label& titleLabel,
                        const juce::String& title, juce::Colour accent);
    void updateUiState();

    void drawStagePanel (juce::Graphics& g, juce::Rectangle<float> area);
    void drawTimelinePanel (juce::Graphics& g, juce::Rectangle<float> area);

    DayInTheLifeAudioProcessor& audioProcessor;
    AbbeyLookAndFeel abbeyLookAndFeel;

    // Key selector (header)
    juce::ComboBox keySelector;

    // Trigger mode buttons (header)
    juce::TextButton autoTriggerBtn   { "AUTO" };
    juce::TextButton hostTriggerBtn   { "HOST" };
    juce::TextButton manualTriggerBtn { "MAN" };

    // Climax mode buttons (header)
    juce::TextButton climaxChordBtn   { "CHORD" };
    juce::TextButton climaxSustainBtn { "HOLD" };
    juce::TextButton climaxLoopBtn    { "LOOP" };

    // Action buttons (header)
    juce::TextButton igniteBtn { "IGNITE" };
    juce::TextButton resetBtn  { "RESET" };

    // 8 Rotary knobs (4 left + 4 right)
    juce::Slider durationSlider;
    juce::Slider chaosSlider;
    juce::Slider densitySlider;
    juce::Slider inputFollowSlider;
    juce::Slider tapeSpaceSlider;
    juce::Slider chordDecaySlider;
    juce::Slider mixSlider;
    juce::Slider outputGainSlider;

    juce::Label durationLabel, chaosLabel, densityLabel, inputFollowLabel;
    juce::Label tapeSpaceLabel, chordDecayLabel, mixLabel, outputGainLabel;

    juce::Label durationValueLabel, chaosValueLabel, densityValueLabel, inputFollowValueLabel;
    juce::Label tapeSpaceValueLabel, chordDecayValueLabel, mixValueLabel, outputGainValueLabel;

    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<ComboBoxAttachment> keyAttachment;
    std::unique_ptr<SliderAttachment> durationAttachment;
    std::unique_ptr<SliderAttachment> chaosAttachment;
    std::unique_ptr<SliderAttachment> densityAttachment;
    std::unique_ptr<SliderAttachment> inputFollowAttachment;
    std::unique_ptr<SliderAttachment> tapeSpaceAttachment;
    std::unique_ptr<SliderAttachment> chordDecayAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> outputGainAttachment;

    // Cached telemetry for smooth 30Hz painting
    float cachedProgress = 0.0f;
    float cachedElapsed = 0.0f;
    DayInTheLifeAudioProcessor::BuildState cachedState = DayInTheLifeAudioProcessor::BuildState::Idle;
    int cachedPitchClass = 4;
    bool cachedKeyIsMinor = false;
    float cachedChordLevel = 0.0f;
    float cachedInputLevel = 0.0f;
    std::array<float, ditl::kNumInstruments> cachedLevels {};
    std::array<float, ditl::kNumInstruments> cachedPitches {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DayInTheLifeAudioProcessorEditor)
};

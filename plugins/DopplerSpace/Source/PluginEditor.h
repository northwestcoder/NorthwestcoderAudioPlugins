#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class RackLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    static constexpr int accentColourPropertyId = 0x2001001;
};

class DopplerSpaceAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit DopplerSpaceAudioProcessorEditor (DopplerSpaceAudioProcessor&);
    ~DopplerSpaceAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void configureKnob (juce::Slider& slider, juce::Label& titleLabel,
                        const juce::String& title, juce::Colour accent);
    void updateModeUiState();

    DopplerSpaceAudioProcessor& audioProcessor;
    RackLookAndFeel rackLookAndFeel;

    // Motion mode switch (Auto vs Manual)
    juce::TextButton autoButton { "AUTO" };
    juce::TextButton manualButton { "MANUAL" };

    // Knobs
    juce::Slider rateSlider;
    juce::Slider positionSlider;
    juce::Slider depthSlider;
    juce::Slider pan3dSlider;
    juce::Slider maxDistSlider;
    juce::Slider spaceSizeSlider;
    juce::Slider spaceMixSlider;
    juce::Slider outputGainSlider;

    juce::Label rateLabel;
    juce::Label positionLabel;
    juce::Label depthLabel;
    juce::Label pan3dLabel;
    juce::Label maxDistLabel;
    juce::Label spaceSizeLabel;
    juce::Label spaceMixLabel;
    juce::Label outputGainLabel;

    juce::Label rateValueLabel;
    juce::Label positionValueLabel;
    juce::Label depthValueLabel;
    juce::Label pan3dValueLabel;
    juce::Label maxDistValueLabel;
    juce::Label spaceSizeValueLabel;
    juce::Label spaceMixValueLabel;
    juce::Label outputGainValueLabel;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> rateAttachment;
    std::unique_ptr<SliderAttachment> positionAttachment;
    std::unique_ptr<SliderAttachment> depthAttachment;
    std::unique_ptr<SliderAttachment> pan3dAttachment;
    std::unique_ptr<SliderAttachment> maxDistAttachment;
    std::unique_ptr<SliderAttachment> spaceSizeAttachment;
    std::unique_ptr<SliderAttachment> spaceMixAttachment;
    std::unique_ptr<SliderAttachment> outputGainAttachment;

    float displayedLivePosition = 0.0f;
    bool isManualMode = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DopplerSpaceAudioProcessorEditor)
};

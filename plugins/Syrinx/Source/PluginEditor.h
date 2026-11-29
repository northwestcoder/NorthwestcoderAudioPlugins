#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class SyrinxLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SyrinxLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;
};

class SyrinxAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         public juce::FileDragAndDropTarget,
                                         private juce::Timer
{
public:
    explicit SyrinxAudioProcessorEditor (SyrinxAudioProcessor&);
    ~SyrinxAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;

private:
    void timerCallback() override;
    void configureKnob (juce::Slider& slider, juce::Label& titleLabel,
                        const juce::String& title, juce::Colour accent);
    void updateUiReadouts();
    void openAudioFileChooser();

    SyrinxAudioProcessor& audioProcessor;
    SyrinxLookAndFeel lookAndFeel;

    // Header toggles & trigger mode buttons
    juce::TextButton pitchLockButton { "PITCH LOCK" };
    juce::TextButton tempoSyncButton { "TEMPO SYNC" };
    juce::TextButton followButton    { "FOLLOW" };
    juce::TextButton callRespButton  { "CALL & RESP" };
    juce::TextButton flockModeButton { "FLOCK" };

    // Bird source bar
    juce::ComboBox birdPresetBox;
    juce::TextButton loadAudioButton { "LOAD AUDIO" };
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool isDragHovering = false;
    juce::String statusBannerText;

    // Knobs (11 total across 3 hardware panels)
    juce::Slider syrinxSlider, chirpSlider, trillRateSlider, wildnessSlider;
    juce::Slider birdLevelSlider, morphSlider, intervalSlider, flockSlider;
    juce::Slider canopySlider, mixSlider, outputGainSlider;

    juce::Label syrinxLabel, chirpLabel, trillRateLabel, wildnessLabel;
    juce::Label birdLevelLabel, morphLabel, intervalLabel, flockLabel;
    juce::Label canopyLabel, mixLabel, outputGainLabel;

    juce::Label syrinxValueLabel, chirpValueLabel, trillRateValueLabel, wildnessValueLabel;
    juce::Label birdLevelValueLabel, morphValueLabel, intervalValueLabel, flockValueLabel;
    juce::Label canopyValueLabel, mixValueLabel, outputGainValueLabel;

    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    std::unique_ptr<SliderAttachment> syrinxAttachment, chirpAttachment, trillRateAttachment, wildnessAttachment;
    std::unique_ptr<SliderAttachment> birdLevelAttachment, morphAttachment, intervalAttachment, flockAttachment;
    std::unique_ptr<SliderAttachment> canopyAttachment, mixAttachment, outputGainAttachment;

    std::unique_ptr<ButtonAttachment> pitchLockAttachment, tempoSyncAttachment;
    std::unique_ptr<ComboBoxAttachment> birdPresetAttachment;

    // Cached telemetry for smooth waveform / pitch meter rendering
    float displayedPlayhead = 0.0f;
    float displayedHz = 0.0f;
    float displayedConfidence = 0.0f;
    bool displayedSinging = false;
    double displayedBpm = 120.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SyrinxAudioProcessorEditor)
};

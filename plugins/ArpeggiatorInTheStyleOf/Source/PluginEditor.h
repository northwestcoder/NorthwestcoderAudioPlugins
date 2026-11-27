#pragma once

#include <array>
#include <deque>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class StyleArpLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    StyleArpLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;
};

class ArpeggiatorInTheStyleOfAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                                         private juce::Timer
{
public:
    explicit ArpeggiatorInTheStyleOfAudioProcessorEditor (ArpeggiatorInTheStyleOfAudioProcessor&);
    ~ArpeggiatorInTheStyleOfAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    struct RibbonNote
    {
        int midiNote = 60;
        int velocity = 96;
        float gateRatio = 0.8f;
        bool isRest = false;
        bool isGhost = false;
        bool isOrnament = false;
        arpstyle::TechniqueTag technique = arpstyle::TechniqueTag::ArpCell;
    };

    void timerCallback() override;
    void configureKnob (juce::Slider& slider, juce::Label& titleLabel,
                        juce::Label& valueLabel, const juce::String& title,
                        bool isHero);
    void refreshAccentColours (juce::Colour accent);
    void updateButtonStates();
    void updateValueLabels();

    void drawHeader (juce::Graphics& g, juce::Rectangle<float> area, const arpstyle::ArtistProfile& profile);
    void drawRibbonPanel (juce::Graphics& g, juce::Rectangle<float> area, const arpstyle::ArtistProfile& profile);
    void drawControlsFrame (juce::Graphics& g, juce::Rectangle<float> area, const arpstyle::ArtistProfile& profile);
    void drawKeyboardStrip (juce::Graphics& g, juce::Rectangle<float> area, const arpstyle::ArtistProfile& profile);

    int hitTestPianoKey (juce::Point<float> pos) const noexcept;
    void handleChordPadClick (int padIndex);

    ArpeggiatorInTheStyleOfAudioProcessor& audioProcessor;
    StyleArpLookAndFeel customLaf;

    // 10 Artist preset buttons
    std::array<juce::TextButton, arpstyle::kNumArtists> artistButtons;

    // Header utility toggles
    juce::TextButton hostSyncBtn  { "HOST SYNC" };
    juce::TextButton latchBtn     { "LATCH" };
    juce::TextButton harmonizeBtn { "1-NOTE VOICING" };
    juce::TextButton auditionBtn  { "AUDITION" };
    juce::TextButton panicBtn     { "CLEAR" };

    // Rotary knobs (2 Hero + 4 Supporting)
    juce::Slider subdivisionSlider;
    juce::Slider varianceSlider;
    juce::Slider octaveSlider;
    juce::Slider gateSlider;
    juce::Slider swingSlider;
    juce::Slider tempoSlider;

    juce::Label subdivisionLabel, varianceLabel, octaveLabel, gateLabel, swingLabel, tempoLabel;
    juce::Label subdivisionValueLabel, varianceValueLabel, octaveValueLabel, gateValueLabel, swingValueLabel, tempoValueLabel;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> subdivisionAttachment;
    std::unique_ptr<SliderAttachment> varianceAttachment;
    std::unique_ptr<SliderAttachment> octaveAttachment;
    std::unique_ptr<SliderAttachment> gateAttachment;
    std::unique_ptr<SliderAttachment> swingAttachment;
    std::unique_ptr<SliderAttachment> tempoAttachment;

    std::unique_ptr<ButtonAttachment> hostSyncAttachment;
    std::unique_ptr<ButtonAttachment> latchAttachment;
    std::unique_ptr<ButtonAttachment> harmonizeAttachment;
    std::unique_ptr<ButtonAttachment> auditionAttachment;

    // Interactive chord pads
    static constexpr int kNumChordPads = 7;
    std::array<juce::TextButton, kNumChordPads> chordPadButtons;
    int activeChordPad = -1;

    // Layout rects for custom painting & mouse interaction
    juce::Rectangle<float> headerBounds;
    juce::Rectangle<float> artistMatrixBounds;
    juce::Rectangle<float> ribbonBounds;
    juce::Rectangle<float> controlsBounds;
    juce::Rectangle<float> keyboardAreaBounds;
    juce::Rectangle<float> pianoKeysBounds;

    // Telemetry state
    uint32_t telemetryReadCursor = 0;
    std::deque<RibbonNote> ribbonHistory;
    static constexpr size_t kMaxRibbonHistory = 32;

    int activeMousePianoNote = -1;
    int cachedStyleIdx = 0;
    int cachedPlayingNote = -1;
    uint64_t cachedPoolLow = 0;
    uint64_t cachedPoolHigh = 0;
    juce::String cachedChordName { "Hold Chord or Click Pads" };
    arpstyle::TechniqueTag cachedTechnique = arpstyle::TechniqueTag::ArpCell;
    float cachedBpm = 112.0f;
    bool cachedHostSynced = false;
    bool cachedHasAudioBus = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArpeggiatorInTheStyleOfAudioProcessorEditor)
};

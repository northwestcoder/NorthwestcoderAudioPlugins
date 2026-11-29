#pragma once

#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PitchGridComponent.h"
#include "PluginProcessor.h"

class PitchCraftLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PitchCraftLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    static constexpr int accentColourId = 0x2009001;
};

class PitchCraftAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit PitchCraftAudioProcessorEditor (PitchCraftAudioProcessor&);
    ~PitchCraftAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    void timerCallback() override;
    void refreshInspectorFromSelection();
    void updateToolButtons();
    void configureKnob (juce::Slider& s, juce::Label& titleLbl, const juce::String& title, juce::Colour accent);
    void configureNoteSlider (juce::Slider& s, juce::Label& titleLbl, const juce::String& title, const juce::String& suffix);

    PitchCraftAudioProcessor& audioProcessor;
    PitchCraftLookAndFeel lookAndFeel;
    PitchGridComponent pitchGrid;

    // Top bar: Mode, File, Transfer, Transport, BPM
    juce::TextButton modeGridBtn   { "GRID" };
    juce::TextButton modeLiveBtn   { "LIVE" };
    juce::TextButton loadFileBtn   { "LOAD AUDIO" };
    juce::TextButton loadSampleBtn { "TEST SAMPLE" };
    juce::TextButton transferBtn   { "TRANSFER" };
    juce::TextButton exportBtn     { "EXPORT" };

    juce::TextButton rewindBtn    { "|<" };
    juce::TextButton jumpFirstBtn { ">1st" };
    juce::TextButton playBtn      { "PLAY" };
    juce::TextButton loopBtn      { "LOOP" };
    juce::ToggleButton followBtn   { "FOLLOW" };
    juce::ToggleButton hostSyncBtn { "DAW SYNC" };
    juce::TextButton guideBtn     { "? GUIDE" };

    juce::Label bpmLabel { {}, "BPM" };
    juce::Slider bpmSlider;
    juce::ComboBox timeSigBox;
    juce::ComboBox gridSubdivBox;

    // Second bar: Key/Scale + Macros + Tools + Undo/Zoom
    juce::ComboBox keyBox;
    juce::ComboBox scaleBox;
    juce::TextButton detectKeyBtn    { "AUTO KEY" };
    juce::TextButton snapScaleBtn    { "SNAP SCALE" };
    juce::TextButton tightenDriftBtn { "TIGHTEN DRIFT" };
    juce::TextButton removeVibBtn    { "NO VIBRATO" };
    juce::TextButton quantizeBtn     { "QUANTIZE" };

    juce::TextButton toolPitchBtn   { "PITCH" };
    juce::TextButton toolTimingBtn  { "TIMING" };
    juce::TextButton toolVibBtn     { "VIBRATO" };
    juce::TextButton toolFormantBtn { "FORMANT" };
    juce::TextButton toolSplitBtn   { "SPLIT" };
    juce::TextButton mergeBtn       { "MERGE" };

    juce::TextButton undoBtn    { "UNDO" };
    juce::TextButton redoBtn    { "REDO" };
    juce::TextButton resetAllBtn { "RESET" };
    juce::TextButton zoomInBtn  { "+" };
    juce::TextButton zoomOutBtn { "-" };
    juce::TextButton fitViewBtn { "FIT" };

    // Bottom Inspector: Selected Note controls + Global Hybrid controls
    juce::Label selectionSummaryLabel;
    juce::Label hoverInfoLabel;

    juce::Slider notePitchSlider;
    juce::Slider noteDriftSlider;
    juce::Slider noteVibratoSlider;
    juce::Slider noteFormantSlider;
    juce::Label notePitchLabel, noteDriftLabel, noteVibratoLabel, noteFormantLabel;
    juce::TextButton resetNoteBtn { "RESET NOTE" };

    juce::Slider retuneSpeedSlider;
    juce::Slider globalPitchSlider;
    juce::Slider globalDriftSlider;
    juce::Slider globalVibratoSlider;
    juce::Slider globalFormantSlider;
    juce::Slider mixSlider;
    juce::Slider outputGainSlider;

    juce::Label retuneSpeedLabel, globalPitchLabel, globalDriftLabel, globalVibratoLabel, globalFormantLabel, mixLabel, outputGainLabel;
    juce::Label retuneSpeedVal, globalPitchVal, globalDriftVal, globalVibratoVal, globalFormantVal, mixVal, outputGainVal;

    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> bpmAttachment;
    std::unique_ptr<ComboBoxAttachment> timeSigAttachment;
    std::unique_ptr<ComboBoxAttachment> gridSubdivAttachment;
    std::unique_ptr<ComboBoxAttachment> keyAttachment;
    std::unique_ptr<ComboBoxAttachment> scaleAttachment;
    std::unique_ptr<ButtonAttachment> hostSyncAttachment;

    std::unique_ptr<SliderAttachment> retuneAttachment;
    std::unique_ptr<SliderAttachment> globalPitchAttachment;
    std::unique_ptr<SliderAttachment> globalDriftAttachment;
    std::unique_ptr<SliderAttachment> globalVibAttachment;
    std::unique_ptr<SliderAttachment> globalFormantAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;
    std::unique_ptr<SliderAttachment> outputGainAttachment;

    std::unique_ptr<juce::FileChooser> fileChooser;
    int lastSourceRevision = -1;
    uint64_t lastHeartbeat = 0;
    int idleTicks = 0;
    bool updatingInspector = false;
    bool sampleFileAvailable = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchCraftAudioProcessorEditor)
};

#include "PluginEditor.h"

#include <cmath>

namespace
{
const juce::Colour kBgColour       { 0xFF14161B };
const juce::Colour kPanelColour    { 0xFF1C2028 };
const juce::Colour kSubPanelColour { 0xFF171A21 };
const juce::Colour kBorderColour   { 0xFF2B313D };
const juce::Colour kTextPrimary    { 0xFFE6EBF2 };
const juce::Colour kTextMuted      { 0xFF8C96A8 };
const juce::Colour kSyrinxAccent   { 0xFF38BDF8 }; // Cyan
const juce::Colour kBirdAccent     { 0xFFF59E0B }; // Amber
const juce::Colour kMasterAccent   { 0xFFA7B4C7 }; // Silver

const char* kIntervalLabels[] = { "-1 Oct", "-5th", "Unison", "+5th", "+1 Oct", "Natural" };

juce::String hzToNoteName (float hz)
{
    if (hz < 40.0f)
        return "--";

    static const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = juce::roundToInt (69.0 + 12.0 * std::log2 (static_cast<double> (hz) / 440.0));
    if (midi < 0 || midi > 127)
        return "--";

    const int noteIdx = midi % 12;
    const int octave = (midi / 12) - 1;
    return juce::String (noteNames[noteIdx]) + juce::String (octave);
}

bool isSupportedAudioExtension (const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff"
           || ext == ".mp3" || ext == ".ogg" || ext == ".flac"
           || ext == ".m4a" || ext == ".caf";
}
} // namespace

SyrinxLookAndFeel::SyrinxLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kTextMuted);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xFF20252F));
    setColour (juce::ComboBox::textColourId, kTextPrimary);
    setColour (juce::ComboBox::outlineColourId, kBorderColour);
    setColour (juce::ComboBox::arrowColourId, kBirdAccent);
    setColour (juce::PopupMenu::backgroundColourId, kPanelColour);
    setColour (juce::PopupMenu::textColourId, kTextPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kBirdAccent.withAlpha (0.28f));
}

void SyrinxLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                          int x, int y, int width, int height,
                                          float sliderPos,
                                          float rotaryStartAngle,
                                          float rotaryEndAngle,
                                          juce::Slider& slider)
{
    const float radius = static_cast<float> (juce::jmin (width, height)) * 0.40f;
    const float centreX = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
    const float centreY = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    juce::Colour accent = kSyrinxAccent;
    if (slider.getProperties().contains ("accentColour"))
        accent = juce::Colour::fromString (slider.getProperties()["accentColour"].toString());

    const float alpha = slider.isEnabled() ? 1.0f : 0.35f;

    const float arcRadius = radius + 4.5f;
    juce::Path trackArc;
    trackArc.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xFF282E3A).withMultipliedAlpha (alpha));
    g.strokePath (trackArc, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (accent.withMultipliedAlpha (alpha));
        g.strokePath (valueArc, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const juce::Rectangle<float> knobBounds (centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);
    juce::ColourGradient grad (juce::Colour (0xFF2C323E), centreX, centreY - radius,
                               juce::Colour (0xFF191C23), centreX, centreY + radius, false);
    g.setGradientFill (grad);
    g.fillEllipse (knobBounds);

    g.setColour (juce::Colour (0xFF3A4252).withMultipliedAlpha (alpha));
    g.drawEllipse (knobBounds, 1.2f);

    juce::Path pointer;
    const float pointerLength = radius * 0.65f;
    const float pointerThickness = 2.2f;
    pointer.addRoundedRectangle (-pointerThickness * 0.5f, -radius + 3.5f, pointerThickness, pointerLength, 1.1f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centreX, centreY));

    g.setColour (accent.withMultipliedAlpha (alpha));
    g.fillPath (pointer);
}

SyrinxAudioProcessorEditor::SyrinxAudioProcessorEditor (SyrinxAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&lookAndFeel);
    setSize (1020, 446);

    auto& apvts = audioProcessor.getAPVTS();

    // Header toggles
    addAndMakeVisible (pitchLockButton);
    pitchLockButton.setClickingTogglesState (true);
    pitchLockAttachment = std::make_unique<ButtonAttachment> (apvts, "pitchLock", pitchLockButton);

    addAndMakeVisible (tempoSyncButton);
    tempoSyncButton.setClickingTogglesState (true);
    tempoSyncAttachment = std::make_unique<ButtonAttachment> (apvts, "tempoSync", tempoSyncButton);

    // 3-way Trigger Mode buttons
    auto setupTriggerBtn = [this] (juce::TextButton& btn, int modeIndex)
    {
        addAndMakeVisible (btn);
        btn.setClickingTogglesState (false);
        btn.onClick = [this, modeIndex]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter ("triggerMode"))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (modeIndex)));
                param->endChangeGesture();
            }
            updateUiReadouts();
        };
    };
    setupTriggerBtn (followButton, 0);
    setupTriggerBtn (callRespButton, 1);
    setupTriggerBtn (flockModeButton, 2);

    // Bird preset selector + file loader
    addAndMakeVisible (birdPresetBox);
    birdPresetBox.addItemList (BirdLibrary::getPresetNames(), 1);
    birdPresetAttachment = std::make_unique<ComboBoxAttachment> (apvts, "birdPreset", birdPresetBox);

    addAndMakeVisible (loadAudioButton);
    loadAudioButton.setColour (juce::TextButton::buttonColourId, kBirdAccent.withAlpha (0.20f));
    loadAudioButton.setColour (juce::TextButton::textColourOffId, kBirdAccent);
    loadAudioButton.onClick = [this] { openAudioFileChooser(); };

    // Section 1: Track -> Bird (Cyan)
    configureKnob (syrinxSlider,    syrinxLabel,    "SYRINX",     kSyrinxAccent);
    configureKnob (chirpSlider,     chirpLabel,     "CHIRP",      kSyrinxAccent);
    configureKnob (trillRateSlider, trillRateLabel, "TRILL RATE", kSyrinxAccent);
    configureKnob (wildnessSlider,  wildnessLabel,  "WILDNESS",   kSyrinxAccent);

    // Section 2: Bird Layer & Morph (Amber)
    configureKnob (birdLevelSlider, birdLevelLabel, "BIRD LEVEL", kBirdAccent);
    configureKnob (morphSlider,     morphLabel,     "MORPH",      kBirdAccent);
    configureKnob (intervalSlider,  intervalLabel,  "INTERVAL",   kBirdAccent);
    configureKnob (flockSlider,     flockLabel,     "FLOCK",      kBirdAccent);

    // Section 3: Canopy & Output (Silver)
    configureKnob (canopySlider,     canopyLabel,     "CANOPY", kMasterAccent);
    configureKnob (mixSlider,        mixLabel,        "MIX",    kMasterAccent);
    configureKnob (outputGainSlider, outputGainLabel, "OUTPUT", kMasterAccent);

    auto setupValueLabel = [this] (juce::Label& lbl)
    {
        addAndMakeVisible (lbl);
        lbl.setJustificationType (juce::Justification::centred);
        lbl.setFont (juce::FontOptions (11.5f));
        lbl.setColour (juce::Label::textColourId, kTextMuted);
    };

    setupValueLabel (syrinxValueLabel);
    setupValueLabel (chirpValueLabel);
    setupValueLabel (trillRateValueLabel);
    setupValueLabel (wildnessValueLabel);
    setupValueLabel (birdLevelValueLabel);
    setupValueLabel (morphValueLabel);
    setupValueLabel (intervalValueLabel);
    setupValueLabel (flockValueLabel);
    setupValueLabel (canopyValueLabel);
    setupValueLabel (mixValueLabel);
    setupValueLabel (outputGainValueLabel);

    syrinxAttachment     = std::make_unique<SliderAttachment> (apvts, "syrinx", syrinxSlider);
    chirpAttachment      = std::make_unique<SliderAttachment> (apvts, "chirp", chirpSlider);
    trillRateAttachment  = std::make_unique<SliderAttachment> (apvts, "trillRate", trillRateSlider);
    wildnessAttachment   = std::make_unique<SliderAttachment> (apvts, "wildness", wildnessSlider);
    birdLevelAttachment  = std::make_unique<SliderAttachment> (apvts, "birdLevel", birdLevelSlider);
    morphAttachment      = std::make_unique<SliderAttachment> (apvts, "morph", morphSlider);
    intervalAttachment   = std::make_unique<SliderAttachment> (apvts, "interval", intervalSlider);
    flockAttachment      = std::make_unique<SliderAttachment> (apvts, "flock", flockSlider);
    canopyAttachment     = std::make_unique<SliderAttachment> (apvts, "canopy", canopySlider);
    mixAttachment        = std::make_unique<SliderAttachment> (apvts, "mix", mixSlider);
    outputGainAttachment = std::make_unique<SliderAttachment> (apvts, "outputGain", outputGainSlider);

    updateUiReadouts();
    startTimerHz (30);
}

SyrinxAudioProcessorEditor::~SyrinxAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SyrinxAudioProcessorEditor::configureKnob (juce::Slider& slider,
                                                juce::Label& titleLabel,
                                                const juce::String& title,
                                                juce::Colour accent)
{
    addAndMakeVisible (slider);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("accentColour", accent.toString());

    addAndMakeVisible (titleLabel);
    titleLabel.setText (title, juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, kTextPrimary);
}

void SyrinxAudioProcessorEditor::openAudioFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Select a bird audio recording (.wav, .aiff, .mp3, .ogg, .flac, .m4a)",
        juce::File::getSpecialLocation (juce::File::userHomeDirectory),
        "*.wav;*.aif;*.aiff;*.mp3;*.ogg;*.flac;*.m4a;*.caf");

    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file.existsAsFile())
        {
            const auto err = audioProcessor.loadCustomBirdFile (file);
            statusBannerText = err.isEmpty() ? ("Loaded: " + file.getFileName()) : err;
            repaint();
        }
    });
}

bool SyrinxAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
        if (isSupportedAudioExtension (juce::File (path)))
            return true;
    return false;
}

void SyrinxAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    isDragHovering = true;
    repaint();
}

void SyrinxAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    isDragHovering = false;
    repaint();
}

void SyrinxAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    isDragHovering = false;
    for (const auto& path : files)
    {
        const juce::File f (path);
        if (isSupportedAudioExtension (f))
        {
            const auto err = audioProcessor.loadCustomBirdFile (f);
            statusBannerText = err.isEmpty() ? ("Loaded: " + f.getFileName()) : err;
            break;
        }
    }
    repaint();
}

void SyrinxAudioProcessorEditor::updateUiReadouts()
{
    auto& apvts = audioProcessor.getAPVTS();
    const bool pitchLock = apvts.getRawParameterValue ("pitchLock")->load() >= 0.5f;
    const bool tempoSync = apvts.getRawParameterValue ("tempoSync")->load() >= 0.5f;
    const int trigMode = juce::roundToInt (apvts.getRawParameterValue ("triggerMode")->load());

    auto styleToggle = [] (juce::TextButton& btn, bool active, juce::Colour accent)
    {
        btn.setColour (juce::TextButton::buttonColourId, active ? accent.withAlpha (0.24f) : juce::Colour (0xFF20252F));
        btn.setColour (juce::TextButton::textColourOnId, accent);
        btn.setColour (juce::TextButton::textColourOffId, active ? accent : kTextMuted);
    };

    styleToggle (pitchLockButton, pitchLock, kSyrinxAccent);
    styleToggle (tempoSyncButton, tempoSync, kSyrinxAccent);
    styleToggle (followButton,    trigMode == 0, kBirdAccent);
    styleToggle (callRespButton,  trigMode == 1, kBirdAccent);
    styleToggle (flockModeButton, trigMode == 2, kBirdAccent);

    intervalSlider.setEnabled (pitchLock);
    intervalValueLabel.setAlpha (pitchLock ? 1.0f : 0.45f);

    auto pctStr = [] (const juce::Slider& s)
    {
        return juce::String (juce::roundToInt (s.getValue() * 100.0)) + "%";
    };

    syrinxValueLabel.setText (pctStr (syrinxSlider), juce::dontSendNotification);
    chirpValueLabel.setText (pctStr (chirpSlider), juce::dontSendNotification);
    trillRateValueLabel.setText (SyrinxEngine::formatTrillRate (static_cast<float> (trillRateSlider.getValue()), tempoSync),
                                 juce::dontSendNotification);
    wildnessValueLabel.setText (pctStr (wildnessSlider), juce::dontSendNotification);

    birdLevelValueLabel.setText (pctStr (birdLevelSlider), juce::dontSendNotification);
    morphValueLabel.setText (pctStr (morphSlider), juce::dontSendNotification);

    const int intervalIdx = juce::jlimit (0, 5, juce::roundToInt (intervalSlider.getValue()));
    intervalValueLabel.setText (pitchLock ? kIntervalLabels[intervalIdx] : "Free", juce::dontSendNotification);
    flockValueLabel.setText (pctStr (flockSlider), juce::dontSendNotification);

    canopyValueLabel.setText (pctStr (canopySlider), juce::dontSendNotification);
    mixValueLabel.setText (pctStr (mixSlider), juce::dontSendNotification);

    const float db = static_cast<float> (outputGainSlider.getValue());
    outputGainValueLabel.setText ((db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB", juce::dontSendNotification);
}

void SyrinxAudioProcessorEditor::timerCallback()
{
    displayedPlayhead   = audioProcessor.getLiveBirdPlayhead();
    displayedHz         = audioProcessor.getLiveDetectedHz();
    displayedConfidence = audioProcessor.getLivePitchConfidence();
    displayedSinging    = audioProcessor.getLiveIsSinging();
    displayedBpm        = audioProcessor.getLiveHostBpm();

    updateUiReadouts();
    repaint (juce::Rectangle<int> (20, 68, 980, 74));
}

void SyrinxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBgColour);

    // Outer rack chassis
    const auto bounds = getLocalBounds().toFloat().reduced (8.0f);
    g.setColour (kPanelColour);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (isDragHovering ? kBirdAccent : kBorderColour);
    g.drawRoundedRectangle (bounds, 10.0f, isDragHovering ? 2.5f : 1.5f);

    // Header title
    juce::AttributedString headerTitle;
    headerTitle.setJustification (juce::Justification::centredLeft);
    headerTitle.setWordWrap (juce::AttributedString::none);
    headerTitle.append ("SYRINX", juce::FontOptions (17.0f, juce::Font::bold), kTextPrimary);
    headerTitle.append ("  by @northwestcoder", juce::FontOptions (11.5f, juce::Font::italic), kTextMuted);
    headerTitle.draw (g, { 26.0f, 18.0f, 400.0f, 24.0f });

    g.setColour (kTextMuted);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("AVIAN VOCAL / LEAD TRANSFORMER  •  PITCH-LOCKED FLOCK  •  SPECTRAL MORPH",
                26, 40, 520, 16, juce::Justification::centredLeft);

    // Bird Source & Live Telemetry Strip
    const juce::Rectangle<float> sourceStrip (22.0f, 68.0f, 976.0f, 66.0f);
    g.setColour (kSubPanelColour);
    g.fillRoundedRectangle (sourceStrip, 8.0f);
    g.setColour (isDragHovering ? kBirdAccent : kBorderColour);
    g.drawRoundedRectangle (sourceStrip, 8.0f, 1.0f);

    // Waveform preview box inside source strip
    const juce::Rectangle<float> waveBox (356.0f, 76.0f, 406.0f, 50.0f);
    g.setColour (juce::Colour (0xFF11141A));
    g.fillRoundedRectangle (waveBox, 6.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (waveBox, 6.0f, 1.0f);

    if (const BirdClip* clip = audioProcessor.getBirdLibrary().getActiveClip())
    {
        const auto& bars = clip->waveformPreview;
        if (! bars.empty())
        {
            const float innerX = waveBox.getX() + 6.0f;
            const float innerW = waveBox.getWidth() - 12.0f;
            const float midY = waveBox.getCentreY();
            const float maxH = waveBox.getHeight() * 0.42f;
            const float stepX = innerW / static_cast<float> (bars.size());

            for (size_t b = 0; b < bars.size(); ++b)
            {
                const float barH = std::max (1.5f, bars[b] * maxH);
                const float bx = innerX + static_cast<float> (b) * stepX;
                const float normX = static_cast<float> (b) / static_cast<float> (bars.size());
                const bool nearHead = std::abs (normX - displayedPlayhead) < 0.025f;
                g.setColour (nearHead ? kBirdAccent : kBirdAccent.withAlpha (0.48f));
                g.fillRect (bx, midY - barH, std::max (1.2f, stepX - 1.0f), barH * 2.0f);
            }

            // Playhead line
            const float headX = innerX + juce::jlimit (0.0f, 1.0f, displayedPlayhead) * innerW;
            g.setColour (kTextPrimary.withAlpha (0.85f));
            g.fillRect (headX - 0.75f, waveBox.getY() + 4.0f, 1.5f, waveBox.getHeight() - 8.0f);
        }

        g.setColour (kTextMuted);
        g.setFont (juce::FontOptions (9.5f));
        const juce::String clipMeta = clip->name + "  (" + juce::String (juce::roundToInt (clip->medianHz)) + " Hz)"
                                      + (isDragHovering ? "  — DROP AUDIO FILE" : "  — drag & drop .wav/.mp3/.aiff");
        g.drawText (clipMeta,
                    static_cast<int> (waveBox.getX() + 8), static_cast<int> (waveBox.getY() + 2),
                    static_cast<int> (waveBox.getWidth() - 16), 13,
                    juce::Justification::centredLeft, true);
    }

    // Live Track Tracker Box (right side of source strip)
    const juce::Rectangle<float> trackerBox (772.0f, 76.0f, 214.0f, 50.0f);
    g.setColour (juce::Colour (0xFF11141A));
    g.fillRoundedRectangle (trackerBox, 6.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (trackerBox, 6.0f, 1.0f);

    const bool hasPitch = displayedConfidence > 0.45f && displayedHz > 50.0f;
    const juce::String pitchText = hasPitch
                                       ? (hzToNoteName (displayedHz) + "  (" + juce::String (juce::roundToInt (displayedHz)) + " Hz)")
                                       : "Listening...";
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.setColour (hasPitch ? kSyrinxAccent : kTextMuted);
    g.drawText ("TRACK: " + pitchText,
                static_cast<int> (trackerBox.getX() + 10), static_cast<int> (trackerBox.getY() + 7),
                static_cast<int> (trackerBox.getWidth() - 20), 16,
                juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (10.5f));
    g.setColour (displayedSinging ? kSyrinxAccent : kBirdAccent);
    const juce::String stateText = (displayedSinging ? "PHRASE ACTIVE" : "PHRASE GAP")
                                   + juce::String ("   •   ")
                                   + juce::String (juce::roundToInt (displayedBpm)) + " BPM";
    g.drawText (stateText,
                static_cast<int> (trackerBox.getX() + 10), static_cast<int> (trackerBox.getY() + 27),
                static_cast<int> (trackerBox.getWidth() - 20), 15,
                juce::Justification::centredLeft);

    // 3 Hardware DSP Section Panels
    const juce::Rectangle<float> syrinxBox (22.0f,  146.0f, 344.0f, 276.0f);
    const juce::Rectangle<float> birdBox   (376.0f, 146.0f, 344.0f, 276.0f);
    const juce::Rectangle<float> masterBox (730.0f, 146.0f, 268.0f, 276.0f);

    g.setColour (kSubPanelColour);
    g.fillRoundedRectangle (syrinxBox, 8.0f);
    g.fillRoundedRectangle (birdBox, 8.0f);
    g.fillRoundedRectangle (masterBox, 8.0f);

    g.setColour (kBorderColour);
    g.drawRoundedRectangle (syrinxBox, 8.0f, 1.0f);
    g.drawRoundedRectangle (birdBox, 8.0f, 1.0f);
    g.drawRoundedRectangle (masterBox, 8.0f, 1.0f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (kSyrinxAccent);
    g.drawText ("TRACK -> BIRD (SYRINX)", 34, 156, 220, 16, juce::Justification::centredLeft);

    g.setColour (kBirdAccent);
    g.drawText ("BIRD LAYER & MORPH", 388, 156, 220, 16, juce::Justification::centredLeft);

    g.setColour (kMasterAccent);
    g.drawText ("CANOPY & OUTPUT", 742, 156, 200, 16, juce::Justification::centredLeft);

    if (statusBannerText.isNotEmpty())
    {
        g.setColour (kTextMuted);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (statusBannerText, 26, 424, 968, 14, juce::Justification::centredRight);
    }
}

void SyrinxAudioProcessorEditor::resized()
{
    // Top-right header controls
    pitchLockButton.setBounds (498, 22, 92, 26);
    tempoSyncButton.setBounds (596, 22, 94, 26);

    followButton.setBounds    (706, 22, 78, 26);
    callRespButton.setBounds  (788, 22, 102, 26);
    flockModeButton.setBounds (894, 22, 72, 26);

    // Bird source selector + load button inside source strip
    birdPresetBox.setBounds   (34,  86, 204, 30);
    loadAudioButton.setBounds (246, 86, 98,  30);

    auto layoutColumn = [] (int centerX,
                            juce::Label& title,
                            juce::Slider& slider,
                            juce::Label& value)
    {
        constexpr int knobW = 76;
        constexpr int knobH = 76;
        constexpr int titleY = 204;
        constexpr int knobY  = 224;
        constexpr int valueY = 304;

        title.setBounds  (centerX - 44, titleY, 88, 16);
        slider.setBounds (centerX - knobW / 2, knobY, knobW, knobH);
        value.setBounds  (centerX - 44, valueY, 88, 18);
    };

    // Section 1: 4 knobs inside [22..366]
    layoutColumn (68,  syrinxLabel,    syrinxSlider,    syrinxValueLabel);
    layoutColumn (151, chirpLabel,     chirpSlider,     chirpValueLabel);
    layoutColumn (234, trillRateLabel, trillRateSlider, trillRateValueLabel);
    layoutColumn (317, wildnessLabel,  wildnessSlider,  wildnessValueLabel);

    // Section 2: 4 knobs inside [376..720]
    layoutColumn (422, birdLevelLabel, birdLevelSlider, birdLevelValueLabel);
    layoutColumn (505, morphLabel,     morphSlider,     morphValueLabel);
    layoutColumn (588, intervalLabel,  intervalSlider,  intervalValueLabel);
    layoutColumn (671, flockLabel,     flockSlider,     flockValueLabel);

    // Section 3: 3 knobs inside [730..998]
    layoutColumn (778, canopyLabel,     canopySlider,     canopyValueLabel);
    layoutColumn (864, mixLabel,        mixSlider,        mixValueLabel);
    layoutColumn (950, outputGainLabel, outputGainSlider, outputGainValueLabel);
}

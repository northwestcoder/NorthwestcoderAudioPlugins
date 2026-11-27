#include "PluginEditor.h"

#include <cmath>

namespace
{
const juce::Colour kBgColour       { 0xFF101115 };
const juce::Colour kPanelColour    { 0xFF171920 };
const juce::Colour kSubPanelColour { 0xFF12141A };
const juce::Colour kBorderColour   { 0xFF2B2E3A };
const juce::Colour kTextPrimary    { 0xFFF4F1EA };
const juce::Colour kTextMuted      { 0xFF9396A3 };

struct ChordPadPreset
{
    const char* label;
    std::array<int, 5> notes;
    int count;
};

constexpr std::array<ChordPadPreset, 7> kChordPads {{
    { "Cmaj9",    { 48, 52, 55, 59, 62 }, 5 },
    { "Dm9",      { 50, 53, 57, 60, 64 }, 5 },
    { "Em7",      { 52, 55, 59, 62, 0  }, 4 },
    { "Fmaj7#11", { 53, 57, 60, 64, 66 }, 5 },
    { "G13b9",    { 43, 53, 56, 59, 64 }, 5 },
    { "Am11",     { 45, 52, 55, 60, 62 }, 5 },
    { "Cm(maj9)", { 48, 51, 55, 59, 62 }, 5 }
}};

const char* midiNoteName (int midiNote) noexcept
{
    static constexpr const char* kNames[12] = {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };
    return kNames[((midiNote % 12) + 12) % 12];
}

bool isBlackKey (int midiNote) noexcept
{
    const int pc = ((midiNote % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

constexpr int kKeyboardStartNote = 48; // C3
constexpr int kKeyboardNumNotes  = 24; // C3..B4 (2 octaves)
} // namespace

StyleArpLookAndFeel::StyleArpLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kTextMuted);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void StyleArpLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& backgroundColour,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    auto col = backgroundColour;
    if (shouldDrawButtonAsDown)
        col = col.brighter (0.16f);
    else if (shouldDrawButtonAsHighlighted)
        col = col.brighter (0.08f);

    g.setColour (col);
    g.fillRoundedRectangle (bounds, 5.5f);

    juce::Colour outline = button.findColour (juce::ComboBox::outlineColourId);
    if (outline.isTransparent())
        outline = kBorderColour;
    g.setColour (outline);
    g.drawRoundedRectangle (bounds, 5.5f, 1.1f);
}

void StyleArpLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPos,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider& slider)
{
    const float minDim = static_cast<float> (juce::jmin (width, height));
    const float radius = minDim * 0.38f;
    const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
    const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    juce::Colour accent { 0xFFE5A93C };
    if (slider.getProperties().contains ("accentColour"))
        accent = juce::Colour::fromString (slider.getProperties()["accentColour"].toString());

    const bool isHero = slider.getProperties().contains ("isHero")
                     && static_cast<bool> (slider.getProperties()["isHero"]);
    const int numDetents = slider.getProperties().contains ("numDetents")
                             ? static_cast<int> (slider.getProperties()["numDetents"])
                             : 0;

    const float alpha = slider.isEnabled() ? 1.0f : 0.35f;
    const float arcRadius = radius + (isHero ? 7.0f : 5.0f);

    // Optional stepped detent markers (for Subdivision dial)
    if (numDetents > 1)
    {
        for (int i = 0; i < numDetents; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (numDetents - 1);
            const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const float dotR = arcRadius + 5.5f;
            const float dx = cx + std::sin (a) * dotR;
            const float dy = cy - std::cos (a) * dotR;
            const bool activeDot = std::abs (t - sliderPos) < (0.5f / static_cast<float> (numDetents - 1));
            g.setColour ((activeDot ? accent : juce::Colour (0xFF474B5E)).withMultipliedAlpha (alpha));
            g.fillEllipse (dx - (activeDot ? 2.4f : 1.5f), dy - (activeDot ? 2.4f : 1.5f),
                           activeDot ? 4.8f : 3.0f, activeDot ? 4.8f : 3.0f);
        }
    }

    // Track arc
    juce::Path trackArc;
    trackArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xFF282B36).withMultipliedAlpha (alpha));
    g.strokePath (trackArc, juce::PathStrokeType (isHero ? 3.8f : 2.8f,
                                                  juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

    // Value arc
    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (accent.withMultipliedAlpha (alpha));
        g.strokePath (valueArc, juce::PathStrokeType (isHero ? 3.8f : 2.8f,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // Knob body
    const juce::Rectangle<float> knobBounds (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    juce::ColourGradient grad (juce::Colour (0xFF2D303C), cx, cy - radius,
                               juce::Colour (0xFF171920), cx, cy + radius, false);
    g.setGradientFill (grad);
    g.fillEllipse (knobBounds);

    g.setColour (juce::Colour (0xFF434758).withMultipliedAlpha (alpha));
    g.drawEllipse (knobBounds, 1.3f);

    // Subtle inner ring on hero knobs
    if (isHero)
    {
        g.setColour (accent.withMultipliedAlpha (0.20f * alpha));
        g.drawEllipse (knobBounds.reduced (4.5f), 1.0f);
    }

    // Pointer line
    juce::Path pointer;
    const float pointerLen = radius * 0.62f;
    const float pointerThick = isHero ? 3.0f : 2.3f;
    pointer.addRoundedRectangle (-pointerThick * 0.5f, -radius + 4.5f,
                                 pointerThick, pointerLen, pointerThick * 0.5f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (accent.withMultipliedAlpha (alpha));
    g.fillPath (pointer);
}

ArpeggiatorInTheStyleOfAudioProcessorEditor::ArpeggiatorInTheStyleOfAudioProcessorEditor (
    ArpeggiatorInTheStyleOfAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&customLaf);
    setSize (980, 640);

    // 10 Artist preset cards
    for (int i = 0; i < arpstyle::kNumArtists; ++i)
    {
        auto& btn = artistButtons[static_cast<size_t> (i)];
        const auto& prof = arpstyle::kArtists[static_cast<size_t> (i)];
        btn.setButtonText (juce::String::fromUTF8 (prof.shortName));
        btn.setTooltip (juce::String::fromUTF8 (prof.name)
                        + juce::String::fromUTF8 (" — ")
                        + juce::String::fromUTF8 (prof.signatureTag));
        addAndMakeVisible (btn);
        btn.onClick = [this, i]
        {
            audioProcessor.applyArtistPreset (i);
            updateButtonStates();
            updateValueLabels();
            repaint();
        };
    }

    // Utility buttons
    for (auto* btn : { &hostSyncBtn, &latchBtn, &harmonizeBtn, &auditionBtn })
    {
        btn->setClickingTogglesState (true);
        addAndMakeVisible (btn);
    }
    addAndMakeVisible (panicBtn);
    panicBtn.onClick = [this]
    {
        activeChordPad = -1;
        audioProcessor.triggerPanic();
        updateButtonStates();
    };

    hostSyncAttachment  = std::make_unique<ButtonAttachment> (audioProcessor.getAPVTS(), "hostSync", hostSyncBtn);
    latchAttachment     = std::make_unique<ButtonAttachment> (audioProcessor.getAPVTS(), "latch", latchBtn);
    harmonizeAttachment = std::make_unique<ButtonAttachment> (audioProcessor.getAPVTS(), "harmonizeSingle", harmonizeBtn);
    auditionAttachment  = std::make_unique<ButtonAttachment> (audioProcessor.getAPVTS(), "audition", auditionBtn);

    // Rotary Knobs
    configureKnob (subdivisionSlider, subdivisionLabel, subdivisionValueLabel, "NOTE SUBDIVISION", true);
    subdivisionSlider.getProperties().set ("numDetents", arpstyle::kNumSubdivisions);

    configureKnob (varianceSlider, varianceLabel, varianceValueLabel, "VARIANCE", true);
    configureKnob (octaveSlider,   octaveLabel,   octaveValueLabel,   "OCTAVE SPAN", false);
    configureKnob (gateSlider,     gateLabel,     gateValueLabel,     "GATE", false);
    configureKnob (swingSlider,    swingLabel,    swingValueLabel,    "SWING / RUBATO", false);
    configureKnob (tempoSlider,    tempoLabel,    tempoValueLabel,    "TEMPO", false);

    subdivisionAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), "subdivision", subdivisionSlider);
    varianceAttachment    = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), "variance", varianceSlider);
    octaveAttachment      = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), "octaveSpan", octaveSlider);
    gateAttachment        = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), "gate", gateSlider);
    swingAttachment       = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), "swingRubato", swingSlider);
    tempoAttachment       = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), "tempo", tempoSlider);

    // Interactive chord pads
    for (int i = 0; i < kNumChordPads; ++i)
    {
        auto& pad = chordPadButtons[static_cast<size_t> (i)];
        pad.setButtonText (kChordPads[static_cast<size_t> (i)].label);
        addAndMakeVisible (pad);
        pad.onClick = [this, i] { handleChordPadClick (i); };
    }

    telemetryReadCursor = audioProcessor.getTelemetryWriteCursor();

    updateButtonStates();
    updateValueLabels();
    startTimerHz (30);
}

ArpeggiatorInTheStyleOfAudioProcessorEditor::~ArpeggiatorInTheStyleOfAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::configureKnob (juce::Slider& slider,
                                                                juce::Label& titleLabel,
                                                                juce::Label& valueLabel,
                                                                const juce::String& title,
                                                                bool isHero)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("isHero", isHero);
    slider.onValueChange = [this] { updateValueLabels(); };
    addAndMakeVisible (slider);

    titleLabel.setText (title, juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::FontOptions (isHero ? 11.5f : 10.2f).withStyle ("Bold"));
    titleLabel.setColour (juce::Label::textColourId, kTextMuted);
    addAndMakeVisible (titleLabel);

    valueLabel.setJustificationType (juce::Justification::centred);
    valueLabel.setFont (juce::FontOptions (isHero ? 14.5f : 12.0f).withStyle ("Bold"));
    valueLabel.setColour (juce::Label::textColourId, kTextPrimary);
    addAndMakeVisible (valueLabel);
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::refreshAccentColours (juce::Colour accent)
{
    const auto accentStr = accent.toString();
    for (auto* s : { &subdivisionSlider, &varianceSlider, &octaveSlider, &gateSlider, &swingSlider, &tempoSlider })
        s->getProperties().set ("accentColour", accentStr);

    subdivisionValueLabel.setColour (juce::Label::textColourId, accent.brighter (0.15f));
    varianceValueLabel.setColour (juce::Label::textColourId, accent.brighter (0.15f));
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::handleChordPadClick (int padIndex)
{
    if (activeChordPad == padIndex)
    {
        activeChordPad = -1;
        audioProcessor.clearUiNotes();
    }
    else
    {
        activeChordPad = padIndex;
        const auto& preset = kChordPads[static_cast<size_t> (padIndex)];
        audioProcessor.setUiChord (preset.notes.data(), preset.count);
    }
    updateButtonStates();
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::updateButtonStates()
{
    const auto* styleParam = audioProcessor.getAPVTS().getRawParameterValue ("style");
    const int styleIdx = styleParam != nullptr
                             ? juce::jlimit (0, arpstyle::kNumArtists - 1, juce::roundToInt (styleParam->load()))
                             : 0;
    cachedStyleIdx = styleIdx;

    const auto& prof = arpstyle::getArtistProfile (styleIdx);
    const juce::Colour accent (prof.accentArgb);
    refreshAccentColours (accent);

    for (int i = 0; i < arpstyle::kNumArtists; ++i)
    {
        auto& btn = artistButtons[static_cast<size_t> (i)];
        const bool selected = (i == styleIdx);
        const juce::Colour cardAccent (arpstyle::kArtists[static_cast<size_t> (i)].accentArgb);

        btn.setColour (juce::TextButton::buttonColourId,
                       selected ? cardAccent.withAlpha (0.24f) : juce::Colour (0xFF1A1D26));
        btn.setColour (juce::TextButton::textColourOffId,
                       selected ? kTextPrimary : kTextMuted);
        btn.setColour (juce::ComboBox::outlineColourId,
                       selected ? cardAccent : kBorderColour);
    }

    auto styleToggle = [accent] (juce::TextButton& btn, bool on)
    {
        btn.setColour (juce::TextButton::buttonColourId,
                       on ? accent.withAlpha (0.22f) : juce::Colour (0xFF1A1D26));
        btn.setColour (juce::TextButton::textColourOnId, kTextPrimary);
        btn.setColour (juce::TextButton::textColourOffId, kTextMuted);
    };

    styleToggle (hostSyncBtn,  hostSyncBtn.getToggleState());
    styleToggle (latchBtn,     latchBtn.getToggleState());
    styleToggle (harmonizeBtn, harmonizeBtn.getToggleState());
    styleToggle (auditionBtn,  auditionBtn.getToggleState());

    panicBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF281A1D));
    panicBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xFFE57373));

    for (int i = 0; i < kNumChordPads; ++i)
    {
        auto& pad = chordPadButtons[static_cast<size_t> (i)];
        const bool isActive = (i == activeChordPad);
        pad.setColour (juce::TextButton::buttonColourId,
                       isActive ? accent.withAlpha (0.30f) : juce::Colour (0xFF1B1E27));
        pad.setColour (juce::TextButton::textColourOffId,
                       isActive ? kTextPrimary : kTextMuted);
    }
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::updateValueLabels()
{
    const int subdivIdx = juce::jlimit (0, arpstyle::kNumSubdivisions - 1,
                                        juce::roundToInt (subdivisionSlider.getValue()));
    const auto& subSpec = arpstyle::kSubdivisions[static_cast<size_t> (subdivIdx)];
    subdivisionValueLabel.setText (juce::String (subSpec.shortLabel) + "  (" + subSpec.longName + ")",
                                   juce::dontSendNotification);

    const int varPct = juce::roundToInt (varianceSlider.getValue() * 100.0);
    varianceValueLabel.setText (juce::String (varPct) + "%", juce::dontSendNotification);

    const int oct = juce::roundToInt (octaveSlider.getValue());
    octaveValueLabel.setText (juce::String (oct) + (oct == 1 ? " Oct" : " Octs"), juce::dontSendNotification);

    const int gatePct = juce::roundToInt (gateSlider.getValue() * 100.0);
    gateValueLabel.setText (juce::String (gatePct) + "%", juce::dontSendNotification);

    const int swingPct = juce::roundToInt (swingSlider.getValue() * 100.0);
    swingValueLabel.setText (juce::String (swingPct) + "%", juce::dontSendNotification);

    const float bpmToShow = cachedHostSynced ? cachedBpm : static_cast<float> (tempoSlider.getValue());
    tempoValueLabel.setText (juce::String (bpmToShow, 1) + (cachedHostSynced ? " DAW" : " BPM"),
                             juce::dontSendNotification);
    tempoSlider.setEnabled (! cachedHostSynced);
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::timerCallback()
{
    // Drain new arpeggiator telemetry events for ribbon visualizer
    std::array<NoteTelemetryEvent, 32> batch {};
    const int count = audioProcessor.drainTelemetryEvents (batch.data(), static_cast<int> (batch.size()), telemetryReadCursor);
    for (int i = 0; i < count; ++i)
    {
        const auto& ev = batch[static_cast<size_t> (i)];
        ribbonHistory.push_back (RibbonNote {
            ev.midiNote,
            ev.velocity,
            ev.gateRatio,
            ev.isRest,
            ev.isGhost,
            ev.isOrnament,
            ev.technique
        });
        while (ribbonHistory.size() > kMaxRibbonHistory)
            ribbonHistory.pop_front();
    }

    cachedPlayingNote = audioProcessor.getLivePlayingNote();
    cachedTechnique = audioProcessor.getLiveTechnique();
    cachedBpm = audioProcessor.getLiveBpm();
    cachedHostSynced = audioProcessor.isLiveHostSynced();
    cachedHasAudioBus = audioProcessor.hasAudioOutputBus();

    const uint64_t low = audioProcessor.getActivePoolMaskLow();
    const uint64_t high = audioProcessor.getActivePoolMaskHigh();
    if (low != cachedPoolLow || high != cachedPoolHigh)
    {
        cachedPoolLow = low;
        cachedPoolHigh = high;
        std::array<int, 32> notes {};
        int noteCount = 0;
        for (int n = 0; n < 128 && noteCount < 32; ++n)
        {
            const bool active = (n < 64) ? ((low & (uint64_t (1) << n)) != 0)
                                         : ((high & (uint64_t (1) << (n - 64))) != 0);
            if (active)
                notes[static_cast<size_t> (noteCount++)] = n;
        }
        cachedChordName = arpstyle::detectChordName (notes.data(), noteCount);
    }

    auditionBtn.setVisible (cachedHasAudioBus);

    updateButtonStates();
    updateValueLabels();
    repaint();
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBgColour);

    const auto& profile = arpstyle::getArtistProfile (cachedStyleIdx);

    drawHeader (g, headerBounds, profile);

    // Subtle panel behind artist matrix
    g.setColour (kPanelColour);
    g.fillRoundedRectangle (artistMatrixBounds, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (artistMatrixBounds, 8.0f, 1.0f);

    drawRibbonPanel (g, ribbonBounds, profile);
    drawControlsFrame (g, controlsBounds, profile);
    drawKeyboardStrip (g, keyboardAreaBounds, profile);
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::drawHeader (juce::Graphics& g,
                                                              juce::Rectangle<float> area,
                                                              const arpstyle::ArtistProfile& profile)
{
    const juce::Colour accent (profile.accentArgb);

    g.setColour (kPanelColour);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (accent.withAlpha (0.35f));
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    const float leftPad = area.getX() + 14.0f;
    juce::AttributedString headerTitle;
    headerTitle.setJustification (juce::Justification::centredLeft);
    headerTitle.setWordWrap (juce::AttributedString::none);
    headerTitle.append ("ARPEGGIATOR IN THE STYLE OF",
                        juce::FontOptions (9.5f).withStyle ("Bold"), kTextMuted);
    headerTitle.append ("  by @northwestcoder",
                        juce::FontOptions (9.5f, juce::Font::italic), kTextMuted);
    headerTitle.draw (g, { leftPad, area.getY() + 7.0f, 265.0f, 14.0f });

    g.setColour (kTextPrimary);
    g.setFont (juce::FontOptions (20.0f).withStyle ("Bold"));
    g.drawText (juce::String::fromUTF8 (profile.name),
                juce::Rectangle<float> (leftPad, area.getY() + 21.0f, 255.0f, 24.0f),
                juce::Justification::centredLeft);

    // Era + Signature pill
    const juce::Rectangle<float> pill (leftPad + 268.0f, area.getY() + 13.0f, 214.0f, 26.0f);
    g.setColour (accent.withAlpha (0.14f));
    g.fillRoundedRectangle (pill, 6.0f);
    g.setColour (accent.withAlpha (0.45f));
    g.drawRoundedRectangle (pill, 6.0f, 1.0f);
    g.setColour (accent.brighter (0.25f));
    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
    g.drawText (juce::String::fromUTF8 (profile.eraTag)
                    + juce::String::fromUTF8 ("  •  ")
                    + juce::String::fromUTF8 (profile.signatureTag),
                pill.reduced (6.0f, 0.0f), juce::Justification::centred, true);
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::drawRibbonPanel (juce::Graphics& g,
                                                                   juce::Rectangle<float> area,
                                                                   const arpstyle::ArtistProfile& profile)
{
    const juce::Colour accent (profile.accentArgb);

    g.setColour (kPanelColour);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    // Top bar inside visualizer: detected chord + live technique + BPM
    auto topBar = area.reduced (12.0f, 8.0f).removeFromTop (24.0f);
    g.setColour (kTextPrimary);
    g.setFont (juce::FontOptions (14.0f).withStyle ("Bold"));
    g.drawText ("CHORD: " + cachedChordName, topBar.removeFromLeft (230.0f),
                juce::Justification::centredLeft, true);

    const auto techText = juce::String (arpstyle::techniqueLabel (cachedTechnique));
    g.setColour (accent.brighter (0.2f));
    g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
    g.drawText (techText, topBar.removeFromLeft (180.0f), juce::Justification::centred, true);

    g.setColour (kTextMuted);
    g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
    g.drawText (juce::String (cachedBpm, 1) + (cachedHostSynced ? " BPM (DAW)" : " BPM"),
                topBar, juce::Justification::centredRight);

    // Inner ribbon canvas
    auto canvas = area.reduced (12.0f, 10.0f);
    canvas.removeFromTop (26.0f);

    g.setColour (kSubPanelColour);
    g.fillRoundedRectangle (canvas, 6.0f);
    g.setColour (kBorderColour.withAlpha (0.7f));
    g.drawRoundedRectangle (canvas, 6.0f, 1.0f);

    // Horizontal octave guide lines (C2=36, C3=48, C4=60, C5=72, C6=84)
    static constexpr int kMinPitch = 30;
    static constexpr int kMaxPitch = 92;
    auto pitchToY = [&canvas] (int midiNote) -> float
    {
        const float norm = static_cast<float> (juce::jlimit (kMinPitch, kMaxPitch, midiNote) - kMinPitch)
                         / static_cast<float> (kMaxPitch - kMinPitch);
        return canvas.getBottom() - 12.0f - norm * (canvas.getHeight() - 24.0f);
    };

    for (int octMidi = 36; octMidi <= 84; octMidi += 12)
    {
        const float y = pitchToY (octMidi);
        g.setColour (juce::Colour (0xFF212430));
        g.drawHorizontalLine (static_cast<int> (y), canvas.getX() + 6.0f, canvas.getRight() - 6.0f);
        g.setColour (kTextMuted.withAlpha (0.45f));
        g.setFont (juce::FontOptions (9.5f));
        g.drawText ("C" + juce::String (octMidi / 12 - 1),
                    juce::Rectangle<float> (canvas.getX() + 8.0f, y - 11.0f, 24.0f, 11.0f),
                    juce::Justification::centredLeft);
    }

    if (ribbonHistory.empty())
    {
        g.setColour (kTextMuted.withAlpha (0.55f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Play a MIDI chord or click a Chord Pad below to start arpeggiating",
                    canvas, juce::Justification::centred);
        return;
    }

    const float leftX = canvas.getX() + 34.0f;
    const float usableW = canvas.getWidth() - 46.0f;
    const float colW = usableW / static_cast<float> (kMaxRibbonHistory);

    for (size_t i = 0; i < ribbonHistory.size(); ++i)
    {
        const auto& note = ribbonHistory[i];
        const float ageAlpha = 0.30f + 0.70f * (static_cast<float> (i + 1) / static_cast<float> (ribbonHistory.size()));
        const float cx = leftX + (static_cast<float> (i) + 0.5f) * colW;

        if (note.isRest)
        {
            // Subtle rest marker at center
            g.setColour (kTextMuted.withAlpha (0.35f * ageAlpha));
            g.fillEllipse (cx - 2.0f, canvas.getCentreY() - 2.0f, 4.0f, 4.0f);
            continue;
        }

        const float cy = pitchToY (note.midiNote);
        const float velNorm = static_cast<float> (note.velocity) / 127.0f;
        const float barW = juce::jlimit (4.0f, colW * 1.35f, colW * 0.85f * note.gateRatio);
        const float barH = note.isGhost ? 4.5f : (5.5f + velNorm * 5.0f);

        juce::Colour barCol = note.isOrnament
                                  ? accent.interpolatedWith (juce::Colours::white, 0.35f)
                                  : (note.isGhost ? kTextMuted : accent);

        g.setColour (barCol.withAlpha (ageAlpha * (note.isGhost ? 0.55f : 0.92f)));
        const juce::Rectangle<float> noteRect (cx - barW * 0.35f, cy - barH * 0.5f, barW, barH);
        g.fillRoundedRectangle (noteRect, barH * 0.45f);

        // Velocity stem at bottom
        const float stemH = velNorm * 16.0f;
        g.setColour (barCol.withAlpha (0.30f * ageAlpha));
        g.fillRect (cx - 1.0f, canvas.getBottom() - 4.0f - stemH, 2.0f, stemH);

        // Highlight latest note pitch label
        if (i + 1 == ribbonHistory.size())
        {
            g.setColour (kTextPrimary);
            g.setFont (juce::FontOptions (10.5f).withStyle ("Bold"));
            g.drawText (juce::String (midiNoteName (note.midiNote)) + juce::String (note.midiNote / 12 - 1),
                        juce::Rectangle<float> (cx - 18.0f, cy - 18.0f, 36.0f, 13.0f),
                        juce::Justification::centred);
        }
    }
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::drawControlsFrame (juce::Graphics& g,
                                                                     juce::Rectangle<float> area,
                                                                     const arpstyle::ArtistProfile& profile)
{
    const juce::Colour accent (profile.accentArgb);

    g.setColour (kPanelColour);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    // Artist-specific variance hint banner between hero dials & secondary dials
    const auto hintRect = juce::Rectangle<float> (area.getX() + 14.0f, area.getY() + 170.0f,
                                                  area.getWidth() - 28.0f, 22.0f);
    g.setColour (accent.withAlpha (0.10f));
    g.fillRoundedRectangle (hintRect, 5.0f);
    g.setColour (accent.brighter (0.25f));
    g.setFont (juce::FontOptions (10.5f));
    g.drawText ("Variance effect: " + juce::String::fromUTF8 (profile.varianceHint),
                hintRect.reduced (6.0f, 0.0f), juce::Justification::centred, true);
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::drawKeyboardStrip (juce::Graphics& g,
                                                                     juce::Rectangle<float> area,
                                                                     const arpstyle::ArtistProfile& profile)
{
    const juce::Colour accent (profile.accentArgb);

    g.setColour (kPanelColour);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    // Draw 2-octave mini piano keyboard (14 white keys)
    auto keysRect = pianoKeysBounds;
    if (keysRect.isEmpty())
        return;

    constexpr int kNumWhiteKeys = 14;
    const float whiteW = keysRect.getWidth() / static_cast<float> (kNumWhiteKeys);
    const float whiteH = keysRect.getHeight();
    const float blackW = whiteW * 0.62f;
    const float blackH = whiteH * 0.60f;

    auto isNoteInPool = [this] (int midi) -> bool
    {
        return (midi < 64) ? ((cachedPoolLow  & (uint64_t (1) << midi)) != 0)
                           : ((cachedPoolHigh & (uint64_t (1) << (midi - 64))) != 0);
    };

    // White keys pass
    int whiteIdx = 0;
    for (int offset = 0; offset < kKeyboardNumNotes; ++offset)
    {
        const int midi = kKeyboardStartNote + offset;
        if (isBlackKey (midi))
            continue;

        juce::Rectangle<float> keyRect (keysRect.getX() + static_cast<float> (whiteIdx) * whiteW,
                                        keysRect.getY(), whiteW - 1.5f, whiteH);
        const bool isPlaying = (midi == cachedPlayingNote);
        const bool isHeld    = isNoteInPool (midi);

        juce::Colour fill (0xFFE3E0D8);
        if (isPlaying)   fill = accent;
        else if (isHeld) fill = accent.interpolatedWith (juce::Colours::white, 0.45f);

        g.setColour (fill);
        g.fillRoundedRectangle (keyRect, 3.0f);
        g.setColour (juce::Colour (0xFF20222B));
        g.drawRoundedRectangle (keyRect, 3.0f, 1.0f);

        if (midi % 12 == 0)
        {
            g.setColour (isPlaying ? juce::Colours::black : juce::Colour (0xFF555866));
            g.setFont (juce::FontOptions (9.0f).withStyle ("Bold"));
            g.drawText ("C" + juce::String (midi / 12 - 1),
                        keyRect.removeFromBottom (14.0f), juce::Justification::centred);
        }

        ++whiteIdx;
    }

    // Black keys pass
    whiteIdx = 0;
    for (int offset = 0; offset < kKeyboardNumNotes; ++offset)
    {
        const int midi = kKeyboardStartNote + offset;
        if (! isBlackKey (midi))
        {
            ++whiteIdx;
            continue;
        }

        const float bx = keysRect.getX() + static_cast<float> (whiteIdx) * whiteW - blackW * 0.5f - 0.75f;
        const juce::Rectangle<float> keyRect (bx, keysRect.getY(), blackW, blackH);

        const bool isPlaying = (midi == cachedPlayingNote);
        const bool isHeld    = isNoteInPool (midi);

        juce::Colour fill (0xFF1A1C23);
        if (isPlaying)   fill = accent;
        else if (isHeld) fill = accent.darker (0.25f);

        g.setColour (fill);
        g.fillRoundedRectangle (keyRect, 2.5f);
        g.setColour (juce::Colour (0xFF0A0B0E));
        g.drawRoundedRectangle (keyRect, 2.5f, 1.0f);
    }
}

int ArpeggiatorInTheStyleOfAudioProcessorEditor::hitTestPianoKey (juce::Point<float> pos) const noexcept
{
    if (! pianoKeysBounds.contains (pos))
        return -1;

    constexpr int kNumWhiteKeys = 14;
    const float whiteW = pianoKeysBounds.getWidth() / static_cast<float> (kNumWhiteKeys);
    const float blackW = whiteW * 0.62f;
    const float blackH = pianoKeysBounds.getHeight() * 0.60f;

    // Check black keys first (they sit on top)
    int whiteIdx = 0;
    for (int offset = 0; offset < kKeyboardNumNotes; ++offset)
    {
        const int midi = kKeyboardStartNote + offset;
        if (! isBlackKey (midi))
        {
            ++whiteIdx;
            continue;
        }
        const float bx = pianoKeysBounds.getX() + static_cast<float> (whiteIdx) * whiteW - blackW * 0.5f - 0.75f;
        const juce::Rectangle<float> keyRect (bx, pianoKeysBounds.getY(), blackW, blackH);
        if (keyRect.contains (pos))
            return midi;
    }

    // White keys
    whiteIdx = 0;
    for (int offset = 0; offset < kKeyboardNumNotes; ++offset)
    {
        const int midi = kKeyboardStartNote + offset;
        if (isBlackKey (midi))
            continue;
        const juce::Rectangle<float> keyRect (pianoKeysBounds.getX() + static_cast<float> (whiteIdx) * whiteW,
                                              pianoKeysBounds.getY(), whiteW - 1.5f, pianoKeysBounds.getHeight());
        if (keyRect.contains (pos))
            return midi;
        ++whiteIdx;
    }

    return -1;
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    const int midi = hitTestPianoKey (e.position);
    if (midi >= 0)
    {
        activeChordPad = -1;
        if (latchBtn.getToggleState())
        {
            const uint64_t uiLow = audioProcessor.getUiNoteMaskLow();
            const uint64_t uiHigh = audioProcessor.getUiNoteMaskHigh();
            const bool currentlyOn = (midi < 64) ? ((uiLow & (uint64_t (1) << midi)) != 0)
                                                 : ((uiHigh & (uint64_t (1) << (midi - 64))) != 0);
            audioProcessor.setUiNoteState (midi, ! currentlyOn);
            activeMousePianoNote = -1;
        }
        else
        {
            activeMousePianoNote = midi;
            audioProcessor.setUiNoteState (midi, true);
        }
        updateButtonStates();
    }
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (latchBtn.getToggleState())
        return;

    const int midi = hitTestPianoKey (e.position);
    if (midi != activeMousePianoNote)
    {
        if (activeMousePianoNote >= 0)
            audioProcessor.setUiNoteState (activeMousePianoNote, false);
        activeMousePianoNote = midi;
        if (activeMousePianoNote >= 0)
            audioProcessor.setUiNoteState (activeMousePianoNote, true);
    }
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::mouseUp (const juce::MouseEvent&)
{
    if (! latchBtn.getToggleState() && activeMousePianoNote >= 0)
    {
        audioProcessor.setUiNoteState (activeMousePianoNote, false);
        activeMousePianoNote = -1;
    }
}

void ArpeggiatorInTheStyleOfAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (12).toFloat();

    // 1. Header bar
    headerBounds = area.removeFromTop (52.0f);
    auto headerRight = headerBounds.reduced (10.0f, 11.0f);
    headerRight.removeFromLeft (468.0f);

    const float gap = 6.0f;
    panicBtn.setBounds     (headerRight.removeFromRight (64.0f).toNearestInt());
    headerRight.removeFromRight (gap);
    auditionBtn.setBounds  (headerRight.removeFromRight (82.0f).toNearestInt());
    headerRight.removeFromRight (gap);
    harmonizeBtn.setBounds (headerRight.removeFromRight (114.0f).toNearestInt());
    headerRight.removeFromRight (gap);
    latchBtn.setBounds     (headerRight.removeFromRight (66.0f).toNearestInt());
    headerRight.removeFromRight (gap);
    hostSyncBtn.setBounds  (headerRight.removeFromRight (92.0f).toNearestInt());

    area.removeFromTop (8.0f);

    // 2. 10 Artist Style Matrix (2 rows x 5 cols)
    artistMatrixBounds = area.removeFromTop (84.0f);
    auto matrixInner = artistMatrixBounds.reduced (8.0f, 8.0f);
    const float cellW = (matrixInner.getWidth() - 4.0f * 8.0f) / 5.0f;
    const float cellH = (matrixInner.getHeight() - 6.0f) / 2.0f;

    for (int i = 0; i < arpstyle::kNumArtists; ++i)
    {
        const int row = i / 5;
        const int col = i % 5;
        const float x = matrixInner.getX() + static_cast<float> (col) * (cellW + 8.0f);
        const float y = matrixInner.getY() + static_cast<float> (row) * (cellH + 6.0f);
        artistButtons[static_cast<size_t> (i)].setBounds (
            juce::Rectangle<float> (x, y, cellW, cellH).toNearestInt());
    }

    area.removeFromTop (8.0f);

    // 3. Bottom Chord Pads + Mini Piano Strip
    keyboardAreaBounds = area.removeFromBottom (100.0f);
    area.removeFromBottom (8.0f);

    auto kbInner = keyboardAreaBounds.reduced (10.0f, 8.0f);
    auto padsArea = kbInner.removeFromLeft (460.0f);
    kbInner.removeFromLeft (12.0f);
    pianoKeysBounds = kbInner;

    const float padW = (padsArea.getWidth() - 3.0f * 6.0f) / 4.0f;
    const float padH = (padsArea.getHeight() - 6.0f) / 2.0f;
    for (int i = 0; i < kNumChordPads; ++i)
    {
        const int row = i / 4;
        const int col = i % 4;
        const float x = padsArea.getX() + static_cast<float> (col) * (padW + 6.0f);
        const float y = padsArea.getY() + static_cast<float> (row) * (padH + 6.0f);
        chordPadButtons[static_cast<size_t> (i)].setBounds (
            juce::Rectangle<float> (x, y, padW, padH).toNearestInt());
    }

    // 4. Center: Left = Live Ribbon Visualizer, Right = Dials Control Deck
    controlsBounds = area.removeFromRight (420.0f);
    area.removeFromRight (8.0f);
    ribbonBounds = area;

    // Layout dials inside controlsBounds
    auto ctrlInner = controlsBounds.reduced (12.0f, 10.0f);
    auto heroRow = ctrlInner.removeFromTop (154.0f);
    ctrlInner.removeFromTop (36.0f); // space for variance hint banner
    auto subRow = ctrlInner;

    auto layoutDial = [] (juce::Rectangle<float> slot, juce::Slider& s, juce::Label& title, juce::Label& val, bool hero)
    {
        title.setBounds (slot.removeFromTop (hero ? 18.0f : 15.0f).toNearestInt());
        val.setBounds (slot.removeFromBottom (hero ? 22.0f : 18.0f).toNearestInt());
        s.setBounds (slot.toNearestInt());
    };

    const float heroW = heroRow.getWidth() * 0.5f;
    layoutDial (heroRow.removeFromLeft (heroW).reduced (6.0f, 0.0f),
                subdivisionSlider, subdivisionLabel, subdivisionValueLabel, true);
    layoutDial (heroRow.reduced (6.0f, 0.0f),
                varianceSlider, varianceLabel, varianceValueLabel, true);

    const float subW = subRow.getWidth() / 4.0f;
    layoutDial (subRow.removeFromLeft (subW).reduced (2.0f, 0.0f), octaveSlider, octaveLabel, octaveValueLabel, false);
    layoutDial (subRow.removeFromLeft (subW).reduced (2.0f, 0.0f), gateSlider,   gateLabel,   gateValueLabel,   false);
    layoutDial (subRow.removeFromLeft (subW).reduced (2.0f, 0.0f), swingSlider,  swingLabel,  swingValueLabel,  false);
    layoutDial (subRow.reduced (2.0f, 0.0f),                       tempoSlider,  tempoLabel,  tempoValueLabel,  false);
}

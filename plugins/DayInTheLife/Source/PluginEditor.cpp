#include "PluginEditor.h"

#include <cmath>

namespace
{
const juce::Colour kBgColour       { 0xFF131316 };
const juce::Colour kPanelColour    { 0xFF1B1B20 };
const juce::Colour kSubPanelColour { 0xFF15151A };
const juce::Colour kBorderColour   { 0xFF2D2C35 };
const juce::Colour kTextPrimary    { 0xFFF3EFE6 };
const juce::Colour kTextMuted      { 0xFF94908A };
const juce::Colour kBrassGold      { 0xFFE5A93C };
const juce::Colour kCrimsonAccent  { 0xFFE05246 };
const juce::Colour kTealAccent     { 0xFF4FB3A8 };
const juce::Colour kCreamAccent    { 0xFFD9CDB8 };

const char* pitchClassName (int pc) noexcept
{
    static const char* names[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return names[((pc % 12) + 12) % 12];
}

juce::Colour familyColour (ditl::InstrumentFamily fam) noexcept
{
    switch (fam)
    {
        case ditl::InstrumentFamily::BowedString:  return kTealAccent;
        case ditl::InstrumentFamily::DoubleReed:
        case ditl::InstrumentFamily::ClarinetReed:
        case ditl::InstrumentFamily::FluteAir:     return kBrassGold;
        case ditl::InstrumentFamily::WarmBrass:
        case ditl::InstrumentFamily::TimpaniPerc:  return kCrimsonAccent;
    }
    return kBrassGold;
}
} // namespace

AbbeyLookAndFeel::AbbeyLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kTextMuted);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xFF212028));
    setColour (juce::ComboBox::textColourId, kBrassGold);
    setColour (juce::ComboBox::outlineColourId, kBorderColour);
    setColour (juce::ComboBox::arrowColourId, kBrassGold);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xFF1B1B20));
    setColour (juce::PopupMenu::textColourId, kTextPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kBrassGold.withAlpha (0.28f));
    setColour (juce::PopupMenu::highlightedTextColourId, kBrassGold);
}

void AbbeyLookAndFeel::drawRotarySlider (juce::Graphics& g,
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

    juce::Colour accent = kBrassGold;
    if (slider.getProperties().contains ("accentColour"))
        accent = juce::Colour::fromString (slider.getProperties()["accentColour"].toString());

    const float alpha = slider.isEnabled() ? 1.0f : 0.35f;

    const float arcRadius = radius + 5.0f;
    juce::Path trackArc;
    trackArc.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xFF2B2A32).withMultipliedAlpha (alpha));
    g.strokePath (trackArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (accent.withMultipliedAlpha (alpha));
        g.strokePath (valueArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const juce::Rectangle<float> knobBounds (centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);
    juce::ColourGradient grad (juce::Colour (0xFF2E2D36), centreX, centreY - radius,
                               juce::Colour (0xFF18181D), centreX, centreY + radius, false);
    g.setGradientFill (grad);
    g.fillEllipse (knobBounds);

    g.setColour (juce::Colour (0xFF42404D).withMultipliedAlpha (alpha));
    g.drawEllipse (knobBounds, 1.2f);

    juce::Path pointer;
    const float pointerLength = radius * 0.64f;
    const float pointerThickness = 2.4f;
    pointer.addRoundedRectangle (-pointerThickness * 0.5f, -radius + 4.0f, pointerThickness, pointerLength, 1.2f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centreX, centreY));

    g.setColour (accent.withMultipliedAlpha (alpha));
    g.fillPath (pointer);
}

DayInTheLifeAudioProcessorEditor::DayInTheLifeAudioProcessorEditor (DayInTheLifeAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&abbeyLookAndFeel);
    setSize (960, 540);

    auto setupChoiceBtn = [this] (juce::TextButton& btn, const char* paramId, int index, int numChoices)
    {
        addAndMakeVisible (btn);
        btn.setClickingTogglesState (false);
        btn.onClick = [this, paramId, index, numChoices]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter (paramId))
            {
                param->beginChangeGesture();
                const float norm = numChoices > 1 ? static_cast<float> (index) / static_cast<float> (numChoices - 1) : 0.0f;
                param->setValueNotifyingHost (norm);
                param->endChangeGesture();
            }
            updateUiState();
        };
    };

    setupChoiceBtn (autoTriggerBtn,   "triggerMode", 0, 3);
    setupChoiceBtn (hostTriggerBtn,   "triggerMode", 1, 3);
    setupChoiceBtn (manualTriggerBtn, "triggerMode", 2, 3);

    setupChoiceBtn (climaxChordBtn,   "climaxMode", 0, 3);
    setupChoiceBtn (climaxSustainBtn, "climaxMode", 1, 3);
    setupChoiceBtn (climaxLoopBtn,    "climaxMode", 2, 3);

    addAndMakeVisible (igniteBtn);
    igniteBtn.onClick = [this] { audioProcessor.triggerIgnite(); };

    addAndMakeVisible (resetBtn);
    resetBtn.onClick = [this] { audioProcessor.triggerReset(); };

    configureKnob (durationSlider,    durationLabel,    "BUILD TIME",    kBrassGold);
    configureKnob (chaosSlider,       chaosLabel,       "CHAOS / GLISS", kCrimsonAccent);
    configureKnob (densitySlider,     densityLabel,     "ENSEMBLE",      kBrassGold);
    configureKnob (inputFollowSlider, inputFollowLabel, "INPUT FOLLOW",  kTealAccent);

    configureKnob (tapeSpaceSlider,   tapeSpaceLabel,   "'67 TAPE/ROOM", kCreamAccent);
    configureKnob (chordDecaySlider,  chordDecayLabel,  "CHORD DECAY",   kCrimsonAccent);
    configureKnob (mixSlider,         mixLabel,         "ORCH MIX",      kBrassGold);
    configureKnob (outputGainSlider,  outputGainLabel,  "OUTPUT",        kCreamAccent);

    auto setupValueLabel = [this] (juce::Label& lbl)
    {
        addAndMakeVisible (lbl);
        lbl.setJustificationType (juce::Justification::centred);
        lbl.setFont (juce::FontOptions (12.0f));
        lbl.setColour (juce::Label::textColourId, kTextMuted);
    };

    setupValueLabel (durationValueLabel);
    setupValueLabel (chaosValueLabel);
    setupValueLabel (densityValueLabel);
    setupValueLabel (inputFollowValueLabel);
    setupValueLabel (tapeSpaceValueLabel);
    setupValueLabel (chordDecayValueLabel);
    setupValueLabel (mixValueLabel);
    setupValueLabel (outputGainValueLabel);

    auto& apvts = audioProcessor.getAPVTS();

    if (auto* keyParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("musicalKey")))
        keySelector.addItemList (keyParam->choices, 1);
    addAndMakeVisible (keySelector);
    keySelector.setJustificationType (juce::Justification::centred);
    keyAttachment = std::make_unique<ComboBoxAttachment> (apvts, "musicalKey", keySelector);

    durationAttachment    = std::make_unique<SliderAttachment> (apvts, "duration",    durationSlider);
    chaosAttachment       = std::make_unique<SliderAttachment> (apvts, "chaos",       chaosSlider);
    densityAttachment     = std::make_unique<SliderAttachment> (apvts, "density",     densitySlider);
    inputFollowAttachment = std::make_unique<SliderAttachment> (apvts, "inputFollow", inputFollowSlider);
    tapeSpaceAttachment   = std::make_unique<SliderAttachment> (apvts, "tapeSpace",   tapeSpaceSlider);
    chordDecayAttachment  = std::make_unique<SliderAttachment> (apvts, "chordDecay",  chordDecaySlider);
    mixAttachment         = std::make_unique<SliderAttachment> (apvts, "mix",         mixSlider);
    outputGainAttachment  = std::make_unique<SliderAttachment> (apvts, "outputGain",  outputGainSlider);

    updateUiState();
    startTimerHz (30);
}

DayInTheLifeAudioProcessorEditor::~DayInTheLifeAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DayInTheLifeAudioProcessorEditor::configureKnob (juce::Slider& slider,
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

void DayInTheLifeAudioProcessorEditor::updateUiState()
{
    const auto* trigRaw = audioProcessor.getAPVTS().getRawParameterValue ("triggerMode");
    const int trigIdx = trigRaw != nullptr ? juce::roundToInt (trigRaw->load()) : 0;

    auto stylePill = [] (juce::TextButton& btn, bool active, juce::Colour col)
    {
        btn.setColour (juce::TextButton::buttonColourId, active ? col.withAlpha (0.26f) : juce::Colour (0xFF212028));
        btn.setColour (juce::TextButton::textColourOffId, active ? col : kTextMuted);
    };

    stylePill (autoTriggerBtn,   trigIdx == 0, kTealAccent);
    stylePill (hostTriggerBtn,   trigIdx == 1, kTealAccent);
    stylePill (manualTriggerBtn, trigIdx == 2, kTealAccent);

    const auto* climaxRaw = audioProcessor.getAPVTS().getRawParameterValue ("climaxMode");
    const int climaxIdx = climaxRaw != nullptr ? juce::roundToInt (climaxRaw->load()) : 0;

    stylePill (climaxChordBtn,   climaxIdx == 0, kCrimsonAccent);
    stylePill (climaxSustainBtn, climaxIdx == 1, kBrassGold);
    stylePill (climaxLoopBtn,    climaxIdx == 2, kTealAccent);

    const bool chordEnabled = (climaxIdx == 0);
    chordDecaySlider.setEnabled (chordEnabled);
    chordDecayValueLabel.setAlpha (chordEnabled ? 1.0f : 0.35f);

    const bool isBuilding = cachedState == DayInTheLifeAudioProcessor::BuildState::Building;
    const bool isClimax   = cachedState == DayInTheLifeAudioProcessor::BuildState::ClimaxChord
                            || cachedState == DayInTheLifeAudioProcessor::BuildState::SustainingPeak;

    igniteBtn.setButtonText (isBuilding ? "RESTART" : "IGNITE");
    igniteBtn.setColour (juce::TextButton::buttonColourId,
                         isBuilding ? kCrimsonAccent.withAlpha (0.34f)
                                    : (isClimax ? kBrassGold.withAlpha (0.30f) : kBrassGold.withAlpha (0.22f)));
    igniteBtn.setColour (juce::TextButton::textColourOffId, isBuilding ? kCrimsonAccent : kBrassGold);

    resetBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF24232C));
    resetBtn.setColour (juce::TextButton::textColourOffId, kTextPrimary);

    durationValueLabel.setText (juce::String (durationSlider.getValue(), 1) + " s", juce::dontSendNotification);
    chaosValueLabel.setText (juce::String (juce::roundToInt (chaosSlider.getValue() * 100.0)) + "%", juce::dontSendNotification);
    densityValueLabel.setText (juce::String (juce::roundToInt (densitySlider.getValue() * 100.0)) + "%", juce::dontSendNotification);
    inputFollowValueLabel.setText (juce::String (juce::roundToInt (inputFollowSlider.getValue() * 100.0)) + "%", juce::dontSendNotification);
    tapeSpaceValueLabel.setText (juce::String (juce::roundToInt (tapeSpaceSlider.getValue() * 100.0)) + "%", juce::dontSendNotification);
    chordDecayValueLabel.setText (juce::String (chordDecaySlider.getValue(), 1) + " s", juce::dontSendNotification);
    mixValueLabel.setText (juce::String (juce::roundToInt (mixSlider.getValue() * 100.0)) + "%", juce::dontSendNotification);

    const float db = static_cast<float> (outputGainSlider.getValue());
    outputGainValueLabel.setText ((db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB", juce::dontSendNotification);
}

void DayInTheLifeAudioProcessorEditor::timerCallback()
{
    cachedProgress   = audioProcessor.getLiveProgress();
    cachedElapsed    = audioProcessor.getLiveElapsedSeconds();
    cachedState       = audioProcessor.getLiveBuildState();
    cachedPitchClass  = audioProcessor.getLiveDetectedPitchClass();
    cachedKeyIsMinor  = audioProcessor.getLiveKeyIsMinor();
    cachedChordLevel  = audioProcessor.getLiveChordLevel();
    cachedInputLevel = audioProcessor.getLiveInputLevel();

    for (int i = 0; i < ditl::kNumInstruments; ++i)
    {
        cachedLevels[static_cast<size_t> (i)]  = audioProcessor.getLiveVoiceLevel (i);
        cachedPitches[static_cast<size_t> (i)] = audioProcessor.getLiveVoicePitch (i);
    }

    updateUiState();
    repaint (juce::Rectangle<int> (20, 68, 920, 240));
}

void DayInTheLifeAudioProcessorEditor::drawStagePanel (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (kSubPanelColour);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (kBrassGold);
    g.drawText ("STUDIO ONE ORCHESTRA STAGE",
                juce::Rectangle<float> (area.getX() + 12.0f, area.getY() + 8.0f, 240.0f, 16.0f),
                juce::Justification::centredLeft);

    const float inW = 54.0f;
    const juce::Rectangle<float> inMeter (area.getRight() - inW - 14.0f, area.getY() + 13.0f, inW, 6.0f);
    g.setColour (juce::Colour (0xFF282730));
    g.fillRoundedRectangle (inMeter, 3.0f);
    g.setColour (kTealAccent);
    g.fillRoundedRectangle (inMeter.withWidth (inW * juce::jlimit (0.0f, 1.0f, cachedInputLevel)), 3.0f);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.setColour (kTextMuted);
    g.drawText ("IN", static_cast<int> (inMeter.getX() - 20.0f), static_cast<int> (area.getY() + 8.0f),
                18, 16, juce::Justification::centredRight);

    const float cx = area.getCentreX();
    const float cy = area.getBottom() - 22.0f;
    g.setColour (kBorderColour.withAlpha (0.55f));
    for (float r : { 64.0f, 108.0f, 154.0f })
    {
        juce::Path arc;
        arc.addCentredArc (cx, cy, r, r * 0.88f, 0.0f,
                           -juce::MathConstants<float>::halfPi * 0.92f,
                            juce::MathConstants<float>::halfPi * 0.92f, true);
        g.strokePath (arc, juce::PathStrokeType (1.0f));
    }

    const auto& specs = ditl::getInstrumentSpecs();
    for (int i = 0; i < ditl::kNumInstruments; ++i)
    {
        const auto& sp = specs[static_cast<size_t> (i)];
        const float lvl = cachedLevels[static_cast<size_t> (i)];
        const float pitchNorm = cachedPitches[static_cast<size_t> (i)];

        const float rowRadius = 72.0f + 86.0f * (static_cast<float> (i) / static_cast<float> (ditl::kNumInstruments - 1));
        const float angle = sp.pan * 1.18f;
        const float nx = cx + std::sin (angle) * rowRadius * 1.28f;
        const float ny = cy - std::cos (angle) * rowRadius * 0.86f;

        const bool active = lvl > 0.02f;
        const juce::Colour nodeCol = familyColour (sp.family);

        if (active)
        {
            const float haloR = 14.0f + 10.0f * lvl;
            g.setColour (nodeCol.withAlpha (0.18f * lvl));
            g.fillEllipse (nx - haloR, ny - haloR, haloR * 2.0f, haloR * 2.0f);
        }

        const float r = 12.0f;
        g.setColour (active ? nodeCol.withAlpha (0.25f + 0.55f * lvl) : juce::Colour (0xFF212028));
        g.fillEllipse (nx - r, ny - r, r * 2.0f, r * 2.0f);

        g.setColour (active ? nodeCol : kBorderColour);
        g.drawEllipse (nx - r, ny - r, r * 2.0f, r * 2.0f, active ? 1.5f : 1.0f);

        if (active && pitchNorm > 0.01f)
        {
            juce::Path pitchArc;
            const float startA = -juce::MathConstants<float>::pi * 0.75f;
            const float endA = startA + pitchNorm * juce::MathConstants<float>::pi * 1.5f;
            pitchArc.addCentredArc (nx, ny, r + 3.0f, r + 3.0f, 0.0f, startA, endA, true);
            g.setColour (kTextPrimary.withAlpha (0.85f));
            g.strokePath (pitchArc, juce::PathStrokeType (1.6f));
        }

        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        g.setColour (active ? kTextPrimary : kTextMuted);
        g.drawText (sp.shortName, static_cast<int> (nx - 24.0f), static_cast<int> (ny + 12.0f),
                    48, 12, juce::Justification::centred);
    }

    if (cachedState == DayInTheLifeAudioProcessor::BuildState::ClimaxChord && cachedChordLevel > 0.01f)
    {
        const float pulseR = 26.0f + 18.0f * cachedChordLevel;
        g.setColour (kBrassGold.withAlpha (0.28f * cachedChordLevel));
        g.fillEllipse (cx - pulseR, cy - pulseR * 0.8f, pulseR * 2.0f, pulseR * 1.6f);

        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.setColour (kBrassGold);
        g.drawText (juce::String (pitchClassName (cachedPitchClass)) + (cachedKeyIsMinor ? " MINOR PIANO CHORD" : " MAJOR PIANO CHORD"),
                    static_cast<int> (cx - 105.0f), static_cast<int> (cy - 18.0f), 210, 18,
                    juce::Justification::centred);
    }
    else
    {
        g.setFont (juce::FontOptions (9.5f));
        g.setColour (kTextMuted.withAlpha (0.75f));
        g.drawText ("CONDUCTOR", static_cast<int> (cx - 45.0f), static_cast<int> (cy - 4.0f),
                    90, 14, juce::Justification::centred);
    }
}

void DayInTheLifeAudioProcessorEditor::drawTimelinePanel (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (kSubPanelColour);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    const float targetDur = static_cast<float> (durationSlider.getValue());
    int activeCount = 0;
    for (float l : cachedLevels)
        if (l > 0.05f) ++activeCount;

    juce::String statusStr = "IDLE  (WAITING FOR TRIGGER)";
    juce::Colour statusCol = kTextMuted;
    if (cachedState == DayInTheLifeAudioProcessor::BuildState::Building)
    {
        statusStr = "BUILDING  " + juce::String (cachedElapsed, 1) + "s / " + juce::String (targetDur, 0) + "s";
        statusCol = kCrimsonAccent;
    }
    else if (cachedState == DayInTheLifeAudioProcessor::BuildState::ClimaxChord)
    {
        statusStr = "CLIMAX  PIANO CHORD DECAYING";
        statusCol = kBrassGold;
    }
    else if (cachedState == DayInTheLifeAudioProcessor::BuildState::SustainingPeak)
    {
        statusStr = "PEAK SUSTAIN  (100% ENSEMBLE)";
        statusCol = kCrimsonAccent;
    }

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (statusCol);
    g.drawText (statusStr,
                juce::Rectangle<float> (area.getX() + 12.0f, area.getY() + 8.0f, 250.0f, 16.0f),
                juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (10.5f));
    g.setColour (kTextMuted);
    const juce::String keyBadge = (keySelector.getSelectedId() <= 1 ? "AUTO: " : "KEY: ")
                                  + juce::String (pitchClassName (cachedPitchClass))
                                  + (cachedKeyIsMinor ? " MIN" : " MAJ");
    g.drawText (juce::String (activeCount) + "/12 LAYERS   " + keyBadge,
                juce::Rectangle<float> (area.getRight() - 190.0f, area.getY() + 8.0f, 178.0f, 16.0f),
                juce::Justification::centredRight);

    const juce::Rectangle<float> plot (area.getX() + 16.0f, area.getY() + 34.0f,
                                       area.getWidth() - 32.0f, area.getHeight() - 62.0f);
    g.setColour (juce::Colour (0xFF101014));
    g.fillRoundedRectangle (plot, 5.0f);
    g.setColour (kBorderColour.withAlpha (0.7f));
    g.drawRoundedRectangle (plot, 5.0f, 1.0f);

    g.setColour (kBorderColour.withAlpha (0.3f));
    for (int frac = 1; frac <= 3; ++frac)
    {
        const float gx = plot.getX() + plot.getWidth() * (static_cast<float> (frac) * 0.25f);
        g.drawVerticalLine (static_cast<int> (gx), plot.getY() + 2.0f, plot.getBottom() - 2.0f);
    }

    const auto& specs = ditl::getInstrumentSpecs();
    const float density = static_cast<float> (densitySlider.getValue());
    const float chaos   = static_cast<float> (chaosSlider.getValue());
    const float stepSharpness = juce::jlimit (1.2f, 9.5f, 9.5f - chaos * 8.0f);
    const float atonalBlend   = juce::jlimit (0.0f, 1.0f, (chaos - 0.72f) / 0.28f);
    const float drawEndX = plot.getX() + plot.getWidth() * juce::jlimit (0.0f, 1.0f, cachedProgress);

    for (int i = 0; i < ditl::kNumInstruments; ++i)
    {
        const auto& sp = specs[static_cast<size_t> (i)];
        const float effEntry = sp.entryNorm * (1.28f - 0.38f * density);
        const bool enabled = static_cast<float> (sp.entryNorm) <= (0.15f + 0.90f * density);
        if (! enabled)
            continue;

        const float anchorMidi = ditl::snapMidiToKeyTriad (sp.startMidi, cachedPitchClass, cachedKeyIsMinor);
        const float endMidi    = ditl::snapMidiToKeyTriad (sp.endMidi, cachedPitchClass, cachedKeyIsMinor);
        const float spanMidi   = juce::jmax (12.0f, endMidi - anchorMidi);

        auto midiAt = [&] (float localP) noexcept
        {
            const float rawOff = std::pow (localP, sp.glissWarp) * spanMidi;
            const float diaOff = ditl::diatonicSteppedOffset (rawOff, stepSharpness, cachedKeyIsMinor);
            return anchorMidi + diaOff * (1.0f - atonalBlend) + rawOff * atonalBlend;
        };

        const juce::Colour lineCol = familyColour (sp.family);

        juce::Path previewPath;
        constexpr int kSteps = 32;
        bool started = false;
        for (int s = 0; s <= kSteps; ++s)
        {
            const float p = static_cast<float> (s) / static_cast<float> (kSteps);
            if (p < effEntry) continue;
            const float localP = juce::jlimit (0.0f, 1.0f, (p - effEntry) / juce::jmax (0.12f, 1.0f - effEntry));
            const float midi = midiAt (localP);
            const float normY = juce::jlimit (0.0f, 1.0f, (midi - 26.0f) / 72.0f);
            const float px = plot.getX() + p * plot.getWidth();
            const float py = plot.getBottom() - 6.0f - normY * (plot.getHeight() - 12.0f);
            if (! started) { previewPath.startNewSubPath (px, py); started = true; }
            else previewPath.lineTo (px, py);
        }
        g.setColour (lineCol.withAlpha (0.18f));
        g.strokePath (previewPath, juce::PathStrokeType (1.2f));

        if (cachedProgress > effEntry)
        {
            juce::Path activePath;
            bool actStarted = false;
            for (int s = 0; s <= kSteps; ++s)
            {
                const float p = effEntry + (cachedProgress - effEntry) * (static_cast<float> (s) / static_cast<float> (kSteps));
                const float localP = juce::jlimit (0.0f, 1.0f, (p - effEntry) / juce::jmax (0.12f, 1.0f - effEntry));
                const float midi = midiAt (localP);
                const float normY = juce::jlimit (0.0f, 1.0f, (midi - 26.0f) / 72.0f);
                const float px = plot.getX() + p * plot.getWidth();
                const float py = plot.getBottom() - 6.0f - normY * (plot.getHeight() - 12.0f);
                if (! actStarted) { activePath.startNewSubPath (px, py); actStarted = true; }
                else activePath.lineTo (px, py);
            }
            g.setColour (lineCol.withAlpha (0.88f));
            g.strokePath (activePath, juce::PathStrokeType (2.0f));
        }
    }

    if (cachedProgress > 0.001f)
    {
        g.setColour (kTextPrimary.withAlpha (0.85f));
        g.drawVerticalLine (static_cast<int> (drawEndX), plot.getY() + 2.0f, plot.getBottom() - 2.0f);
    }

    const juce::Rectangle<float> bar (plot.getX(), plot.getBottom() + 9.0f, plot.getWidth(), 7.0f);
    g.setColour (juce::Colour (0xFF25242D));
    g.fillRoundedRectangle (bar, 3.5f);
    if (cachedProgress > 0.001f)
    {
        juce::ColourGradient barGrad (kTealAccent, bar.getX(), bar.getY(),
                                      kCrimsonAccent, bar.getRight(), bar.getY(), false);
        g.setGradientFill (barGrad);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, cachedProgress)), 3.5f);
    }
}

void DayInTheLifeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBgColour);

    const auto bounds = getLocalBounds().toFloat().reduced (8.0f);
    g.setColour (kPanelColour);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (bounds, 10.0f, 1.5f);

    // Header title
    juce::AttributedString title;
    title.setJustification (juce::Justification::centredLeft);
    title.setWordWrap (juce::AttributedString::none);
    title.append ("DAY IN THE LIFE", juce::FontOptions (16.5f, juce::Font::bold), kTextPrimary);
    title.draw (g, { 24.0f, 12.0f, 190.0f, 20.0f });

    g.setColour (kTextMuted);
    g.setFont (juce::FontOptions (10.5f, juce::Font::italic));
    g.drawText ("by @northwestcoder", 24, 32, 190, 14,
                juce::Justification::centredLeft);

    g.setColour (kTextMuted.withAlpha (0.85f));
    g.setFont (juce::FontOptions (9.0f));
    g.drawText ("ORCHESTRAL CRESCENDO", 24, 48, 190, 13,
                juce::Justification::centredLeft);

    // Subtle group micro-labels over header controls
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.setColour (kTextMuted);
    g.drawText ("KEY", 218, 12, 114, 12, juce::Justification::centred);
    g.drawText ("TRIGGER", 348, 12, 160, 12, juce::Justification::centred);
    g.drawText ("AT CLIMAX", 524, 12, 172, 12, juce::Justification::centred);

    // Visualizer panels
    drawStagePanel (g, { 22.0f, 70.0f, 452.0f, 234.0f });
    drawTimelinePanel (g, { 486.0f, 70.0f, 452.0f, 234.0f });

    // Bottom control deck panels
    const juce::Rectangle<float> leftDeck  (22.0f, 316.0f, 452.0f, 202.0f);
    const juce::Rectangle<float> rightDeck (486.0f, 316.0f, 452.0f, 202.0f);

    g.setColour (kSubPanelColour);
    g.fillRoundedRectangle (leftDeck, 8.0f);
    g.fillRoundedRectangle (rightDeck, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (leftDeck, 8.0f, 1.0f);
    g.drawRoundedRectangle (rightDeck, 8.0f, 1.0f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (kBrassGold);
    g.drawText ("CRESCENDO & ENSEMBLE", 34, 326, 220, 16, juce::Justification::centredLeft);
    g.setColour (kCreamAccent);
    g.drawText ("TAPE, PIANO CHORD & OUTPUT", 498, 326, 240, 16, juce::Justification::centredLeft);
}

void DayInTheLifeAudioProcessorEditor::resized()
{
    // Header key selector
    keySelector.setBounds (218, 26, 114, 26);

    // Header trigger mode pills
    autoTriggerBtn.setBounds   (348, 26, 52, 26);
    hostTriggerBtn.setBounds   (402, 26, 52, 26);
    manualTriggerBtn.setBounds (456, 26, 52, 26);

    // Header climax mode pills
    climaxChordBtn.setBounds   (524, 26, 58, 26);
    climaxSustainBtn.setBounds (584, 26, 56, 26);
    climaxLoopBtn.setBounds    (642, 26, 54, 26);

    // Header action buttons
    igniteBtn.setBounds (716, 22, 114, 30);
    resetBtn.setBounds  (836, 22, 100, 30);

    auto layoutColumn = [] (int centerX,
                            juce::Label& title,
                            juce::Slider& slider,
                            juce::Label& value)
    {
        constexpr int knobW = 92;
        constexpr int knobH = 92;
        constexpr int titleY = 352;
        constexpr int knobY  = 372;
        constexpr int valueY = 470;

        title.setBounds (centerX - 52, titleY, 104, 16);
        slider.setBounds (centerX - knobW / 2, knobY, knobW, knobH);
        value.setBounds (centerX - 52, valueY, 104, 18);
    };

    // Left deck (4 knobs)
    layoutColumn (80,  durationLabel,    durationSlider,    durationValueLabel);
    layoutColumn (192, chaosLabel,       chaosSlider,       chaosValueLabel);
    layoutColumn (304, densityLabel,     densitySlider,     densityValueLabel);
    layoutColumn (416, inputFollowLabel, inputFollowSlider, inputFollowValueLabel);

    // Right deck (4 knobs)
    layoutColumn (544, tapeSpaceLabel,   tapeSpaceSlider,   tapeSpaceValueLabel);
    layoutColumn (656, chordDecayLabel,  chordDecaySlider,  chordDecayValueLabel);
    layoutColumn (768, mixLabel,         mixSlider,         mixValueLabel);
    layoutColumn (880, outputGainLabel,  outputGainSlider,  outputGainValueLabel);
}

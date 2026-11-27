#include "PluginEditor.h"

#include <cmath>

namespace
{
const juce::Colour kBgColour         { 0xFF14161B };
const juce::Colour kPanelColour      { 0xFF1C2028 };
const juce::Colour kBorderColour     { 0xFF2B313D };
const juce::Colour kTextPrimary      { 0xFFE6EBF2 };
const juce::Colour kTextMuted        { 0xFF8C96A8 };
const juce::Colour kDopplerAccent    { 0xFF38BDF8 };
const juce::Colour kSpaceAccent      { 0xFFF59E0B };
const juce::Colour kOutputAccent     { 0xFFA7B4C7 };

juce::String formatSpaceLabel (float size)
{
    const int pct = juce::roundToInt (size * 100.0f);
    if (size < 0.22f) return juce::String (pct) + "%  Booth";
    if (size < 0.48f) return juce::String (pct) + "%  Room";
    if (size < 0.74f) return juce::String (pct) + "%  Stage";
    return juce::String (pct) + "%  Hall";
}

juce::String formatPositionLabel (float pos)
{
    if (std::abs (pos) < 0.03f)
        return "Center";

    const int pct = juce::roundToInt (std::abs (pos) * 100.0f);
    return (pos < 0.0f ? "L " : "R ") + juce::String (pct) + "%";
}

juce::String formatPan3dLabel (float stepVal)
{
    const int rounded = juce::roundToInt (stepVal);
    if (rounded == 0)
        return "Off";

    return (rounded < 0 ? "L " : "R ") + juce::String (std::abs (rounded)) + "%";
}
} // namespace

RackLookAndFeel::RackLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kTextMuted);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void RackLookAndFeel::drawRotarySlider (juce::Graphics& g,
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

    juce::Colour accent = kDopplerAccent;
    if (slider.getProperties().contains ("accentColour"))
        accent = juce::Colour::fromString (slider.getProperties()["accentColour"].toString());

    const float alpha = slider.isEnabled() ? 1.0f : 0.35f;

    // Outer track arc
    const float arcRadius = radius + 5.0f;
    juce::Path trackArc;
    trackArc.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xFF282E3A).withMultipliedAlpha (alpha));
    g.strokePath (trackArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc
    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centreX, centreY, arcRadius, arcRadius, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (accent.withMultipliedAlpha (alpha));
        g.strokePath (valueArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Knob cap body
    const juce::Rectangle<float> knobBounds (centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);
    juce::ColourGradient grad (juce::Colour (0xFF2C323E), centreX, centreY - radius,
                               juce::Colour (0xFF191C23), centreX, centreY + radius, false);
    g.setGradientFill (grad);
    g.fillEllipse (knobBounds);

    g.setColour (juce::Colour (0xFF3A4252).withMultipliedAlpha (alpha));
    g.drawEllipse (knobBounds, 1.2f);

    // Indicator pointer line
    juce::Path pointer;
    const float pointerLength = radius * 0.65f;
    const float pointerThickness = 2.4f;
    pointer.addRoundedRectangle (-pointerThickness * 0.5f, -radius + 4.0f, pointerThickness, pointerLength, 1.2f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centreX, centreY));

    g.setColour (accent.withMultipliedAlpha (alpha));
    g.fillPath (pointer);
}

DopplerSpaceAudioProcessorEditor::DopplerSpaceAudioProcessorEditor (DopplerSpaceAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&rackLookAndFeel);
    setSize (940, 320);

    // Mode toggle buttons
    auto setupModeBtn = [this] (juce::TextButton& btn, int modeIndex)
    {
        addAndMakeVisible (btn);
        btn.setClickingTogglesState (false);
        btn.onClick = [this, modeIndex]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter ("mode"))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (static_cast<float> (modeIndex));
                param->endChangeGesture();
            }
            updateModeUiState();
        };
    };
    setupModeBtn (autoButton, 0);
    setupModeBtn (manualButton, 1);

    configureKnob (rateSlider,       rateLabel,       "RATE",       kDopplerAccent);
    configureKnob (positionSlider,   positionLabel,   "POSITION",   kDopplerAccent);
    configureKnob (depthSlider,      depthLabel,      "DEPTH",      kDopplerAccent);
    configureKnob (pan3dSlider,      pan3dLabel,      "3D PAN",     kDopplerAccent);
    configureKnob (maxDistSlider,    maxDistLabel,    "MAX DIST",   kSpaceAccent);
    configureKnob (spaceSizeSlider,  spaceSizeLabel,  "SPACE SIZE", kSpaceAccent);
    configureKnob (spaceMixSlider,   spaceMixLabel,   "SPACE MIX",  kSpaceAccent);
    configureKnob (outputGainSlider, outputGainLabel, "OUTPUT",     kOutputAccent);

    auto setupValueLabel = [this] (juce::Label& lbl)
    {
        addAndMakeVisible (lbl);
        lbl.setJustificationType (juce::Justification::centred);
        lbl.setFont (juce::FontOptions (12.0f));
        lbl.setColour (juce::Label::textColourId, kTextMuted);
    };

    setupValueLabel (rateValueLabel);
    setupValueLabel (positionValueLabel);
    setupValueLabel (depthValueLabel);
    setupValueLabel (pan3dValueLabel);
    setupValueLabel (maxDistValueLabel);
    setupValueLabel (spaceSizeValueLabel);
    setupValueLabel (spaceMixValueLabel);
    setupValueLabel (outputGainValueLabel);

    auto& apvts = audioProcessor.getAPVTS();
    rateAttachment       = std::make_unique<SliderAttachment> (apvts, "rate", rateSlider);
    positionAttachment   = std::make_unique<SliderAttachment> (apvts, "position", positionSlider);
    depthAttachment      = std::make_unique<SliderAttachment> (apvts, "depth", depthSlider);
    pan3dAttachment      = std::make_unique<SliderAttachment> (apvts, "pan3d", pan3dSlider);
    maxDistAttachment    = std::make_unique<SliderAttachment> (apvts, "maxDopplerDistance", maxDistSlider);
    spaceSizeAttachment  = std::make_unique<SliderAttachment> (apvts, "spaceSize", spaceSizeSlider);
    spaceMixAttachment   = std::make_unique<SliderAttachment> (apvts, "spaceMix", spaceMixSlider);
    outputGainAttachment = std::make_unique<SliderAttachment> (apvts, "outputGain", outputGainSlider);

    updateModeUiState();
    startTimerHz (30);
}

DopplerSpaceAudioProcessorEditor::~DopplerSpaceAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DopplerSpaceAudioProcessorEditor::configureKnob (juce::Slider& slider,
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
    titleLabel.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, kTextPrimary);
}

void DopplerSpaceAudioProcessorEditor::updateModeUiState()
{
    auto* modeRaw = audioProcessor.getAPVTS().getRawParameterValue ("mode");
    isManualMode = modeRaw != nullptr && modeRaw->load() >= 0.5f;

    rateSlider.setEnabled (! isManualMode);
    positionSlider.setEnabled (isManualMode);

    autoButton.setColour (juce::TextButton::buttonColourId,
                          ! isManualMode ? kDopplerAccent.withAlpha (0.24f) : juce::Colour (0xFF20252F));
    autoButton.setColour (juce::TextButton::textColourOffId,
                          ! isManualMode ? kDopplerAccent : kTextMuted);

    manualButton.setColour (juce::TextButton::buttonColourId,
                            isManualMode ? kDopplerAccent.withAlpha (0.24f) : juce::Colour (0xFF20252F));
    manualButton.setColour (juce::TextButton::textColourOffId,
                            isManualMode ? kDopplerAccent : kTextMuted);

    const float posToShow = isManualMode ? static_cast<float> (positionSlider.getValue()) : displayedLivePosition;
    const float pan3dVal = static_cast<float> (pan3dSlider.getValue());
    const bool spaceMixOverridden = std::abs (pan3dVal) >= 99.5f;

    spaceMixSlider.setEnabled (! spaceMixOverridden);
    spaceMixValueLabel.setAlpha (spaceMixOverridden ? 0.35f : 1.0f);

    rateValueLabel.setText (juce::String (rateSlider.getValue(), 2) + " Hz", juce::dontSendNotification);
    positionValueLabel.setText (formatPositionLabel (posToShow), juce::dontSendNotification);
    depthValueLabel.setText (juce::String (juce::roundToInt (depthSlider.getValue() * 100.0)) + "%", juce::dontSendNotification);
    pan3dValueLabel.setText (formatPan3dLabel (pan3dVal), juce::dontSendNotification);
    maxDistValueLabel.setText (juce::String (juce::roundToInt (maxDistSlider.getValue() * 100.0)) + "%", juce::dontSendNotification);
    spaceSizeValueLabel.setText (formatSpaceLabel (static_cast<float> (spaceSizeSlider.getValue())), juce::dontSendNotification);
    spaceMixValueLabel.setText (spaceMixOverridden
                                    ? "3D Auto"
                                    : juce::String (juce::roundToInt (spaceMixSlider.getValue() * 100.0)) + "%",
                                juce::dontSendNotification);

    const float db = static_cast<float> (outputGainSlider.getValue());
    outputGainValueLabel.setText ((db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB", juce::dontSendNotification);
}

void DopplerSpaceAudioProcessorEditor::timerCallback()
{
    displayedLivePosition = audioProcessor.getLiveNormalizedPosition();
    updateModeUiState();
    repaint (juce::Rectangle<int> (24, 248, 434, 34));
}

void DopplerSpaceAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBgColour);

    // Outer rack chassis frame
    const auto bounds = getLocalBounds().toFloat().reduced (8.0f);
    g.setColour (kPanelColour);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (bounds, 10.0f, 1.5f);

    // Header bar
    juce::AttributedString headerTitle;
    headerTitle.setJustification (juce::Justification::centredLeft);
    headerTitle.setWordWrap (juce::AttributedString::none);
    headerTitle.append ("DOPPLER SPACE", juce::FontOptions (17.0f, juce::Font::bold), kTextPrimary);
    headerTitle.append ("  by @northwestcoder", juce::FontOptions (11.5f, juce::Font::italic), kTextMuted);
    headerTitle.draw (g, { 26.0f, 20.0f, 400.0f, 24.0f });

    g.setColour (kTextMuted);
    g.setFont (juce::FontOptions (11.5f));
    g.drawText ("MOVING SOURCE + ACOUSTIC ENVIRONMENT", 26, 42, 280, 16, juce::Justification::centredLeft);

    // Section panels
    const juce::Rectangle<float> dopplerBox (22.0f, 70.0f, 440.0f, 226.0f);
    const juce::Rectangle<float> spaceBox   (478.0f, 70.0f, 440.0f, 226.0f);

    g.setColour (juce::Colour (0xFF171A21));
    g.fillRoundedRectangle (dopplerBox, 8.0f);
    g.fillRoundedRectangle (spaceBox, 8.0f);

    g.setColour (kBorderColour);
    g.drawRoundedRectangle (dopplerBox, 8.0f, 1.0f);
    g.drawRoundedRectangle (spaceBox, 8.0f, 1.0f);

    // Section titles
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (kDopplerAccent);
    g.drawText ("DOPPLER MOTION", 34, 80, 150, 16, juce::Justification::centredLeft);

    g.setColour (kSpaceAccent);
    g.drawText ("ACOUSTIC SPACE & OUTPUT", 490, 80, 200, 16, juce::Justification::centredLeft);

    // Subtle live position indicator strip at bottom of Doppler section
    const juce::Rectangle<float> trackBar (42.0f, 260.0f, 400.0f, 6.0f);
    g.setColour (juce::Colour (0xFF252B36));
    g.fillRoundedRectangle (trackBar, 3.0f);

    const float norm = juce::jlimit (-1.0f, 1.0f, displayedLivePosition);
    const float cx = trackBar.getCentreX();
    const float dotX = cx + norm * (trackBar.getWidth() * 0.5f - 6.0f);

    // Listener center notch
    g.setColour (kTextMuted.withAlpha (0.45f));
    g.fillRect (cx - 1.0f, trackBar.getY() - 3.0f, 2.0f, trackBar.getHeight() + 6.0f);

    // Moving source indicator dot
    g.setColour (kDopplerAccent);
    g.fillEllipse (dotX - 5.0f, trackBar.getCentreY() - 5.0f, 10.0f, 10.0f);

    g.setColour (kTextMuted);
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("L", 28, 255, 12, 16, juce::Justification::centred);
    g.drawText ("R", 444, 255, 12, 16, juce::Justification::centred);
}

void DopplerSpaceAudioProcessorEditor::resized()
{
    // Mode buttons top right
    autoButton.setBounds (746, 22, 82, 28);
    manualButton.setBounds (834, 22, 82, 28);

    auto layoutColumn = [] (int centerX,
                            juce::Label& title,
                            juce::Slider& slider,
                            juce::Label& value)
    {
        constexpr int knobW = 94;
        constexpr int knobH = 94;
        constexpr int knobY = 120;
        constexpr int titleY = 102;
        constexpr int valueY = 216;

        title.setBounds (centerX - 52, titleY, 104, 16);
        slider.setBounds (centerX - knobW / 2, knobY, knobW, knobH);
        value.setBounds (centerX - 52, valueY, 104, 18);
    };

    // Doppler section (4 knobs)
    layoutColumn (77,  rateLabel,     rateSlider,     rateValueLabel);
    layoutColumn (187, positionLabel, positionSlider, positionValueLabel);
    layoutColumn (297, depthLabel,    depthSlider,    depthValueLabel);
    layoutColumn (407, pan3dLabel,    pan3dSlider,    pan3dValueLabel);

    // Space & Output section (4 knobs)
    layoutColumn (533, maxDistLabel,    maxDistSlider,    maxDistValueLabel);
    layoutColumn (643, spaceSizeLabel,  spaceSizeSlider,  spaceSizeValueLabel);
    layoutColumn (753, spaceMixLabel,   spaceMixSlider,   spaceMixValueLabel);
    layoutColumn (863, outputGainLabel, outputGainSlider, outputGainValueLabel);
}

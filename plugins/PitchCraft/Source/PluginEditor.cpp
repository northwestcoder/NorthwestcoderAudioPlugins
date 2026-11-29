#include "PluginEditor.h"
#include <cmath>

PitchCraftLookAndFeel::PitchCraftLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff0c1017));
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff171f2e));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff2b384e));
    setColour (juce::ComboBox::textColourId, juce::Colour (0xffe6eef8));
    setColour (juce::ComboBox::arrowColourId, juce::Colour (0xff8ca2c2));
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff151d2b));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff20d3c2));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff091017));
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xff182130));
    setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff20d3c2));
    setColour (juce::TextButton::textColourOffId, juce::Colour (0xffcbd7e8));
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff081016));
}

void PitchCraftLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                              int x, int y, int width, int height,
                                              float sliderPosProportional,
                                              float rotaryStartAngle,
                                              float rotaryEndAngle,
                                              juce::Slider& slider)
{
    const float radius = static_cast<float> (std::min (width, height)) * 0.42f;
    const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
    const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    juce::Colour accent (0xff20d3c2);
    if (slider.getProperties().contains (juce::Identifier ("accent")))
        accent = juce::Colour::fromString (slider.getProperties()["accent"].toString());

    // Track arc
    juce::Path bgArc;
    bgArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xff243044));
    g.strokePath (bgArc, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active arc
    juce::Path valArc;
    valArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, angle, true);
    g.setColour (accent);
    g.strokePath (valArc, juce::PathStrokeType (3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Cap body
    const float capR = radius * 0.72f;
    g.setColour (juce::Colour (0xff171f2e));
    g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colour (0xff314059));
    g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    // Pointer line
    const float px = cx + std::sin (angle) * (capR * 0.85f);
    const float py = cy - std::cos (angle) * (capR * 0.85f);
    g.setColour (juce::Colours::white);
    g.drawLine (cx, cy, px, py, 2.0f);
}

PitchCraftAudioProcessorEditor::PitchCraftAudioProcessorEditor (PitchCraftAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      pitchGrid (p)
{
    setLookAndFeel (&lookAndFeel);
    setResizable (true, true);
    setResizeLimits (1120, 640, 1920, 1200);
    setSize (1320, 780);

    auto& apvts = audioProcessor.getAPVTS();

    // --- Mode buttons ---
    addAndMakeVisible (modeGridBtn);
    addAndMakeVisible (modeLiveBtn);
    modeGridBtn.setClickingTogglesState (false);
    modeLiveBtn.setClickingTogglesState (false);
    modeGridBtn.onClick = [this]
    {
        if (auto* pMode = audioProcessor.getAPVTS().getParameter ("mode"))
            pMode->setValueNotifyingHost (0.0f);
    };
    modeLiveBtn.onClick = [this]
    {
        if (auto* pMode = audioProcessor.getAPVTS().getParameter ("mode"))
            pMode->setValueNotifyingHost (1.0f);
    };

    // --- File / Sample / Transfer / Export ---
    addAndMakeVisible (loadFileBtn);
    loadFileBtn.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            "Load Audio File",
            juce::File::getCurrentWorkingDirectory(),
            "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.m4a");
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      const auto f = fc.getResult();
                                      if (f.existsAsFile())
                                          audioProcessor.loadAudioFile (f);
                                  });
    };

    sampleFileAvailable = audioProcessor.findDefaultSampleFile().existsAsFile();
    addAndMakeVisible (loadSampleBtn);
    loadSampleBtn.setVisible (sampleFileAvailable);
    loadSampleBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1f3640));
    loadSampleBtn.onClick = [this]
    {
        const auto f = audioProcessor.findDefaultSampleFile();
        if (f.existsAsFile())
            audioProcessor.loadAudioFile (f);
    };

    addAndMakeVisible (transferBtn);
    transferBtn.onClick = [this]
    {
        if (audioProcessor.isTransferCapturing())
            audioProcessor.stopTransferCaptureAndAnalyze();
        else
            audioProcessor.startTransferCapture();
    };

    addAndMakeVisible (exportBtn);
    exportBtn.onClick = [this]
    {
        if (! audioProcessor.hasLoadedAudio())
            return;
        fileChooser = std::make_unique<juce::FileChooser> (
            "Export Rendered WAV",
            juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("PitchCraft_Export.wav"),
            "*.wav");
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult();
                                      if (f != juce::File())
                                      {
                                          if (! f.hasFileExtension (".wav"))
                                              f = f.withFileExtension (".wav");
                                          audioProcessor.exportRenderedWav (f);
                                      }
                                  });
    };

    // --- Transport ---
    addAndMakeVisible (rewindBtn);
    addAndMakeVisible (jumpFirstBtn);
    addAndMakeVisible (playBtn);
    addAndMakeVisible (loopBtn);
    addAndMakeVisible (followBtn);
    addAndMakeVisible (hostSyncBtn);
    addAndMakeVisible (guideBtn);

    rewindBtn.onClick    = [this] { audioProcessor.stopAndRewind(); };
    jumpFirstBtn.onClick = [this] { audioProcessor.seekToFirstNote(); pitchGrid.repaint(); };
    playBtn.onClick      = [this] { audioProcessor.togglePlay(); };
    loopBtn.setClickingTogglesState (true);
    loopBtn.setToggleState (audioProcessor.isLoopEnabled(), juce::dontSendNotification);
    loopBtn.onClick = [this] { audioProcessor.setLoopEnabled (loopBtn.getToggleState()); };

    followBtn.setToggleState (true, juce::dontSendNotification);
    followBtn.onClick = [this] { pitchGrid.setFollowPlayhead (followBtn.getToggleState()); };

    hostSyncAttachment = std::make_unique<ButtonAttachment> (apvts, "hostSync", hostSyncBtn);

    guideBtn.onClick = [this]
    {
        pitchGrid.setShowGuide (! pitchGrid.isShowingGuide());
        guideBtn.setColour (juce::TextButton::buttonColourId,
                            pitchGrid.isShowingGuide() ? juce::Colour (0xff20d3c2) : juce::Colour (0xff182130));
        guideBtn.setColour (juce::TextButton::textColourOffId,
                            pitchGrid.isShowingGuide() ? juce::Colour (0xff071015) : juce::Colour (0xffcbd7e8));
    };
    pitchGrid.onGuideClosed = [this]
    {
        guideBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff182130));
        guideBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffcbd7e8));
    };

    // --- BPM / Time Sig / Grid ---
    addAndMakeVisible (bpmLabel);
    bpmLabel.setJustificationType (juce::Justification::centredRight);
    bpmLabel.setColour (juce::Label::textColourId, juce::Colour (0xff8fa3bf));

    addAndMakeVisible (bpmSlider);
    bpmSlider.setSliderStyle (juce::Slider::IncDecButtons);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 58, 24);
    bpmSlider.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
    bpmSlider.setTextValueSuffix (" BPM");
    bpmAttachment = std::make_unique<SliderAttachment> (apvts, "bpm", bpmSlider);

    addAndMakeVisible (timeSigBox);
    timeSigBox.addItemList ({ "4/4", "3/4", "6/8", "5/4" }, 1);
    timeSigAttachment = std::make_unique<ComboBoxAttachment> (apvts, "timeSigNum", timeSigBox);

    addAndMakeVisible (gridSubdivBox);
    gridSubdivBox.addItemList ({ "1/1", "1/2", "1/4", "1/8", "1/16", "Off" }, 1);
    gridSubdivAttachment = std::make_unique<ComboBoxAttachment> (apvts, "gridSubdiv", gridSubdivBox);

    // --- Key / Scale / Macros ---
    addAndMakeVisible (keyBox);
    for (int i = 0; i < 12; ++i)
        keyBox.addItem (pitchcraft::getKeyName (i), i + 1);
    keyAttachment = std::make_unique<ComboBoxAttachment> (apvts, "rootKey", keyBox);

    addAndMakeVisible (scaleBox);
    for (int i = 0; i < static_cast<int> (pitchcraft::ScaleType::NumScales); ++i)
        scaleBox.addItem (pitchcraft::getScaleName (static_cast<pitchcraft::ScaleType> (i)), i + 1);
    scaleAttachment = std::make_unique<ComboBoxAttachment> (apvts, "scale", scaleBox);

    addAndMakeVisible (detectKeyBtn);
    detectKeyBtn.onClick = [this] { audioProcessor.autoDetectAndApplyKey(); };

    addAndMakeVisible (snapScaleBtn);
    snapScaleBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15393d));
    snapScaleBtn.onClick = [this]
    {
        bool anySel = false;
        for (const auto& n : audioProcessor.getProject().notes)
            if (n.selected) { anySel = true; break; }
        audioProcessor.snapAllToSelectedScale (anySel);
        refreshInspectorFromSelection();
        pitchGrid.repaint();
    };

    addAndMakeVisible (tightenDriftBtn);
    tightenDriftBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1c2d4a));
    tightenDriftBtn.onClick = [this]
    {
        bool anySel = false;
        for (const auto& n : audioProcessor.getProject().notes)
            if (n.selected) { anySel = true; break; }
        audioProcessor.tightenPitchDrift (0.0f, anySel);
        refreshInspectorFromSelection();
        pitchGrid.repaint();
    };

    addAndMakeVisible (removeVibBtn);
    removeVibBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff312445));
    removeVibBtn.onClick = [this]
    {
        bool anySel = false;
        for (const auto& n : audioProcessor.getProject().notes)
            if (n.selected) { anySel = true; break; }
        audioProcessor.removeAllVibrato (anySel);
        refreshInspectorFromSelection();
        pitchGrid.repaint();
    };

    addAndMakeVisible (quantizeBtn);
    quantizeBtn.onClick = [this]
    {
        bool anySel = false;
        for (const auto& n : audioProcessor.getProject().notes)
            if (n.selected) { anySel = true; break; }
        const int idx = static_cast<int> (audioProcessor.getAPVTS().getRawParameterValue ("gridSubdiv")->load (std::memory_order_relaxed));
        static constexpr int divs[] = { 1, 2, 4, 8, 16, 8 };
        audioProcessor.quantizeTimingToGrid (divs[juce::jlimit (0, 5, idx)], anySel);
        refreshInspectorFromSelection();
        pitchGrid.repaint();
    };

    // --- Tools ---
    auto setupTool = [this] (juce::TextButton& b, PitchGridComponent::EditTool t)
    {
        addAndMakeVisible (b);
        b.onClick = [this, t]
        {
            pitchGrid.setActiveTool (t);
            updateToolButtons();
        };
    };
    setupTool (toolPitchBtn,   PitchGridComponent::EditTool::Pitch);
    setupTool (toolTimingBtn,  PitchGridComponent::EditTool::Timing);
    setupTool (toolVibBtn,     PitchGridComponent::EditTool::Vibrato);
    setupTool (toolFormantBtn, PitchGridComponent::EditTool::Formant);
    setupTool (toolSplitBtn,   PitchGridComponent::EditTool::Split);

    addAndMakeVisible (mergeBtn);
    mergeBtn.onClick = [this]
    {
        if (audioProcessor.getProject().mergeSelectedNotes())
        {
            audioProcessor.commitProjectChanges();
            refreshInspectorFromSelection();
            pitchGrid.repaint();
        }
    };

    addAndMakeVisible (undoBtn);
    undoBtn.onClick = [this]
    {
        if (audioProcessor.getProject().undo())
        {
            audioProcessor.commitProjectChanges();
            refreshInspectorFromSelection();
            pitchGrid.repaint();
        }
    };

    addAndMakeVisible (redoBtn);
    redoBtn.onClick = [this]
    {
        if (audioProcessor.getProject().redo())
        {
            audioProcessor.commitProjectChanges();
            refreshInspectorFromSelection();
            pitchGrid.repaint();
        }
    };

    addAndMakeVisible (resetAllBtn);
    resetAllBtn.onClick = [this]
    {
        audioProcessor.getProject().resetAllEdits (false);
        audioProcessor.commitProjectChanges();
        refreshInspectorFromSelection();
        pitchGrid.repaint();
    };

    addAndMakeVisible (zoomInBtn);
    addAndMakeVisible (zoomOutBtn);
    addAndMakeVisible (fitViewBtn);
    zoomInBtn.onClick  = [this] { pitchGrid.zoomHorizontal (0.72f); };
    zoomOutBtn.onClick = [this] { pitchGrid.zoomHorizontal (1.38f); };
    fitViewBtn.onClick = [this] { pitchGrid.fitNotesVertically(); };

    // --- Pitch Grid ---
    addAndMakeVisible (pitchGrid);
    pitchGrid.onSelectionChanged = [this] { refreshInspectorFromSelection(); };
    pitchGrid.onProjectEdited    = [this] { refreshInspectorFromSelection(); };
    pitchGrid.onHoverInfoChanged = [this] (const juce::String& info)
    {
        hoverInfoLabel.setText (info, juce::dontSendNotification);
    };

    // --- Note Inspector (Selected Note Sliders) ---
    addAndMakeVisible (selectionSummaryLabel);
    selectionSummaryLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    selectionSummaryLabel.setColour (juce::Label::textColourId, juce::Colour (0xffe6eef8));

    addAndMakeVisible (hoverInfoLabel);
    hoverInfoLabel.setFont (juce::FontOptions (11.5f));
    hoverInfoLabel.setColour (juce::Label::textColourId, juce::Colour (0xff8ca2c2));

    configureNoteSlider (notePitchSlider, notePitchLabel, "NOTE PITCH", " st");
    notePitchSlider.setRange (-24.0, 24.0, 0.05);
    notePitchSlider.onValueChange = [this]
    {
        if (updatingInspector) return;
        const float val = static_cast<float> (notePitchSlider.getValue());
        for (auto& n : audioProcessor.getProject().notes)
            if (n.selected) n.pitchOffsetSt = val;
        audioProcessor.getProject().bumpRevision();
        audioProcessor.commitProjectChanges();
        pitchGrid.repaint();
    };

    configureNoteSlider (noteDriftSlider, noteDriftLabel, "PITCH DRIFT", "%");
    noteDriftSlider.setRange (0.0, 100.0, 1.0);
    noteDriftSlider.onValueChange = [this]
    {
        if (updatingInspector) return;
        const float val = static_cast<float> (noteDriftSlider.getValue()) * 0.01f;
        audioProcessor.getProject().setSelectedDrift (val);
        audioProcessor.commitProjectChanges();
        pitchGrid.repaint();
    };

    configureNoteSlider (noteVibratoSlider, noteVibratoLabel, "NOTE VIBRATO", "%");
    noteVibratoSlider.setRange (0.0, 200.0, 1.0);
    noteVibratoSlider.onValueChange = [this]
    {
        if (updatingInspector) return;
        const float val = static_cast<float> (noteVibratoSlider.getValue()) * 0.01f;
        audioProcessor.getProject().setSelectedVibrato (val);
        audioProcessor.commitProjectChanges();
        pitchGrid.repaint();
    };

    configureNoteSlider (noteFormantSlider, noteFormantLabel, "NOTE FORMANT (Dark/Shrill)", " st");
    noteFormantSlider.setRange (-12.0, 12.0, 0.1);
    noteFormantSlider.onValueChange = [this]
    {
        if (updatingInspector) return;
        const float val = static_cast<float> (noteFormantSlider.getValue());
        audioProcessor.getProject().setSelectedFormant (val);
        audioProcessor.commitProjectChanges();
        pitchGrid.repaint();
    };

    addAndMakeVisible (resetNoteBtn);
    resetNoteBtn.onClick = [this]
    {
        audioProcessor.getProject().resetAllEdits (true);
        audioProcessor.commitProjectChanges();
        refreshInspectorFromSelection();
        pitchGrid.repaint();
    };

    // --- Global Hybrid Knobs ---
    configureKnob (retuneSpeedSlider,   retuneSpeedLabel,   "RETUNE",   juce::Colour (0xffffb84d));
    configureKnob (globalPitchSlider,   globalPitchLabel,   "PITCH",    juce::Colour (0xff20d3c2));
    configureKnob (globalDriftSlider,   globalDriftLabel,   "DRIFT",    juce::Colour (0xff5ca9ff));
    configureKnob (globalVibratoSlider, globalVibratoLabel, "VIBRATO",  juce::Colour (0xff9b72ff));
    configureKnob (globalFormantSlider, globalFormantLabel, "FORMANT",  juce::Colour (0xffff5c93));
    configureKnob (mixSlider,           mixLabel,           "MIX",      juce::Colour (0xff4ea8ff));
    configureKnob (outputGainSlider,    outputGainLabel,    "OUTPUT",   juce::Colour (0xff7ee081));

    for (auto* lbl : { &retuneSpeedVal, &globalPitchVal, &globalDriftVal, &globalVibratoVal, &globalFormantVal, &mixVal, &outputGainVal })
    {
        addAndMakeVisible (*lbl);
        lbl->setJustificationType (juce::Justification::centred);
        lbl->setFont (juce::FontOptions (10.5f));
        lbl->setColour (juce::Label::textColourId, juce::Colour (0xffb2c2d9));
    }

    retuneAttachment        = std::make_unique<SliderAttachment> (apvts, "retuneSpeed",   retuneSpeedSlider);
    globalPitchAttachment   = std::make_unique<SliderAttachment> (apvts, "globalPitch",   globalPitchSlider);
    globalDriftAttachment   = std::make_unique<SliderAttachment> (apvts, "globalDrift",   globalDriftSlider);
    globalVibAttachment     = std::make_unique<SliderAttachment> (apvts, "globalVibrato", globalVibratoSlider);
    globalFormantAttachment = std::make_unique<SliderAttachment> (apvts, "globalFormant", globalFormantSlider);
    mixAttachment           = std::make_unique<SliderAttachment> (apvts, "mix",           mixSlider);
    outputGainAttachment    = std::make_unique<SliderAttachment> (apvts, "outputGain",    outputGainSlider);

    updateToolButtons();
    refreshInspectorFromSelection();
    startTimerHz (30);
}

PitchCraftAudioProcessorEditor::~PitchCraftAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PitchCraftAudioProcessorEditor::configureKnob (juce::Slider& s, juce::Label& titleLbl,
                                                    const juce::String& title, juce::Colour accent)
{
    addAndMakeVisible (s);
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.getProperties().set ("accent", accent.toString());

    addAndMakeVisible (titleLbl);
    titleLbl.setText (title, juce::dontSendNotification);
    titleLbl.setJustificationType (juce::Justification::centred);
    titleLbl.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    titleLbl.setColour (juce::Label::textColourId, juce::Colour (0xff9db0cb));
}

void PitchCraftAudioProcessorEditor::configureNoteSlider (juce::Slider& s, juce::Label& titleLbl,
                                                          const juce::String& title, const juce::String& suffix)
{
    addAndMakeVisible (s);
    s.setSliderStyle (juce::Slider::LinearHorizontal);
    s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 22);
    s.setTextValueSuffix (suffix);
    s.setColour (juce::Slider::trackColourId, juce::Colour (0xff20d3c2));
    s.setColour (juce::Slider::thumbColourId, juce::Colours::white);

    addAndMakeVisible (titleLbl);
    titleLbl.setText (title, juce::dontSendNotification);
    titleLbl.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    titleLbl.setColour (juce::Label::textColourId, juce::Colour (0xff8fa3bf));
}

void PitchCraftAudioProcessorEditor::updateToolButtons()
{
    const auto t = pitchGrid.getActiveTool();
    auto setActive = [] (juce::TextButton& b, bool on)
    {
        b.setToggleState (on, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonColourId, on ? juce::Colour (0xff20d3c2) : juce::Colour (0xff182130));
        b.setColour (juce::TextButton::textColourOffId, on ? juce::Colour (0xff071015) : juce::Colour (0xffcbd7e8));
    };

    setActive (toolPitchBtn,   t == PitchGridComponent::EditTool::Pitch);
    setActive (toolTimingBtn,  t == PitchGridComponent::EditTool::Timing);
    setActive (toolVibBtn,     t == PitchGridComponent::EditTool::Vibrato);
    setActive (toolFormantBtn, t == PitchGridComponent::EditTool::Formant);
    setActive (toolSplitBtn,   t == PitchGridComponent::EditTool::Split);
}

void PitchCraftAudioProcessorEditor::refreshInspectorFromSelection()
{
    updatingInspector = true;
    const auto& notes = audioProcessor.getProject().notes;

    int count = 0;
    const pitchcraft::NoteBlob* firstSel = nullptr;
    for (const auto& n : notes)
    {
        if (n.selected)
        {
            if (! firstSel) firstSel = &n;
            ++count;
        }
    }

    const bool hasSel = (count > 0 && firstSel != nullptr);
    notePitchSlider.setEnabled (hasSel);
    noteDriftSlider.setEnabled (hasSel);
    noteVibratoSlider.setEnabled (hasSel);
    noteFormantSlider.setEnabled (hasSel);
    resetNoteBtn.setEnabled (hasSel);

    if (hasSel)
    {
        juce::String summary = (count == 1)
            ? ("Selected: " + pitchcraft::midiToNoteName (firstSel->getTargetCenterMidi(), true))
            : ("Selected: " + juce::String (count) + " notes");
        selectionSummaryLabel.setText (summary, juce::dontSendNotification);
        notePitchSlider.setValue (firstSel->pitchOffsetSt, juce::dontSendNotification);
        noteDriftSlider.setValue (firstSel->pitchDriftScale * 100.0f, juce::dontSendNotification);
        noteVibratoSlider.setValue (firstSel->vibratoScale * 100.0f, juce::dontSendNotification);
        noteFormantSlider.setValue (firstSel->formantShiftSt, juce::dontSendNotification);
    }
    else
    {
        const juce::String fname = audioProcessor.getLoadedFileName();
        selectionSummaryLabel.setText (
            audioProcessor.hasLoadedAudio()
                ? (fname + "  (" + juce::String (static_cast<int> (notes.size())) + " notes)")
                : "No note selected (click a note blob or drag to select)",
            juce::dontSendNotification);
        notePitchSlider.setValue (0.0, juce::dontSendNotification);
        noteDriftSlider.setValue (100.0, juce::dontSendNotification);
        noteVibratoSlider.setValue (100.0, juce::dontSendNotification);
        noteFormantSlider.setValue (0.0, juce::dontSendNotification);
    }
    updatingInspector = false;
}

void PitchCraftAudioProcessorEditor::timerCallback()
{
    const int rev = audioProcessor.getSourceRevision();
    if (rev != lastSourceRevision)
    {
        lastSourceRevision = rev;
        pitchGrid.fitNotesVertically();
        refreshInspectorFromSelection();
    }

    const int mode = static_cast<int> (audioProcessor.getAPVTS().getRawParameterValue ("mode")->load (std::memory_order_relaxed));
    modeGridBtn.setColour (juce::TextButton::buttonColourId, mode == 0 ? juce::Colour (0xff20d3c2) : juce::Colour (0xff182130));
    modeGridBtn.setColour (juce::TextButton::textColourOffId, mode == 0 ? juce::Colour (0xff071015) : juce::Colour (0xffcbd7e8));
    modeLiveBtn.setColour (juce::TextButton::buttonColourId, mode == 1 ? juce::Colour (0xffffb84d) : juce::Colour (0xff182130));
    modeLiveBtn.setColour (juce::TextButton::textColourOffId, mode == 1 ? juce::Colour (0xff171005) : juce::Colour (0xffcbd7e8));

    const bool rec = audioProcessor.isTransferCapturing();
    transferBtn.setButtonText (rec ? "STOP REC" : "TRANSFER");
    transferBtn.setColour (juce::TextButton::buttonColourId, rec ? juce::Colour (0xffff4b63) : juce::Colour (0xff182130));

    const bool playing = audioProcessor.isPlaying();
    playBtn.setButtonText (playing ? "PAUSE" : "PLAY");
    playBtn.setColour (juce::TextButton::buttonColourId, playing ? juce::Colour (0xff20d3c2) : juce::Colour (0xff182130));
    playBtn.setColour (juce::TextButton::textColourOffId, playing ? juce::Colour (0xff071015) : juce::Colour (0xffcbd7e8));

    // Detect if DAW has suspended processBlock while user is trying to play inside PitchCraft
    const uint64_t hb = audioProcessor.getProcessBlockHeartbeat();
    if (hb == lastHeartbeat)
        ++idleTicks;
    else
    {
        lastHeartbeat = hb;
        idleTicks = 0;
    }

    if (playing && ! audioProcessor.isHostPlaying() && idleTicks > 10)
    {
        pitchGrid.setStatusWarning (
            "DAW audio engine idle - in Logic Pro, enable Input Monitoring (I) on this track or press Spacebar (Play) to wake audio, or use PitchCraft Standalone.");
    }
    else
    {
        pitchGrid.setStatusWarning ({});
    }

    undoBtn.setEnabled (audioProcessor.getProject().canUndo());
    redoBtn.setEnabled (audioProcessor.getProject().canRedo());

    retuneSpeedVal.setText   (juce::String (retuneSpeedSlider.getValue(), 0) + " ms", juce::dontSendNotification);
    globalPitchVal.setText   (juce::String (globalPitchSlider.getValue(), 1) + " st", juce::dontSendNotification);
    globalDriftVal.setText   (juce::String (globalDriftSlider.getValue(), 0) + "%", juce::dontSendNotification);
    globalVibratoVal.setText (juce::String (globalVibratoSlider.getValue(), 0) + "%", juce::dontSendNotification);
    const float gf = static_cast<float> (globalFormantSlider.getValue());
    globalFormantVal.setText (juce::String (gf, 1) + (gf < -0.5f ? " Dark" : (gf > 0.5f ? " Shrill" : " st")),
                              juce::dontSendNotification);
    mixVal.setText           (juce::String (mixSlider.getValue(), 0) + "%", juce::dontSendNotification);
    outputGainVal.setText    (juce::String (outputGainSlider.getValue(), 1) + " dB", juce::dontSendNotification);

    pitchGrid.repaint();
}

void PitchCraftAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b0f16));

    // Top bar background
    g.setColour (juce::Colour (0xff121824));
    g.fillRect (0, 0, getWidth(), 82);
    g.setColour (juce::Colour (0xff253145));
    g.drawHorizontalLine (42, 0.0f, static_cast<float> (getWidth()));
    g.drawHorizontalLine (82, 0.0f, static_cast<float> (getWidth()));

    // Brand Title
    g.setColour (juce::Colour (0xffeef4fc));
    g.setFont (juce::FontOptions (14.5f, juce::Font::bold));
    g.drawText ("PITCHCRAFT", 12, 5, 114, 19, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xff8fa3bf));
    g.setFont (juce::FontOptions (9.5f, juce::Font::italic));
    g.drawText ("by @northwestcoder", 12, 23, 114, 14, juce::Justification::centredLeft);

    // Bottom Inspector panel background
    const int botY = getHeight() - 104;
    g.setColour (juce::Colour (0xff111722));
    g.fillRect (0, botY, getWidth(), 104);
    g.setColour (juce::Colour (0xff253145));
    g.drawHorizontalLine (botY, 0.0f, static_cast<float> (getWidth()));
    g.drawVerticalLine (getWidth() - 506, static_cast<float> (botY + 6), static_cast<float> (getHeight() - 6));
}

void PitchCraftAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    // --- Row 1 (y = 7..35): Brand | Mode | File | Transport | BPM ---
    int x = 128;
    const int y1 = 8;
    const int bh = 26;

    modeGridBtn.setBounds (x, y1, 52, bh); x += 54;
    modeLiveBtn.setBounds (x, y1, 52, bh); x += 64;

    loadFileBtn.setBounds (x, y1, 84, bh); x += 87;
    if (sampleFileAvailable)
    {
        loadSampleBtn.setBounds (x, y1, 80, bh);
        x += 83;
    }
    transferBtn.setBounds (x, y1, 74, bh); x += 77;
    exportBtn.setBounds   (x, y1, 60, bh); x += 68;

    rewindBtn.setBounds    (x, y1, 28, bh); x += 30;
    jumpFirstBtn.setBounds (x, y1, 38, bh); x += 41;
    playBtn.setBounds      (x, y1, 56, bh); x += 59;
    loopBtn.setBounds      (x, y1, 46, bh); x += 50;
    followBtn.setBounds    (x, y1, 68, bh); x += 70;
    hostSyncBtn.setBounds  (x, y1, 80, bh); x += 84;
    guideBtn.setBounds     (x, y1, 64, bh);

    // Right side of row 1: BPM + TimeSig + Grid
    int rx = w - 10;
    gridSubdivBox.setBounds (rx - 66, y1, 66, bh); rx -= 72;
    timeSigBox.setBounds    (rx - 58, y1, 58, bh); rx -= 64;
    bpmSlider.setBounds     (rx - 106, y1, 106, bh); rx -= 110;
    bpmLabel.setBounds      (rx - 32, y1, 30, bh);

    // --- Row 2 (y = 49..75): Key/Scale | Macros | Tools | Undo/Zoom ---
    x = 10;
    const int y2 = 49;
    keyBox.setBounds       (x, y2, 48, bh); x += 51;
    scaleBox.setBounds     (x, y2, 108, bh); x += 111;
    detectKeyBtn.setBounds (x, y2, 64, bh); x += 68;

    snapScaleBtn.setBounds    (x, y2, 86, bh); x += 89;
    tightenDriftBtn.setBounds (x, y2, 98, bh); x += 101;
    removeVibBtn.setBounds    (x, y2, 86, bh); x += 89;
    quantizeBtn.setBounds     (x, y2, 76, bh); x += 82;

    toolPitchBtn.setBounds   (x, y2, 48, bh); x += 50;
    toolTimingBtn.setBounds  (x, y2, 54, bh); x += 56;
    toolVibBtn.setBounds     (x, y2, 58, bh); x += 60;
    toolFormantBtn.setBounds (x, y2, 64, bh); x += 66;
    toolSplitBtn.setBounds   (x, y2, 46, bh); x += 48;
    mergeBtn.setBounds       (x, y2, 52, bh);

    int rx2 = w - 10;
    fitViewBtn.setBounds (rx2 - 36, y2, 36, bh); rx2 -= 39;
    zoomInBtn.setBounds  (rx2 - 24, y2, 24, bh); rx2 -= 26;
    zoomOutBtn.setBounds (rx2 - 24, y2, 24, bh); rx2 -= 30;
    resetAllBtn.setBounds (rx2 - 46, y2, 46, bh); rx2 -= 49;
    redoBtn.setBounds    (rx2 - 42, y2, 42, bh); rx2 -= 44;
    undoBtn.setBounds    (rx2 - 42, y2, 42, bh);

    // --- Main Pitch Grid ---
    const int botH = 104;
    pitchGrid.setBounds (0, 83, w, h - 83 - botH);

    // --- Bottom Panel: Left Note Inspector | Right Global Hybrid Knobs ---
    const int botY = h - botH;
    const int rightPanelW = 500;
    const int leftW = w - rightPanelW - 16;

    selectionSummaryLabel.setBounds (12, botY + 8, leftW / 2, 20);
    hoverInfoLabel.setBounds (12 + leftW / 2, botY + 8, leftW / 2 - 96, 20);
    resetNoteBtn.setBounds (leftW - 88, botY + 6, 88, 22);

    const int colW = (leftW - 36) / 4;
    auto placeNoteCtrl = [&] (int idx, juce::Label& lbl, juce::Slider& s)
    {
        const int cx = 12 + idx * (colW + 10);
        lbl.setBounds (cx, botY + 34, colW, 18);
        s.setBounds   (cx, botY + 54, colW, 32);
    };
    placeNoteCtrl (0, notePitchLabel,   notePitchSlider);
    placeNoteCtrl (1, noteDriftLabel,   noteDriftSlider);
    placeNoteCtrl (2, noteVibratoLabel, noteVibratoSlider);
    placeNoteCtrl (3, noteFormantLabel, noteFormantSlider);

    // 7 Global Knobs on right
    const int knobStartX = w - rightPanelW + 6;
    const int knobW = (rightPanelW - 12) / 7;
    auto placeKnob = [&] (int idx, juce::Slider& s, juce::Label& lbl, juce::Label& val)
    {
        const int kx = knobStartX + idx * knobW;
        lbl.setBounds (kx, botY + 6, knobW, 16);
        s.setBounds   (kx + (knobW - 54) / 2, botY + 23, 54, 54);
        val.setBounds (kx, botY + 81, knobW, 16);
    };
    placeKnob (0, retuneSpeedSlider,   retuneSpeedLabel,   retuneSpeedVal);
    placeKnob (1, globalPitchSlider,   globalPitchLabel,   globalPitchVal);
    placeKnob (2, globalDriftSlider,   globalDriftLabel,   globalDriftVal);
    placeKnob (3, globalVibratoSlider, globalVibratoLabel, globalVibratoVal);
    placeKnob (4, globalFormantSlider, globalFormantLabel, globalFormantVal);
    placeKnob (5, mixSlider,           mixLabel,           mixVal);
    placeKnob (6, outputGainSlider,    outputGainLabel,    outputGainVal);
}

bool PitchCraftAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        audioProcessor.togglePlay();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z'))
    {
        if (key.getModifiers().isShiftDown())
            audioProcessor.getProject().redo();
        else
            audioProcessor.getProject().undo();
        audioProcessor.commitProjectChanges();
        refreshInspectorFromSelection();
        pitchGrid.repaint();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'A' || key.getKeyCode() == 'a'))
    {
        for (auto& n : audioProcessor.getProject().notes)
            n.selected = true;
        refreshInspectorFromSelection();
        pitchGrid.repaint();
        return true;
    }
    if (key.getTextCharacter() == '1') { pitchGrid.setActiveTool (PitchGridComponent::EditTool::Pitch); updateToolButtons(); return true; }
    if (key.getTextCharacter() == '2') { pitchGrid.setActiveTool (PitchGridComponent::EditTool::Timing); updateToolButtons(); return true; }
    if (key.getTextCharacter() == '3') { pitchGrid.setActiveTool (PitchGridComponent::EditTool::Vibrato); updateToolButtons(); return true; }
    if (key.getTextCharacter() == '4') { pitchGrid.setActiveTool (PitchGridComponent::EditTool::Formant); updateToolButtons(); return true; }
    if (key.getTextCharacter() == '5') { pitchGrid.setActiveTool (PitchGridComponent::EditTool::Split); updateToolButtons(); return true; }

    return false;
}

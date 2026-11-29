#include "PitchGridComponent.h"
#include "PluginProcessor.h"
#include <algorithm>
#include <cmath>

PitchGridComponent::PitchGridComponent (PitchCraftAudioProcessor& proc)
    : processor (proc)
{
    setWantsKeyboardFocus (true);
}

void PitchGridComponent::setActiveTool (EditTool t)
{
    activeTool = t;
    repaint();
}

void PitchGridComponent::setStatusWarning (const juce::String& msg)
{
    if (statusWarning != msg)
    {
        statusWarning = msg;
        repaint();
    }
}

void PitchGridComponent::setShowGuide (bool show)
{
    if (showGuide != show)
    {
        showGuide = show;
        repaint();
    }
}

juce::Rectangle<float> PitchGridComponent::getMinimapRect() const noexcept
{
    return { kPianoWidth, 0.0f, std::max (1.0f, static_cast<float> (getWidth()) - kPianoWidth), kMinimapHeight };
}

juce::Rectangle<float> PitchGridComponent::getRulerRect() const noexcept
{
    return { kPianoWidth, kMinimapHeight, std::max (1.0f, static_cast<float> (getWidth()) - kPianoWidth), kRulerHeight };
}

juce::Rectangle<float> PitchGridComponent::getPianoRect() const noexcept
{
    return { 0.0f, kMinimapHeight + kRulerHeight, kPianoWidth,
             std::max (1.0f, static_cast<float> (getHeight()) - kMinimapHeight - kRulerHeight) };
}

juce::Rectangle<float> PitchGridComponent::getGridRect() const noexcept
{
    return { kPianoWidth, kMinimapHeight + kRulerHeight,
             std::max (1.0f, static_cast<float> (getWidth()) - kPianoWidth),
             std::max (1.0f, static_cast<float> (getHeight()) - kMinimapHeight - kRulerHeight) };
}

double PitchGridComponent::getTotalDurationSeconds() const noexcept
{
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    const int64_t totalSamps = processor.getTotalEditSamples();
    if (totalSamps <= 0)
        return 32.0;
    return std::max (8.0, static_cast<double> (totalSamps) / sr);
}

double PitchGridComponent::getViewEndSeconds() const noexcept
{
    return viewStartSec + viewDurationSec;
}

void PitchGridComponent::clampViewBounds()
{
    const double total = getTotalDurationSeconds();
    viewDurationSec = juce::jlimit (1.5, std::max (16.0, total), viewDurationSec);
    viewStartSec = juce::jlimit (0.0, std::max (0.0, total - viewDurationSec * 0.5), viewStartSec);
    viewMidiSpan = juce::jlimit (12.0f, kMaxMidi - kMinMidi, viewMidiSpan);
    viewBottomMidi = juce::jlimit (kMinMidi, kMaxMidi - viewMidiSpan, viewBottomMidi);
}

float PitchGridComponent::timeToX (double sec) const noexcept
{
    const auto grid = getGridRect();
    const float norm = static_cast<float> ((sec - viewStartSec) / std::max (0.001, viewDurationSec));
    return grid.getX() + norm * grid.getWidth();
}

double PitchGridComponent::xToTime (float x) const noexcept
{
    const auto grid = getGridRect();
    const double norm = static_cast<double> ((x - grid.getX()) / std::max (1.0f, grid.getWidth()));
    return viewStartSec + norm * viewDurationSec;
}

float PitchGridComponent::sampleToX (int64_t sample) const noexcept
{
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    return timeToX (static_cast<double> (sample) / sr);
}

int64_t PitchGridComponent::xToSample (float x) const noexcept
{
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    return static_cast<int64_t> (std::llround (xToTime (x) * sr));
}

float PitchGridComponent::midiToY (float midi) const noexcept
{
    const auto grid = getGridRect();
    const float norm = (midi - viewBottomMidi) / std::max (1.0f, viewMidiSpan);
    return grid.getBottom() - norm * grid.getHeight();
}

float PitchGridComponent::yToMidi (float y) const noexcept
{
    const auto grid = getGridRect();
    const float norm = (grid.getBottom() - y) / std::max (1.0f, grid.getHeight());
    return viewBottomMidi + norm * viewMidiSpan;
}

void PitchGridComponent::zoomHorizontal (float factor, float anchorNormX)
{
    const double anchorTime = viewStartSec + static_cast<double> (anchorNormX) * viewDurationSec;
    viewDurationSec *= static_cast<double> (factor);
    viewStartSec = anchorTime - static_cast<double> (anchorNormX) * viewDurationSec;
    clampViewBounds();
    repaint();
}

void PitchGridComponent::zoomVertical (float factor)
{
    const float center = viewBottomMidi + 0.5f * viewMidiSpan;
    viewMidiSpan *= factor;
    viewBottomMidi = center - 0.5f * viewMidiSpan;
    clampViewBounds();
    repaint();
}

void PitchGridComponent::fitNotesVertically()
{
    const auto& notes = processor.getProject().notes;
    if (notes.empty())
        return;

    float minM = 120.0f, maxM = 0.0f;
    double firstSec = 1.0e9;
    for (const auto& n : notes)
    {
        minM = std::min (minM, n.getTargetCenterMidi());
        maxM = std::max (maxM, n.getTargetCenterMidi());
        firstSec = std::min (firstSec, static_cast<double> (n.editStartSample) / std::max (1.0, processor.getLoadedSampleRate()));
    }
    const float pad = 5.0f;
    viewMidiSpan = juce::jlimit (16.0f, 48.0f, (maxM - minM) + pad * 2.0f);
    viewBottomMidi = minM - pad;
    viewStartSec = std::max (0.0, firstSec - 1.5);
    viewDurationSec = std::min (18.0, getTotalDurationSeconds());
    clampViewBounds();
    repaint();
}

void PitchGridComponent::resetView()
{
    viewStartSec = 0.0;
    viewDurationSec = std::min (18.0, getTotalDurationSeconds());
    viewBottomMidi = 40.0f;
    viewMidiSpan = 30.0f;
    clampViewBounds();
    repaint();
}

double PitchGridComponent::getGridStepSeconds() const noexcept
{
    const float bpm = processor.getAPVTS().getRawParameterValue ("bpm")->load (std::memory_order_relaxed);
    const int subdivIdx = static_cast<int> (processor.getAPVTS().getRawParameterValue ("gridSubdiv")->load (std::memory_order_relaxed));
    const double beatSec = 60.0 / std::max (40.0, static_cast<double> (bpm));

    switch (subdivIdx)
    {
        case 0: return beatSec * 4.0;   // 1/1
        case 1: return beatSec * 2.0;   // 1/2
        case 2: return beatSec;         // 1/4
        case 3: return beatSec * 0.5;   // 1/8
        case 4: return beatSec * 0.25;  // 1/16
        default: return 0.0;            // Off
    }
}

int64_t PitchGridComponent::snapSampleToGrid (int64_t rawSample) const noexcept
{
    const double stepSec = getGridStepSeconds();
    if (stepSec <= 0.0)
        return rawSample;
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    const double stepSamps = stepSec * sr;
    return static_cast<int64_t> (std::llround (static_cast<double> (std::llround (static_cast<double> (rawSample) / stepSamps)) * stepSamps));
}

juce::Rectangle<float> PitchGridComponent::getNoteBounds (const pitchcraft::NoteBlob& n) const noexcept
{
    const float x0 = sampleToX (n.editStartSample);
    const float x1 = sampleToX (n.editEndSample);
    const float yc = midiToY (n.getTargetCenterMidi());
    const float laneH = getGridRect().getHeight() / std::max (1.0f, viewMidiSpan);
    const float h = juce::jlimit (10.0f, 34.0f, laneH * 0.92f);
    return { x0, yc - h * 0.5f, std::max (6.0f, x1 - x0), h };
}

int PitchGridComponent::hitTestNote (juce::Point<float> pos, int& outEdgeHit) const noexcept
{
    outEdgeHit = 0;
    const auto& notes = processor.getProject().notes;
    for (int i = static_cast<int> (notes.size()) - 1; i >= 0; --i)
    {
        const auto r = getNoteBounds (notes[static_cast<size_t> (i)]).expanded (2.0f, 3.0f);
        if (r.contains (pos))
        {
            const float edgeZone = std::min (8.0f, r.getWidth() * 0.24f);
            if (pos.x - r.getX() <= edgeZone)
                outEdgeHit = -1;
            else if (r.getRight() - pos.x <= edgeZone)
                outEdgeHit = 1;
            else
                outEdgeHit = 0;
            return i;
        }
    }
    return -1;
}

juce::Colour PitchGridComponent::getColourForFormant (float formantSt, bool selected) const noexcept
{
    const float t = juce::jlimit (-1.0f, 1.0f, formantSt / 12.0f);
    const juce::Colour neutral (0xff1cd4c4); // Crisp studio cyan-teal
    const juce::Colour dark    (0xff4a58ff); // Deep indigo-violet (lower formant)
    const juce::Colour shrill  (0xffff4d88); // Vivid coral-magenta (higher formant)

    juce::Colour c = (t < 0.0f) ? neutral.interpolatedWith (dark, -t)
                                : neutral.interpolatedWith (shrill, t);
    if (selected)
        c = c.brighter (0.35f);
    return c;
}

void PitchGridComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0c1017));

    // Auto-scroll during playback if enabled
    if (followPlayhead && processor.isPlaying() && dragKind == DragKind::None)
    {
        const double sr = std::max (1.0, processor.getLoadedSampleRate());
        const double playSec = static_cast<double> (processor.getPlayheadSample()) / sr;
        if (playSec > viewStartSec + viewDurationSec * 0.85 || playSec < viewStartSec)
        {
            viewStartSec = std::max (0.0, playSec - viewDurationSec * 0.2);
            clampViewBounds();
        }
    }

    const auto minimapArea = getMinimapRect();
    const auto rulerArea   = getRulerRect();
    const auto pianoArea   = getPianoRect();
    const auto gridArea    = getGridRect();

    // Top-left corner badge
    {
        juce::Rectangle<float> corner (0.0f, 0.0f, kPianoWidth, kMinimapHeight + kRulerHeight);
        g.setColour (juce::Colour (0xff121722));
        g.fillRect (corner);
        g.setColour (juce::Colour (0xff263042));
        g.drawLine (corner.getRight(), 0.0f, corner.getRight(), corner.getBottom(), 1.0f);
        g.drawLine (0.0f, corner.getBottom(), corner.getRight(), corner.getBottom(), 1.0f);
        g.setColour (juce::Colour (0xff7d8da6));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawFittedText ("PITCH\nGRID", corner.toNearestInt(), juce::Justification::centred, 2);
    }

    drawMinimap (g, minimapArea);
    drawRuler (g, rulerArea);
    drawGridBackground (g, gridArea);

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (gridArea.toNearestInt());

        const int mode = static_cast<int> (processor.getAPVTS().getRawParameterValue ("mode")->load (std::memory_order_relaxed));
        if (mode == 1) // LIVE mode
            drawLivePitchOverlay (g, gridArea);
        else
            drawNoteBlobs (g, gridArea);

        drawPlayhead (g, gridArea);

        // Marquee selection box
        if (dragKind == DragKind::Marquee)
        {
            const auto box = juce::Rectangle<float>::leftTopRightBottom (
                std::min (dragStartPos.x, dragCurrentPos.x),
                std::min (dragStartPos.y, dragCurrentPos.y),
                std::max (dragStartPos.x, dragCurrentPos.x),
                std::max (dragStartPos.y, dragCurrentPos.y));
            g.setColour (juce::Colour (0x2836e2d0));
            g.fillRect (box);
            g.setColour (juce::Colour (0xff36e2d0));
            g.drawRect (box, 1.2f);
        }

        // Empty-state / analyzing overlay
        if (processor.isAnalyzing())
        {
            g.setColour (juce::Colour (0xb00b0f16));
            g.fillRect (gridArea);
            const auto box = gridArea.withSizeKeepingCentre (320.0f, 76.0f);
            g.setColour (juce::Colour (0xff171f2d));
            g.fillRoundedRectangle (box, 10.0f);
            g.setColour (juce::Colour (0xff2c3a52));
            g.drawRoundedRectangle (box, 10.0f, 1.2f);

            const float prog = processor.getAnalysisProgress();
            g.setColour (juce::Colour (0xffe8eef7));
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText ("Analyzing Pitch & Notes... " + juce::String (static_cast<int> (prog * 100.0f)) + "%",
                        box.withTrimmedBottom (26.0f).toNearestInt(), juce::Justification::centred);

            auto bar = box.reduced (22.0f, 0.0f).removeFromBottom (22.0f).withHeight (8.0f);
            g.setColour (juce::Colour (0xff0c1119));
            g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (juce::Colour (0xff20d3c2));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * prog), 4.0f);
        }
        else if (! processor.hasLoadedAudio() && mode == 0)
        {
            const auto card = gridArea.withSizeKeepingCentre (470.0f, 118.0f);
            g.setColour (juce::Colour (0xd8131a26));
            g.fillRoundedRectangle (card, 12.0f);
            g.setColour (dragOverFile ? juce::Colour (0xff20d3c2) : juce::Colour (0xff2b384e));
            g.drawRoundedRectangle (card, 12.0f, dragOverFile ? 2.2f : 1.2f);

            g.setColour (juce::Colour (0xfff0f5fc));
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawText ("Drop Audio File Here or Click LOAD AUDIO",
                        card.withTrimmedBottom (46.0f).toNearestInt(), juce::Justification::centred);

            g.setColour (juce::Colour (0xff90a2bd));
            g.setFont (juce::FontOptions (12.5f));
            g.drawFittedText ("Renders vocals onto the metered pitch grid (default 104 BPM).\n"
                              "Or switch to LIVE for real-time Auto-Tune, or click TRANSFER to capture DAW audio.",
                              card.reduced (18.0f, 12.0f).withTrimmedTop (42.0f).toNearestInt(),
                              juce::Justification::centred, 3);
        }
    }

    drawPiano (g, pianoArea);

    if (dragOverFile)
    {
        g.setColour (juce::Colour (0x2420d3c2));
        g.fillRect (gridArea);
        g.setColour (juce::Colour (0xff20d3c2));
        g.drawRect (gridArea.reduced (2.0f), 2.5f);
    }

    if (statusWarning.isNotEmpty() && ! showGuide)
    {
        const auto banner = gridArea.reduced (18.0f, 10.0f).withHeight (34.0f);
        g.setColour (juce::Colour (0xe6291f0d));
        g.fillRoundedRectangle (banner, 7.0f);
        g.setColour (juce::Colour (0xffffb84d));
        g.drawRoundedRectangle (banner, 7.0f, 1.3f);
        g.setColour (juce::Colour (0xffffe4b5));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawFittedText (statusWarning, banner.reduced (12.0f, 4.0f).toNearestInt(),
                          juce::Justification::centred, 2);
    }

    if (showGuide)
        drawGuideOverlay (g, gridArea);
}

void PitchGridComponent::drawMinimap (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());

    g.setColour (juce::Colour (0xff10151f));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff252e3f));
    g.drawLine (area.getX(), area.getBottom(), area.getRight(), area.getBottom(), 1.0f);

    const auto peaks = processor.getWaveformPeaks();
    const double total = getTotalDurationSeconds();
    if (! peaks.empty())
    {
        const float cy = area.getCentreY();
        const float halfH = area.getHeight() * 0.40f;
        const int n = static_cast<int> (peaks.size());
        g.setColour (juce::Colour (0xff3c5473));
        for (int i = 0; i < n; ++i)
        {
            const float x = area.getX() + (static_cast<float> (i) / static_cast<float> (n)) * area.getWidth();
            const float h = std::max (1.0f, peaks[static_cast<size_t> (i)] * halfH);
            g.drawVerticalLine (static_cast<int> (x), cy - h, cy + h);
        }
    }

    // Viewport rectangle
    const float vx0 = area.getX() + static_cast<float> (viewStartSec / total) * area.getWidth();
    const float vx1 = area.getX() + static_cast<float> (getViewEndSeconds() / total) * area.getWidth();
    const juce::Rectangle<float> vp (vx0, area.getY() + 2.0f, std::max (8.0f, vx1 - vx0), area.getHeight() - 4.0f);
    g.setColour (juce::Colour (0x2a20d3c2));
    g.fillRoundedRectangle (vp, 3.0f);
    g.setColour (juce::Colour (0xff20d3c2));
    g.drawRoundedRectangle (vp, 3.0f, 1.2f);

    // Playhead on minimap
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    const double playSec = static_cast<double> (processor.getPlayheadSample()) / sr;
    const float px = area.getX() + static_cast<float> (playSec / total) * area.getWidth();
    g.setColour (juce::Colour (0xffffb84d));
    g.drawLine (px, area.getY(), px, area.getBottom(), 1.5f);
}

void PitchGridComponent::drawRuler (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());

    g.setColour (juce::Colour (0xff141b27));
    g.fillRect (area);
    g.setColour (juce::Colour (0xff273245));
    g.drawLine (area.getX(), area.getBottom(), area.getRight(), area.getBottom(), 1.0f);

    // Loop range highlight
    if (processor.isLoopEnabled() && processor.getTotalEditSamples() > 0)
    {
        const float lx0 = juce::jlimit (area.getX(), area.getRight(), sampleToX (processor.getLoopStartSample()));
        const float lx1 = juce::jlimit (area.getX(), area.getRight(), sampleToX (processor.getLoopEndSample()));
        if (lx1 > lx0 + 2.0f)
        {
            g.setColour (juce::Colour (0x2620d3c2));
            g.fillRect (lx0, area.getY(), lx1 - lx0, area.getHeight());
            g.setColour (juce::Colour (0xff20d3c2));
            g.fillRect (lx0, area.getY(), lx1 - lx0, 3.0f);
        }
    }

    const float bpm = processor.getAPVTS().getRawParameterValue ("bpm")->load (std::memory_order_relaxed);
    const int tsIdx = static_cast<int> (processor.getAPVTS().getRawParameterValue ("timeSigNum")->load (std::memory_order_relaxed));
    static constexpr int beatsPerBarArr[] = { 4, 3, 6, 5 };
    const int beatsPerBar = beatsPerBarArr[juce::jlimit (0, 3, tsIdx)];

    const double beatSec = 60.0 / std::max (40.0, static_cast<double> (bpm));
    const double barSec = beatSec * static_cast<double> (beatsPerBar);

    const int firstBar = std::max (0, static_cast<int> (std::floor (viewStartSec / barSec)));
    const int lastBar = static_cast<int> (std::ceil (getViewEndSeconds() / barSec)) + 1;

    // Adaptive bar label step so labels never collide at any zoom level
    const float pxPerBar = static_cast<float> (barSec / viewDurationSec) * area.getWidth();
    int barLabelStep = 1;
    while (pxPerBar * static_cast<float> (barLabelStep) < 42.0f && barLabelStep < 64)
        barLabelStep *= 2;

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    for (int b = firstBar; b <= lastBar; ++b)
    {
        const double tBar = static_cast<double> (b) * barSec;
        const float x = timeToX (tBar);
        if (x >= area.getX() - 10.0f && x <= area.getRight() + 10.0f)
        {
            g.setColour (juce::Colour (0xff4c5d78));
            g.drawLine (x, area.getY() + 4.0f, x, area.getBottom(), 1.2f);
            if ((b % barLabelStep) == 0)
            {
                g.setColour (juce::Colour (0xffd5e0f0));
                g.drawText (juce::String (b + 1),
                            static_cast<int> (x + 4.0f), static_cast<int> (area.getY() + 3.0f),
                            34, static_cast<int> (area.getHeight() - 4.0f),
                            juce::Justification::centredLeft);
            }
        }

        if (pxPerBar > 46.0f)
        {
            for (int bt = 1; bt < beatsPerBar; ++bt)
            {
                const float bx = timeToX (tBar + static_cast<double> (bt) * beatSec);
                if (bx >= area.getX() && bx <= area.getRight())
                {
                    g.setColour (juce::Colour (0xff2d384c));
                    g.drawLine (bx, area.getBottom() - 8.0f, bx, area.getBottom(), 1.0f);
                }
            }
        }
    }
}

void PitchGridComponent::drawPiano (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (0xff121722));
    g.fillRect (area);

    const int rootKey = static_cast<int> (processor.getAPVTS().getRawParameterValue ("rootKey")->load (std::memory_order_relaxed));
    const auto scale = static_cast<pitchcraft::ScaleType> (static_cast<int> (processor.getAPVTS().getRawParameterValue ("scale")->load (std::memory_order_relaxed)));

    const int minM = static_cast<int> (std::floor (viewBottomMidi));
    const int maxM = static_cast<int> (std::ceil (viewBottomMidi + viewMidiSpan));
    const float laneH = area.getHeight() / std::max (1.0f, viewMidiSpan);

    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());

    for (int m = minM; m <= maxM; ++m)
    {
        const float yTop = midiToY (static_cast<float> (m) + 0.5f);
        const float yBot = midiToY (static_cast<float> (m) - 0.5f);
        const juce::Rectangle<float> keyRect (area.getX(), yTop, area.getWidth() - 1.0f, yBot - yTop);

        const int pc = ((m % 12) + 12) % 12;
        const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
        const bool inScale = pitchcraft::isMidiInScale (m, rootKey, scale);

        g.setColour (isBlack ? juce::Colour (0xff171d29) : juce::Colour (0xff232c3d));
        g.fillRect (keyRect);
        g.setColour (juce::Colour (0xff0e131b));
        g.drawHorizontalLine (static_cast<int> (yBot), area.getX(), area.getRight());

        if (inScale)
        {
            g.setColour (pc == rootKey ? juce::Colour (0xffffb84d) : juce::Colour (0xff20d3c2));
            g.fillRect (area.getRight() - 4.0f, keyRect.getY() + 1.0f, 3.0f, std::max (2.0f, keyRect.getHeight() - 2.0f));
        }

        if (pc == 0 || laneH > 15.0f)
        {
            g.setColour (pc == 0 ? juce::Colour (0xffe8f0fc) : juce::Colour (0xff8a9bb5));
            g.setFont (juce::FontOptions (pc == 0 ? 10.5f : 9.5f, pc == 0 ? juce::Font::bold : juce::Font::plain));
            g.drawText (pitchcraft::midiToNoteName (static_cast<float> (m)),
                        keyRect.reduced (4.0f, 0.0f).withTrimmedRight (5.0f).toNearestInt(),
                        juce::Justification::centredRight);
        }
    }

    g.setColour (juce::Colour (0xff2b3648));
    g.drawLine (area.getRight(), area.getY(), area.getRight(), area.getBottom(), 1.0f);
}

void PitchGridComponent::drawGridBackground (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());

    const int rootKey = static_cast<int> (processor.getAPVTS().getRawParameterValue ("rootKey")->load (std::memory_order_relaxed));
    const auto scale = static_cast<pitchcraft::ScaleType> (static_cast<int> (processor.getAPVTS().getRawParameterValue ("scale")->load (std::memory_order_relaxed)));

    const int minM = static_cast<int> (std::floor (viewBottomMidi));
    const int maxM = static_cast<int> (std::ceil (viewBottomMidi + viewMidiSpan));

    // Horizontal pitch lanes (scale-aware shading)
    for (int m = minM; m <= maxM; ++m)
    {
        const float yTop = midiToY (static_cast<float> (m) + 0.5f);
        const float yBot = midiToY (static_cast<float> (m) - 0.5f);
        const int pc = ((m % 12) + 12) % 12;
        const bool inScale = pitchcraft::isMidiInScale (m, rootKey, scale);

        juce::Colour rowCol = inScale ? juce::Colour (0xff121925) : juce::Colour (0xff0b0f17);
        if (pc == rootKey)
            rowCol = juce::Colour (0xff172131);

        g.setColour (rowCol);
        g.fillRect (area.getX(), yTop, area.getWidth(), yBot - yTop);

        g.setColour (pc == 0 ? juce::Colour (0xff2a364c) : juce::Colour (0xff192130));
        g.drawHorizontalLine (static_cast<int> (yBot), area.getX(), area.getRight());
    }

    // Vertical metered bar / beat / subdivision lines
    const float bpm = processor.getAPVTS().getRawParameterValue ("bpm")->load (std::memory_order_relaxed);
    const int tsIdx = static_cast<int> (processor.getAPVTS().getRawParameterValue ("timeSigNum")->load (std::memory_order_relaxed));
    static constexpr int beatsPerBarArr[] = { 4, 3, 6, 5 };
    const int beatsPerBar = beatsPerBarArr[juce::jlimit (0, 3, tsIdx)];

    const double beatSec = 60.0 / std::max (40.0, static_cast<double> (bpm));
    const double barSec = beatSec * static_cast<double> (beatsPerBar);
    const double stepSec = getGridStepSeconds();

    const int firstBar = std::max (0, static_cast<int> (std::floor (viewStartSec / barSec)));
    const int lastBar = static_cast<int> (std::ceil (getViewEndSeconds() / barSec)) + 1;
    const float pxPerBeat = static_cast<float> (beatSec / viewDurationSec) * area.getWidth();

    for (int b = firstBar; b <= lastBar; ++b)
    {
        const double tBar = static_cast<double> (b) * barSec;
        const float bx = timeToX (tBar);
        if (bx >= area.getX() && bx <= area.getRight())
        {
            g.setColour (juce::Colour (0xff2b384e));
            g.drawLine (bx, area.getY(), bx, area.getBottom(), 1.2f);
        }

        if (pxPerBeat > 14.0f)
        {
            for (int bt = 1; bt < beatsPerBar; ++bt)
            {
                const float x = timeToX (tBar + static_cast<double> (bt) * beatSec);
                if (x >= area.getX() && x <= area.getRight())
                {
                    g.setColour (juce::Colour (0xff1c2536));
                    g.drawLine (x, area.getY(), x, area.getBottom(), 1.0f);
                }
            }
        }
    }

    // Subdivision grid ticks
    if (stepSec > 0.0 && (stepSec / viewDurationSec) * area.getWidth() > 10.0)
    {
        const int firstStep = std::max (0, static_cast<int> (std::floor (viewStartSec / stepSec)));
        const int lastStep = static_cast<int> (std::ceil (getViewEndSeconds() / stepSec)) + 1;
        g.setColour (juce::Colour (0xff151d2b));
        for (int s = firstStep; s <= lastStep; ++s)
        {
            const float sx = timeToX (static_cast<double> (s) * stepSec);
            if (sx >= area.getX() && sx <= area.getRight())
                g.drawVerticalLine (static_cast<int> (sx), area.getY(), area.getBottom());
        }
    }
}

void PitchGridComponent::drawNoteBlobs (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto& notes = processor.getProject().notes;
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    const float laneH = area.getHeight() / std::max (1.0f, viewMidiSpan);
    const float globalDriftScale = processor.getAPVTS().getRawParameterValue ("globalDrift")->load (std::memory_order_relaxed) * 0.01f;
    const float globalVibScale = processor.getAPVTS().getRawParameterValue ("globalVibrato")->load (std::memory_order_relaxed) * 0.01f;
    const float globalPitch = processor.getAPVTS().getRawParameterValue ("globalPitch")->load (std::memory_order_relaxed);
    const float globalFormant = processor.getAPVTS().getRawParameterValue ("globalFormant")->load (std::memory_order_relaxed);

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        const double startSec = static_cast<double> (n.editStartSample) / sr;
        const double endSec   = static_cast<double> (n.editEndSample) / sr;
        if (endSec < viewStartSec || startSec > getViewEndSeconds())
            continue;

        auto bounds = getNoteBounds (n);
        bounds.setY (bounds.getY() - globalPitch * laneH);

        const float effFormant = n.formantShiftSt + globalFormant;
        const juce::Colour baseCol = getColourForFormant (effFormant, n.selected);

        // 1) Ghost outline at original pitch if moved
        if (std::abs (n.pitchOffsetSt + globalPitch) > 0.05f)
        {
            const float origY = midiToY (n.detectedMidi);
            const juce::Rectangle<float> ghost (bounds.getX(), origY - bounds.getHeight() * 0.4f,
                                                bounds.getWidth(), bounds.getHeight() * 0.8f);
            g.setColour (juce::Colour (0x249ab0cc));
            g.fillRoundedRectangle (ghost, 5.0f);
            g.setColour (juce::Colour (0x459ab0cc));
            g.drawRoundedRectangle (ghost, 5.0f, 1.0f);
        }

        // 2) Blob capsule background
        const float corner = std::min (8.0f, bounds.getHeight() * 0.45f);
        g.setColour (baseCol.withAlpha (n.selected ? 0.36f : 0.22f));
        g.fillRoundedRectangle (bounds, corner);

        // 3) Inner RMS energy envelope silhouette
        if (n.visualRmsCurve.size() >= 2 && bounds.getWidth() > 8.0f)
        {
            juce::Path envPath;
            const int pts = static_cast<int> (n.visualRmsCurve.size());
            const float cy = bounds.getCentreY();
            const float maxHalf = bounds.getHeight() * 0.46f;

            envPath.startNewSubPath (bounds.getX(), cy);
            for (int p = 0; p < pts; ++p)
            {
                const float px = bounds.getX() + (static_cast<float> (p) / static_cast<float> (pts - 1)) * bounds.getWidth();
                const float py = cy - n.visualRmsCurve[static_cast<size_t> (p)] * maxHalf;
                envPath.lineTo (px, py);
            }
            for (int p = pts - 1; p >= 0; --p)
            {
                const float px = bounds.getX() + (static_cast<float> (p) / static_cast<float> (pts - 1)) * bounds.getWidth();
                const float py = cy + n.visualRmsCurve[static_cast<size_t> (p)] * maxHalf;
                envPath.lineTo (px, py);
            }
            envPath.closeSubPath();
            g.setColour (baseCol.withAlpha (n.selected ? 0.42f : 0.28f));
            g.fillPath (envPath);
        }

        // 4) Blob border
        g.setColour (n.selected ? juce::Colour (0xffffffff) : baseCol.withAlpha (0.85f));
        g.drawRoundedRectangle (bounds, corner, n.selected ? 1.8f : 1.1f);

        // 5) Center line & Live Pitch (Drift + Vibrato) curve inside the blob
        const float effDrift = juce::jlimit (0.0f, 1.0f, n.pitchDriftScale * globalDriftScale);
        const float effVib   = juce::jlimit (0.0f, 2.0f, n.vibratoScale * globalVibScale);
        if (n.visualDriftCurve.size() >= 2 && n.visualVibCurve.size() == n.visualDriftCurve.size() && bounds.getWidth() > 5.0f)
        {
            juce::Path pitchPath;
            const int pts = static_cast<int> (n.visualDriftCurve.size());
            const float centerMidi = n.getTargetCenterMidi() + globalPitch;
            for (int p = 0; p < pts; ++p)
            {
                const float px = bounds.getX() + (static_cast<float> (p) / static_cast<float> (pts - 1)) * bounds.getWidth();
                const float mVal = centerMidi
                                 + n.visualDriftCurve[static_cast<size_t> (p)] * effDrift
                                 + n.visualVibCurve[static_cast<size_t> (p)] * effVib;
                const float py = midiToY (mVal);
                if (p == 0)
                    pitchPath.startNewSubPath (px, py);
                else
                    pitchPath.lineTo (px, py);
            }
            g.setColour (n.selected ? juce::Colour (0xfffff3b0) : juce::Colour (0xffe8fbff));
            g.strokePath (pitchPath, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 6) Note name badge when wide enough
        if (bounds.getWidth() > 36.0f && bounds.getHeight() > 13.0f)
        {
            g.setColour (juce::Colour (0xfff4f8ff));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText (pitchcraft::midiToNoteName (n.getTargetCenterMidi() + globalPitch),
                        bounds.reduced (5.0f, 0.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);
        }
    }
}

void PitchGridComponent::drawLivePitchOverlay (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto trail = processor.getLiveTrailSnapshot();
    if (trail.size() < 2)
        return;

    juce::Path rawPath, corPath;
    bool rawOpen = false, corOpen = false;
    const int n = static_cast<int> (trail.size());

    for (int i = 0; i < n; ++i)
    {
        const float x = area.getX() + (static_cast<float> (i) / static_cast<float> (n - 1)) * area.getWidth();
        const auto& pt = trail[static_cast<size_t> (i)];
        if (pt.voiced && pt.detectedMidi > 10.0f)
        {
            const float yRaw = midiToY (pt.detectedMidi);
            const float yCor = midiToY (pt.correctedMidi);
            if (! rawOpen) { rawPath.startNewSubPath (x, yRaw); rawOpen = true; }
            else           { rawPath.lineTo (x, yRaw); }

            if (! corOpen) { corPath.startNewSubPath (x, yCor); corOpen = true; }
            else           { corPath.lineTo (x, yCor); }
        }
        else
        {
            rawOpen = false;
            corOpen = false;
        }
    }

    g.setColour (juce::Colour (0x77ff6b6b));
    g.strokePath (rawPath, juce::PathStrokeType (1.6f));
    g.setColour (juce::Colour (0xff20e8d5));
    g.strokePath (corPath, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void PitchGridComponent::drawPlayhead (juce::Graphics& g, juce::Rectangle<float> gridArea)
{
    if (! processor.hasLoadedAudio())
        return;
    const float px = sampleToX (processor.getPlayheadSample());
    if (px >= gridArea.getX() && px <= gridArea.getRight())
    {
        g.setColour (juce::Colour (0xffffb84d));
        g.drawLine (px, gridArea.getY(), px, gridArea.getBottom(), 1.8f);
    }
}

void PitchGridComponent::drawGuideOverlay (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (0xcc070a10));
    g.fillRect (area);

    const auto card = area.reduced (28.0f, 18.0f).withSizeKeepingCentre (
        std::min (860.0f, area.getWidth() - 40.0f),
        std::min (430.0f, area.getHeight() - 28.0f));

    g.setColour (juce::Colour (0xff121926));
    g.fillRoundedRectangle (card, 12.0f);
    g.setColour (juce::Colour (0xff20d3c2));
    g.drawRoundedRectangle (card, 12.0f, 1.5f);

    auto inner = card.reduced (22.0f, 16.0f);
    g.setColour (juce::Colour (0xfff2f7ff));
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText ("PITCHCRAFT QUICK GUIDE  (Click anywhere to close)",
                inner.removeFromTop (28.0f).toNearestInt(), juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xff243247));
    g.drawHorizontalLine (static_cast<int> (inner.getY() + 2.0f), inner.getX(), inner.getRight());
    inner.removeFromTop (10.0f);

    const float colW = (inner.getWidth() - 20.0f) * 0.5f;
    auto leftCol  = inner.removeFromLeft (colW);
    inner.removeFromLeft (20.0f);
    auto rightCol = inner;

    auto drawSection = [&] (juce::Rectangle<float>& col, const juce::String& heading, const juce::String& body)
    {
        g.setColour (juce::Colour (0xff20d3c2));
        g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.drawText (heading, col.removeFromTop (20.0f).toNearestInt(), juce::Justification::centredLeft);

        g.setColour (juce::Colour (0xffc9d5e6));
        g.setFont (juce::FontOptions (11.5f));
        const int lines = 5;
        auto textBox = col.removeFromTop (74.0f);
        g.drawFittedText (body, textBox.toNearestInt(), juce::Justification::topLeft, lines);
        col.removeFromTop (6.0f);
    };

    drawSection (leftCol, "1. WHY ISN'T LOADED AUDIO PLAYING IN LOGIC PRO?",
                 "Logic Pro pauses AU effect plugins on silent/idle audio tracks.\n"
                 "- Enable Track Input Monitoring (I) in Logic, OR press Logic Spacebar (Play).\n"
                 "- Turn DAW SYNC ON to follow Logic's timeline, or OFF for independent looping.\n"
                 "- Use >1st to jump straight to the first vocal note (skips leading silence).");

    drawSection (leftCol, "2. HYBRID MODES: GRID / LIVE / TRANSFER",
                 "- GRID: Melodyne-style pitch/timing/vibrato/formant editor for loaded files.\n"
                 "- LIVE: Real-time Auto-Tune on live input (uses Key, Scale, Retune, Formant).\n"
                 "- TRANSFER: Click TRANSFER, play your DAW track, click STOP REC to analyze.\n"
                 "- EXPORT: Bounce your edited GRID track directly to 24-bit WAV.");

    drawSection (leftCol, "3. MACROS: SCALE, DRIFT & VIBRATO",
                 "- AUTO KEY: Analyzes notes and picks the best matching Key & Scale.\n"
                 "- SNAP SCALE: Snaps selected notes (or all notes) into the chosen scale.\n"
                 "- TIGHTEN DRIFT: Evens out slow pitch sag while keeping natural vibrato!\n"
                 "- NO VIBRATO / QUANTIZE: Flattens vibrato (0%) or aligns note starts to grid.");

    drawSection (rightCol, "4. EDIT TOOLS (KEYS 1 - 5)",
                 "- 1 PITCH: Drag vertically to shift pitch (hold Shift for fine cents).\n"
                 "- 2 TIMING: Drag body to move note, or drag left/right edges to stretch.\n"
                 "- 3 VIBRATO: Drag vertically for vibrato (0%-200%), Shift+Drag for Pitch Drift.\n"
                 "- 4 FORMANT: Lower = Darker (blue), Higher = Shrill (magenta).\n"
                 "- 5 SPLIT / MERGE: Click inside a blob to split; select adjacent & MERGE.");

    drawSection (rightCol, "5. MOUSE & KEYBOARD SHORTCUTS",
                 "- Double-Click Note: Snap to scale (Pitch), 0% (Vibrato), or reset (Formant).\n"
                 "- Click Empty Ruler / Minimap: Seek playhead or pan across the track.\n"
                 "- Wheel: Scroll time | Shift+Wheel: Scroll pitch | Cmd+Wheel: Zoom.\n"
                 "- Space: Play/Pause | Cmd+A: Select All | Cmd+Z / Cmd+Shift+Z: Undo/Redo.");

    drawSection (rightCol, "6. STANDALONE APP TIP",
                 "PitchCraft Standalone runs CoreAudio continuously without a DAW.\n"
                 "Use SAMPLE or drag-and-drop any WAV/AIFF/MP3/FLAC file to edit & audition.");
}

void PitchGridComponent::resized() {}

void PitchGridComponent::mouseMove (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    if (getRulerRect().contains (pos) || getMinimapRect().contains (pos))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        return;
    }

    if (! getGridRect().contains (pos))
    {
        setMouseCursor (juce::MouseCursor::NormalCursor);
        return;
    }

    int edge = 0;
    const int hit = hitTestNote (pos, edge);
    if (hit >= 0)
    {
        const auto& n = processor.getProject().notes[static_cast<size_t> (hit)];
        if (onHoverInfoChanged)
        {
            juce::String info = pitchcraft::midiToNoteName (n.getTargetCenterMidi(), true)
                              + "  |  Drift: " + juce::String (static_cast<int> (std::round (n.pitchDriftScale * 100.0f))) + "%"
                              + "  |  Vib: " + juce::String (static_cast<int> (std::round (n.vibratoScale * 100.0f))) + "%"
                              + "  |  Formant: " + juce::String (n.formantShiftSt, 1) + " st";
            onHoverInfoChanged (info);
        }

        if (activeTool == EditTool::Split)
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
        else if ((activeTool == EditTool::Pitch || activeTool == EditTool::Timing) && edge != 0)
            setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        else if (activeTool == EditTool::Timing)
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        else
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }
    else
    {
        setMouseCursor (juce::MouseCursor::NormalCursor);
        if (onHoverInfoChanged)
            onHoverInfoChanged ({});
    }
}

void PitchGridComponent::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (showGuide)
    {
        showGuide = false;
        if (onGuideClosed) onGuideClosed();
        repaint();
        return;
    }
    const auto pos = e.position;
    dragStartPos = pos;
    dragCurrentPos = pos;
    dragPushedUndo = false;
    dragBackups.clear();

    // 1) Minimap click/drag pans viewport
    if (getMinimapRect().contains (pos))
    {
        dragKind = DragKind::MinimapPan;
        const auto mm = getMinimapRect();
        const double total = getTotalDurationSeconds();
        const double centerSec = ((pos.x - mm.getX()) / mm.getWidth()) * total;
        viewStartSec = centerSec - viewDurationSec * 0.5;
        clampViewBounds();
        repaint();
        return;
    }

    // 2) Ruler click/drag seeks playhead
    if (getRulerRect().contains (pos))
    {
        dragKind = DragKind::ScrubRuler;
        const int64_t samp = std::max<int64_t> (0, xToSample (pos.x));
        processor.seekToSample (samp);
        repaint();
        return;
    }

    if (! getGridRect().contains (pos))
        return;

    // 3) Hit test notes
    int edge = 0;
    const int hit = hitTestNote (pos, edge);
    auto& proj = processor.getProject();

    if (hit < 0)
    {
        if (! e.mods.isCommandDown() && ! e.mods.isShiftDown())
        {
            for (auto& n : proj.notes)
                n.selected = false;
            if (onSelectionChanged) onSelectionChanged();
        }
        dragKind = DragKind::Marquee;
        repaint();
        return;
    }

    // Split tool: immediate split at click sample
    if (activeTool == EditTool::Split)
    {
        const int64_t splitSamp = xToSample (pos.x);
        if (proj.splitNoteAtSample (hit, splitSamp))
        {
            processor.commitProjectChanges();
            if (onProjectEdited) onProjectEdited();
            repaint();
        }
        return;
    }

    // Selection management
    auto& hitNote = proj.notes[static_cast<size_t> (hit)];
    if (e.mods.isCommandDown())
    {
        hitNote.selected = ! hitNote.selected;
    }
    else if (! hitNote.selected)
    {
        for (auto& n : proj.notes)
            n.selected = false;
        hitNote.selected = true;
    }

    if (onSelectionChanged)
        onSelectionChanged();

    // Audition clicked note if transport is stopped
    if (! processor.isPlaying())
        processor.triggerAuditionSlice (hitNote.editStartSample, hitNote.editEndSample);

    dragPrimaryNoteIdx = hit;
    for (int i = 0; i < static_cast<int> (proj.notes.size()); ++i)
    {
        const auto& n = proj.notes[static_cast<size_t> (i)];
        if (n.selected)
        {
            dragBackups.push_back ({ i, n.pitchOffsetSt, n.pitchDriftScale, n.vibratoScale, n.formantShiftSt,
                                     n.editStartSample, n.editEndSample });
        }
    }

    if (edge == -1 && (activeTool == EditTool::Pitch || activeTool == EditTool::Timing))
        dragKind = DragKind::NoteTimingLeft;
    else if (edge == 1 && (activeTool == EditTool::Pitch || activeTool == EditTool::Timing))
        dragKind = DragKind::NoteTimingRight;
    else if (activeTool == EditTool::Timing || (activeTool == EditTool::Pitch && e.mods.isAltDown()))
        dragKind = DragKind::NoteTimingMove;
    else if (activeTool == EditTool::Vibrato && e.mods.isShiftDown())
        dragKind = DragKind::NoteDrift;
    else if (activeTool == EditTool::Vibrato)
        dragKind = DragKind::NoteVibrato;
    else if (activeTool == EditTool::Formant)
        dragKind = DragKind::NoteFormant;
    else
        dragKind = DragKind::NotePitch;

    repaint();
}

void PitchGridComponent::mouseDrag (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    dragCurrentPos = pos;

    if (dragKind == DragKind::MinimapPan)
    {
        const auto mm = getMinimapRect();
        const double total = getTotalDurationSeconds();
        const double centerSec = ((pos.x - mm.getX()) / mm.getWidth()) * total;
        viewStartSec = centerSec - viewDurationSec * 0.5;
        clampViewBounds();
        repaint();
        return;
    }

    if (dragKind == DragKind::ScrubRuler)
    {
        processor.seekToSample (std::max<int64_t> (0, xToSample (pos.x)));
        repaint();
        return;
    }

    if (dragKind == DragKind::Marquee)
    {
        repaint();
        return;
    }

    if (dragBackups.empty())
        return;

    if (! dragPushedUndo && pos.getDistanceFrom (dragStartPos) > 2.5f)
    {
        processor.getProject().pushUndoState();
        dragPushedUndo = true;
    }

    auto& proj = processor.getProject();
    const float dy = dragStartPos.y - pos.y; // up is positive
    const float pxPerSemitone = getGridRect().getHeight() / std::max (1.0f, viewMidiSpan);
    const int64_t dxSamples = xToSample (pos.x) - xToSample (dragStartPos.x);
    const double sr = std::max (1.0, processor.getLoadedSampleRate());
    const int64_t minDurSamples = static_cast<int64_t> (0.03 * sr);

    const int rootKey = static_cast<int> (processor.getAPVTS().getRawParameterValue ("rootKey")->load (std::memory_order_relaxed));
    const auto scale = static_cast<pitchcraft::ScaleType> (static_cast<int> (processor.getAPVTS().getRawParameterValue ("scale")->load (std::memory_order_relaxed)));

    if (dragKind == DragKind::NotePitch)
    {
        const float deltaSt = dy / std::max (4.0f, pxPerSemitone);
        const bool freeFine = e.mods.isShiftDown();
        for (const auto& b : dragBackups)
        {
            auto& n = proj.notes[static_cast<size_t> (b.index)];
            const float rawTarget = n.detectedMidi + b.pitchOffsetSt + deltaSt;
            if (freeFine)
            {
                n.pitchOffsetSt = juce::jlimit (-24.0f, 24.0f, b.pitchOffsetSt + deltaSt);
            }
            else if (scale != pitchcraft::ScaleType::Chromatic)
            {
                const int snapped = pitchcraft::snapMidiToScale (rawTarget, rootKey, scale);
                n.pitchOffsetSt = juce::jlimit (-24.0f, 24.0f, static_cast<float> (snapped) - n.detectedMidi);
            }
            else
            {
                const float snapped = std::round (rawTarget);
                n.pitchOffsetSt = juce::jlimit (-24.0f, 24.0f, snapped - n.detectedMidi);
            }
        }
    }
    else if (dragKind == DragKind::NoteDrift)
    {
        const float deltaDrift = dy / 90.0f;
        for (const auto& b : dragBackups)
            proj.notes[static_cast<size_t> (b.index)].pitchDriftScale = juce::jlimit (0.0f, 1.0f, b.pitchDriftScale + deltaDrift);
    }
    else if (dragKind == DragKind::NoteVibrato)
    {
        const float deltaVib = dy / 90.0f; // 90px drag = 100% change
        for (const auto& b : dragBackups)
            proj.notes[static_cast<size_t> (b.index)].vibratoScale = juce::jlimit (0.0f, 2.0f, b.vibratoScale + deltaVib);
    }
    else if (dragKind == DragKind::NoteFormant)
    {
        const float deltaFmt = dy / 8.0f; // 8px per semitone
        for (const auto& b : dragBackups)
            proj.notes[static_cast<size_t> (b.index)].formantShiftSt = juce::jlimit (-12.0f, 12.0f, b.formantShiftSt + deltaFmt);
    }
    else if (dragKind == DragKind::NoteTimingMove)
    {
        const bool freeFine = e.mods.isShiftDown();
        for (const auto& b : dragBackups)
        {
            auto& n = proj.notes[static_cast<size_t> (b.index)];
            const int64_t dur = b.editEndSample - b.editStartSample;
            int64_t newStart = b.editStartSample + dxSamples;
            if (! freeFine)
                newStart = snapSampleToGrid (newStart);
            const int64_t minStart = (b.index > 0) ? proj.notes[static_cast<size_t> (b.index - 1)].editEndSample : 0;
            int64_t maxEnd = (b.index + 1 < static_cast<int> (proj.notes.size()))
                                 ? proj.notes[static_cast<size_t> (b.index + 1)].editStartSample
                                 : std::max<int64_t> (proj.totalSamples, b.editEndSample + static_cast<int64_t> (sr * 2.0));
            if (maxEnd < minStart + dur) maxEnd = minStart + dur;
            newStart = juce::jlimit (minStart, std::max (minStart, maxEnd - dur), newStart);
            n.editStartSample = newStart;
            n.editEndSample = newStart + dur;
        }
    }
    else if (dragKind == DragKind::NoteTimingLeft)
    {
        const bool freeFine = e.mods.isShiftDown();
        for (const auto& b : dragBackups)
        {
            auto& n = proj.notes[static_cast<size_t> (b.index)];
            int64_t newStart = b.editStartSample + dxSamples;
            if (! freeFine)
                newStart = snapSampleToGrid (newStart);
            const int64_t minStart = (b.index > 0) ? proj.notes[static_cast<size_t> (b.index - 1)].editEndSample : 0;
            n.editStartSample = juce::jlimit (minStart, b.editEndSample - minDurSamples, newStart);
        }
    }
    else if (dragKind == DragKind::NoteTimingRight)
    {
        const bool freeFine = e.mods.isShiftDown();
        for (const auto& b : dragBackups)
        {
            auto& n = proj.notes[static_cast<size_t> (b.index)];
            int64_t newEnd = b.editEndSample + dxSamples;
            if (! freeFine)
                newEnd = snapSampleToGrid (newEnd);
            const int64_t maxEnd = (b.index + 1 < static_cast<int> (proj.notes.size()))
                                       ? proj.notes[static_cast<size_t> (b.index + 1)].editStartSample
                                       : std::max<int64_t> (proj.totalSamples, b.editEndSample + static_cast<int64_t> (sr * 4.0));
            n.editEndSample = juce::jlimit (b.editStartSample + minDurSamples, std::max (b.editStartSample + minDurSamples, maxEnd), newEnd);
        }
    }

    proj.bumpRevision();
    processor.commitProjectChanges();
    if (onProjectEdited) onProjectEdited();
    repaint();
}

void PitchGridComponent::mouseUp (const juce::MouseEvent&)
{
    if (dragKind == DragKind::Marquee)
    {
        const auto box = juce::Rectangle<float>::leftTopRightBottom (
            std::min (dragStartPos.x, dragCurrentPos.x),
            std::min (dragStartPos.y, dragCurrentPos.y),
            std::max (dragStartPos.x, dragCurrentPos.x),
            std::max (dragStartPos.y, dragCurrentPos.y));

        if (box.getWidth() > 4.0f || box.getHeight() > 4.0f)
        {
            for (auto& n : processor.getProject().notes)
            {
                if (getNoteBounds (n).intersects (box))
                    n.selected = true;
            }
            if (onSelectionChanged) onSelectionChanged();
        }
    }

    dragKind = DragKind::None;
    dragBackups.clear();
    repaint();
}

void PitchGridComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    int edge = 0;
    const int hit = hitTestNote (e.position, edge);
    if (hit < 0) return;

    auto& proj = processor.getProject();
    proj.pushUndoState();
    auto& n = proj.notes[static_cast<size_t> (hit)];

    if (activeTool == EditTool::Vibrato)
        n.vibratoScale = 0.0f;
    else if (activeTool == EditTool::Formant)
        n.formantShiftSt = 0.0f;
    else if (activeTool == EditTool::Timing)
    {
        n.editStartSample = n.origStartSample;
        n.editEndSample = n.origEndSample;
    }
    else
    {
        const int rootKey = static_cast<int> (processor.getAPVTS().getRawParameterValue ("rootKey")->load (std::memory_order_relaxed));
        const auto scale = static_cast<pitchcraft::ScaleType> (static_cast<int> (processor.getAPVTS().getRawParameterValue ("scale")->load (std::memory_order_relaxed)));
        const int target = pitchcraft::snapMidiToScale (n.getTargetCenterMidi(), rootKey, scale);
        n.pitchOffsetSt = static_cast<float> (target) - n.detectedMidi;
    }

    proj.bumpRevision();
    processor.commitProjectChanges();
    if (onProjectEdited) onProjectEdited();
    repaint();
}

void PitchGridComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto grid = getGridRect();
    const float anchor = juce::jlimit (0.0f, 1.0f, (e.position.x - grid.getX()) / std::max (1.0f, grid.getWidth()));

    if (e.mods.isCommandDown())
    {
        const float factor = (wheel.deltaY > 0.0f) ? 0.85f : 1.18f;
        zoomHorizontal (factor, anchor);
    }
    else if (e.mods.isAltDown())
    {
        const float factor = (wheel.deltaY > 0.0f) ? 0.88f : 1.14f;
        zoomVertical (factor);
    }
    else if (e.mods.isShiftDown() || std::abs (wheel.deltaY) > std::abs (wheel.deltaX))
    {
        if (std::abs (wheel.deltaX) > 0.001f)
            viewStartSec -= static_cast<double> (wheel.deltaX) * viewDurationSec * 0.35;

        if (e.mods.isShiftDown())
            viewBottomMidi += wheel.deltaY * 6.0f;
        else
            viewStartSec -= static_cast<double> (wheel.deltaY) * viewDurationSec * 0.35;

        clampViewBounds();
        repaint();
    }
    else
    {
        viewStartSec -= static_cast<double> (wheel.deltaX) * viewDurationSec * 0.35;
        clampViewBounds();
        repaint();
    }
}

bool PitchGridComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac" || ext == ".mp3" || ext == ".m4a")
            return true;
    }
    return false;
}

void PitchGridComponent::fileDragEnter (const juce::StringArray&, int, int)
{
    dragOverFile = true;
    repaint();
}

void PitchGridComponent::fileDragExit (const juce::StringArray&)
{
    dragOverFile = false;
    repaint();
}

void PitchGridComponent::filesDropped (const juce::StringArray& files, int, int)
{
    dragOverFile = false;
    for (const auto& f : files)
    {
        juce::File file (f);
        if (file.existsAsFile() && processor.loadAudioFile (file))
            break;
    }
    repaint();
}

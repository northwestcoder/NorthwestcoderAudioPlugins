#pragma once

#include <functional>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "MusicalScale.h"
#include "NoteModel.h"

class PitchCraftAudioProcessor;

class PitchGridComponent final : public juce::Component,
                                 public juce::FileDragAndDropTarget
{
public:
    enum class EditTool
    {
        Pitch = 0,
        Timing,
        Vibrato,
        Formant,
        Split
    };

    explicit PitchGridComponent (PitchCraftAudioProcessor& proc);
    ~PitchGridComponent() override = default;

    void setActiveTool (EditTool t);
    EditTool getActiveTool() const noexcept { return activeTool; }

    void setFollowPlayhead (bool follow) noexcept { followPlayhead = follow; }
    bool isFollowingPlayhead() const noexcept { return followPlayhead; }

    void zoomHorizontal (float factor, float anchorNormX = 0.5f);
    void zoomVertical (float factor);
    void fitNotesVertically();
    void resetView();

    void setStatusWarning (const juce::String& msg);
    void setShowGuide (bool show);
    bool isShowingGuide() const noexcept { return showGuide; }
    std::function<void()> onGuideClosed;

    std::function<void()> onSelectionChanged;
    std::function<void()> onProjectEdited;
    std::function<void (const juce::String&)> onHoverInfoChanged;

    // Component
    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;

private:
    static constexpr float kMinimapHeight = 34.0f;
    static constexpr float kRulerHeight   = 26.0f;
    static constexpr float kPianoWidth    = 58.0f;
    static constexpr float kMinMidi       = 28.0f; // E1
    static constexpr float kMaxMidi       = 92.0f; // G#6

    enum class DragKind
    {
        None = 0,
        Marquee,
        ScrubRuler,
        MinimapPan,
        NotePitch,
        NoteTimingMove,
        NoteTimingLeft,
        NoteTimingRight,
        NoteDrift,
        NoteVibrato,
        NoteFormant
    };

    struct DragBackupNote
    {
        int index = -1;
        float pitchOffsetSt = 0.0f;
        float pitchDriftScale = 1.0f;
        float vibratoScale = 1.0f;
        float formantShiftSt = 0.0f;
        int64_t editStartSample = 0;
        int64_t editEndSample = 0;
    };

    juce::Rectangle<float> getMinimapRect() const noexcept;
    juce::Rectangle<float> getRulerRect() const noexcept;
    juce::Rectangle<float> getPianoRect() const noexcept;
    juce::Rectangle<float> getGridRect() const noexcept;

    double getTotalDurationSeconds() const noexcept;
    double getViewEndSeconds() const noexcept;
    void clampViewBounds();

    float timeToX (double sec) const noexcept;
    double xToTime (float x) const noexcept;
    float sampleToX (int64_t sample) const noexcept;
    int64_t xToSample (float x) const noexcept;
    float midiToY (float midi) const noexcept;
    float yToMidi (float y) const noexcept;

    juce::Rectangle<float> getNoteBounds (const pitchcraft::NoteBlob& n) const noexcept;
    int hitTestNote (juce::Point<float> pos, int& outEdgeHit) const noexcept; // edge: -1 left, 0 body, +1 right
    double getGridStepSeconds() const noexcept;
    int64_t snapSampleToGrid (int64_t rawSample) const noexcept;
    juce::Colour getColourForFormant (float formantSt, bool selected) const noexcept;

    void drawMinimap (juce::Graphics& g, juce::Rectangle<float> area);
    void drawRuler (juce::Graphics& g, juce::Rectangle<float> area);
    void drawPiano (juce::Graphics& g, juce::Rectangle<float> area);
    void drawGridBackground (juce::Graphics& g, juce::Rectangle<float> area);
    void drawNoteBlobs (juce::Graphics& g, juce::Rectangle<float> area);
    void drawLivePitchOverlay (juce::Graphics& g, juce::Rectangle<float> area);
    void drawPlayhead (juce::Graphics& g, juce::Rectangle<float> gridArea);
    void drawGuideOverlay (juce::Graphics& g, juce::Rectangle<float> area);

    PitchCraftAudioProcessor& processor;
    EditTool activeTool = EditTool::Pitch;
    bool followPlayhead = true;
    bool dragOverFile = false;
    bool showGuide = false;
    juce::String statusWarning;

    // View window
    double viewStartSec = 0.0;
    double viewDurationSec = 16.0;
    float viewBottomMidi = 40.0f; // E2
    float viewMidiSpan   = 30.0f; // 2.5 octaves visible at once

    // Drag state
    DragKind dragKind = DragKind::None;
    juce::Point<float> dragStartPos;
    juce::Point<float> dragCurrentPos;
    int dragPrimaryNoteIdx = -1;
    std::vector<DragBackupNote> dragBackups;
    bool dragPushedUndo = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchGridComponent)
};

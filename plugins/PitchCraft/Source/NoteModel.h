#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <juce_core/juce_core.h>
#include "MusicalScale.h"

namespace pitchcraft
{

struct PitchFrame
{
    double sampleCenter = 0.0;
    float midiPitch = 0.0f;
    float slowMidi = 0.0f; // Slow intonation trend (< ~3 Hz) separated from vibrato
    float clarity = 0.0f;
    float rms = 0.0f;
    bool voiced = false;
};

struct NoteBlob
{
    int id = 0;
    int64_t origStartSample = 0;
    int64_t origEndSample = 0;
    int64_t editStartSample = 0;
    int64_t editEndSample = 0;

    float detectedMidi = 60.0f;     // Weighted median pitch of original note
    float pitchOffsetSt = 0.0f;     // Semitones added to detectedMidi
    float pitchDriftScale = 1.0f;   // 0.0 = flat intonation center, 1.0 = original slow pitch drift
    float vibratoScale = 1.0f;      // 0.0 = flat (no vibrato), 1.0 = original, 2.0 = double
    float formantShiftSt = 0.0f;    // -12 (darker) to +12 (shrill)
    float peakRms = 0.1f;

    int startFrame = 0;             // Inclusive index into frames
    int endFrame = 0;               // Exclusive index into frames

    // Normalized per-bin contours inside note for crisp visualization (32 points)
    std::vector<float> visualDriftCurve; // slowMidi - detectedMidi (semitones)
    std::vector<float> visualVibCurve;   // midiPitch - slowMidi (semitones)
    std::vector<float> visualRmsCurve;   // 0..1 normalized energy

    bool selected = false;

    float getTargetCenterMidi() const noexcept { return detectedMidi + pitchOffsetSt; }
    int64_t getOrigDuration() const noexcept { return std::max<int64_t> (1, origEndSample - origStartSample); }
    int64_t getEditDuration() const noexcept { return std::max<int64_t> (1, editEndSample - editStartSample); }
};

struct TimeMapSegment
{
    int64_t editStart = 0;
    int64_t editEnd = 0;
    int64_t origStart = 0;
    int64_t origEnd = 0;
    int noteIndex = -1; // -1 for unvoiced gap
};

/** Immutable snapshot shared safely from UI/controller to the audio engine. */
struct EngineSnapshot
{
    double sampleRate = 48000.0;
    int hopSize = 256;
    int64_t totalSamples = 0;
    std::vector<PitchFrame> frames;
    std::vector<NoteBlob> notes;
    std::vector<TimeMapSegment> timeMap;
    int revision = 0;
};

/** Computes smooth slow pitch trend (`slowMidi`) across a note's frames to separate drift from vibrato. */
inline void computeSlowTrendForNote (std::vector<PitchFrame>& frames, const NoteBlob& n, double sampleRate, int hopSize)
{
    const int nFrames = static_cast<int> (frames.size());
    const int f0 = std::max (0, n.startFrame);
    const int f1 = std::min (nFrames, n.endFrame);
    if (f1 <= f0)
        return;

    const double hopSec = static_cast<double> (std::max (1, hopSize)) / std::max (8000.0, sampleRate);
    // ~140 ms half-window smooths out 4-9 Hz vibrato cleanly while preserving slow drift
    const int halfWin = juce::jlimit (6, 40, static_cast<int> (std::round (0.14 / hopSec)));

    std::vector<float> slowVals (static_cast<size_t> (f1 - f0), n.detectedMidi);
    for (int f = f0; f < f1; ++f)
    {
        if (! frames[static_cast<size_t> (f)].voiced)
        {
            slowVals[static_cast<size_t> (f - f0)] = n.detectedMidi;
            continue;
        }
        double sumW = 0.0;
        double sumP = 0.0;
        const int kMin = std::max (f0, f - halfWin);
        const int kMax = std::min (f1 - 1, f + halfWin);
        for (int k = kMin; k <= kMax; ++k)
        {
            const auto& fr = frames[static_cast<size_t> (k)];
            if (! fr.voiced)
                continue;
            const double dist = static_cast<double> (std::abs (k - f)) / static_cast<double> (halfWin + 1);
            const double w = (1.0 - dist) * static_cast<double> (fr.rms + 0.01f);
            sumW += w;
            sumP += w * static_cast<double> (fr.midiPitch);
        }
        slowVals[static_cast<size_t> (f - f0)] = (sumW > 1.0e-9)
            ? static_cast<float> (sumP / sumW)
            : frames[static_cast<size_t> (f)].midiPitch;
    }

    for (int f = f0; f < f1; ++f)
        frames[static_cast<size_t> (f)].slowMidi = slowVals[static_cast<size_t> (f - f0)];
}

class NoteProject
{
public:
    static constexpr int maxUndoLevels = 40;

    void setAnalysis (double sr, int hop, int64_t totalSamps,
                      std::vector<PitchFrame> newFrames,
                      std::vector<NoteBlob> newNotes)
    {
        sampleRate = sr;
        hopSize = hop;
        totalSamples = totalSamps;
        frames = std::move (newFrames);
        notes = std::move (newNotes);
        undoStack.clear();
        redoStack.clear();
        nextNoteId = 1;
        for (auto& n : notes)
        {
            n.id = nextNoteId++;
            computeSlowTrendForNote (frames, n, sampleRate, hopSize);
            rebuildVisualContours (n);
        }
        ++revision;
    }

    void clear()
    {
        totalSamples = 0;
        frames.clear();
        notes.clear();
        undoStack.clear();
        redoStack.clear();
        ++revision;
    }

    void pushUndoState()
    {
        undoStack.push_back (notes);
        if (static_cast<int> (undoStack.size()) > maxUndoLevels)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }

    bool undo()
    {
        if (undoStack.empty())
            return false;
        redoStack.push_back (notes);
        notes = std::move (undoStack.back());
        undoStack.pop_back();
        ++revision;
        return true;
    }

    bool redo()
    {
        if (redoStack.empty())
            return false;
        undoStack.push_back (notes);
        notes = std::move (redoStack.back());
        redoStack.pop_back();
        ++revision;
        return true;
    }

    void snapNotesToScale (int rootKey, ScaleType scale, float strength, bool selectedOnly)
    {
        if (notes.empty()) return;
        pushUndoState();
        const float amt = juce::jlimit (0.0f, 1.0f, strength);
        for (auto& n : notes)
        {
            if (selectedOnly && ! n.selected)
                continue;
            const int target = snapMidiToScale (n.detectedMidi + n.pitchOffsetSt, rootKey, scale);
            const float fullOffset = static_cast<float> (target) - n.detectedMidi;
            n.pitchOffsetSt = n.pitchOffsetSt + (fullOffset - n.pitchOffsetSt) * amt;
        }
        ++revision;
    }

    void tightenPitchDrift (float targetDriftScale, bool selectedOnly)
    {
        if (notes.empty()) return;
        pushUndoState();
        const float val = juce::jlimit (0.0f, 1.0f, targetDriftScale);
        for (auto& n : notes)
        {
            if (selectedOnly && ! n.selected)
                continue;
            n.pitchDriftScale = val;
        }
        ++revision;
    }

    void removeAllVibrato (bool selectedOnly)
    {
        if (notes.empty()) return;
        pushUndoState();
        for (auto& n : notes)
        {
            if (selectedOnly && ! n.selected)
                continue;
            n.vibratoScale = 0.0f;
        }
        ++revision;
    }

    void setSelectedDrift (float scale)
    {
        for (auto& n : notes)
            if (n.selected)
                n.pitchDriftScale = juce::jlimit (0.0f, 1.0f, scale);
        ++revision;
    }

    void setSelectedVibrato (float scale)
    {
        for (auto& n : notes)
            if (n.selected)
                n.vibratoScale = juce::jlimit (0.0f, 2.0f, scale);
        ++revision;
    }

    void setSelectedFormant (float semitones)
    {
        for (auto& n : notes)
            if (n.selected)
                n.formantShiftSt = juce::jlimit (-12.0f, 12.0f, semitones);
        ++revision;
    }

    void quantizeTiming (double bpm, int gridSubdiv, float strength, bool selectedOnly)
    {
        if (notes.empty() || bpm <= 1.0 || sampleRate <= 1.0)
            return;
        pushUndoState();
        const double beatSamples = (60.0 / bpm) * sampleRate;
        const double stepSamples = beatSamples * (4.0 / static_cast<double> (std::max (1, gridSubdiv)));
        const float amt = juce::jlimit (0.0f, 1.0f, strength);

        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto& n = notes[i];
            if (selectedOnly && ! n.selected)
                continue;

            const int64_t dur = n.getEditDuration();
            const double snappedStart = std::round (static_cast<double> (n.editStartSample) / stepSamples) * stepSamples;
            int64_t newStart = static_cast<int64_t> (std::llround (
                static_cast<double> (n.editStartSample) + (snappedStart - static_cast<double> (n.editStartSample)) * amt));

            const int64_t minStart = (i > 0) ? notes[i - 1].editEndSample : 0;
            int64_t maxEnd = (i + 1 < notes.size()) ? notes[i + 1].editStartSample : totalSamples;
            if (maxEnd < minStart + dur)
                maxEnd = minStart + dur;

            newStart = juce::jlimit (minStart, std::max (minStart, maxEnd - dur), newStart);
            n.editStartSample = newStart;
            n.editEndSample = newStart + dur;
        }
        ++revision;
    }

    void resetAllEdits (bool selectedOnly)
    {
        if (notes.empty()) return;
        pushUndoState();
        for (auto& n : notes)
        {
            if (selectedOnly && ! n.selected)
                continue;
            n.pitchOffsetSt = 0.0f;
            n.pitchDriftScale = 1.0f;
            n.vibratoScale = 1.0f;
            n.formantShiftSt = 0.0f;
            n.editStartSample = n.origStartSample;
            n.editEndSample = n.origEndSample;
        }
        ++revision;
    }

    bool splitNoteAtSample (int noteIndex, int64_t editSplitSample)
    {
        if (noteIndex < 0 || noteIndex >= static_cast<int> (notes.size()))
            return false;

        NoteBlob orig = notes[static_cast<size_t> (noteIndex)];
        const int64_t minLen = static_cast<int64_t> (0.04 * sampleRate);
        if (editSplitSample - orig.editStartSample < minLen || orig.editEndSample - editSplitSample < minLen)
            return false;

        pushUndoState();

        const double frac = static_cast<double> (editSplitSample - orig.editStartSample) /
                            static_cast<double> (orig.getEditDuration());
        const int64_t origSplit = orig.origStartSample + static_cast<int64_t> (std::llround (frac * static_cast<double> (orig.getOrigDuration())));

        int splitFrame = orig.startFrame;
        for (int f = orig.startFrame; f < orig.endFrame; ++f)
        {
            if (frames[static_cast<size_t> (f)].sampleCenter >= static_cast<double> (origSplit))
            {
                splitFrame = f;
                break;
            }
            splitFrame = f + 1;
        }
        splitFrame = juce::jlimit (orig.startFrame + 1, std::max (orig.startFrame + 1, orig.endFrame - 1), splitFrame);

        auto computeMedianMidi = [&] (int f0, int f1, float fallback) -> float
        {
            std::vector<float> vals;
            for (int f = f0; f < f1 && f < static_cast<int> (frames.size()); ++f)
                if (frames[static_cast<size_t> (f)].voiced)
                    vals.push_back (frames[static_cast<size_t> (f)].midiPitch);
            if (vals.empty()) return fallback;
            std::sort (vals.begin(), vals.end());
            return vals[vals.size() / 2];
        };

        NoteBlob left = orig;
        left.origEndSample = origSplit;
        left.editEndSample = editSplitSample;
        left.endFrame = splitFrame;
        left.detectedMidi = computeMedianMidi (left.startFrame, left.endFrame, orig.detectedMidi);
        left.pitchOffsetSt = (orig.detectedMidi + orig.pitchOffsetSt) - left.detectedMidi;
        computeSlowTrendForNote (frames, left, sampleRate, hopSize);
        rebuildVisualContours (left);

        NoteBlob right = orig;
        right.id = nextNoteId++;
        right.origStartSample = origSplit;
        right.editStartSample = editSplitSample;
        right.startFrame = splitFrame;
        right.detectedMidi = computeMedianMidi (right.startFrame, right.endFrame, orig.detectedMidi);
        right.pitchOffsetSt = (orig.detectedMidi + orig.pitchOffsetSt) - right.detectedMidi;
        computeSlowTrendForNote (frames, right, sampleRate, hopSize);
        rebuildVisualContours (right);

        notes[static_cast<size_t> (noteIndex)] = std::move (left);
        notes.insert (notes.begin() + noteIndex + 1, std::move (right));
        ++revision;
        return true;
    }

    bool mergeSelectedNotes()
    {
        std::vector<int> sel;
        for (int i = 0; i < static_cast<int> (notes.size()); ++i)
            if (notes[static_cast<size_t> (i)].selected)
                sel.push_back (i);

        if (sel.size() < 2)
            return false;

        pushUndoState();
        std::vector<NoteBlob> merged;
        for (size_t i = 0; i < notes.size();)
        {
            if (! notes[i].selected)
            {
                merged.push_back (notes[i]);
                ++i;
                continue;
            }

            size_t j = i + 1;
            while (j < notes.size() && notes[j].selected)
                ++j;

            if (j == i + 1)
            {
                merged.push_back (notes[i]);
                i = j;
                continue;
            }

            NoteBlob m = notes[i];
            m.origEndSample = notes[j - 1].origEndSample;
            m.editEndSample = notes[j - 1].editEndSample;
            m.endFrame = notes[j - 1].endFrame;
            for (size_t k = i + 1; k < j; ++k)
                m.peakRms = std::max (m.peakRms, notes[k].peakRms);

            std::vector<float> vals;
            for (int f = m.startFrame; f < m.endFrame && f < static_cast<int> (frames.size()); ++f)
                if (frames[static_cast<size_t> (f)].voiced)
                    vals.push_back (frames[static_cast<size_t> (f)].midiPitch);
            if (! vals.empty())
            {
                std::sort (vals.begin(), vals.end());
                m.detectedMidi = vals[vals.size() / 2];
            }
            computeSlowTrendForNote (frames, m, sampleRate, hopSize);
            rebuildVisualContours (m);
            merged.push_back (std::move (m));
            i = j;
        }

        notes = std::move (merged);
        ++revision;
        return true;
    }

    void rebuildVisualContours (NoteBlob& n) const
    {
        static constexpr int kPoints = 32;
        n.visualDriftCurve.assign (kPoints, 0.0f);
        n.visualVibCurve.assign (kPoints, 0.0f);
        n.visualRmsCurve.assign (kPoints, 0.25f);

        const int fCount = std::max (1, n.endFrame - n.startFrame);
        float maxRms = 1.0e-5f;
        for (int f = n.startFrame; f < n.endFrame && f < static_cast<int> (frames.size()); ++f)
            maxRms = std::max (maxRms, frames[static_cast<size_t> (f)].rms);

        for (int i = 0; i < kPoints; ++i)
        {
            const float pos = static_cast<float> (i) / static_cast<float> (kPoints - 1);
            const int fIdx = juce::jlimit (0, static_cast<int> (frames.size()) - 1,
                                           n.startFrame + static_cast<int> (pos * static_cast<float> (fCount - 1)));
            if (! frames.empty())
            {
                const auto& fr = frames[static_cast<size_t> (fIdx)];
                if (fr.voiced)
                {
                    const float slow = (fr.slowMidi > 1.0f) ? fr.slowMidi : fr.midiPitch;
                    n.visualDriftCurve[static_cast<size_t> (i)] = juce::jlimit (-6.0f, 6.0f, slow - n.detectedMidi);
                    n.visualVibCurve[static_cast<size_t> (i)]   = juce::jlimit (-4.0f, 4.0f, fr.midiPitch - slow);
                }
                n.visualRmsCurve[static_cast<size_t> (i)] = juce::jlimit (0.1f, 1.0f, fr.rms / maxRms);
            }
        }
    }

    std::shared_ptr<const EngineSnapshot> createSnapshot() const
    {
        auto snap = std::make_shared<EngineSnapshot>();
        snap->sampleRate = sampleRate;
        snap->hopSize = hopSize;
        snap->totalSamples = totalSamples;
        snap->frames = frames;
        snap->notes = notes;
        snap->revision = revision;

        std::sort (snap->notes.begin(), snap->notes.end(),
                   [] (const NoteBlob& a, const NoteBlob& b) { return a.editStartSample < b.editStartSample; });

        int64_t prevEditEnd = 0;
        int64_t prevOrigEnd = 0;

        for (int i = 0; i < static_cast<int> (snap->notes.size()); ++i)
        {
            auto& n = snap->notes[static_cast<size_t> (i)];
            const int64_t eStart = std::max (prevEditEnd, n.editStartSample);
            const int64_t eEnd = std::max (eStart + 1, n.editEndSample);

            if (eStart > prevEditEnd)
            {
                TimeMapSegment gap;
                gap.editStart = prevEditEnd;
                gap.editEnd = eStart;
                gap.origStart = prevOrigEnd;
                gap.origEnd = std::max (prevOrigEnd, n.origStartSample);
                gap.noteIndex = -1;
                snap->timeMap.push_back (gap);
            }

            TimeMapSegment seg;
            seg.editStart = eStart;
            seg.editEnd = eEnd;
            seg.origStart = n.origStartSample;
            seg.origEnd = n.origEndSample;
            seg.noteIndex = i;
            snap->timeMap.push_back (seg);

            prevEditEnd = eEnd;
            prevOrigEnd = std::max (prevOrigEnd, n.origEndSample);
        }

        const int64_t endTotal = std::max (totalSamples, prevEditEnd);
        if (endTotal > prevEditEnd || snap->timeMap.empty())
        {
            TimeMapSegment tail;
            tail.editStart = prevEditEnd;
            tail.editEnd = std::max (prevEditEnd + 1, endTotal);
            tail.origStart = prevOrigEnd;
            tail.origEnd = std::max (prevOrigEnd, totalSamples);
            tail.noteIndex = -1;
            snap->timeMap.push_back (tail);
        }

        return snap;
    }

    KeyDetectionResult detectKey() const noexcept
    {
        std::array<double, 12> hist {};
        for (const auto& n : notes)
        {
            const int pc = ((static_cast<int> (std::round (n.detectedMidi)) % 12) + 12) % 12;
            const double durSec = static_cast<double> (n.getOrigDuration()) / std::max (1.0, sampleRate);
            hist[static_cast<size_t> (pc)] += durSec * static_cast<double> (n.peakRms + 0.05f);
        }
        return detectKeyFromHistogram (hist);
    }

    void bumpRevision() noexcept { ++revision; }
    int getRevision() const noexcept { return revision; }

    double sampleRate = 48000.0;
    int hopSize = 256;
    int64_t totalSamples = 0;
    std::vector<PitchFrame> frames;
    std::vector<NoteBlob> notes;

private:
    std::vector<std::vector<NoteBlob>> undoStack;
    std::vector<std::vector<NoteBlob>> redoStack;
    int nextNoteId = 1;
    int revision = 0;
};

} // namespace pitchcraft

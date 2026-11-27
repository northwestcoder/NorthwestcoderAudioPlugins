#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include "ArtistStyles.h"

namespace arpstyle
{

struct StepOutput
{
    int midiNote = 60;
    int velocity = 96;
    float gateRatio = 0.80f;
    float stepDurationScale = 1.0f; // <1.0 = faster (double-time / accel), >1.0 = rubato linger
    float swingOffsetRatio = 0.0f;  // 0..0.45 fraction of step delayed
    bool isRest = false;
    bool isGhost = false;
    bool isOrnament = false;
    TechniqueTag technique = TechniqueTag::ArpCell;
};

struct NotePool
{
    static constexpr int kMaxBaseNotes = 32;
    static constexpr int kMaxExpandedNotes = 96;

    std::array<int, kMaxBaseNotes> baseNotes {};
    int numBase = 0;

    std::array<int, kMaxExpandedNotes> expanded {};
    int numExpanded = 0;
};

class StyleArpEngine
{
public:
    StyleArpEngine() = default;

    void reset (uint32_t seed = 0x51A7B3C9u) noexcept
    {
        rngState = seed != 0 ? seed : 0x51A7B3C9u;
        stepCounter = 0;
        cursor = 0;
        direction = 1;
        ornamentCount = 0;
        ornamentReadIdx = 0;
        coltraneCycle = 0;
        lastGeneratedNote = -1;
        milesSilenceStreak = 0;
    }

    void resetPhrase() noexcept
    {
        stepCounter = 0;
        cursor = 0;
        direction = 1;
        ornamentCount = 0;
        ornamentReadIdx = 0;
        coltraneCycle = 0;
        milesSilenceStreak = 0;
    }

    static void buildNotePool (const int* rawSortedNotes, int rawCount,
                               int octaveSpan, ArtistId artist,
                               float variance, bool harmonizeSingle,
                               NotePool& outPool) noexcept
    {
        outPool.numBase = 0;
        outPool.numExpanded = 0;

        if (rawCount <= 0)
            return;

        // Copy unique sorted base notes
        for (int i = 0; i < rawCount && outPool.numBase < NotePool::kMaxBaseNotes; ++i)
        {
            const int n = juce::jlimit (0, 127, rawSortedNotes[i]);
            if (outPool.numBase == 0 || outPool.baseNotes[static_cast<size_t> (outPool.numBase - 1)] != n)
                outPool.baseNotes[static_cast<size_t> (outPool.numBase++)] = n;
        }

        // Optional single-note artist harmonic bloom when playing 1 key
        if (outPool.numBase == 1 && harmonizeSingle)
        {
            const int root = outPool.baseNotes[0];
            auto addInterval = [&] (int semitones)
            {
                const int n = root + semitones;
                if (n <= 127 && outPool.numBase < NotePool::kMaxBaseNotes)
                    outPool.baseNotes[static_cast<size_t> (outPool.numBase++)] = n;
            };

            if (variance < 0.12f)
            {
                addInterval (12);
            }
            else
            {
                switch (artist)
                {
                    case ArtistId::Bach:
                    case ArtistId::Mozart:
                    case ArtistId::Beethoven:
                        addInterval (4);
                        addInterval (7);
                        if (variance > 0.55f) addInterval (12);
                        break;
                    case ArtistId::Chopin:
                        addInterval (7);
                        addInterval (11);
                        addInterval (16);
                        break;
                    case ArtistId::Debussy:
                        addInterval (7);
                        addInterval (14);
                        if (variance > 0.35f) addInterval (18); // #11
                        break;
                    case ArtistId::Shostakovich:
                        addInterval (3);
                        addInterval (6);
                        if (variance > 0.45f) addInterval (11);
                        break;
                    case ArtistId::MilesDavis:
                        addInterval (3);
                        addInterval (7);
                        addInterval (10);
                        addInterval (14);
                        break;
                    case ArtistId::JohnColtrane:
                        addInterval (2);
                        addInterval (4);
                        addInterval (7);
                        break;
                    case ArtistId::MichaelBrecker:
                        addInterval (5);
                        addInterval (10);
                        addInterval (15);
                        break;
                    case ArtistId::JanekGwizdala:
                        addInterval (7);
                        addInterval (10);
                        addInterval (14);
                        break;
                    case ArtistId::Count:
                        break;
                }
            }
            std::sort (outPool.baseNotes.begin(), outPool.baseNotes.begin() + outPool.numBase);
        }

        const int clampedOct = juce::jlimit (1, 3, octaveSpan);
        for (int oct = 0; oct < clampedOct; ++oct)
        {
            for (int i = 0; i < outPool.numBase; ++i)
            {
                const int candidate = outPool.baseNotes[static_cast<size_t> (i)] + oct * 12;
                if (candidate >= 0 && candidate <= 127 && outPool.numExpanded < NotePool::kMaxExpandedNotes)
                {
                    // Avoid duplicates if base chord already spans > 1 octave
                    bool duplicate = false;
                    for (int k = 0; k < outPool.numExpanded; ++k)
                    {
                        if (outPool.expanded[static_cast<size_t> (k)] == candidate)
                        {
                            duplicate = true;
                            break;
                        }
                    }
                    if (! duplicate)
                        outPool.expanded[static_cast<size_t> (outPool.numExpanded++)] = candidate;
                }
            }
        }

        std::sort (outPool.expanded.begin(), outPool.expanded.begin() + outPool.numExpanded);
    }

    StepOutput generateNextStep (ArtistId artist,
                               const NotePool& pool,
                               float variance,
                               float baseGate,
                               float swingRubato) noexcept
    {
        StepOutput out;
        if (pool.numExpanded <= 0)
        {
            out.isRest = true;
            return out;
        }

        const float var = juce::jlimit (0.0f, 1.0f, variance);
        const float gate = juce::jlimit (0.15f, 1.35f, baseGate);
        const float swing = juce::jlimit (0.0f, 1.0f, swingRubato);

        // Drain queued multi-note ornaments (turns, enclosures, DSCH, fioritura)
        if (ornamentReadIdx < ornamentCount)
        {
            out = ornamentQueue[static_cast<size_t> (ornamentReadIdx++)];
            if (ornamentReadIdx >= ornamentCount)
            {
                ornamentCount = 0;
                ornamentReadIdx = 0;
            }
            out.midiNote = juce::jlimit (21, 108, out.midiNote);
            out.velocity = juce::jlimit (18, 127, out.velocity);
            lastGeneratedNote = out.midiNote;
            ++stepCounter;
            return out;
        }

        switch (artist)
        {
            case ArtistId::Bach:           out = stepBach (pool, var, gate, swing); break;
            case ArtistId::Mozart:         out = stepMozart (pool, var, gate, swing); break;
            case ArtistId::Beethoven:      out = stepBeethoven (pool, var, gate, swing); break;
            case ArtistId::Chopin:         out = stepChopin (pool, var, gate, swing); break;
            case ArtistId::Debussy:        out = stepDebussy (pool, var, gate, swing); break;
            case ArtistId::Shostakovich:   out = stepShostakovich (pool, var, gate, swing); break;
            case ArtistId::MilesDavis:     out = stepMilesDavis (pool, var, gate, swing); break;
            case ArtistId::JohnColtrane:   out = stepJohnColtrane (pool, var, gate, swing); break;
            case ArtistId::MichaelBrecker: out = stepMichaelBrecker (pool, var, gate, swing); break;
            case ArtistId::JanekGwizdala:  out = stepJanekGwizdala (pool, var, gate, swing); break;
            case ArtistId::Count:          out = stepBach (pool, var, gate, swing); break;
        }

        out.midiNote = juce::jlimit (21, 108, out.midiNote);
        out.velocity = juce::jlimit (18, 127, out.velocity);
        out.gateRatio = juce::jlimit (0.12f, 1.40f, out.gateRatio);
        out.stepDurationScale = juce::jlimit (0.35f, 1.85f, out.stepDurationScale);
        out.swingOffsetRatio = juce::jlimit (0.0f, 0.45f, out.swingOffsetRatio);

        if (! out.isRest)
            lastGeneratedNote = out.midiNote;

        ++stepCounter;
        return out;
    }

private:
    struct PendingOrnament
    {
        StepOutput step;
    };

    uint32_t rngState = 0x51A7B3C9u;
    uint64_t stepCounter = 0;
    int cursor = 0;
    int direction = 1;
    int coltraneCycle = 0;
    int lastGeneratedNote = -1;
    int milesSilenceStreak = 0;

    std::array<StepOutput, 4> ornamentQueue {};
    int ornamentCount = 0;
    int ornamentReadIdx = 0;

    float nextFloat() noexcept
    {
        uint32_t x = rngState;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rngState = x;
        return static_cast<float> (x & 0x00FFFFFFu) / static_cast<float> (0x01000000u);
    }

    int nextInt (int bound) noexcept
    {
        if (bound <= 1) return 0;
        return static_cast<int> (nextFloat() * static_cast<float> (bound)) % bound;
    }

    void pushOrnament (const StepOutput& s) noexcept
    {
        if (ornamentCount < static_cast<int> (ornamentQueue.size()))
            ornamentQueue[static_cast<size_t> (ornamentCount++)] = s;
    }

    int noteAt (const NotePool& p, int idx) const noexcept
    {
        const int n = p.numExpanded;
        if (n <= 0) return 60;
        const int wrapped = ((idx % n) + n) % n;
        return p.expanded[static_cast<size_t> (wrapped)];
    }

    int baseAt (const NotePool& p, int idx) const noexcept
    {
        const int n = p.numBase;
        if (n <= 0) return 60;
        const int wrapped = ((idx % n) + n) % n;
        return p.baseNotes[static_cast<size_t> (wrapped)];
    }

    int bounceIndex (int step, int count) const noexcept
    {
        if (count <= 1) return 0;
        const int period = (count - 1) * 2;
        const int m = step % period;
        return m < count ? m : period - m;
    }

    float applyBasicSwing (float swing) const noexcept
    {
        return (stepCounter % 2 == 1) ? (swing * 0.34f) : 0.0f;
    }

    // 1. J.S. BACH: Basso continuo pedal + BWV 846 undulating counterpoint + baroque turns
    StepOutput stepBach (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int phase = static_cast<int> (stepCounter % 8);

        // Classic terraced metric dynamic (beat 1 & 3 strong, offbeats lighter)
        const int beatPos = static_cast<int> (stepCounter % 4);
        int vel = (beatPos == 0) ? 102 : (beatPos == 2 ? 90 : 76);

        if (n >= 3 && (phase == 0 || phase == 4) && var < 0.65f)
        {
            // Basso continuo pedal anchor
            s.midiNote = p.expanded[0];
            s.technique = TechniqueTag::BassoContinuo;
            vel = 104;
        }
        else
        {
            // BWV 846 style ascending/undulating voice weaving
            static constexpr int kPattern[8] = { 0, 1, 2, 3, 4, 2, 3, 1 };
            int idx = kPattern[phase];
            if (var > 0.30f && (stepCounter / 8) % 2 == 1)
                idx = (n - 1) - (idx % n); // Inverted baroque answer on alternate bars

            s.midiNote = noteAt (p, idx);
            s.technique = TechniqueTag::ArpCell;

            // Baroque upper/lower neighbor turn at higher variance
            if (var > 0.22f && beatPos == 2 && nextFloat() < var * 0.55f)
            {
                const int target = s.midiNote;
                s.midiNote = target + 2; // Upper diatonic neighbor
                s.velocity = vel - 6;
                s.gateRatio = gate * 0.92f;
                s.isOrnament = true;
                s.technique = TechniqueTag::BaroqueTurn;

                StepOutput r1 = s;
                r1.midiNote = target;
                r1.velocity = vel - 2;
                StepOutput r2 = s;
                r2.midiNote = target - 1;
                r2.velocity = vel - 8;
                StepOutput r3 = s;
                r3.midiNote = target;
                r3.velocity = vel + 4;
                r3.isOrnament = false;
                pushOrnament (r1);
                pushOrnament (r2);
                pushOrnament (r3);
                return s;
            }
        }

        s.velocity = vel + nextInt (7) - 3;
        s.gateRatio = gate * (beatPos == 0 ? 1.02f : 0.94f);
        s.swingOffsetRatio = applyBasicSwing (swing * 0.35f);
        return s;
    }

    // 2. W.A. MOZART: Alberti Bass (Low-High-Mid-High) + Galant upper appoggiaturas
    StepOutput stepMozart (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int beatPos = static_cast<int> (stepCounter % 4);
        const bool galantBar = ((stepCounter / 8) % 4 == 3) && (var > 0.15f);

        if (galantBar && n >= 2)
        {
            // Pearly upper-register classical scalewise cadence
            const int topIdx = n - 1;
            const int stepInBar = static_cast<int> (stepCounter % 8);
            if (stepInBar == 0 && nextFloat() < (0.35f + var * 0.55f))
            {
                const int target = noteAt (p, topIdx);
                s.midiNote = target + 2; // Classical appoggiatura
                s.velocity = 98;
                s.gateRatio = gate * 1.05f;
                s.isOrnament = true;
                s.technique = TechniqueTag::GalantGrace;

                StepOutput res = s;
                res.midiNote = target;
                res.velocity = 82;
                res.gateRatio = gate * 0.78f;
                res.isOrnament = false;
                pushOrnament (res);
                return s;
            }
            s.midiNote = noteAt (p, topIdx - (stepInBar % juce::jmin (n, 4)));
            s.velocity = 88 - (stepInBar % 2) * 10;
            s.gateRatio = gate * 0.85f;
            s.technique = TechniqueTag::GalantGrace;
        }
        else
        {
            // Pure Alberti Bass: Low - High - Mid - High
            const int low = baseAt (p, 0);
            const int mid = baseAt (p, p.numBase > 2 ? 1 : 0);
            const int high = baseAt (p, p.numBase - 1);
            static constexpr int kVel[4] = { 94, 72, 82, 70 };

            if (beatPos == 0)      s.midiNote = low;
            else if (beatPos == 2) s.midiNote = mid;
            else                   s.midiNote = high;

            if (var > 0.45f && (stepCounter % 16) >= 12)
                s.midiNote += 12; // Delicate upper-octave classical lift

            s.velocity = kVel[beatPos] + nextInt (6) - 3;
            s.gateRatio = gate * (beatPos == 0 ? 0.96f : 0.80f);
            s.technique = TechniqueTag::AlbertiBass;
        }

        s.swingOffsetRatio = applyBasicSwing (swing * 0.30f);
        return s;
    }

    // 3. L. VAN BEETHOVEN: Sturm & Drang triplet surges, bass reinforcement & sforzando
    StepOutput stepBeethoven (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int phrase = static_cast<int> (stepCounter % 12);

        // Heroic dynamic arc: building tension into dramatic sforzando
        const bool isSfz = (phrase == 6 || (phrase == 10 && var > 0.30f)) && nextFloat() < (0.35f + var * 0.55f);

        if (phrase == 0 && var > 0.15f)
        {
            // Heavy low-octave Sturm & Drang bass strike
            s.midiNote = juce::jmax (24, p.expanded[0] - 12);
            s.velocity = 114;
            s.gateRatio = gate * 1.08f;
            s.technique = TechniqueTag::SturmSurge;
        }
        else if (isSfz)
        {
            const int peak = noteAt (p, n - 1);
            // Tension leading-tone / diminished pull at high variance
            s.midiNote = (nextFloat() < var * 0.6f) ? (peak - 1) : peak;
            s.velocity = 124;
            s.gateRatio = gate * 1.12f;
            s.isOrnament = (s.midiNote != peak);
            s.technique = TechniqueTag::Sforzando;
        }
        else
        {
            const int idx = bounceIndex (static_cast<int> (stepCounter), n);
            s.midiNote = noteAt (p, idx);
            // Rising crescendo across 6-note wave
            const float crescendo = static_cast<float> (phrase % 6) / 5.0f;
            s.velocity = static_cast<int> (64.0f + crescendo * 42.0f);
            s.gateRatio = gate * 0.95f;
            s.technique = TechniqueTag::SturmSurge;
        }

        s.swingOffsetRatio = applyBasicSwing (swing * 0.25f);
        return s;
    }

    // 4. FRÉDÉRIC CHOPIN: Nocturne wide-span harp waves, elastic rubato & chromatic fioritura
    StepOutput stepChopin (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int phrasePos = static_cast<int> (stepCounter % 16);

        // Elastic Chopin rubato wave: accelerates smoothly up the arch, lingers at apex & cadence
        const float archPhase = static_cast<float> (phrasePos) / 16.0f * juce::MathConstants<float>::twoPi;
        const float rubatoDepth = 0.08f + swing * 0.28f + var * 0.12f;
        s.stepDurationScale = 1.0f - rubatoDepth * std::sin (archPhase);

        const int idx = bounceIndex (static_cast<int> (stepCounter), n);
        s.midiNote = noteAt (p, idx);
        s.technique = TechniqueTag::RubatoWave;

        // Wide harp 10th voicing on downbeats
        if (phrasePos == 0 && p.numBase >= 2)
        {
            s.midiNote = p.baseNotes[0];
            s.velocity = 92;
            s.gateRatio = gate * 1.15f;
        }
        else if (var > 0.25f && phrasePos == 7 && nextFloat() < var * 0.65f)
        {
            // Delicate chromatic fioritura cascade at the top of the nocturne arch
            const int top = noteAt (p, n - 1);
            s.midiNote = top + 3;
            s.velocity = 78;
            s.gateRatio = gate * 1.05f;
            s.stepDurationScale = 0.66f;
            s.isOrnament = true;
            s.technique = TechniqueTag::Fioritura;

            StepOutput f1 = s;
            f1.midiNote = top + 2;
            f1.velocity = 74;
            StepOutput f2 = s;
            f2.midiNote = top + 1;
            f2.velocity = 70;
            StepOutput f3 = s;
            f3.midiNote = top;
            f3.velocity = 84;
            f3.stepDurationScale = 1.18f;
            f3.isOrnament = false;
            pushOrnament (f1);
            pushOrnament (f2);
            pushOrnament (f3);
            return s;
        }
        else
        {
            const float bellCurve = 0.5f - 0.5f * std::cos (archPhase);
            s.velocity = static_cast<int> (62.0f + bellCurve * 32.0f) + nextInt (5) - 2;
            s.gateRatio = gate * 1.08f; // Singing sustain overlap
        }

        return s;
    }

    // 5. CLAUDE DEBUSSY: Impressionist water cascades, whole-tone / Lydian #11 / 9th halos
    StepOutput stepDebussy (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int phrase = static_cast<int> (stepCounter % 10);

        // Fluid asymmetric ripple
        const float wave = std::sin (static_cast<float> (phrase) * 0.6283f);
        s.stepDurationScale = 1.0f + (swing * 0.18f + var * 0.12f) * wave;

        // Top-down / fountain-like Arabesque contour
        int idx = (phrase < 5) ? (n - 1 - (phrase % n)) : (phrase % n);
        int note = noteAt (p, idx);
        s.technique = TechniqueTag::ModalWash;

        // Impressionist color extension (+2 = 9th, +6 = #11, +9 = 13th)
        if (var > 0.15f && nextFloat() < var * 0.48f)
        {
            static constexpr int kColorOffsets[4] = { 2, 6, 9, 14 };
            const int root = p.baseNotes[0];
            const int octaveBase = ((note - root) / 12) * 12;
            note = root + octaveBase + kColorOffsets[nextInt (4)];
            s.isOrnament = true;
            s.technique = TechniqueTag::WholeToneHalo;
        }

        s.midiNote = note;
        // Soft shimmering bell-like velocity (never harsh)
        s.velocity = static_cast<int> (58.0f + 24.0f * (0.5f + 0.5f * wave)) + nextInt (6);
        s.gateRatio = gate * 1.15f;
        return s;
    }

    // 6. DMITRI SHOSTAKOVICH: DSCH motif, angular leaps, bitonal spikes & staccatissimo
    StepOutput stepShostakovich (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int beat = static_cast<int> (stepCounter % 4);

        // Iconic DSCH cell transposed to chord root: +2 (D), +3 (Eb), 0 (C), -1 (B)
        if (var > 0.20f && (stepCounter % 16) == 8 && nextFloat() < (0.30f + var * 0.65f))
        {
            const int anchor = noteAt (p, n > 1 ? n / 2 : 0);
            s.midiNote = anchor + 2;
            s.velocity = 112;
            s.gateRatio = gate * 0.82f;
            s.isOrnament = true;
            s.technique = TechniqueTag::DschMotif;

            StepOutput d2 = s;
            d2.midiNote = anchor + 3;
            d2.velocity = 104;
            StepOutput d3 = s;
            d3.midiNote = anchor;
            d3.velocity = 96;
            StepOutput d4 = s;
            d4.midiNote = anchor - 1;
            d4.velocity = 118;
            d4.gateRatio = gate * 1.10f;
            pushOrnament (d2);
            pushOrnament (d3);
            pushOrnament (d4);
            return s;
        }

        // Jagged angular leaps (alternating extremes)
        const int halfStep = static_cast<int> ((stepCounter / 2) % static_cast<uint64_t> (n));
        const int angularIdx = (stepCounter % 2 == 0) ? halfStep : ((n - 1) - halfStep);
        int note = noteAt (p, angularIdx);
        s.technique = TechniqueTag::ArpCell;

        // Sardonic tritone / minor-2nd clash at variance
        if (var > 0.25f && beat == 3 && nextFloat() < var * 0.55f)
        {
            static constexpr int kBite[3] = { 6, 1, 11 };
            note += kBite[nextInt (3)];
            s.isOrnament = true;
            s.technique = TechniqueTag::BitonalSpike;
        }

        s.midiNote = note;
        // Sarcastic offbeat accents
        s.velocity = (beat == 1 || beat == 3) ? (108 + nextInt (14)) : (76 + nextInt (10));
        s.gateRatio = gate * 0.78f; // Extra clipped staccatissimo
        s.swingOffsetRatio = applyBasicSwing (swing * 0.20f);
        return s;
    }

    // 7. MILES DAVIS: Cool modal space, intentional rests, 9/11/13 extensions & behind-the-beat pocket
    StepOutput stepMilesDavis (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;

        // Miles's signature: silence & breathing space (up to ~55% rests, but cap streak so it doesn't vanish)
        const float restProb = 0.26f + var * 0.34f;
        if (milesSilenceStreak < 3 && (stepCounter % 4 != 0 || milesSilenceStreak == 0) && nextFloat() < restProb)
        {
            ++milesSilenceStreak;
            s.isRest = true;
            s.technique = TechniqueTag::ModalRest;
            return s;
        }
        milesSilenceStreak = 0;

        // Lyrical mid-register modal cell
        const int midBase = juce::jmax (0, (n / 3));
        const int span = juce::jmax (1, n - midBase);
        const int idx = midBase + ((cursor + nextInt (2)) % span);
        cursor = (cursor + 1) % span;

        int note = noteAt (p, idx);
        s.technique = TechniqueTag::LaidBackCell;

        // Modal Dorian / Mixolydian colorations (9th, 11th, 13th)
        if (var > 0.20f && nextFloat() < var * 0.50f)
        {
            static constexpr int kModalExt[3] = { 2, 5, 9 }; // 9th, 11th, 13th
            const int oct = ((note - p.baseNotes[0]) / 12) * 12;
            note = p.baseNotes[0] + oct + kModalExt[nextInt (3)];
            s.isOrnament = true;
        }

        s.midiNote = note;
        s.velocity = 64 + nextInt (26); // Intimate Harmon-mute dynamics
        s.gateRatio = gate * (0.95f + nextFloat() * 0.35f);
        // Deep laid-back swing pocket (always leans slightly behind the beat)
        s.swingOffsetRatio = (stepCounter % 2 == 1)
                                 ? (0.12f + swing * 0.28f)
                                 : (0.04f + swing * 0.08f);
        return s;
    }

    // 8. JOHN COLTRANE: Sheets of Sound 1-2-3-5 pentatonics + Giant Steps Major-3rd cycles
    StepOutput stepJohnColtrane (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;

        // Every 8 steps, Giant Steps M3 cycle shift (+0, +4, +8 semitones) when variance > 0.25
        if (stepCounter % 8 == 0)
        {
            if (var > 0.25f && nextFloat() < var * 0.80f)
                coltraneCycle = (coltraneCycle + 1) % 3;
            else
                coltraneCycle = 0;
        }

        // Classic 1-2-3-5 digital pattern ascending across octaves
        static constexpr int kDigital1235[4] = { 0, 2, 4, 7 };
        const int cellStep = static_cast<int> (stepCounter % 4);
        const int octaveLift = static_cast<int> ((stepCounter / 4) % static_cast<uint64_t> (juce::jmax (1, n / juce::jmax (1, p.numBase)))) * 12;

        int note = p.baseNotes[0] + octaveLift + kDigital1235[cellStep];
        if (p.numBase >= 3 && cellStep == 2)
        {
            // Respect minor/major 3rd of held chord!
            note = p.baseNotes[1] + octaveLift;
        }
        else if (p.numBase >= 3 && cellStep == 3)
        {
            note = p.baseNotes[2] + octaveLift;
        }

        const int cycleSemis = coltraneCycle * 4; // 0, +4, +8 (Major-third symmetry)
        note += cycleSemis;
        while (note > 96) note -= 12;

        s.midiNote = note;
        s.technique = (cycleSemis != 0) ? TechniqueTag::ColtraneCycle : TechniqueTag::SheetsOfSound;

        // Sheets of sound double-time burst!
        if (var > 0.35f && nextFloat() < var * 0.32f)
        {
            s.stepDurationScale = 0.50f;
            s.technique = TechniqueTag::SheetsOfSound;
        }

        s.velocity = 92 + cellStep * 6 + nextInt (8);
        s.gateRatio = gate * 0.92f;
        s.swingOffsetRatio = applyBasicSwing (swing * 0.45f);
        return s;
    }

    // 9. MICHAEL BRECKER: Quartal leaps, chromatic enclosures & explosive double-time
    StepOutput stepMichaelBrecker (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int idx = static_cast<int> ((stepCounter * 2) % static_cast<uint64_t> (n));
        const int target = noteAt (p, idx);

        // Chromatic enclosure around chord target (+1 -> -1 -> target)
        if (var > 0.20f && (stepCounter % 6 == 3) && nextFloat() < (0.25f + var * 0.65f))
        {
            s.midiNote = target + 1;
            s.velocity = 74;
            s.gateRatio = gate * 0.78f;
            s.stepDurationScale = (var > 0.50f) ? 0.50f : 1.0f;
            s.isOrnament = true;
            s.technique = TechniqueTag::Enclosure;

            StepOutput e2 = s;
            e2.midiNote = target - 1;
            e2.velocity = 68;
            StepOutput e3 = s;
            e3.midiNote = target;
            e3.velocity = 118; // Explosive target accent!
            e3.gateRatio = gate * 1.10f;
            e3.stepDurationScale = 1.0f;
            e3.isOrnament = false;
            pushOrnament (e2);
            pushOrnament (e3);
            return s;
        }

        // Modern quartal leap (+5 / +10 semitones) vs held chord tone
        if (var > 0.15f && (stepCounter % 4 == 1))
        {
            s.midiNote = target + ((nextFloat() < 0.5f) ? 5 : -5);
            s.velocity = 84 + nextInt (16);
            s.technique = TechniqueTag::QuartalLeap;
        }
        else
        {
            s.midiNote = target;
            s.velocity = (stepCounter % 4 == 0) ? 114 : (58 + nextInt (24));
            s.technique = TechniqueTag::ArpCell;
        }

        if (var > 0.45f && (stepCounter % 8 == 6) && nextFloat() < var * 0.55f)
        {
            s.stepDurationScale = 0.50f;
            s.technique = TechniqueTag::DoubleTime;
        }

        s.gateRatio = gate * ((s.velocity > 100) ? 1.05f : 0.78f);
        s.swingOffsetRatio = applyBasicSwing (swing * 0.40f);
        return s;
    }

    // 10. JANEK GWIZDALA: Fusion bass pocket, muted ghost notes, 9th/11th pops & 5/7 groupings
    StepOutput stepJanekGwizdala (const NotePool& p, float var, float gate, float swing) noexcept
    {
        StepOutput s;
        const int n = p.numExpanded;
        const int step16 = static_cast<int> (stepCounter % 16);

        // Low electric-bass fundamental (octave below root if above E1)
        const int bassNote = (p.baseNotes[0] >= 40) ? (p.baseNotes[0] - 12) : p.baseNotes[0];

        // Odd-grouping linear pocket displacement when variance rises (5s/7s over 16ths)
        if (var > 0.38f && step16 >= 10 && nextFloat() < (var - 0.30f) * 0.65f)
            s.stepDurationScale = 0.80f; // 5-against-4 feel!

        // Syncopated pocket: strong root anchor on 0 and syncopated 'a' of beat 2 (step 7)
        if (step16 == 0 || (step16 == 7 && var > 0.15f))
        {
            s.midiNote = bassNote;
            s.velocity = 112;
            s.gateRatio = gate * 1.15f;
            s.technique = TechniqueTag::BassAnchor;
        }
        // Muted percussive dead-note ghost hits on weak 16ths!
        else if ((step16 == 2 || step16 == 5 || step16 == 9 || step16 == 13) && nextFloat() < (0.45f + var * 0.35f))
        {
            s.midiNote = (step16 == 5) ? bassNote + 7 : bassNote;
            s.velocity = 38 + nextInt (14);
            s.gateRatio = 0.20f; // Short muted ghost thump
            s.isGhost = true;
            s.technique = TechniqueTag::GhostPocket;
        }
        // Occasional fusion pocket breath rest
        else if (step16 == 4 && nextFloat() < (0.25f + var * 0.30f))
        {
            s.isRest = true;
            s.technique = TechniqueTag::GhostPocket;
            return s;
        }
        else
        {
            // Upper-register chord-melody 9th / 11th pop
            const int upperIdx = 1 + (step16 % juce::jmax (1, n - 1));
            int note = noteAt (p, upperIdx);
            if (var > 0.30f && (step16 == 10 || step16 == 14))
                note = p.baseNotes[0] + ((step16 == 10) ? 14 : 17); // 9th or 11th chord-melody pop
            s.midiNote = note;
            s.velocity = 84 + nextInt (22);
            s.gateRatio = gate * 0.85f;
            s.technique = TechniqueTag::ArpCell;
        }

        s.swingOffsetRatio = applyBasicSwing (swing * 0.36f);
        return s;
    }
};

} // namespace arpstyle

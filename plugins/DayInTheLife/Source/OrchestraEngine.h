#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "InputAnalyzer.h"

namespace ditl
{

inline float polyBlep (float t, float dt) noexcept
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

inline float midiToHz (float midi) noexcept
{
    return 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
}

/** Maps a semitone offset >= 0 onto a diatonic Major or Natural Minor scale with smooth portamento stepping. */
inline float diatonicSteppedOffset (float rawSemis, float stepSharpness, bool isMinor) noexcept
{
    static constexpr float kMajorScale[7] = { 0.0f, 2.0f, 4.0f, 5.0f, 7.0f, 9.0f, 11.0f };
    static constexpr float kMinorScale[7] = { 0.0f, 2.0f, 3.0f, 5.0f, 7.0f, 8.0f, 10.0f };
    const float* scale = isMinor ? kMinorScale : kMajorScale;

    const float clamped = juce::jmax (0.0f, rawSemis);
    const int octave = static_cast<int> (std::floor (clamped / 12.0f));
    const float rem = clamped - static_cast<float> (octave) * 12.0f;

    // Find scale degree index 0..6 below or at rem
    int deg = 0;
    for (int i = 0; i < 7; ++i)
    {
        if (rem >= scale[i])
            deg = i;
    }

    const float note0 = static_cast<float> (octave) * 12.0f + scale[deg];
    const float nextSemis = (deg < 6) ? scale[deg + 1] : 12.0f;
    const float note1 = static_cast<float> (octave) * 12.0f + nextSemis;
    const float span = juce::jmax (0.5f, note1 - note0);
    const float frac = juce::jlimit (0.0f, 1.0f, (rem - note0) / span);

    // Smooth S-curve dwell on diatonic pitches, controlled by stepSharpness (high = tight dwell, low = glide)
    const float shaped = 0.5f + 0.5f * std::tanh (stepSharpness * (frac - 0.5f))
                                    / std::max (1.0e-4f, std::tanh (0.5f * stepSharpness));
    return note0 + shaped * (note1 - note0);
}

/** Snaps a target MIDI note to the nearest root/3rd/5th triad tone of (rootPc, isMinor). */
inline float snapMidiToKeyTriad (float targetMidi, int rootPc, bool isMinor) noexcept
{
    const int thirdOffset = isMinor ? 3 : 4;
    const int triad[3] = { 0, thirdOffset, 7 };

    float bestMidi = targetMidi;
    float bestDist = 999.0f;
    const int baseOct = static_cast<int> (std::floor (targetMidi / 12.0f)) * 12;

    for (int octShift = -12; octShift <= 12; octShift += 12)
    {
        for (int interval : triad)
        {
            const float candidate = static_cast<float> (baseOct + octShift + ((rootPc % 12 + 12) % 12) + interval);
            const float d = std::abs (candidate - targetMidi);
            if (d < bestDist)
            {
                bestDist = d;
                bestMidi = candidate;
            }
        }
    }
    return bestMidi;
}

enum class InstrumentFamily
{
    BowedString,
    DoubleReed,
    ClarinetReed,
    FluteAir,
    WarmBrass,
    TimpaniPerc
};

struct InstrumentSpec
{
    const char* name;
    const char* shortName;
    InstrumentFamily family;
    float entryNorm;      // 0..1 when this section enters
    float pan;            // -1 (L) .. +1 (R)
    float startMidi;
    float endMidi;
    float formantHz;
    float bodyHz;
    float vibratoRateHz;
    float vibratoDepthSemis;
    float glissWarp;      // exponent/shape for non-uniform conductor cues
    float wavePhaseOffset;
    float baseGain;
};

static constexpr int kNumInstruments = 12;

inline const std::array<InstrumentSpec, kNumInstruments>& getInstrumentSpecs() noexcept
{
    // String-heavy Abbey Road orchestra: 6 string sections, 4 woodwinds, 1 warm horn section, 1 timpani/cymbal
    static const std::array<InstrumentSpec, kNumInstruments> specs {{
        { "Double Bass",     "BASS",    InstrumentFamily::BowedString,  0.00f, +0.72f, 28.0f, 52.0f,  210.0f,   82.0f, 4.0f, 0.14f, 1.20f, 0.1f, 0.56f },
        { "Cellos",          "CELLO",   InstrumentFamily::BowedString,  0.03f, +0.44f, 36.0f, 64.0f,  680.0f,  215.0f, 5.1f, 0.20f, 1.15f, 0.9f, 0.58f },
        { "Violas",          "VIOLA",   InstrumentFamily::BowedString,  0.09f, +0.16f, 48.0f, 72.0f, 1250.0f,  360.0f, 5.5f, 0.22f, 1.18f, 2.4f, 0.54f },
        { "Bassoons",        "BSN",     InstrumentFamily::DoubleReed,   0.13f, -0.22f, 36.0f, 60.0f,  460.0f,  190.0f, 4.5f, 0.16f, 1.25f, 1.7f, 0.30f },
        { "Violins II",      "VLN II",  InstrumentFamily::BowedString,  0.18f, -0.44f, 55.0f, 84.0f, 2100.0f,  460.0f, 5.9f, 0.24f, 1.22f, 3.3f, 0.56f },
        { "Clarinets",       "CLAR",    InstrumentFamily::ClarinetReed, 0.24f, -0.34f, 52.0f, 79.0f, 1450.0f,  580.0f, 5.0f, 0.18f, 1.12f, 3.1f, 0.32f },
        { "Violins I",       "VLN I",   InstrumentFamily::BowedString,  0.30f, -0.78f, 60.0f, 91.0f, 2800.0f,  520.0f, 6.2f, 0.26f, 1.28f, 0.5f, 0.62f },
        { "Oboes",           "OBOE",    InstrumentFamily::DoubleReed,   0.42f, -0.06f, 60.0f, 79.0f, 1320.0f, 2400.0f, 5.8f, 0.20f, 1.18f, 4.5f, 0.24f },
        { "French Horns",    "HORN",    InstrumentFamily::WarmBrass,    0.48f, +0.58f, 41.0f, 65.0f,  720.0f,  290.0f, 4.3f, 0.12f, 1.30f, 3.9f, 0.24f },
        { "High Strings",    "STR 8VA", InstrumentFamily::BowedString,  0.54f, +0.26f, 67.0f, 96.0f, 3400.0f,  620.0f, 6.4f, 0.25f, 1.32f, 1.4f, 0.52f },
        { "Flutes & Picc",   "FLUTE",   InstrumentFamily::FluteAir,     0.62f, -0.14f, 64.0f, 96.0f, 3000.0f, 1200.0f, 6.5f, 0.22f, 1.26f, 2.0f, 0.28f },
        { "Timpani & Cymb",  "TIMP",    InstrumentFamily::TimpaniPerc,  0.72f, +0.02f, 40.0f, 52.0f,  240.0f,  110.0f, 7.2f, 0.10f, 1.10f, 5.7f, 0.40f }
    }};
    return specs;
}

struct InstrumentVoice
{
    void prepare (double sr, uint32_t seed) noexcept
    {
        sampleRate = sr > 1000.0 ? sr : 44100.0;
        rngState = seed | 1u;
        bodyFilter.prepare (sampleRate);
        formantFilter.prepare (sampleRate);
        noiseFilter.prepare (sampleRate);
        reset();
    }

    void reset() noexcept
    {
        phase1 = 0.0f;
        phase2 = 0.27f;
        phase3 = 0.61f;
        phase4 = 0.83f;
        vibPhase = 0.0f;
        tremPhase = 0.0f;
        percPhase = 0.0f;
        percEnv = 0.0f;
        cymbalEnv = 0.0f;
        smoothedLevel = 0.0f;
        currentPitchNorm = 0.0f;
        bodyFilter.reset();
        formantFilter.reset();
        noiseFilter.reset();
    }

    float nextNoise() noexcept
    {
        rngState = rngState * 1664525u + 1013904223u;
        const float u = static_cast<float> ((rngState >> 9) & 0x7fffff) / static_cast<float> (0x400000) - 1.0f;
        return u;
    }

    void process (const InstrumentSpec& spec,
                  float globalProgress,
                  float density,
                  float chaos,
                  int keyRootPc,
                  bool keyIsMinor,
                  float inputEnvNorm,
                  float inputBrightness,
                  float inputFollow,
                  int sampleIndex,
                  float& outL,
                  float& outR) noexcept
    {
        const float effectiveEntry = spec.entryNorm * (1.28f - 0.38f * density);
        const float span = juce::jmax (0.12f, 1.0f - effectiveEntry);
        const float rawLocal = (globalProgress - effectiveEntry) / span;

        const float voiceCountCutoff = static_cast<float> (spec.entryNorm) <= (0.15f + 0.90f * density) ? 1.0f : 0.0f;
        const float targetGate = (rawLocal > 0.0f && voiceCountCutoff > 0.5f)
                                     ? juce::jlimit (0.0f, 1.0f, rawLocal * 3.5f)
                                     : 0.0f;

        const float coeff = targetGate > smoothedLevel ? 0.0008f : 0.0025f;
        smoothedLevel += coeff * (targetGate - smoothedLevel);

        if (smoothedLevel < 1.0e-5f)
        {
            currentPitchNorm = 0.0f;
            return;
        }

        const float localP = juce::jlimit (0.0f, 1.0f, rawLocal);

        // Conductor wave: gentle expressive phrasing at low/mid chaos, wilder surge only at high chaos
        const float highChaos = juce::jmax (0.0f, (chaos - 0.45f) / 0.55f);
        const float warpedP = std::pow (localP, spec.glissWarp);
        const float surgeWave = std::sin (localP * 9.0f + spec.wavePhaseOffset) * 0.045f * highChaos * (1.0f - localP * 0.3f);
        const float pitchProgress = juce::jlimit (0.0f, 1.0f, warpedP + surgeWave);
        currentPitchNorm = pitchProgress;

        // Anchor strictly to the selected Key (root/octave for low voices, nearest triad tone for mid/high voices)
        // and target a triad tone of the same Key at 100% progress so the entire rise builds into the Key's climax.
        float anchorMidi = spec.startMidi;
        if (spec.entryNorm < 0.08f)
        {
            // Bass & Cellos anchor directly on the key root octave near spec.startMidi
            const int baseOct = static_cast<int> (std::floor (spec.startMidi / 12.0f)) * 12;
            anchorMidi = static_cast<float> (baseOct + ((keyRootPc % 12 + 12) % 12));
            while (anchorMidi < spec.startMidi - 5.0f) anchorMidi += 12.0f;
            while (anchorMidi > spec.startMidi + 7.0f) anchorMidi -= 12.0f;
        }
        else
        {
            anchorMidi = snapMidiToKeyTriad (spec.startMidi, keyRootPc, keyIsMinor);
        }

        const float targetEndMidi = snapMidiToKeyTriad (spec.endMidi, keyRootPc, keyIsMinor);
        const float rawOffset = pitchProgress * juce::jmax (12.0f, targetEndMidi - anchorMidi);

        // Diatonic scale stepping (0..75% chaos) -> smooth blend into chromatic gliss (75..100% chaos)
        const float stepSharpness = juce::jlimit (1.2f, 9.5f, 9.5f - chaos * 8.0f);
        const float diatonicOffset = diatonicSteppedOffset (rawOffset, stepSharpness, keyIsMinor);
        const float atonalBlend = juce::jlimit (0.0f, 1.0f, (chaos - 0.72f) / 0.28f);
        const float midiNote = anchorMidi + diatonicOffset * (1.0f - atonalBlend) + rawOffset * atonalBlend;

        // Expressive vibrato
        const float vibRate = spec.vibratoRateHz * (0.88f + 0.30f * localP);
        vibPhase += vibRate / static_cast<float> (sampleRate);
        if (vibPhase >= 1.0f) vibPhase -= 1.0f;

        tremPhase += (3.6f + 6.0f * localP) / static_cast<float> (sampleRate);
        if (tremPhase >= 1.0f) tremPhase -= 1.0f;

        const float vib = std::sin (juce::MathConstants<float>::twoPi * vibPhase)
                          * spec.vibratoDepthSemis * (0.35f + 0.65f * localP);
        const float freq = juce::jlimit (28.0f, static_cast<float> (sampleRate) * 0.35f, midiToHz (midiNote + vib));

        // Musical ensemble chorus detune (tight and warm unless chaos is cranked)
        const float dt1 = freq / static_cast<float> (sampleRate);
        const float detuneSpread = 0.0012f + 0.0042f * highChaos;
        const float dt2 = dt1 * (1.0f + detuneSpread);
        const float dt3 = dt1 / (1.0f + 0.85f * detuneSpread);
        const float dt4 = dt1 * (1.0f + 1.45f * detuneSpread);

        auto advancePhase = [] (float& ph, float dt) noexcept
        {
            ph += dt;
            if (ph >= 1.0f) ph -= 1.0f;
        };
        advancePhase (phase1, dt1);
        advancePhase (phase2, dt2);
        advancePhase (phase3, dt3);
        advancePhase (phase4, dt4);

        auto sawAt = [] (float ph, float dt) noexcept
        {
            return (2.0f * ph - 1.0f) - polyBlep (ph, dt);
        };
        auto squareAt = [&] (float ph, float dt) noexcept
        {
            float s = ph < 0.5f ? 1.0f : -1.0f;
            s += polyBlep (ph, dt);
            float phShifted = ph + 0.5f;
            if (phShifted >= 1.0f) phShifted -= 1.0f;
            s -= polyBlep (phShifted, dt);
            return s;
        };

        const float noise = nextNoise();
        float sample = 0.0f;

        switch (spec.family)
        {
            case InstrumentFamily::BowedString:
            {
                // 4-voice lush string chorus with gentle bow shimmer
                const float s1 = sawAt (phase1, dt1);
                const float s2 = sawAt (phase2, dt2);
                const float s3 = sawAt (phase3, dt3);
                const float s4 = sawAt (phase4, dt4);
                const float bowTrem = 1.0f - (0.12f * localP) * (0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * tremPhase));
                const float raw = (s1 + 0.90f * s2 + 0.90f * s3 + 0.75f * s4) * 0.28f * bowTrem + noise * (0.022f + 0.022f * localP);

                if ((sampleIndex & 15) == 0)
                {
                    bodyFilter.setParams (spec.bodyHz + freq * 0.35f, 1.1f, SimpleTPTFilter::Mode::Bandpass);
                    formantFilter.setParams (spec.formantHz * (0.72f + 0.55f * localP + 0.20f * inputBrightness), 0.78f, SimpleTPTFilter::Mode::Lowpass);
                }
                sample = formantFilter.process (raw) + 0.38f * bodyFilter.process (raw);
                break;
            }

            case InstrumentFamily::DoubleReed:
            {
                const float saw = sawAt (phase1, dt1);
                const float sq  = squareAt (phase2, dt2);
                const float raw = 0.55f * saw + 0.45f * sq + noise * 0.02f;
                if ((sampleIndex & 15) == 0)
                {
                    formantFilter.setParams (spec.formantHz * (0.85f + 0.30f * localP), 1.9f, SimpleTPTFilter::Mode::Bandpass);
                    bodyFilter.setParams (spec.bodyHz * (0.9f + 0.35f * localP), 0.8f, SimpleTPTFilter::Mode::Lowpass);
                }
                sample = 0.58f * formantFilter.process (raw) + 0.48f * bodyFilter.process (raw);
                break;
            }

            case InstrumentFamily::ClarinetReed:
            {
                const float sq1 = squareAt (phase1, dt1);
                const float sq2 = squareAt (phase2, dt2);
                const float tri = 4.0f * std::abs (phase1 - 0.5f) - 1.0f;
                const float raw = 0.48f * sq1 + 0.24f * sq2 + 0.32f * tri + noise * 0.025f;
                if ((sampleIndex & 15) == 0)
                    bodyFilter.setParams (spec.formantHz * (0.6f + 0.75f * localP), 0.85f, SimpleTPTFilter::Mode::Lowpass);
                sample = bodyFilter.process (raw);
                break;
            }

            case InstrumentFamily::FluteAir:
            {
                const float sine1 = std::sin (juce::MathConstants<float>::twoPi * phase1);
                const float sine2 = std::sin (juce::MathConstants<float>::twoPi * phase2);
                const float flutter = 0.78f + 0.22f * std::sin (juce::MathConstants<float>::twoPi * tremPhase);
                if ((sampleIndex & 15) == 0)
                    noiseFilter.setParams (juce::jmin (9000.0f, freq * 1.35f), 2.0f, SimpleTPTFilter::Mode::Bandpass);
                const float breath = noiseFilter.process (noise) * (0.22f + 0.16f * localP);
                sample = (0.58f * sine1 + 0.34f * sine2) * flutter + breath;
                break;
            }

            case InstrumentFamily::WarmBrass:
            {
                // Mellow, soft French horn blend (restrained drive & dark velvet filter)
                const float raw = 0.55f * sawAt (phase1, dt1) + 0.45f * sawAt (phase2, dt2);
                const float drive = 0.85f + 0.85f * localP;
                const float warm = std::tanh (raw * drive);
                if ((sampleIndex & 15) == 0)
                    bodyFilter.setParams (spec.bodyHz + localP * spec.formantHz * 0.95f, 0.9f, SimpleTPTFilter::Mode::Lowpass);
                sample = bodyFilter.process (warm);
                break;
            }

            case InstrumentFamily::TimpaniPerc:
            {
                const float rollHz = 3.0f + 11.0f * localP * localP;
                tremPhase += rollHz / static_cast<float> (sampleRate);
                if (tremPhase >= 1.0f)
                {
                    tremPhase -= 1.0f;
                    percEnv = 1.0f;
                }
                percEnv *= std::exp (-1.0f / (0.14f * static_cast<float> (sampleRate)));

                const float strikeFreq = freq * (1.0f + 0.20f * percEnv);
                percPhase += strikeFreq / static_cast<float> (sampleRate);
                if (percPhase >= 1.0f) percPhase -= 1.0f;

                const float drum = (std::sin (juce::MathConstants<float>::twoPi * percPhase)
                                    + 0.35f * std::sin (juce::MathConstants<float>::twoPi * 1.50f * percPhase)
                                    + 0.15f * std::sin (juce::MathConstants<float>::twoPi * 1.98f * percPhase))
                                   * percEnv;

                if ((sampleIndex & 15) == 0)
                    noiseFilter.setParams (3400.0f + 3200.0f * localP, 0.85f, SimpleTPTFilter::Mode::Highpass);
                cymbalEnv = localP * localP;
                const float cym = noiseFilter.process (noise) * cymbalEnv * 0.36f;
                sample = drum * 0.82f + cym;
                break;
            }
        }

        const float swell = 0.22f + 0.78f * (localP * localP * 0.65f + localP * 0.35f);
        const float envFollow = (1.0f - inputFollow) + inputFollow * juce::jlimit (0.15f, 1.35f, 0.25f + inputEnvNorm * 1.15f);
        const float gain = smoothedLevel * swell * envFollow * spec.baseGain;

        const float monoOut = sample * gain;
        const float panAngle = (spec.pan * 0.5f + 0.5f) * juce::MathConstants<float>::halfPi;
        outL += monoOut * std::cos (panAngle);
        outR += monoOut * std::sin (panAngle);
    }

    float getLiveLevel() const noexcept { return smoothedLevel; }
    float getLivePitchNorm() const noexcept { return currentPitchNorm; }

private:
    double sampleRate = 44100.0;
    uint32_t rngState = 12345u;

    float phase1 = 0.0f, phase2 = 0.27f, phase3 = 0.61f, phase4 = 0.83f;
    float vibPhase = 0.0f, tremPhase = 0.0f, percPhase = 0.0f;
    float percEnv = 0.0f, cymbalEnv = 0.0f;
    float smoothedLevel = 0.0f;
    float currentPitchNorm = 0.0f;

    SimpleTPTFilter bodyFilter;
    SimpleTPTFilter formantFilter;
    SimpleTPTFilter noiseFilter;
};

/**
 * Concert Grand Piano Final Chord Bank.
 * Models hammer strike transient, prompt + aftersound double decay, per-partial harmonic
 * damping, triple-string unison beating, and an explicit decay-to-silence time in seconds.
 */
class FinalChordBank
{
public:
    static constexpr int kNumChordNotes = 10;

    void prepare (double sr) noexcept
    {
        sampleRate = sr > 1000.0 ? sr : 44100.0;
        hammerFilter.prepare (sampleRate);
        hammerFilter.setParams (420.0f, 1.1f, SimpleTPTFilter::Mode::Bandpass);
        bodyLP.prepare (sampleRate);
        bodyLP.setParams (5500.0f, 0.7f, SimpleTPTFilter::Mode::Lowpass);
        reset();
    }

    void reset() noexcept
    {
        active = false;
        elapsedSinceStrike = 0.0f;
        phasesA.fill (0.0f);
        phasesB.fill (0.0f);
        phasesC.fill (0.0f);
        promptEnvs.fill (0.0f);
        tailEnvs.fill (0.0f);
        brightEnvs.fill (0.0f);
        hammerFilter.reset();
        bodyLP.reset();
        liveLevel = 0.0f;
    }

    void trigger (int rootPitchClass, bool isMinor, float decayTimeSeconds) noexcept
    {
        totalDecaySeconds = juce::jlimit (2.0f, 35.0f, decayTimeSeconds);
        chordIsMinor = isMinor;

        int shift = rootPitchClass - 4; // 4 = E
        if (shift > 6)  shift -= 12;
        if (shift < -5) shift += 12;

        const float third = isMinor ? 43.0f : 44.0f;
        const float thirdHi = isMinor ? 55.0f : 56.0f;
        const std::array<float, kNumChordNotes> kVoicing {{
            28.0f, // Root1
            35.0f, // 5th1
            40.0f, // Root2
            third, // 3rd2 (Major or Minor)
            47.0f, // 5th2
            52.0f, // Root3
            thirdHi, // 3rd3 (Major or Minor)
            59.0f, // 5th3
            64.0f, // Root4
            76.0f  // Root5
        }};

        for (int i = 0; i < kNumChordNotes; ++i)
        {
            const auto idx = static_cast<size_t> (i);
            noteFreqs[idx] = midiToHz (kVoicing[idx] + static_cast<float> (shift));

            // Stagger initial phases cleanly so the strike is rich and wide without DC spike
            phasesA[idx] = static_cast<float> (i) * 0.11f;
            phasesB[idx] = static_cast<float> (i) * 0.27f + 0.15f;
            phasesC[idx] = static_cast<float> (i) * 0.43f + 0.31f;

            promptEnvs[idx] = 1.0f;
            tailEnvs[idx]   = 1.0f;
            brightEnvs[idx] = 1.0f;

            // Acoustic piano prompt decay (fast initial drop ~0.32..0.75s)
            const float promptTau = 0.72f - 0.042f * static_cast<float> (i);
            promptCoeffs[idx] = std::exp (-1.0f / (promptTau * static_cast<float> (sampleRate)));

            // Aftersound decay scaled proportionally to user's totalDecaySeconds dial
            const float tailTau = totalDecaySeconds * (0.42f - 0.020f * static_cast<float> (i));
            tailCoeffs[idx] = std::exp (-1.0f / (juce::jmax (0.4f, tailTau) * static_cast<float> (sampleRate)));

            // Upper partials decay much faster than fundamental (classic struck piano string behavior)
            const float brightTau = juce::jmin (totalDecaySeconds * 0.32f, 1.45f - 0.09f * static_cast<float> (i));
            brightCoeffs[idx] = std::exp (-1.0f / (juce::jmax (0.12f, brightTau) * static_cast<float> (sampleRate)));
        }

        active = true;
        elapsedSinceStrike = 0.0f;
        currentChordRootPc = rootPitchClass;
    }

    void process (float& outL, float& outR) noexcept
    {
        if (! active)
        {
            liveLevel = 0.0f;
            return;
        }

        elapsedSinceStrike += 1.0f / static_cast<float> (sampleRate);

        constexpr float kGapSeconds = 0.10f;
        if (elapsedSinceStrike < kGapSeconds)
        {
            liveLevel = 0.0f;
            return;
        }

        const float t = elapsedSinceStrike - kGapSeconds;
        if (t >= totalDecaySeconds)
        {
            active = false;
            liveLevel = 0.0f;
            return;
        }

        // Fast 2.5 ms hammer strike attack
        const float attack = juce::jlimit (0.0f, 1.0f, t / 0.0025f);

        // Guaranteed smooth fade-out to exact 0.0 at totalDecaySeconds (cosine window over last 22%)
        float endFade = 1.0f;
        const float fadeStart = totalDecaySeconds * 0.78f;
        if (t > fadeStart)
        {
            const float fadeFrac = juce::jlimit (0.0f, 1.0f, (t - fadeStart) / (totalDecaySeconds - fadeStart));
            endFade = 0.5f * (1.0f + std::cos (juce::MathConstants<float>::pi * fadeFrac));
        }

        // Short acoustic soundboard & felt hammer impact noise at t = 0..25ms
        rngState = rngState * 1664525u + 1013904223u;
        const float noise = static_cast<float> ((rngState >> 9) & 0x7fffff) / static_cast<float> (0x400000) - 1.0f;
        const float thumpEnv = std::exp (-t / 0.014f);
        const float hammerThump = hammerFilter.process (noise) * thumpEnv * 0.55f;

        float sumL = hammerThump;
        float sumR = hammerThump;
        float avgEnv = 0.0f;

        for (int i = 0; i < kNumChordNotes; ++i)
        {
            const auto idx = static_cast<size_t> (i);
            const float f = noteFreqs[idx];
            const float dt = f / static_cast<float> (sampleRate);

            // Triple-string piano unison detuning (very tight ~0.3..0.9 Hz beat)
            phasesA[idx] += dt;
            phasesB[idx] += dt * 1.00055f;
            phasesC[idx] += dt * 0.99945f;
            if (phasesA[idx] >= 1.0f) phasesA[idx] -= 1.0f;
            if (phasesB[idx] >= 1.0f) phasesB[idx] -= 1.0f;
            if (phasesC[idx] >= 1.0f) phasesC[idx] -= 1.0f;

            const float pA = phasesA[idx];
            const float pB = phasesB[idx];
            const float pC = phasesC[idx];

            // Advance double-decay + harmonic brightness envelopes
            promptEnvs[idx] *= promptCoeffs[idx];
            tailEnvs[idx]   *= tailCoeffs[idx];
            brightEnvs[idx] *= brightCoeffs[idx];

            const float noteEnv = 0.46f * promptEnvs[idx] + 0.54f * tailEnvs[idx];
            const float b = brightEnvs[idx];
            const float b2 = b * b;
            const float b3 = b2 * b;

            // Piano string partials with stiff-string inharmonic stretch
            const float fund = (std::sin (juce::MathConstants<float>::twoPi * pA)
                              + std::sin (juce::MathConstants<float>::twoPi * pB)
                              + std::sin (juce::MathConstants<float>::twoPi * pC)) * 0.333f;

            // Lower notes have richer upper harmonic stack; high notes are purer bell-like
            const float upperWeight = 1.0f - 0.55f * (static_cast<float> (i) / static_cast<float> (kNumChordNotes - 1));
            const float h2 = std::sin (juce::MathConstants<float>::twoPi * (2.0008f * pA)) * (0.42f * b) * upperWeight;
            const float h3 = std::sin (juce::MathConstants<float>::twoPi * (3.0024f * pB)) * (0.28f * b2) * upperWeight;
            const float h4 = std::sin (juce::MathConstants<float>::twoPi * (4.0052f * pC)) * (0.18f * b2) * upperWeight;
            const float h5 = std::sin (juce::MathConstants<float>::twoPi * (5.0095f * pA)) * (0.12f * b3) * upperWeight;
            const float h6 = std::sin (juce::MathConstants<float>::twoPi * (6.0150f * pB)) * (0.07f * b3) * upperWeight;

            // Weight slightly heavier on middle/lower octaves like a real Steinway grand chord
            const float registerWeight = (i == 0) ? 0.85f : (i >= 8 ? 0.68f : 1.0f);
            const float voiceSample = (fund + h2 + h3 + h4 + h5 + h6) * noteEnv * registerWeight;
            avgEnv += noteEnv;

            // Natural piano stereo spread (bass slightly left, treble slightly right)
            const float pan = -0.45f + 0.90f * (static_cast<float> (i) / static_cast<float> (kNumChordNotes - 1));
            const float panAng = (pan * 0.5f + 0.5f) * juce::MathConstants<float>::halfPi;

            sumL += voiceSample * std::cos (panAng);
            sumR += voiceSample * std::sin (panAng);
        }

        // Soundboard lowpass opens sharply on strike and warms smoothly as strings decay
        const float avgBright = brightEnvs[2];
        const float lpCutoff = 650.0f + 5600.0f * (avgBright * avgBright);
        if ((static_cast<int> (t * 2000.0f) & 3) == 0)
            bodyLP.setParams (lpCutoff, 0.72f, SimpleTPTFilter::Mode::Lowpass);

        const float masterScale = 0.28f * attack * endFade;
        const float pianoL = bodyLP.process (sumL) * masterScale;
        const float pianoR = sumR * masterScale * (0.65f + 0.35f * avgBright);

        outL += std::tanh (pianoL * 1.15f);
        outR += std::tanh (pianoR * 1.15f);

        liveLevel = juce::jlimit (0.0f, 1.0f, (avgEnv / static_cast<float> (kNumChordNotes)) * endFade * 1.15f);
    }

    bool isActive() const noexcept { return active; }
    float getLiveLevel() const noexcept { return liveLevel; }
    int getRootPitchClass() const noexcept { return currentChordRootPc; }
    bool isMinorChord() const noexcept { return chordIsMinor; }

private:
    double sampleRate = 44100.0;
    uint32_t rngState = 98765u;
    bool active = false;
    float elapsedSinceStrike = 0.0f;
    float totalDecaySeconds = 8.0f;
    float liveLevel = 0.0f;
    int currentChordRootPc = 4; // E
    bool chordIsMinor = false;

    std::array<float, kNumChordNotes> noteFreqs {};
    std::array<float, kNumChordNotes> phasesA {};
    std::array<float, kNumChordNotes> phasesB {};
    std::array<float, kNumChordNotes> phasesC {};
    std::array<float, kNumChordNotes> promptEnvs {};
    std::array<float, kNumChordNotes> tailEnvs {};
    std::array<float, kNumChordNotes> brightEnvs {};
    std::array<float, kNumChordNotes> promptCoeffs {};
    std::array<float, kNumChordNotes> tailCoeffs {};
    std::array<float, kNumChordNotes> brightCoeffs {};

    SimpleTPTFilter hammerFilter;
    SimpleTPTFilter bodyLP;
};

} // namespace ditl

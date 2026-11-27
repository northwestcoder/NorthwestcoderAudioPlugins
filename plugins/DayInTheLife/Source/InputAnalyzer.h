#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace ditl
{

struct SimpleTPTFilter
{
    enum class Mode { Lowpass, Bandpass, Highpass };

    void prepare (double sr) noexcept
    {
        sampleRate = sr > 1000.0 ? sr : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        ic1eq = 0.0f;
        ic2eq = 0.0f;
    }

    void setParams (float cutoffHz, float q, Mode m) noexcept
    {
        mode = m;
        const float maxCut = static_cast<float> (sampleRate) * 0.42f;
        const float fc = juce::jlimit (20.0f, maxCut, cutoffHz);
        const float safeQ = juce::jlimit (0.3f, 12.0f, q);
        g = std::tan (juce::MathConstants<float>::pi * fc / static_cast<float> (sampleRate));
        k = 1.0f / safeQ;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float process (float v0) noexcept
    {
        const float v3 = v0 - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;

        switch (mode)
        {
            case Mode::Lowpass:  return v2;
            case Mode::Bandpass: return v1;
            case Mode::Highpass: return v0 - k * v1 - v2;
        }
        return v2;
    }

private:
    double sampleRate = 44100.0;
    Mode mode = Mode::Lowpass;
    float g = 0.1f, k = 1.0f, a1 = 0.5f, a2 = 0.1f, a3 = 0.01f;
    float ic1eq = 0.0f, ic2eq = 0.0f;
};

/**
 * Tracks live input RMS envelope, brightness, fundamental pitch (via lightweight YIN/CMNDF),
 * and generates an Abbey Road ADT + pitch-smeared input wash to blend with the orchestra.
 */
class InputAnalyzer
{
public:
    static constexpr int kAnalysisBufferSize = 2048;
    static constexpr int kMaxAdtDelaySamples = 16384;

    void prepare (double sr) noexcept
    {
        sampleRate = sr > 1000.0 ? sr : 44100.0;

        fastAttackCoeff  = std::exp (-1.0f / (0.008f * static_cast<float> (sampleRate)));
        fastReleaseCoeff = std::exp (-1.0f / (0.160f * static_cast<float> (sampleRate)));
        slowReleaseCoeff = std::exp (-1.0f / (0.850f * static_cast<float> (sampleRate)));
        brightCoeff      = std::exp (-2.0f * juce::MathConstants<float>::pi * 1200.0f / static_cast<float> (sampleRate));

        adtLeft.fill (0.0f);
        adtRight.fill (0.0f);
        analysisRing.fill (0.0f);

        adtWritePos = 0;
        analysisWritePos = 0;
        samplesSincePitchUpdate = 0;

        fastEnv = 0.0f;
        slowEnv = 0.0f;
        lpState = 0.0f;
        lpEnergy = 0.0f;
        hpEnergy = 0.0f;
        brightness = 0.35f;

        // Default to E2 (MIDI 40, ~82.4 Hz) so unpitched/silent start feels authentically "Day in the Life"
        detectedMidi = 40.0f;
        smoothedMidi = 40.0f;
        pitchConfidence = 0.0f;
        adtLfoPhase = 0.0;
        shifterPhase = 0.0f;
    }

    void reset() noexcept
    {
        adtLeft.fill (0.0f);
        adtRight.fill (0.0f);
        analysisRing.fill (0.0f);
        fastEnv = 0.0f;
        slowEnv = 0.0f;
        pitchConfidence = 0.0f;
        adtLfoPhase = 0.0;
        shifterPhase = 0.0f;
    }

    void processSample (float inL, float inR, float buildProgress, float& outWashL, float& outWashR) noexcept
    {
        const float mono = 0.5f * (inL + inR);
        const float absMono = std::abs (mono);

        // Dual-stage envelope follower
        if (absMono > fastEnv)
            fastEnv = fastAttackCoeff * fastEnv + (1.0f - fastAttackCoeff) * absMono;
        else
            fastEnv = fastReleaseCoeff * fastEnv + (1.0f - fastReleaseCoeff) * absMono;

        if (absMono > slowEnv)
            slowEnv = fastAttackCoeff * slowEnv + (1.0f - fastAttackCoeff) * absMono;
        else
            slowEnv = slowReleaseCoeff * slowEnv + (1.0f - slowReleaseCoeff) * absMono;

        // Spectral tilt / brightness estimator around 1.2 kHz
        lpState = brightCoeff * lpState + (1.0f - brightCoeff) * mono;
        const float hp = mono - lpState;
        lpEnergy = 0.995f * lpEnergy + 0.005f * (lpState * lpState);
        hpEnergy = 0.995f * hpEnergy + 0.005f * (hp * hp);
        const float totalE = lpEnergy + hpEnergy + 1.0e-9f;
        brightness = juce::jlimit (0.0f, 1.0f, hpEnergy / totalE);

        // Record into ring for periodic pitch estimation
        analysisRing[static_cast<size_t> (analysisWritePos)] = mono;
        analysisWritePos = (analysisWritePos + 1) & (kAnalysisBufferSize - 1);

        if (++samplesSincePitchUpdate >= 512)
        {
            samplesSincePitchUpdate = 0;
            updatePitchEstimate();
        }

        // Smooth MIDI pitch target
        smoothedMidi += 0.0005f * (detectedMidi - smoothedMidi);

        // Write input into stereo ADT / varispeed shimmer ring buffer
        adtLeft[static_cast<size_t> (adtWritePos)]  = inL;
        adtRight[static_cast<size_t> (adtWritePos)] = inR;

        // ADT modulated delay (16-38 ms) + octave-up / fifth varispeed dual-tap grain
        const double lfoInc = juce::MathConstants<double>::twoPi * (0.28 + 1.1 * buildProgress) / sampleRate;
        adtLfoPhase += lfoInc;
        if (adtLfoPhase >= juce::MathConstants<double>::twoPi)
            adtLfoPhase -= juce::MathConstants<double>::twoPi;

        const float wobble = static_cast<float> (std::sin (adtLfoPhase));
        const float baseMs = 18.0f + 14.0f * buildProgress;
        const float delaySampL = (baseMs + 4.5f * wobble) * 0.001f * static_cast<float> (sampleRate);
        const float delaySampR = (baseMs - 4.5f * wobble + 3.0f) * 0.001f * static_cast<float> (sampleRate);

        const float adtL = readRingLinear (adtLeft, delaySampL);
        const float adtR = readRingLinear (adtRight, delaySampR);

        // Simple dual-tap octave-up varispeed smear (only blended in as crescendo climbs)
        const float grainSize = 0.055f * static_cast<float> (sampleRate);
        shifterPhase += 1.0f / grainSize; // +1 octave read rate (2x write rate -> advance 1 sample extra per sample)
        if (shifterPhase >= 1.0f)
            shifterPhase -= 1.0f;

        const float phaseA = shifterPhase;
        const float phaseB = phaseA >= 0.5f ? phaseA - 0.5f : phaseA + 0.5f;
        const float winA = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * phaseA));
        const float winB = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * phaseB));

        const float delA = 32.0f + (1.0f - phaseA) * grainSize;
        const float delB = 32.0f + (1.0f - phaseB) * grainSize;

        const float octL = readRingLinear (adtLeft, delA) * winA + readRingLinear (adtLeft, delB) * winB;
        const float octR = readRingLinear (adtRight, delA) * winA + readRingLinear (adtRight, delB) * winB;

        const float octAmount = 0.35f * buildProgress * buildProgress;
        outWashL = adtL * 0.65f + octL * octAmount;
        outWashR = adtR * 0.65f + octR * octAmount;

        adtWritePos = (adtWritePos + 1) & (kMaxAdtDelaySamples - 1);
    }

    float getFastEnv() const noexcept { return fastEnv; }
    float getSlowEnv() const noexcept { return slowEnv; }
    float getBrightness() const noexcept { return brightness; }
    float getSmoothedMidi() const noexcept { return smoothedMidi; }
    float getPitchConfidence() const noexcept { return pitchConfidence; }

    int getDetectedPitchClass() const noexcept
    {
        const int midiInt = juce::roundToInt (smoothedMidi);
        return ((midiInt % 12) + 12) % 12;
    }

private:
    float readRingLinear (const std::array<float, kMaxAdtDelaySamples>& buf, float delaySamples) const noexcept
    {
        const float safeDelay = juce::jlimit (1.0f, static_cast<float> (kMaxAdtDelaySamples - 4), delaySamples);
        const int intDelay = static_cast<int> (safeDelay);
        const float frac = safeDelay - static_cast<float> (intDelay);

        const int idx0 = (adtWritePos - intDelay) & (kMaxAdtDelaySamples - 1);
        const int idx1 = (idx0 - 1) & (kMaxAdtDelaySamples - 1);
        return buf[static_cast<size_t> (idx0)] * (1.0f - frac) + buf[static_cast<size_t> (idx1)] * frac;
    }

    void updatePitchEstimate() noexcept
    {
        // Only run pitch detection when there is meaningful signal (-52 dB threshold)
        if (fastEnv < 0.0025f)
        {
            pitchConfidence *= 0.90f;
            return;
        }

        // Downsampled 2x YIN difference function over ~65 Hz .. 660 Hz
        constexpr int kWindow = 512; // 1024 real samples at 2x decimation
        const int minLag = juce::jmax (8, static_cast<int> (sampleRate / (2.0 * 660.0)));
        const int maxLag = juce::jmin (480, static_cast<int> (sampleRate / (2.0 * 62.0)));
        if (maxLag <= minLag + 4)
            return;

        auto sampleAt = [this] (int backIdx) noexcept -> float
        {
            const int idx = (analysisWritePos - 1 - backIdx * 2) & (kAnalysisBufferSize - 1);
            return analysisRing[static_cast<size_t> (idx)];
        };

        float runningSum = 0.0f;
        float bestCmndf = 1.0f;
        int bestLag = -1;

        for (int tau = 1; tau <= maxLag; ++tau)
        {
            float diffSum = 0.0f;
            for (int j = 0; j < kWindow; j += 2)
            {
                const float d = sampleAt (j) - sampleAt (j + tau);
                diffSum += d * d;
            }

            runningSum += diffSum;
            const float cmndf = (runningSum > 1.0e-8f) ? (diffSum * static_cast<float> (tau) / runningSum) : 1.0f;

            if (tau >= minLag && cmndf < bestCmndf)
            {
                bestCmndf = cmndf;
                bestLag = tau;
            }
        }

        if (bestLag > 0 && bestCmndf < 0.28f)
        {
            const float freq = static_cast<float> (sampleRate) / (2.0f * static_cast<float> (bestLag));
            const float midi = 69.0f + 12.0f * std::log2 (freq / 440.0f);
            if (std::isfinite (midi) && midi >= 28.0f && midi <= 88.0f)
            {
                detectedMidi = midi;
                pitchConfidence = juce::jlimit (0.0f, 1.0f, 1.0f - bestCmndf * 2.5f);
            }
        }
        else
        {
            pitchConfidence *= 0.92f;
        }
    }

    double sampleRate = 44100.0;
    float fastAttackCoeff = 0.99f;
    float fastReleaseCoeff = 0.999f;
    float slowReleaseCoeff = 0.9999f;
    float brightCoeff = 0.85f;

    std::array<float, kMaxAdtDelaySamples> adtLeft {};
    std::array<float, kMaxAdtDelaySamples> adtRight {};
    std::array<float, kAnalysisBufferSize> analysisRing {};

    int adtWritePos = 0;
    int analysisWritePos = 0;
    int samplesSincePitchUpdate = 0;

    float fastEnv = 0.0f;
    float slowEnv = 0.0f;
    float lpState = 0.0f;
    float lpEnergy = 0.0f;
    float hpEnergy = 0.0f;
    float brightness = 0.35f;

    float detectedMidi = 40.0f;
    float smoothedMidi = 40.0f;
    float pitchConfidence = 0.0f;

    double adtLfoPhase = 0.0;
    float shifterPhase = 0.0f;
};

} // namespace ditl

#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "MusicalScale.h"
#include "NoteModel.h"

namespace pitchcraft
{

/**
    Fast FFT-accelerated YIN pitch analyzer & melodyne-style note segmenter.
    Designed to analyze multi-minute vocal tracks in < 1 second on a background thread.
*/
class AudioAnalyzer
{
public:
    static constexpr int kHopSize = 256;       // ~5.33 ms at 48 kHz
    static constexpr int kFftOrder = 11;       // 2048 samples (~42.67 ms at 48 kHz)
    static constexpr int kWindowSize = 1 << kFftOrder;
    static constexpr int kHalfWin = kWindowSize / 2;

    struct Result
    {
        double sampleRate = 48000.0;
        int hopSize = kHopSize;
        int64_t totalSamples = 0;
        std::vector<PitchFrame> frames;
        std::vector<NoteBlob> notes;
        KeyDetectionResult detectedKey;
    };

    /** Fast single-frame YIN pitch estimation for both offline and live tracking. */
    static void analyzeFrameYIN (const float* monoSamples, int numAvailable, double sampleRate,
                                 const juce::dsp::FFT& fft,
                                 std::vector<float>& scratchA,
                                 std::vector<float>& scratchB,
                                 std::vector<float>& diffBuf,
                                 float& outHz, float& outClarity, float& outRms) noexcept
    {
        outHz = 0.0f;
        outClarity = 0.0f;

        if (numAvailable < kWindowSize)
        {
            outRms = 0.0f;
            return;
        }

        double energy = 0.0;
        for (int i = 0; i < kWindowSize; ++i)
            energy += static_cast<double> (monoSamples[i]) * static_cast<double> (monoSamples[i]);
        outRms = static_cast<float> (std::sqrt (energy / static_cast<double> (kWindowSize)));

        if (outRms < 0.0025f)
            return;

        // Prefix sum of squares for O(1) window energy terms
        double cumSq[kWindowSize + 1];
        cumSq[0] = 0.0;
        for (int i = 0; i < kWindowSize; ++i)
        {
            const double v = static_cast<double> (monoSamples[i]);
            cumSq[i + 1] = cumSq[i] + v * v;
        }

        // Cross-correlation of x[0..kHalfWin-1] with x[0..kWindowSize-1] via FFT:
        // R[tau] = sum_{j=0}^{M-1} x[j] * x[j + tau]
        // Compute IFFT( conj(FFT(x_first_half)) * FFT(x_full) )
        std::fill (scratchA.begin(), scratchA.end(), 0.0f);
        std::fill (scratchB.begin(), scratchB.end(), 0.0f);
        std::copy (monoSamples, monoSamples + kHalfWin, scratchA.begin());
        std::copy (monoSamples, monoSamples + kWindowSize, scratchB.begin());

        fft.performRealOnlyForwardTransform (scratchA.data(), true);
        fft.performRealOnlyForwardTransform (scratchB.data(), true);

        const int numBins = kWindowSize / 2 + 1;
        for (int k = 0; k < numBins; ++k)
        {
            const float ar = scratchA[static_cast<size_t> (2 * k)];
            const float ai = scratchA[static_cast<size_t> (2 * k + 1)];
            const float br = scratchB[static_cast<size_t> (2 * k)];
            const float bi = scratchB[static_cast<size_t> (2 * k + 1)];
            // conj(A) * B
            scratchA[static_cast<size_t> (2 * k)]     = ar * br + ai * bi;
            scratchA[static_cast<size_t> (2 * k + 1)] = ar * bi - ai * br;
        }
        fft.performRealOnlyInverseTransform (scratchA.data());

        // Min/max lag bounds for 55 Hz .. 1100 Hz
        const int minLag = std::max (8, static_cast<int> (std::floor (sampleRate / 1100.0)));
        const int maxLag = std::min (kHalfWin - 2, static_cast<int> (std::ceil (sampleRate / 55.0)));
        if (maxLag <= minLag + 2)
            return;

        const double e0 = cumSq[kHalfWin];
        diffBuf[0] = 0.0f;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            const double eTau = cumSq[tau + kHalfWin] - cumSq[tau];
            const double acf = static_cast<double> (scratchA[static_cast<size_t> (tau)]);
            const double d = std::max (0.0, e0 + eTau - 2.0 * acf);
            diffBuf[static_cast<size_t> (tau)] = static_cast<float> (d);
        }

        // Cumulative Mean Normalized Difference Function (CMNDF)
        double runningSum = 0.0;
        int bestTau = -1;
        float bestVal = 1.0f;

        // First accumulate up to minLag so CMNDF denominator is exact
        for (int tau = 1; tau < minLag; ++tau)
            runningSum += diffBuf[static_cast<size_t> (tau)];

        static constexpr float kYinThreshold = 0.18f;
        int firstBelow = -1;
        std::vector<float> cmndf (static_cast<size_t> (maxLag + 1), 1.0f);

        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            runningSum += diffBuf[static_cast<size_t> (tau)];
            const float val = (runningSum > 1.0e-12)
                                  ? static_cast<float> (diffBuf[static_cast<size_t> (tau)] * static_cast<double> (tau) / runningSum)
                                  : 1.0f;
            cmndf[static_cast<size_t> (tau)] = val;

            if (val < bestVal)
            {
                bestVal = val;
                bestTau = tau;
            }
            if (firstBelow < 0 && val < kYinThreshold)
            {
                // Walk to local minimum
                firstBelow = tau;
            }
            else if (firstBelow >= 0 && val > cmndf[static_cast<size_t> (tau - 1)])
            {
                bestTau = tau - 1;
                bestVal = cmndf[static_cast<size_t> (bestTau)];
                break;
            }
        }

        if (bestTau <= minLag || bestTau >= maxLag || bestVal > 0.42f)
            return;

        // Parabolic interpolation around bestTau
        const float y0 = cmndf[static_cast<size_t> (bestTau - 1)];
        const float y1 = cmndf[static_cast<size_t> (bestTau)];
        const float y2 = cmndf[static_cast<size_t> (bestTau + 1)];
        const float denom = 2.0f * (y0 - 2.0f * y1 + y2);
        float shift = 0.0f;
        if (std::abs (denom) > 1.0e-9f)
            shift = juce::jlimit (-0.5f, 0.5f, (y0 - y2) / denom);

        const float refinedTau = static_cast<float> (bestTau) + shift;
        if (refinedTau > 1.0f)
        {
            outHz = static_cast<float> (sampleRate / static_cast<double> (refinedTau));
            outClarity = juce::jlimit (0.0f, 1.0f, 1.0f - bestVal);
        }
    }

    static Result analyzeAudioBuffer (const juce::AudioBuffer<float>& buffer,
                                      double sampleRate,
                                      std::atomic<float>* progressOut = nullptr,
                                      std::atomic<bool>* shouldCancel = nullptr)
    {
        Result res;
        res.sampleRate = sampleRate;
        res.hopSize = kHopSize;
        res.totalSamples = buffer.getNumSamples();

        const int numSamples = buffer.getNumSamples();
        const int numCh = buffer.getNumChannels();
        if (numSamples < kWindowSize || numCh == 0)
            return res;

        // Build mono analysis mix
        std::vector<float> mono (static_cast<size_t> (numSamples), 0.0f);
        const float chScale = 1.0f / static_cast<float> (numCh);
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* src = buffer.getReadPointer (ch);
            for (int i = 0; i < numSamples; ++i)
                mono[static_cast<size_t> (i)] += src[i] * chScale;
        }

        const int numFrames = std::max (0, (numSamples - kWindowSize) / kHopSize + 1);
        res.frames.resize (static_cast<size_t> (numFrames));

        juce::dsp::FFT fft (kFftOrder);
        std::vector<float> scratchA (static_cast<size_t> (2 * kWindowSize), 0.0f);
        std::vector<float> scratchB (static_cast<size_t> (2 * kWindowSize), 0.0f);
        std::vector<float> diffBuf (static_cast<size_t> (kWindowSize), 0.0f);

        for (int f = 0; f < numFrames; ++f)
        {
            if (shouldCancel != nullptr && shouldCancel->load (std::memory_order_relaxed))
                return res;

            if (progressOut != nullptr && (f & 63) == 0)
                progressOut->store (0.85f * static_cast<float> (f) / static_cast<float> (std::max (1, numFrames)),
                                    std::memory_order_relaxed);

            const int start = f * kHopSize;
            float hz = 0.0f, clarity = 0.0f, rms = 0.0f;
            analyzeFrameYIN (mono.data() + start, numSamples - start, sampleRate,
                             fft, scratchA, scratchB, diffBuf, hz, clarity, rms);

            auto& fr = res.frames[static_cast<size_t> (f)];
            fr.sampleCenter = static_cast<double> (start + kWindowSize / 2);
            fr.rms = rms;
            fr.clarity = clarity;
            fr.voiced = (hz >= 55.0f && hz <= 1100.0f && clarity >= 0.62f && rms >= 0.004f);
            fr.midiPitch = fr.voiced ? hzToMidi (hz) : 0.0f;
        }

        // 1) Bridge short 1-2 frame unvoiced dropouts inside steady notes
        for (int f = 2; f + 2 < numFrames; ++f)
        {
            auto& cur = res.frames[static_cast<size_t> (f)];
            if (! cur.voiced && cur.rms >= 0.004f)
            {
                const auto& prev = res.frames[static_cast<size_t> (f - 1)];
                const auto& next = res.frames[static_cast<size_t> (f + 1)];
                if (prev.voiced && next.voiced && std::abs (prev.midiPitch - next.midiPitch) < 1.5f)
                {
                    cur.voiced = true;
                    cur.midiPitch = 0.5f * (prev.midiPitch + next.midiPitch);
                    cur.clarity = 0.65f;
                }
            }
        }

        // 2) Octave-jump & single-frame outlier smoothing
        smoothOctaveErrors (res.frames);

        // 3) Segment frames into individual NoteBlobs
        segmentNotes (res);

        // 3b) Separate slow pitch drift from vibrato per note
        for (const auto& n : res.notes)
            computeSlowTrendForNote (res.frames, n, sampleRate, kHopSize);

        // 4) Auto-detect key
        std::array<double, 12> hist {};
        for (const auto& n : res.notes)
        {
            const int pc = ((static_cast<int> (std::round (n.detectedMidi)) % 12) + 12) % 12;
            const double durSec = static_cast<double> (n.getOrigDuration()) / sampleRate;
            hist[static_cast<size_t> (pc)] += durSec * static_cast<double> (n.peakRms + 0.05f);
        }
        res.detectedKey = detectKeyFromHistogram (hist);

        if (progressOut != nullptr)
            progressOut->store (1.0f, std::memory_order_relaxed);

        return res;
    }

private:
    static void smoothOctaveErrors (std::vector<PitchFrame>& frames)
    {
        const int n = static_cast<int> (frames.size());
        if (n < 5) return;

        // First pass: pull isolated octave flips toward local 5-frame median
        std::vector<float> smoothed (static_cast<size_t> (n), 0.0f);
        for (int i = 0; i < n; ++i)
        {
            if (! frames[static_cast<size_t> (i)].voiced)
                continue;

            std::vector<float> win;
            for (int k = std::max (0, i - 3); k <= std::min (n - 1, i + 3); ++k)
                if (frames[static_cast<size_t> (k)].voiced)
                    win.push_back (frames[static_cast<size_t> (k)].midiPitch);

            if (win.size() >= 3)
            {
                std::sort (win.begin(), win.end());
                const float med = win[win.size() / 2];
                float p = frames[static_cast<size_t> (i)].midiPitch;
                if (std::abs ((p + 12.0f) - med) < 1.5f) p += 12.0f;
                else if (std::abs ((p - 12.0f) - med) < 1.5f) p -= 12.0f;
                smoothed[static_cast<size_t> (i)] = p;
            }
            else
            {
                smoothed[static_cast<size_t> (i)] = frames[static_cast<size_t> (i)].midiPitch;
            }
        }

        for (int i = 0; i < n; ++i)
            if (frames[static_cast<size_t> (i)].voiced)
                frames[static_cast<size_t> (i)].midiPitch = smoothed[static_cast<size_t> (i)];
    }

    static void segmentNotes (Result& res)
    {
        const int numFrames = static_cast<int> (res.frames.size());
        if (numFrames == 0) return;

        const double frameDurSec = static_cast<double> (kHopSize) / res.sampleRate;
        const int minNoteFrames = std::max (5, static_cast<int> (std::round (0.048 / frameDurSec))); // ~48 ms min note
        const int pitchChangeHold = std::max (3, static_cast<int> (std::round (0.032 / frameDurSec)));

        auto finalizeNote = [&] (int fStart, int fEnd)
        {
            if (fEnd - fStart < minNoteFrames)
                return;

            std::vector<float> pitches;
            float peakRms = 0.0f;
            for (int f = fStart; f < fEnd; ++f)
            {
                const auto& fr = res.frames[static_cast<size_t> (f)];
                if (fr.voiced)
                    pitches.push_back (fr.midiPitch);
                peakRms = std::max (peakRms, fr.rms);
            }
            if (pitches.size() < 3)
                return;

            std::sort (pitches.begin(), pitches.end());
            const float medianMidi = pitches[pitches.size() / 2];

            NoteBlob blob;
            blob.startFrame = fStart;
            blob.endFrame = fEnd;
            blob.origStartSample = std::max<int64_t> (0, static_cast<int64_t> (fStart) * kHopSize);
            blob.origEndSample = std::min<int64_t> (res.totalSamples,
                                                    static_cast<int64_t> (fEnd) * kHopSize + kHopSize);
            blob.editStartSample = blob.origStartSample;
            blob.editEndSample = blob.origEndSample;
            blob.detectedMidi = medianMidi;
            blob.peakRms = peakRms;
            res.notes.push_back (std::move (blob));
        };

        int curStart = -1;
        float runningSum = 0.0f;
        int runningCount = 0;
        int deviateCount = 0;
        float prevPeakRms = 0.0f;
        bool sawDip = false;

        for (int f = 0; f < numFrames; ++f)
        {
            const auto& fr = res.frames[static_cast<size_t> (f)];

            if (! fr.voiced)
            {
                if (curStart >= 0)
                {
                    finalizeNote (curStart, f);
                    curStart = -1;
                    runningSum = 0.0f;
                    runningCount = 0;
                    deviateCount = 0;
                    prevPeakRms = 0.0f;
                    sawDip = false;
                }
                continue;
            }

            if (curStart < 0)
            {
                curStart = f;
                runningSum = fr.midiPitch;
                runningCount = 1;
                deviateCount = 0;
                prevPeakRms = fr.rms;
                sawDip = false;
                continue;
            }

            const float curCenter = runningSum / static_cast<float> (runningCount);
            const float pitchDiff = std::abs (fr.midiPitch - curCenter);

            // Detect syllable re-attack (amplitude dip followed by strong re-rise)
            prevPeakRms = std::max (prevPeakRms * 0.96f, fr.rms);
            if (fr.rms < prevPeakRms * 0.38f && (f - curStart) >= minNoteFrames)
                sawDip = true;

            const bool reAttack = sawDip && (f > 0) && (fr.rms > res.frames[static_cast<size_t> (f - 1)].rms * 1.45f) && (fr.rms > 0.015f);

            if (pitchDiff > 0.90f)
                ++deviateCount;
            else
                deviateCount = 0;

            if (deviateCount >= pitchChangeHold)
            {
                const int splitAt = std::max (curStart + 1, f - pitchChangeHold + 1);
                finalizeNote (curStart, splitAt);
                curStart = splitAt;
                runningSum = 0.0f;
                runningCount = 0;
                for (int k = curStart; k <= f; ++k)
                {
                    if (res.frames[static_cast<size_t> (k)].voiced)
                    {
                        runningSum += res.frames[static_cast<size_t> (k)].midiPitch;
                        ++runningCount;
                    }
                }
                if (runningCount == 0)
                {
                    runningSum = fr.midiPitch;
                    runningCount = 1;
                }
                deviateCount = 0;
                prevPeakRms = fr.rms;
                sawDip = false;
            }
            else if (reAttack && (f - curStart) >= minNoteFrames)
            {
                finalizeNote (curStart, f);
                curStart = f;
                runningSum = fr.midiPitch;
                runningCount = 1;
                deviateCount = 0;
                prevPeakRms = fr.rms;
                sawDip = false;
            }
            else
            {
                runningSum += fr.midiPitch;
                ++runningCount;
            }
        }

        if (curStart >= 0)
            finalizeNote (curStart, numFrames);
    }
};

} // namespace pitchcraft

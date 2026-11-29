#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "AudioAnalyzer.h"
#include "MusicalScale.h"
#include "NoteModel.h"

namespace pitchcraft
{

/**
    Stereo Melodyne-Inspired Phase Vocoder Engine:
    1. Transient Detection & Phase Reset (keeps plosives/consonants crisp, prevents 42ms FFT smearing).
    2. Intra-Frame Harmonic vs. Breath/Sibilance Separation (harmonic peaks shift pitch; broadband
       breath/aspiration & sibilance stay unpitched at their original frequencies — no chirpy noise).
    3. True-Envelope Iterative Cepstral Formant Tracking (4-iteration Roebel true envelope rides across
       harmonic peaks instead of sagging into valleys, preserving natural throat/chest resonance).
    4. Independent Pitch Drift & Vibrato modulation per note and globally.
    5. Supports both time-warped GRID playback and real-time LIVE Auto-Tune mode.
*/
class PhaseVocoderEngine
{
public:
    static constexpr int kFftOrder = 11;              // 2048
    static constexpr int kFftSize  = 1 << kFftOrder;  // 2048
    static constexpr int kNumBins  = kFftSize / 2 + 1;
    static constexpr int kHopSyn   = 256;             // 8x overlap
    static constexpr int kRefDelta = 128;             // Analysis delta for instantaneous freq
    static constexpr float kPi     = 3.14159265358979323846f;
    static constexpr float kTwoPi  = 6.28318530717958647692f;
    static constexpr float kColaNorm = 3.0f;          // Sum(hann^2) for 8x overlap

    PhaseVocoderEngine()
        : fft (kFftOrder),
          yinFft (kFftOrder)
    {
        window.resize (kFftSize);
        for (int i = 0; i < kFftSize; ++i)
            window[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (kTwoPi * static_cast<float> (i) / static_cast<float> (kFftSize)));

        for (size_t ch = 0; ch < 2; ++ch)
        {
            olaOut[ch].assign (kFftSize * 4, 0.0f);
            liveInRing[ch].assign (kFftSize * 4, 0.0f);
            specA[ch].assign (kFftSize * 2, 0.0f);
            specB[ch].assign (kFftSize * 2, 0.0f);
            outSpec[ch].assign (kFftSize * 2, 0.0f);
            magB[ch].assign (kNumBins, 0.0f);
            phaseB[ch].assign (kNumBins, 0.0f);
            excHarm[ch].assign (kNumBins, 0.0f);
            noiseMag[ch].assign (kNumBins, 0.0f);
        }

        magMid.assign (kNumBins, 0.0f);
        harmMask.assign (kNumBins, 1.0f);
        logSpecOrig.assign (kNumBins, 0.0f);
        logSpecWork.assign (kNumBins, 0.0f);
        outHarmMag.assign (kNumBins, 0.0f);
        instFreq.assign (kNumBins, 0.0f);
        synPhase.assign (kNumBins, 0.0f);
        nextSynPhase.assign (kNumBins, 0.0f);
        cepstrumBuf.assign (kFftSize * 2, 0.0f);
        envBuf.assign (kNumBins, 1.0f);
        peakBinForBin.assign (kNumBins, 0);
        isPeak.assign (kNumBins, 0);

        yinScratchA.assign (kFftSize * 2, 0.0f);
        yinScratchB.assign (kFftSize * 2, 0.0f);
        yinDiffBuf.assign (kFftSize, 0.0f);
        liveMonoWin.assign (kFftSize, 0.0f);
    }

    void prepare (double newSampleRate)
    {
        sampleRate = std::max (8000.0, newSampleRate);
        reset();
    }

    void reset()
    {
        for (size_t ch = 0; ch < 2; ++ch)
        {
            std::fill (olaOut[ch].begin(), olaOut[ch].end(), 0.0f);
            std::fill (liveInRing[ch].begin(), liveInRing[ch].end(), 0.0f);
        }
        std::fill (synPhase.begin(), synPhase.end(), 0.0f);
        olaWritePos = kFftSize;
        olaReadPos = 0;
        hopAccum = 0;
        liveWritePos = 0;
        liveHopAccum = 0;
        smoothedPitchRatio = 1.0f;
        smoothedFormantRatio = 1.0f;
        liveDetectedMidi = 0.0f;
        liveCorrectedMidi = 0.0f;
        liveSlowMidi = 0.0f;
        liveVoiced = false;
        wasTransparent = true;
        transientCooldown = 0;
    }

    /**
        Renders `numSamples` from `sourceAudio` using time-warped GRID `snapshot` starting at `editSampleCursor`.
        Advances `editSampleCursor` in place.
    */
    void renderGridBlock (const juce::AudioBuffer<float>& sourceAudio,
                          const EngineSnapshot& snapshot,
                          int64_t& editSampleCursor,
                          bool loopEnabled,
                          int64_t loopStartSample,
                          int64_t loopEndSample,
                          float globalPitchSt,
                          float globalDriftScale,
                          float globalVibratoScale,
                          float globalFormantSt,
                          juce::AudioBuffer<float>& destBuffer,
                          int numSamples)
    {
        const int outCh = std::min (2, destBuffer.getNumChannels());
        const int srcCh = sourceAudio.getNumChannels();
        const int64_t srcLen = sourceAudio.getNumSamples();

        if (srcCh == 0 || srcLen < kFftSize || snapshot.timeMap.empty())
        {
            destBuffer.clear();
            editSampleCursor += numSamples;
            return;
        }

        const int ringMask = static_cast<int> (olaOut[0].size()) - 1;
        const int64_t totalEditLen = std::max<int64_t> (1, snapshot.timeMap.back().editEnd);

        for (int i = 0; i < numSamples; ++i)
        {
            if (loopEnabled && loopEndSample > loopStartSample + kHopSyn)
            {
                if (editSampleCursor >= loopEndSample)
                    editSampleCursor = loopStartSample;
            }

            if (hopAccum <= 0)
            {
                double origPos = 0.0;
                float targetPitchRatio = 1.0f;
                float targetFormantRatio = 1.0f;
                float timeStretchRatio = 1.0f;
                float activeF0Hz = 180.0f;
                bool isVoiced = false;

                queryGridAt (snapshot, editSampleCursor,
                             globalPitchSt, globalDriftScale, globalVibratoScale, globalFormantSt,
                             origPos, targetPitchRatio, targetFormantRatio, timeStretchRatio, activeF0Hz, isVoiced);

                smoothedPitchRatio   += 0.55f * (targetPitchRatio - smoothedPitchRatio);
                smoothedFormantRatio += 0.55f * (targetFormantRatio - smoothedFormantRatio);

                if (editSampleCursor >= 0 && editSampleCursor < totalEditLen && origPos >= 0.0 && origPos < static_cast<double> (srcLen))
                {
                    processGridFrame (sourceAudio, origPos,
                                      smoothedPitchRatio, smoothedFormantRatio, timeStretchRatio,
                                      activeF0Hz, isVoiced);
                }
                else
                {
                    wasTransparent = true;
                }

                hopAccum = kHopSyn;
            }

            for (size_t ch = 0; ch < static_cast<size_t> (outCh); ++ch)
            {
                const float s = olaOut[ch][static_cast<size_t> (olaReadPos & ringMask)] / kColaNorm;
                destBuffer.setSample (static_cast<int> (ch), i, s);
                olaOut[ch][static_cast<size_t> (olaReadPos & ringMask)] = 0.0f;
            }
            if (destBuffer.getNumChannels() > outCh)
            {
                for (int ch = outCh; ch < destBuffer.getNumChannels(); ++ch)
                    destBuffer.setSample (ch, i, destBuffer.getSample (0, i));
            }

            ++olaReadPos;
            --hopAccum;
            ++editSampleCursor;
        }
    }

    /**
        Real-time LIVE Auto-Tune mode on incoming audio block (in-place processing).
    */
    void processLiveBlock (juce::AudioBuffer<float>& ioBuffer,
                           int numSamples,
                           int rootKey,
                           ScaleType scale,
                           float retuneSpeedMs,
                           float globalPitchSt,
                           float globalDriftScale,
                           float globalVibratoScale,
                           float globalFormantSt)
    {
        const int numCh = std::min (2, ioBuffer.getNumChannels());
        if (numCh == 0)
            return;

        const int inRingSize = static_cast<int> (liveInRing[0].size());
        const int inMask = inRingSize - 1;
        const int outMask = static_cast<int> (olaOut[0].size()) - 1;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = ioBuffer.getSample (0, i);
            const float inR = (numCh > 1) ? ioBuffer.getSample (1, i) : inL;

            liveInRing[0][static_cast<size_t> (liveWritePos & inMask)] = inL;
            liveInRing[1][static_cast<size_t> (liveWritePos & inMask)] = inR;
            ++liveWritePos;
            ++liveHopAccum;

            if (liveHopAccum >= kHopSyn)
            {
                liveHopAccum = 0;

                const int startIdx = liveWritePos - kFftSize;
                for (int n = 0; n < kFftSize; ++n)
                {
                    const int idx = (startIdx + n) & inMask;
                    liveMonoWin[static_cast<size_t> (n)] = 0.5f * (liveInRing[0][static_cast<size_t> (idx)]
                                                                 + liveInRing[1][static_cast<size_t> (idx)]);
                }

                float hz = 0.0f, clarity = 0.0f, rms = 0.0f;
                AudioAnalyzer::analyzeFrameYIN (liveMonoWin.data(), kFftSize, sampleRate,
                                                yinFft, yinScratchA, yinScratchB, yinDiffBuf,
                                                hz, clarity, rms);

                const bool voiced = (hz >= 55.0f && hz <= 1100.0f && clarity >= 0.60f && rms >= 0.004f);
                liveVoiced = voiced;

                float pitchRatio = 1.0f;
                float formantRatio = std::pow (2.0f, globalFormantSt / 12.0f);
                float activeF0 = 180.0f;

                if (voiced)
                {
                    activeF0 = hz;
                    const float midi = hzToMidi (hz);
                    liveDetectedMidi = midi;

                    if (liveSlowMidi <= 1.0f || std::abs (midi - liveSlowMidi) > 3.0f)
                        liveSlowMidi = midi;
                    else
                        liveSlowMidi += 0.12f * (midi - liveSlowMidi);

                    const int snapped = snapMidiToScale (liveSlowMidi, rootKey, scale);
                    const float targetCenter = static_cast<float> (snapped) + globalPitchSt;
                    const float driftDev = (liveSlowMidi - static_cast<float> (snapped)) * globalDriftScale;
                    const float vibDev   = (midi - liveSlowMidi) * globalVibratoScale;

                    const double hopSec = static_cast<double> (kHopSyn) / sampleRate;
                    const double tauSec = std::max (0.001, static_cast<double> (retuneSpeedMs) * 0.001);
                    const float alpha = 1.0f - static_cast<float> (std::exp (-hopSec / tauSec));

                    const float desired = targetCenter + driftDev + vibDev;
                    if (liveCorrectedMidi <= 1.0f)
                        liveCorrectedMidi = desired;
                    else
                        liveCorrectedMidi += alpha * (desired - liveCorrectedMidi);

                    pitchRatio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (liveCorrectedMidi - midi) / 12.0f));
                }
                else
                {
                    liveDetectedMidi = 0.0f;
                    liveCorrectedMidi = 0.0f;
                    liveSlowMidi = 0.0f;
                    pitchRatio = 1.0f;
                }

                smoothedPitchRatio   += 0.5f * (pitchRatio - smoothedPitchRatio);
                smoothedFormantRatio += 0.5f * (juce::jlimit (0.35f, 2.8f, formantRatio) - smoothedFormantRatio);

                processRingFrame (liveWritePos - kFftSize, smoothedPitchRatio, smoothedFormantRatio, activeF0, voiced);
            }

            const float outL = olaOut[0][static_cast<size_t> (olaReadPos & outMask)] / kColaNorm;
            const float outR = olaOut[1][static_cast<size_t> (olaReadPos & outMask)] / kColaNorm;
            olaOut[0][static_cast<size_t> (olaReadPos & outMask)] = 0.0f;
            olaOut[1][static_cast<size_t> (olaReadPos & outMask)] = 0.0f;
            ++olaReadPos;

            ioBuffer.setSample (0, i, outL);
            if (numCh > 1)
                ioBuffer.setSample (1, i, outR);
        }
    }

    float getLiveDetectedMidi() const noexcept { return liveDetectedMidi; }
    float getLiveCorrectedMidi() const noexcept { return liveCorrectedMidi; }
    bool isLiveVoiced() const noexcept { return liveVoiced; }

private:
    static inline float wrapPhase (float p) noexcept
    {
        p = std::fmod (p + kPi, kTwoPi);
        if (p < 0.0f) p += kTwoPi;
        return p - kPi;
    }

    static inline float interpArray (const std::vector<float>& arr, float idx) noexcept
    {
        const int maxIdx = static_cast<int> (arr.size()) - 1;
        if (idx <= 0.0f) return arr[0];
        if (idx >= static_cast<float> (maxIdx)) return arr[static_cast<size_t> (maxIdx)];
        const int i0 = static_cast<int> (idx);
        const float frac = idx - static_cast<float> (i0);
        return arr[static_cast<size_t> (i0)] * (1.0f - frac) + arr[static_cast<size_t> (i0 + 1)] * frac;
    }

    void queryGridAt (const EngineSnapshot& snap, int64_t editSample,
                      float globalPitchSt, float globalDriftScale, float globalVibratoScale, float globalFormantSt,
                      double& outOrigPos, float& outPitchRatio, float& outFormantRatio,
                      float& outTimeRatio, float& outF0Hz, bool& outVoiced) const noexcept
    {
        outOrigPos = static_cast<double> (editSample);
        outPitchRatio = 1.0f;
        outFormantRatio = std::pow (2.0f, globalFormantSt / 12.0f);
        outTimeRatio = 1.0f;
        outF0Hz = 180.0f;
        outVoiced = false;

        const auto& map = snap.timeMap;
        if (map.empty()) return;

        auto it = std::upper_bound (map.begin(), map.end(), editSample,
                                    [] (int64_t val, const TimeMapSegment& seg) { return val < seg.editEnd; });
        if (it == map.end())
            it = map.end() - 1;

        const auto& seg = *it;
        const double editDur = static_cast<double> (std::max<int64_t> (1, seg.editEnd - seg.editStart));
        const double origDur = static_cast<double> (std::max<int64_t> (0, seg.origEnd - seg.origStart));
        const double frac = juce::jlimit (0.0, 1.0, static_cast<double> (editSample - seg.editStart) / editDur);
        outOrigPos = static_cast<double> (seg.origStart) + frac * origDur;
        outTimeRatio = static_cast<float> (origDur / editDur);

        if (seg.noteIndex >= 0 && seg.noteIndex < static_cast<int> (snap.notes.size()))
        {
            const auto& note = snap.notes[static_cast<size_t> (seg.noteIndex)];
            const int frameIdx = juce::jlimit (0, std::max (0, static_cast<int> (snap.frames.size()) - 1),
                                               static_cast<int> (std::llround (outOrigPos / static_cast<double> (std::max (1, snap.hopSize)))));

            float origMidi = note.detectedMidi;
            float slowMidi = note.detectedMidi;
            if (! snap.frames.empty())
            {
                const auto& fr = snap.frames[static_cast<size_t> (frameIdx)];
                if (fr.voiced)
                {
                    origMidi = fr.midiPitch;
                    slowMidi = (fr.slowMidi > 1.0f) ? fr.slowMidi : fr.midiPitch;
                    outVoiced = true;
                    outF0Hz = midiToHz (origMidi);
                }
            }

            if (outVoiced)
            {
                const float driftScale = juce::jlimit (0.0f, 1.0f, note.pitchDriftScale * globalDriftScale);
                const float vibScale   = juce::jlimit (0.0f, 2.0f, note.vibratoScale * globalVibratoScale);
                const float drift = slowMidi - note.detectedMidi;
                const float vib   = origMidi - slowMidi;
                const float desiredMidi = note.detectedMidi + note.pitchOffsetSt + globalPitchSt
                                        + drift * driftScale + vib * vibScale;
                outPitchRatio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (desiredMidi - origMidi) / 12.0f));
            }

            outFormantRatio = juce::jlimit (0.35f, 2.8f,
                                            std::pow (2.0f, (note.formantShiftSt + globalFormantSt) / 12.0f));
        }
        else
        {
            outVoiced = false;
            outPitchRatio = 1.0f;
            outFormantRatio = 1.0f;
        }
    }

    void processGridFrame (const juce::AudioBuffer<float>& src, double origPos,
                           float pitchRatio, float formantRatio, float timeRatio,
                           float f0Hz, bool isVoiced)
    {
        const int srcCh = src.getNumChannels();
        const int64_t srcLen = src.getNumSamples();
        const int64_t centerB = static_cast<int64_t> (std::llround (origPos));
        const int64_t startB = centerB - kFftSize / 2;
        const int64_t startA = startB - kRefDelta;

        for (size_t ch = 0; ch < 2; ++ch)
        {
            const float* ptr = src.getReadPointer (std::min (static_cast<int> (ch), srcCh - 1));
            for (int n = 0; n < kFftSize; ++n)
            {
                const int64_t idxA = startA + n;
                const int64_t idxB = startB + n;
                const float sA = (idxA >= 0 && idxA < srcLen) ? ptr[idxA] : 0.0f;
                const float sB = (idxB >= 0 && idxB < srcLen) ? ptr[idxB] : 0.0f;
                specA[ch][static_cast<size_t> (n)] = sA * window[static_cast<size_t> (n)];
                specB[ch][static_cast<size_t> (n)] = sB * window[static_cast<size_t> (n)];
            }
            std::fill (specA[ch].begin() + kFftSize, specA[ch].end(), 0.0f);
            std::fill (specB[ch].begin() + kFftSize, specB[ch].end(), 0.0f);
        }

        synthesiseVocoderFrame (pitchRatio, formantRatio, timeRatio, f0Hz, isVoiced);
    }

    void processRingFrame (int ringStartSample,
                           float pitchRatio, float formantRatio,
                           float f0Hz, bool isVoiced)
    {
        const int inMask = static_cast<int> (liveInRing[0].size()) - 1;
        const int startB = ringStartSample;
        const int startA = startB - kRefDelta;

        for (size_t ch = 0; ch < 2; ++ch)
        {
            for (int n = 0; n < kFftSize; ++n)
            {
                const float sA = liveInRing[ch][static_cast<size_t> ((startA + n) & inMask)];
                const float sB = liveInRing[ch][static_cast<size_t> ((startB + n) & inMask)];
                specA[ch][static_cast<size_t> (n)] = sA * window[static_cast<size_t> (n)];
                specB[ch][static_cast<size_t> (n)] = sB * window[static_cast<size_t> (n)];
            }
            std::fill (specA[ch].begin() + kFftSize, specA[ch].end(), 0.0f);
            std::fill (specB[ch].begin() + kFftSize, specB[ch].end(), 0.0f);
        }

        synthesiseVocoderFrame (pitchRatio, formantRatio, 1.0f, f0Hz, isVoiced);
    }

    /**
        Roebel True-Envelope Iterative Cepstral Estimator (4 iterations).
        Rides across harmonic peaks rather than sagging into inter-harmonic valleys.
    */
    void computeTrueEnvelope (const std::vector<float>& mag, int cepCutoff)
    {
        for (int k = 0; k < kNumBins; ++k)
        {
            const float lm = std::log (std::max (mag[static_cast<size_t> (k)], 1.0e-5f));
            logSpecOrig[static_cast<size_t> (k)] = lm;
            logSpecWork[static_cast<size_t> (k)] = lm;
        }

        static constexpr int kIterations = 4;
        for (int it = 0; it < kIterations; ++it)
        {
            std::fill (cepstrumBuf.begin(), cepstrumBuf.end(), 0.0f);
            for (int k = 0; k < kNumBins; ++k)
            {
                cepstrumBuf[static_cast<size_t> (2 * k)] = logSpecWork[static_cast<size_t> (k)];
                cepstrumBuf[static_cast<size_t> (2 * k + 1)] = 0.0f;
            }
            fft.performRealOnlyInverseTransform (cepstrumBuf.data());

            for (int q = 1; q < kFftSize; ++q)
            {
                const int dist = std::min (q, kFftSize - q);
                if (dist >= cepCutoff)
                {
                    cepstrumBuf[static_cast<size_t> (q)] = 0.0f;
                }
                else
                {
                    const float w = 0.5f * (1.0f + std::cos (kPi * static_cast<float> (dist) / static_cast<float> (cepCutoff)));
                    cepstrumBuf[static_cast<size_t> (q)] *= w;
                }
            }
            std::fill (cepstrumBuf.begin() + kFftSize, cepstrumBuf.end(), 0.0f);
            fft.performRealOnlyForwardTransform (cepstrumBuf.data(), true);

            for (int k = 0; k < kNumBins; ++k)
            {
                const float smoothed = cepstrumBuf[static_cast<size_t> (2 * k)];
                if (it + 1 < kIterations)
                    logSpecWork[static_cast<size_t> (k)] = std::max (logSpecOrig[static_cast<size_t> (k)], smoothed);
                else
                    envBuf[static_cast<size_t> (k)] = std::exp (juce::jlimit (-14.0f, 14.0f, smoothed));
            }
        }
    }

    void synthesiseVocoderFrame (float pitchRatio, float formantRatio, float timeRatio,
                                 float f0Hz, bool isVoiced)
    {
        const bool bypassFrame = (std::abs (pitchRatio - 1.0f) < 0.002f
                                  && std::abs (formantRatio - 1.0f) < 0.002f
                                  && std::abs (timeRatio - 1.0f) < 0.002f);

        if (bypassFrame)
        {
            const int outMask = static_cast<int> (olaOut[0].size()) - 1;
            for (size_t ch = 0; ch < 2; ++ch)
            {
                for (int n = 0; n < kFftSize; ++n)
                {
                    olaOut[ch][static_cast<size_t> ((olaWritePos + n) & outMask)]
                        += specB[ch][static_cast<size_t> (n)] * window[static_cast<size_t> (n)];
                }
            }
            olaWritePos += kHopSyn;
            wasTransparent = true;
            if (transientCooldown > 0) --transientCooldown;
            return;
        }

        for (size_t ch = 0; ch < 2; ++ch)
        {
            fft.performRealOnlyForwardTransform (specA[ch].data(), true);
            fft.performRealOnlyForwardTransform (specB[ch].data(), true);
        }

        // 1) Magnitudes, phases, instantaneous frequency, and high-frequency-weighted spectral flux (for transient detection)
        double fluxNum = 0.0;
        double fluxDen = 0.0;
        for (int k = 0; k < kNumBins; ++k)
        {
            const float r0 = specB[0][static_cast<size_t> (2 * k)];
            const float i0 = specB[0][static_cast<size_t> (2 * k + 1)];
            const float r1 = specB[1][static_cast<size_t> (2 * k)];
            const float i1 = specB[1][static_cast<size_t> (2 * k + 1)];

            const float m0 = std::hypot (r0, i0);
            const float m1 = std::hypot (r1, i1);
            magB[0][static_cast<size_t> (k)] = m0;
            magB[1][static_cast<size_t> (k)] = m1;
            magMid[static_cast<size_t> (k)] = 0.5f * (m0 + m1);

            phaseB[0][static_cast<size_t> (k)] = std::atan2 (i0, r0);
            phaseB[1][static_cast<size_t> (k)] = std::atan2 (i1, r1);

            const float ar = specA[0][static_cast<size_t> (2 * k)];
            const float ai = specA[0][static_cast<size_t> (2 * k + 1)];
            const float magA0 = std::hypot (ar, ai);
            const float phA = std::atan2 (ai, ar);

            const float expected = kTwoPi * static_cast<float> (k * kRefDelta) / static_cast<float> (kFftSize);
            const float dev = wrapPhase ((phaseB[0][static_cast<size_t> (k)] - phA) - expected);
            instFreq[static_cast<size_t> (k)] = (expected + dev) / static_cast<float> (kRefDelta);

            const float hfW = (k > 24) ? 1.5f : 0.6f;
            fluxNum += static_cast<double> (hfW * std::max (0.0f, m0 - magA0));
            fluxDen += static_cast<double> (hfW * magA0);
        }

        const bool isTransient = (transientCooldown <= 0)
                                 && (fluxDen > 0.05)
                                 && (fluxNum / (fluxDen + 1.0e-5) > 0.42);
        if (isTransient)
            transientCooldown = 4; // ~21 ms cooldown
        else if (transientCooldown > 0)
            --transientCooldown;

        // On sharp attack transients, reset synthesis phase to exact input phase so plosives/consonants stay punchy!
        if (wasTransparent || isTransient)
        {
            std::copy (phaseB[0].begin(), phaseB[0].end(), synPhase.begin());
            wasTransparent = false;
        }

        // 2) True-Envelope Cepstral Spectral Envelope (shared across L/R for stereo stability)
        const int cepCutoff = juce::jlimit (18, 72, static_cast<int> (0.65 * sampleRate / std::max (80.0f, f0Hz)));
        computeTrueEnvelope (magMid, cepCutoff);

        // 3) Spectral peak detection for Identity Phase Locking + Harmonic/Breath mask
        std::fill (isPeak.begin(), isPeak.end(), 0);
        for (int k = 2; k < kNumBins - 2; ++k)
        {
            const float m = magMid[static_cast<size_t> (k)];
            if (m > magMid[static_cast<size_t> (k - 1)]
                && m >= magMid[static_cast<size_t> (k + 1)]
                && m > magMid[static_cast<size_t> (k - 2)]
                && m >= magMid[static_cast<size_t> (k + 2)])
            {
                isPeak[static_cast<size_t> (k)] = 1;
            }
        }
        int lastPeak = 0;
        for (int k = 0; k < kNumBins; ++k)
        {
            if (isPeak[static_cast<size_t> (k)])
                lastPeak = k;
            peakBinForBin[static_cast<size_t> (k)] = lastPeak;
        }
        int nextPeak = kNumBins - 1;
        for (int k = kNumBins - 1; k >= 0; --k)
        {
            if (isPeak[static_cast<size_t> (k)])
                nextPeak = k;
            if (std::abs (nextPeak - k) < std::abs (k - peakBinForBin[static_cast<size_t> (k)]))
                peakBinForBin[static_cast<size_t> (k)] = nextPeak;
        }

        // Build per-bin Harmonic vs. Breath/Sibilance mask:
        // Bins near prominent spectral peaks (< ~7.5 kHz) are harmonic; broadband air/sibilance stays unpitched!
        const float binHz = static_cast<float> (sampleRate / static_cast<double> (kFftSize));
        for (int k = 0; k < kNumBins; ++k)
        {
            if (! isVoiced || isTransient)
            {
                harmMask[static_cast<size_t> (k)] = 0.0f;
                continue;
            }

            const int p = peakBinForBin[static_cast<size_t> (k)];
            const int dist = std::abs (k - p);
            const float peakProm = magMid[static_cast<size_t> (p)] / std::max (envBuf[static_cast<size_t> (p)], 1.0e-5f);
            const float freq = static_cast<float> (k) * binHz;
            const float hfTaper = juce::jlimit (0.0f, 1.0f, 1.0f - (freq - 4800.0f) / 3400.0f);
            const float distW = (dist <= 2) ? 1.0f : ((dist == 3) ? 0.45f : 0.0f);
            const float promW = juce::jlimit (0.0f, 1.0f, (peakProm - 0.65f) * 1.6f);

            harmMask[static_cast<size_t> (k)] = distW * promW * hfTaper;
        }

        // 4) Advance synthesis phase via Identity Phase Locking (unless transient reset)
        const float effPitch = (isVoiced && ! isTransient) ? pitchRatio : 1.0f;
        if (! isTransient)
        {
            for (int k = 0; k < kNumBins; ++k)
            {
                if (isPeak[static_cast<size_t> (k)] || k == 0)
                {
                    nextSynPhase[static_cast<size_t> (k)] = wrapPhase (
                        synPhase[static_cast<size_t> (k)] + static_cast<float> (kHopSyn) * instFreq[static_cast<size_t> (k)] * effPitch);
                }
            }
            for (int k = 0; k < kNumBins; ++k)
            {
                const int p = peakBinForBin[static_cast<size_t> (k)];
                if (! isPeak[static_cast<size_t> (k)] && k != 0)
                {
                    const int mappedSrc = juce::jlimit (0, kNumBins - 1, static_cast<int> (std::round (static_cast<float> (k) / effPitch)));
                    const int pSrc = peakBinForBin[static_cast<size_t> (mappedSrc)];
                    nextSynPhase[static_cast<size_t> (k)] = wrapPhase (
                        nextSynPhase[static_cast<size_t> (p)] + (phaseB[0][static_cast<size_t> (mappedSrc)] - phaseB[0][static_cast<size_t> (pSrc)]));
                }
            }
            synPhase = nextSynPhase;
        }

        // 5) Recombine Harmonic (pitch + formant shifted) + Unpitched Breath/Transient Residual per channel
        const float effFormant = (isVoiced && ! isTransient)
                                     ? formantRatio
                                     : juce::jlimit (0.75f, 1.35f, 1.0f + (formantRatio - 1.0f) * 0.25f);

        for (size_t ch = 0; ch < 2; ++ch)
        {
            const auto& mag = magB[ch];
            double origHarmEnergy = 0.0;

            for (int k = 0; k < kNumBins; ++k)
            {
                const float m = mag[static_cast<size_t> (k)];
                const float hm = harmMask[static_cast<size_t> (k)];
                const float hPart = m * hm;
                excHarm[ch][static_cast<size_t> (k)] = hPart / std::max (envBuf[static_cast<size_t> (k)], 1.0e-5f);
                noiseMag[ch][static_cast<size_t> (k)] = m * (1.0f - hm);
                origHarmEnergy += static_cast<double> (hPart) * static_cast<double> (hPart);
            }

            double newHarmEnergy = 0.0;
            for (int k = 0; k < kNumBins; ++k)
            {
                const float srcExcIdx = static_cast<float> (k) / effPitch;
                const float srcEnvIdx = static_cast<float> (k) / effFormant;

                float hOut = 0.0f;
                if (srcExcIdx < static_cast<float> (kNumBins - 1) && srcEnvIdx < static_cast<float> (kNumBins - 1))
                    hOut = interpArray (excHarm[ch], srcExcIdx) * interpArray (envBuf, srcEnvIdx);

                if (k > kNumBins - 32)
                {
                    const float fade = static_cast<float> (kNumBins - 1 - k) / 31.0f;
                    hOut *= juce::jlimit (0.0f, 1.0f, fade);
                }

                outHarmMag[static_cast<size_t> (k)] = hOut;
                newHarmEnergy += static_cast<double> (hOut) * static_cast<double> (hOut);
            }

            const float harmRmsGain = (newHarmEnergy > 1.0e-9 && origHarmEnergy > 1.0e-9)
                                          ? juce::jlimit (0.65f, 1.55f, static_cast<float> (std::pow (origHarmEnergy / newHarmEnergy, 0.20)))
                                          : 1.0f;

            for (int k = 0; k < kNumBins; ++k)
            {
                const int mappedSrc = juce::jlimit (0, kNumBins - 1, static_cast<int> (std::round (static_cast<float> (k) / effPitch)));
                const float ipd = (ch == 0) ? 0.0f : (phaseB[1][static_cast<size_t> (mappedSrc)] - phaseB[0][static_cast<size_t> (mappedSrc)]);
                const float hPh = synPhase[static_cast<size_t> (k)] + ipd;
                const float hM  = outHarmMag[static_cast<size_t> (k)] * harmRmsGain;

                const float nPh = phaseB[ch][static_cast<size_t> (k)];
                const float nM  = noiseMag[ch][static_cast<size_t> (k)];

                outSpec[ch][static_cast<size_t> (2 * k)]     = hM * std::cos (hPh) + nM * std::cos (nPh);
                outSpec[ch][static_cast<size_t> (2 * k + 1)] = hM * std::sin (hPh) + nM * std::sin (nPh);
            }

            fft.performRealOnlyInverseTransform (outSpec[ch].data());

            const int outMask = static_cast<int> (olaOut[0].size()) - 1;
            for (int n = 0; n < kFftSize; ++n)
            {
                olaOut[ch][static_cast<size_t> ((olaWritePos + n) & outMask)]
                    += outSpec[ch][static_cast<size_t> (n)] * window[static_cast<size_t> (n)];
            }
        }

        olaWritePos += kHopSyn;
    }

    double sampleRate = 48000.0;
    juce::dsp::FFT fft;
    juce::dsp::FFT yinFft;
    std::vector<float> window;

    std::array<std::vector<float>, 2> olaOut;
    std::array<std::vector<float>, 2> liveInRing;
    std::array<std::vector<float>, 2> specA;
    std::array<std::vector<float>, 2> specB;
    std::array<std::vector<float>, 2> outSpec;
    std::array<std::vector<float>, 2> magB;
    std::array<std::vector<float>, 2> phaseB;
    std::array<std::vector<float>, 2> excHarm;
    std::array<std::vector<float>, 2> noiseMag;

    std::vector<float> magMid;
    std::vector<float> harmMask;
    std::vector<float> logSpecOrig;
    std::vector<float> logSpecWork;
    std::vector<float> outHarmMag;
    std::vector<float> instFreq;
    std::vector<float> synPhase;
    std::vector<float> nextSynPhase;
    std::vector<float> cepstrumBuf;
    std::vector<float> envBuf;
    std::vector<int> peakBinForBin;
    std::vector<uint8_t> isPeak;

    std::vector<float> yinScratchA;
    std::vector<float> yinScratchB;
    std::vector<float> yinDiffBuf;
    std::vector<float> liveMonoWin;

    int olaWritePos = kFftSize;
    int olaReadPos = 0;
    int hopAccum = 0;
    int liveWritePos = 0;
    int liveHopAccum = 0;

    float smoothedPitchRatio = 1.0f;
    float smoothedFormantRatio = 1.0f;
    float liveDetectedMidi = 0.0f;
    float liveCorrectedMidi = 0.0f;
    float liveSlowMidi = 0.0f;
    bool liveVoiced = false;
    bool wasTransparent = true;
    int transientCooldown = 0;
};

} // namespace pitchcraft

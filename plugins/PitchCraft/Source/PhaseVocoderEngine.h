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
    Stereo Formant-Preserving Phase Vocoder Engine.
    - Identity Phase Locking (peak-based harmonic phase propagation)
    - Pitch-adaptive Cepstral Spectral Envelope separation for independent Formant & Pitch
    - Supports both time-warped GRID playback (Melodyne mode) and real-time LIVE Auto-Tune mode.
*/
class PhaseVocoderEngine
{
public:
    static constexpr int kFftOrder = 11;              // 2048
    static constexpr int kFftSize  = 1 << kFftOrder;  // 2048
    static constexpr int kNumBins  = kFftSize / 2 + 1;
    static constexpr int kHopSyn   = 256;             // 8x overlap -> smooth, low latency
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
        }

        outMag.assign (kNumBins, 0.0f);
        instFreq.assign (kNumBins, 0.0f);
        synPhase.assign (kNumBins, 0.0f);
        cepstrumBuf.assign (kFftSize * 2, 0.0f);
        envBuf.assign (kNumBins, 1.0f);
        excBuf.assign (kNumBins, 0.0f);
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
                // Query time map & per-note parameters at editSampleCursor
                double origPos = 0.0;
                float targetPitchRatio = 1.0f;
                float targetFormantRatio = 1.0f;
                float timeStretchRatio = 1.0f;
                float activeF0Hz = 180.0f;
                bool isVoiced = false;

                queryGridAt (snapshot, editSampleCursor, globalPitchSt, globalVibratoScale, globalFormantSt,
                             origPos, targetPitchRatio, targetFormantRatio, timeStretchRatio, activeF0Hz, isVoiced);

                // Smooth pitch/formant transitions across adjacent frames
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
                    // Outside audio range: clear frame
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

                // Extract mono window ending at liveWritePos for YIN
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
                    const float vibDev = (midi - liveSlowMidi) * globalVibratoScale;

                    const double hopSec = static_cast<double> (kHopSyn) / sampleRate;
                    const double tauSec = std::max (0.001, static_cast<double> (retuneSpeedMs) * 0.001);
                    const float alpha = 1.0f - static_cast<float> (std::exp (-hopSec / tauSec));

                    const float desired = targetCenter + vibDev;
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
                      float globalPitchSt, float globalVibratoScale, float globalFormantSt,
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

        // Binary search for segment containing editSample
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
            if (! snap.frames.empty())
            {
                const auto& fr = snap.frames[static_cast<size_t> (frameIdx)];
                if (fr.voiced)
                {
                    origMidi = fr.midiPitch;
                    outVoiced = true;
                    outF0Hz = midiToHz (origMidi);
                }
            }

            if (outVoiced)
            {
                const float vibScale = juce::jlimit (0.0f, 2.0f, note.vibratoScale * globalVibratoScale);
                const float deviation = origMidi - note.detectedMidi;
                const float desiredMidi = note.detectedMidi + note.pitchOffsetSt + globalPitchSt + deviation * vibScale;
                outPitchRatio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (desiredMidi - origMidi) / 12.0f));
            }

            outFormantRatio = juce::jlimit (0.35f, 2.8f,
                                            std::pow (2.0f, (note.formantShiftSt + globalFormantSt) / 12.0f));
        }
        else
        {
            // Unvoiced gap / silence / breath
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

    void synthesiseVocoderFrame (float pitchRatio, float formantRatio, float timeRatio,
                                 float f0Hz, bool isVoiced)
    {
        const bool bypassFrame = (std::abs (pitchRatio - 1.0f) < 0.002f
                                  && std::abs (formantRatio - 1.0f) < 0.002f
                                  && std::abs (timeRatio - 1.0f) < 0.002f);

        // If unedited and unity speed, overlap-add windowed frame directly for zero coloration!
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
            return;
        }

        for (size_t ch = 0; ch < 2; ++ch)
        {
            fft.performRealOnlyForwardTransform (specA[ch].data(), true);
            fft.performRealOnlyForwardTransform (specB[ch].data(), true);
        }

        // Compute magnitudes, phases, and reference instantaneous frequency from Mid/L
        for (int k = 0; k < kNumBins; ++k)
        {
            const float r0 = specB[0][static_cast<size_t> (2 * k)];
            const float i0 = specB[0][static_cast<size_t> (2 * k + 1)];
            const float r1 = specB[1][static_cast<size_t> (2 * k)];
            const float i1 = specB[1][static_cast<size_t> (2 * k + 1)];

            magB[0][static_cast<size_t> (k)] = std::hypot (r0, i0);
            magB[1][static_cast<size_t> (k)] = std::hypot (r1, i1);
            phaseB[0][static_cast<size_t> (k)] = std::atan2 (i0, r0);
            phaseB[1][static_cast<size_t> (k)] = std::atan2 (i1, r1);

            // Instantaneous frequency from frameA -> frameB (channel 0 reference)
            const float ar = specA[0][static_cast<size_t> (2 * k)];
            const float ai = specA[0][static_cast<size_t> (2 * k + 1)];
            const float phA = std::atan2 (ai, ar);
            const float expected = kTwoPi * static_cast<float> (k * kRefDelta) / static_cast<float> (kFftSize);
            const float dev = wrapPhase ((phaseB[0][static_cast<size_t> (k)] - phA) - expected);
            instFreq[static_cast<size_t> (k)] = (expected + dev) / static_cast<float> (kRefDelta);
        }

        if (wasTransparent)
        {
            std::copy (phaseB[0].begin(), phaseB[0].end(), synPhase.begin());
            wasTransparent = false;
        }

        // Peak detection on reference magnitude for Identity Phase Locking
        std::fill (isPeak.begin(), isPeak.end(), 0);
        for (int k = 2; k < kNumBins - 2; ++k)
        {
            const float m = magB[0][static_cast<size_t> (k)];
            if (m > magB[0][static_cast<size_t> (k - 1)]
                && m >= magB[0][static_cast<size_t> (k + 1)]
                && m > magB[0][static_cast<size_t> (k - 2)]
                && m >= magB[0][static_cast<size_t> (k + 2)])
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
        // Refine nearest peak (choose closer of left vs right peak)
        int nextPeak = kNumBins - 1;
        for (int k = kNumBins - 1; k >= 0; --k)
        {
            if (isPeak[static_cast<size_t> (k)])
                nextPeak = k;
            if (std::abs (nextPeak - k) < std::abs (k - peakBinForBin[static_cast<size_t> (k)]))
                peakBinForBin[static_cast<size_t> (k)] = nextPeak;
        }

        // Advance reference synthesis phase via Identity Phase Locking
        const float effPitch = isVoiced ? pitchRatio : 1.0f;
        std::vector<float> nextSynPhase (kNumBins, 0.0f);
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
        synPhase = std::move (nextSynPhase);

        // Compute Cepstral Spectral Envelope & shift excitation + formant per channel
        const int cepCutoff = juce::jlimit (20, 74, static_cast<int> (0.65 * sampleRate / std::max (80.0f, f0Hz)));

        for (size_t ch = 0; ch < 2; ++ch)
        {
            const auto& mag = magB[ch];

            // 1) Log magnitude -> Real Cepstrum
            std::fill (cepstrumBuf.begin(), cepstrumBuf.end(), 0.0f);
            for (int k = 0; k < kNumBins; ++k)
            {
                cepstrumBuf[static_cast<size_t> (2 * k)] = std::log (std::max (mag[static_cast<size_t> (k)], 1.0e-5f));
                cepstrumBuf[static_cast<size_t> (2 * k + 1)] = 0.0f;
            }
            fft.performRealOnlyInverseTransform (cepstrumBuf.data());

            // 2) Raised-cosine low-quefrency lifter
            for (int q = 1; q < kFftSize; ++q)
            {
                const int dist = std::min (q, kFftSize - q);
                if (dist >= cepCutoff)
                    cepstrumBuf[static_cast<size_t> (q)] = 0.0f;
                else
                {
                    const float w = 0.5f * (1.0f + std::cos (kPi * static_cast<float> (dist) / static_cast<float> (cepCutoff)));
                    cepstrumBuf[static_cast<size_t> (q)] *= w;
                }
            }
            std::fill (cepstrumBuf.begin() + kFftSize, cepstrumBuf.end(), 0.0f);
            fft.performRealOnlyForwardTransform (cepstrumBuf.data(), true);

            double origEnergy = 0.0;
            for (int k = 0; k < kNumBins; ++k)
            {
                const float logEnv = juce::jlimit (-14.0f, 14.0f, cepstrumBuf[static_cast<size_t> (2 * k)]);
                const float e = std::exp (logEnv);
                envBuf[static_cast<size_t> (k)] = e;
                excBuf[static_cast<size_t> (k)] = mag[static_cast<size_t> (k)] / std::max (e, 1.0e-5f);
                origEnergy += static_cast<double> (mag[static_cast<size_t> (k)]) * static_cast<double> (mag[static_cast<size_t> (k)]);
            }

            // 3) Recombine shifted excitation (effPitch) & shifted formant (formantRatio)
            double newEnergy = 0.0;
            const float effFormant = (isVoiced || std::abs (formantRatio - 1.0f) < 0.2f) ? formantRatio : 1.0f;

            for (int k = 0; k < kNumBins; ++k)
            {
                const float srcExcIdx = static_cast<float> (k) / effPitch;
                const float srcEnvIdx = static_cast<float> (k) / effFormant;

                float mOut = 0.0f;
                if (srcExcIdx < static_cast<float> (kNumBins - 1) && srcEnvIdx < static_cast<float> (kNumBins - 1))
                {
                    const float excVal = interpArray (excBuf, srcExcIdx);
                    const float envVal = interpArray (envBuf, srcEnvIdx);
                    mOut = excVal * envVal;
                }

                // Gentle high-bin rolloff near Nyquist to prevent aliasing when shifting up
                if (k > kNumBins - 32)
                {
                    const float fade = static_cast<float> (kNumBins - 1 - k) / 31.0f;
                    mOut *= juce::jlimit (0.0f, 1.0f, fade);
                }

                outMag[static_cast<size_t> (k)] = mOut;
                newEnergy += static_cast<double> (mOut) * static_cast<double> (mOut);
            }

            // Mild energy balance (50%) so extreme formant shifts remain audible & punchy while keeping dark/shrill timbre
            const float rmsGain = (newEnergy > 1.0e-9 && origEnergy > 1.0e-9)
                                      ? juce::jlimit (0.5f, 2.0f, static_cast<float> (std::pow (origEnergy / newEnergy, 0.25)))
                                      : 1.0f;

            // 4) Reconstruct complex spectrum preserving inter-channel phase difference!
            for (int k = 0; k < kNumBins; ++k)
            {
                const int mappedSrc = juce::jlimit (0, kNumBins - 1, static_cast<int> (std::round (static_cast<float> (k) / effPitch)));
                const float ipd = (ch == 0) ? 0.0f : (phaseB[1][static_cast<size_t> (mappedSrc)] - phaseB[0][static_cast<size_t> (mappedSrc)]);
                const float ph = synPhase[static_cast<size_t> (k)] + ipd;
                const float m = outMag[static_cast<size_t> (k)] * rmsGain;

                outSpec[ch][static_cast<size_t> (2 * k)]     = m * std::cos (ph);
                outSpec[ch][static_cast<size_t> (2 * k + 1)] = m * std::sin (ph);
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
    std::vector<float> outMag;

    std::vector<float> instFreq;
    std::vector<float> synPhase;
    std::vector<float> cepstrumBuf;
    std::vector<float> envBuf;
    std::vector<float> excBuf;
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
};

} // namespace pitchcraft

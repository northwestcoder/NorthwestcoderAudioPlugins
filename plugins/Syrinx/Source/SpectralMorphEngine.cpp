#include "SpectralMorphEngine.h"

#include <algorithm>
#include <cmath>

SpectralMorphEngine::SpectralMorphEngine()
    : fft (kFftOrder)
{
    for (int i = 0; i < kFftSize; ++i)
        hannWindow[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kFftSize)));
}

void SpectralMorphEngine::prepare (double sampleRate, int maxChannels)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    numChannels = juce::jlimit (1, 2, maxChannels);

    for (auto& buf : inputRing)
        buf.assign (kFftSize, 0.0f);
    for (auto& buf : outputRing)
        buf.assign (kFftSize, 0.0f);

    reset();
}

void SpectralMorphEngine::reset()
{
    for (auto& buf : inputRing)
        std::fill (buf.begin(), buf.end(), 0.0f);
    for (auto& buf : outputRing)
        std::fill (buf.begin(), buf.end(), 0.0f);

    ringPos = 0;
    hopCounter = 0;
    birdReadPos = 0.0;
}

void SpectralMorphEngine::processSample (const BirdClip* clip,
                                         float morphAmount,
                                         float wildness,
                                         float& left,
                                         float& right,
                                         bool isStereo)
{
    inputRing[0][static_cast<size_t> (ringPos)] = left;
    if (isStereo)
        inputRing[1][static_cast<size_t> (ringPos)] = right;

    // Read latency-aligned output sample and clear slot for future overlap-add
    const float outL = outputRing[0][static_cast<size_t> (ringPos)];
    outputRing[0][static_cast<size_t> (ringPos)] = 0.0f;

    float outR = outL;
    if (isStereo)
    {
        outR = outputRing[1][static_cast<size_t> (ringPos)];
        outputRing[1][static_cast<size_t> (ringPos)] = 0.0f;
    }

    ringPos = (ringPos + 1) % kFftSize;

    if (++hopCounter >= kHopSize)
    {
        hopCounter = 0;
        processFftFrame (clip, std::clamp (morphAmount, 0.0f, 1.0f), std::clamp (wildness, 0.0f, 1.0f), isStereo);
    }

    left = outL;
    if (isStereo)
        right = outR;
}

void SpectralMorphEngine::processFftFrame (const BirdClip* clip,
                                           float morphAmount,
                                           float wildness,
                                           bool isStereo)
{
    const bool hasBird = (clip != nullptr && clip->audio.getNumSamples() > kFftSize && morphAmount > 0.001f);

    // 1. Analyze current bird frame spectrum if morph is active
    if (hasBird)
    {
        const int birdLen = clip->audio.getNumSamples();
        const float* bL = clip->audio.getReadPointer (0);
        const float* bR = clip->audio.getNumChannels() > 1 ? clip->audio.getReadPointer (1) : bL;
        const double srStep = clip->sampleRate / std::max (8000.0, sr);

        std::fill (birdFftBuf.begin(), birdFftBuf.end(), 0.0f);
        for (int i = 0; i < kFftSize; ++i)
        {
            const int idx = (static_cast<int> (birdReadPos + static_cast<double> (i) * srStep)) % birdLen;
            const float monoBird = 0.5f * (bL[idx] + bR[idx]);
            birdFftBuf[static_cast<size_t> (i)] = monoBird * hannWindow[static_cast<size_t> (i)];
        }

        birdReadPos += static_cast<double> (kHopSize) * srStep;
        while (birdReadPos >= static_cast<double> (birdLen))
            birdReadPos -= static_cast<double> (birdLen);

        fft.performRealOnlyForwardTransform (birdFftBuf.data(), true);

        float birdMean = 1e-6f;
        for (int b = 0; b < kNumBins; ++b)
        {
            const float re = birdFftBuf[static_cast<size_t> (2 * b)];
            const float im = birdFftBuf[static_cast<size_t> (2 * b + 1)];
            const float mag = std::sqrt (re * re + im * im);
            birdMag[static_cast<size_t> (b)] = mag;
            birdMean += mag;
        }
        birdMean /= static_cast<float> (kNumBins);
        const float invBirdMean = 1.0f / std::max (1e-6f, birdMean);
        for (int b = 0; b < kNumBins; ++b)
            birdMag[static_cast<size_t> (b)] *= invBirdMean;

        // Smooth bird spectral envelope across neighboring bins (formant/whistle shape)
        const int radius = 6;
        for (int b = 0; b < kNumBins; ++b)
        {
            const int lo = std::max (0, b - radius);
            const int hi = std::min (kNumBins - 1, b + radius);
            float sum = 0.0f;
            for (int k = lo; k <= hi; ++k)
                sum += birdMag[static_cast<size_t> (k)];
            birdEnv[static_cast<size_t> (b)] = sum / static_cast<float> (hi - lo + 1);
        }
    }

    // 2. Process each channel's STFT frame
    const int activeCh = isStereo ? 2 : 1;
    // Hann analysis * Hann synthesis with 4x overlap sums to 1.5
    constexpr float kWolaNorm = 1.0f / 1.5f;

    for (int ch = 0; ch < activeCh; ++ch)
    {
        std::fill (trackFftBuf.begin(), trackFftBuf.end(), 0.0f);
        for (int i = 0; i < kFftSize; ++i)
        {
            const int rIdx = (ringPos + i) % kFftSize;
            trackFftBuf[static_cast<size_t> (i)] = inputRing[static_cast<size_t> (ch)][static_cast<size_t> (rIdx)]
                                                   * hannWindow[static_cast<size_t> (i)];
        }

        if (hasBird)
        {
            fft.performRealOnlyForwardTransform (trackFftBuf.data(), true);

            // Compute track spectral envelope & total energy for loudness matching
            float trackEnergy = 1e-6f;
            float morphedEnergy = 1e-6f;

            for (int b = 0; b < kNumBins; ++b)
            {
                const float re = trackFftBuf[static_cast<size_t> (2 * b)];
                const float im = trackFftBuf[static_cast<size_t> (2 * b + 1)];
                const float mag = std::sqrt (re * re + im * im);
                trackEnv[static_cast<size_t> (b)] = mag;
                trackEnergy += mag * mag;
            }

            // Cross-synthesize: carve vocal/lead magnitudes by bird spectral contour + fine bird partials
            for (int b = 0; b < kNumBins; ++b)
            {
                const float re = trackFftBuf[static_cast<size_t> (2 * b)];
                const float im = trackFftBuf[static_cast<size_t> (2 * b + 1)];
                const float tMag = trackEnv[static_cast<size_t> (b)];

                // Bird formant mask + sharp whistle peaks scaled by wildness
                const float birdShape = birdEnv[static_cast<size_t> (b)] * (1.0f - wildness)
                                        + birdMag[static_cast<size_t> (b)] * wildness;

                // Blend between pure track magnitude and bird-carved track magnitude
                const float carvedMag = tMag * (0.12f + 1.85f * birdShape);
                const float newMag = tMag * (1.0f - morphAmount) + carvedMag * morphAmount;
                morphedEnergy += newMag * newMag;

                const float scale = tMag > 1e-7f ? (newMag / tMag) : 0.0f;
                trackFftBuf[static_cast<size_t> (2 * b)]     = re * scale;
                trackFftBuf[static_cast<size_t> (2 * b + 1)] = im * scale;
            }

            // RMS energy match so morphed vocals stay consistent in volume
            const float targetGain = std::clamp (std::sqrt (trackEnergy / morphedEnergy), 0.25f, 3.0f);
            const float matchedGain = 1.0f + morphAmount * (targetGain - 1.0f);

            fft.performRealOnlyInverseTransform (trackFftBuf.data());

            for (int i = 0; i < kFftSize; ++i)
            {
                const int wIdx = (ringPos + i) % kFftSize;
                outputRing[static_cast<size_t> (ch)][static_cast<size_t> (wIdx)] +=
                    trackFftBuf[static_cast<size_t> (i)] * hannWindow[static_cast<size_t> (i)] * kWolaNorm * matchedGain;
            }
        }
        else
        {
            // Bypass with exact same WOLA windowing & latency so dry/wet blend has zero comb filtering
            for (int i = 0; i < kFftSize; ++i)
            {
                const int wIdx = (ringPos + i) % kFftSize;
                outputRing[static_cast<size_t> (ch)][static_cast<size_t> (wIdx)] +=
                    trackFftBuf[static_cast<size_t> (i)] * hannWindow[static_cast<size_t> (i)] * kWolaNorm;
            }
        }
    }
}

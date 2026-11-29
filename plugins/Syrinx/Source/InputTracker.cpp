#include "InputTracker.h"

#include <algorithm>
#include <cmath>

void InputTracker::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;

    fastAtkCoeff = std::exp (-1.0f / static_cast<float> (0.002 * sr));
    fastRelCoeff = std::exp (-1.0f / static_cast<float> (0.035 * sr));
    slowAtkCoeff = std::exp (-1.0f / static_cast<float> (0.030 * sr));
    slowRelCoeff = std::exp (-1.0f / static_cast<float> (0.280 * sr));

    yinWindowSize = sr > 60000.0 ? 2048 : 1024;
    yinHopSize = yinWindowSize / 4;

    ringBuffer.assign (static_cast<size_t> (yinWindowSize), 0.0f);
    contiguousBuffer.assign (static_cast<size_t> (yinWindowSize), 0.0f);
    yinScratch.assign (static_cast<size_t> (yinWindowSize / 2 + 1), 0.0f);

    reset();
}

void InputTracker::reset()
{
    fastEnv = 0.0f;
    slowEnv = 0.0f;
    onsetThresholdEnv = 0.0f;
    onsetCooldownSec = 0.0f;
    currentlySinging = false;
    singHoldSec = 0.0f;
    gapDurationSec = 10.0f;
    writePos = 0;
    hopCounter = 0;
    lastRawHz = 220.0f;
    smoothedLogHz = std::log2 (220.0f);
    lastConfidence = 0.0f;

    std::fill (ringBuffer.begin(), ringBuffer.end(), 0.0f);
    std::fill (contiguousBuffer.begin(), contiguousBuffer.end(), 0.0f);
}

TrackerFrame InputTracker::processSample (float monoSample)
{
    const float absIn = std::abs (monoSample);
    const float dt = 1.0f / static_cast<float> (sr);

    // Fast & slow envelopes
    const float fCoeff = absIn > fastEnv ? fastAtkCoeff : fastRelCoeff;
    fastEnv = fCoeff * fastEnv + (1.0f - fCoeff) * absIn;

    const float sCoeff = absIn > slowEnv ? slowAtkCoeff : slowRelCoeff;
    slowEnv = sCoeff * slowEnv + (1.0f - sCoeff) * absIn;

    onsetThresholdEnv = 0.9992f * onsetThresholdEnv + 0.0008f * slowEnv;

    if (onsetCooldownSec > 0.0f)
        onsetCooldownSec = std::max (0.0f, onsetCooldownSec - dt);

    bool onsetTriggered = false;
    if (onsetCooldownSec <= 0.0f
        && fastEnv > 0.014f
        && fastEnv > slowEnv * 1.45f + 0.008f)
    {
        onsetTriggered = true;
        onsetCooldownSec = 0.065f; // ~65 ms refractory window for clean syllable separation
    }

    // Phrase / gap state for Call & Response
    bool phraseJustEnded = false;
    if (fastEnv > 0.015f)
    {
        currentlySinging = true;
        singHoldSec = 0.16f;
        gapDurationSec = 0.0f;
    }
    else if (currentlySinging)
    {
        singHoldSec -= dt;
        if (singHoldSec <= 0.0f)
        {
            currentlySinging = false;
            phraseJustEnded = true;
            gapDurationSec = 0.0f;
        }
    }
    else
    {
        gapDurationSec = std::min (30.0f, gapDurationSec + dt);
    }

    // Store into circular buffer for YIN pitch analysis
    ringBuffer[static_cast<size_t> (writePos)] = monoSample;
    writePos = (writePos + 1) % yinWindowSize;

    if (++hopCounter >= yinHopSize)
    {
        hopCounter = 0;
        if (fastEnv > 0.008f)
        {
            for (int i = 0; i < yinWindowSize; ++i)
                contiguousBuffer[static_cast<size_t> (i)] = ringBuffer[static_cast<size_t> ((writePos + i) % yinWindowSize)];

            float conf = 0.0f;
            const float hz = estimatePitchYin (contiguousBuffer.data(),
                                               yinWindowSize,
                                               sr,
                                               75.0f,
                                               1400.0f,
                                               conf,
                                               yinScratch);
            lastConfidence = conf;
            if (hz > 0.0f && conf > 0.55f)
            {
                lastRawHz = hz;
                const float targetLog = std::log2 (hz);
                const float alpha = 0.25f + 0.35f * conf;
                smoothedLogHz += alpha * (targetLog - smoothedLogHz);
            }
        }
        else
        {
            lastConfidence *= 0.7f;
        }
    }

    TrackerFrame frame;
    frame.envelope = slowEnv;
    frame.fastEnvelope = fastEnv;
    frame.slowEnvelope = slowEnv;
    frame.detectedHz = lastRawHz;
    frame.smoothedHz = std::pow (2.0f, smoothedLogHz);
    frame.pitchConfidence = lastConfidence;
    frame.onsetTriggered = onsetTriggered;
    frame.isSinging = currentlySinging;
    frame.phraseJustEnded = phraseJustEnded;
    frame.gapDurationSeconds = gapDurationSec;
    return frame;
}

float InputTracker::estimatePitchYin (const float* samples,
                                      int numSamples,
                                      double sampleRate,
                                      float minHz,
                                      float maxHz,
                                      float& outConfidence,
                                      std::vector<float>& scratchDiff)
{
    outConfidence = 0.0f;
    if (samples == nullptr || numSamples < 64 || sampleRate <= 0.0)
        return 0.0f;

    const int halfLen = numSamples / 2;
    const int minTau = std::max (2, static_cast<int> (std::floor (sampleRate / static_cast<double> (maxHz))));
    const int maxTau = std::min (halfLen - 2, static_cast<int> (std::ceil (sampleRate / static_cast<double> (minHz))));

    if (maxTau <= minTau + 2)
        return 0.0f;

    if (static_cast<int> (scratchDiff.size()) <= maxTau + 1)
        scratchDiff.resize (static_cast<size_t> (maxTau + 2), 0.0f);

    // Difference function d(tau)
    scratchDiff[0] = 0.0f;
    for (int tau = 1; tau <= maxTau + 1; ++tau)
    {
        float sum = 0.0f;
        for (int j = 0; j < halfLen; ++j)
        {
            const float delta = samples[j] - samples[j + tau];
            sum += delta * delta;
        }
        scratchDiff[static_cast<size_t> (tau)] = sum;
    }

    // Cumulative mean normalized difference function (CMNDF)
    float runningSum = 0.0f;
    scratchDiff[0] = 1.0f;
    for (int tau = 1; tau <= maxTau + 1; ++tau)
    {
        runningSum += scratchDiff[static_cast<size_t> (tau)];
        scratchDiff[static_cast<size_t> (tau)] = runningSum > 1e-12f
                                                     ? scratchDiff[static_cast<size_t> (tau)] * static_cast<float> (tau) / runningSum
                                                     : 1.0f;
    }

    // Absolute threshold search
    constexpr float kYinThreshold = 0.18f;
    int bestTau = -1;
    for (int tau = minTau; tau <= maxTau; ++tau)
    {
        if (scratchDiff[static_cast<size_t> (tau)] < kYinThreshold)
        {
            while (tau + 1 <= maxTau && scratchDiff[static_cast<size_t> (tau + 1)] < scratchDiff[static_cast<size_t> (tau)])
                ++tau;
            bestTau = tau;
            break;
        }
    }

    // Fallback to global minimum in search range
    if (bestTau < 0)
    {
        float minVal = 1.0f;
        for (int tau = minTau; tau <= maxTau; ++tau)
        {
            if (scratchDiff[static_cast<size_t> (tau)] < minVal)
            {
                minVal = scratchDiff[static_cast<size_t> (tau)];
                bestTau = tau;
            }
        }
        if (bestTau < 0 || minVal > 0.42f)
            return 0.0f;
    }

    const float cmndfBest = scratchDiff[static_cast<size_t> (bestTau)];
    outConfidence = std::clamp (1.0f - cmndfBest, 0.0f, 1.0f);

    // Parabolic interpolation around bestTau
    float refinedTau = static_cast<float> (bestTau);
    if (bestTau > minTau && bestTau < maxTau)
    {
        const float s0 = scratchDiff[static_cast<size_t> (bestTau - 1)];
        const float s1 = scratchDiff[static_cast<size_t> (bestTau)];
        const float s2 = scratchDiff[static_cast<size_t> (bestTau + 1)];
        const float denom = 2.0f * (2.0f * s1 - s2 - s0);
        if (std::abs (denom) > 1e-9f)
            refinedTau += std::clamp ((s2 - s0) / denom, -0.5f, 0.5f);
    }

    return static_cast<float> (sampleRate) / std::max (1.0f, refinedTau);
}

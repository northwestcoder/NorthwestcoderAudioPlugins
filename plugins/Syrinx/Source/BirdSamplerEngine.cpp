#include "BirdSamplerEngine.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float kIntervalSemitones[] = { -12.0f, -7.0f, 0.0f, 7.0f, 12.0f, 0.0f };
} // namespace

void BirdSamplerEngine::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    reset();
}

void BirdSamplerEngine::reset()
{
    for (auto& v : voices)
        v.active = false;

    nextSliceCursor = 0;
    triggerTimerSec = 0.0f;
    pendingResponseCalls = 0;
    followGainSmoothed = 0.0f;
    livePlayheadNorm.store (0.0f, std::memory_order_relaxed);
}

float BirdSamplerEngine::nextRandomUnit()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return static_cast<float> (rngState & 0x00FFFFFFu) / static_cast<float> (0x01000000u);
}

float BirdSamplerEngine::nextRandomSigned()
{
    return nextRandomUnit() * 2.0f - 1.0f;
}

float BirdSamplerEngine::computeMusicalPlaybackRate (float clipNativeHz,
                                                     float trackHz,
                                                     double clipSampleRate,
                                                     double hostSampleRate,
                                                     int intervalMode,
                                                     bool pitchLock,
                                                     float wildness,
                                                     float detuneSeed)
{
    const double baseSrRatio = clipSampleRate / std::max (8000.0, hostSampleRate);

    if (! pitchLock || intervalMode == NaturalPitch || trackHz <= 50.0f || clipNativeHz <= 80.0f)
    {
        // Natural bird pitch with optional flock detune spread
        const float wildDetuneSemis = detuneSeed * (1.5f + 5.0f * wildness);
        return static_cast<float> (baseSrRatio * std::pow (2.0, static_cast<double> (wildDetuneSemis) / 12.0));
    }

    // Octave-fold the vocal/lead pitch into the bird's comfortable formant register
    // so the bird aligns harmonically with your melody without sounding slowed down like a foghorn.
    const float intervalSemis = kIntervalSemitones[juce::jlimit (0, 5, intervalMode)];
    float targetHz = trackHz * std::pow (2.0f, intervalSemis / 12.0f);

    while (targetHz < clipNativeHz * 0.62f)
        targetHz *= 2.0f;
    while (targetHz > clipNativeHz * 1.60f)
        targetHz *= 0.5f;

    const float ratio = std::clamp (targetHz / clipNativeHz, 0.40f, 2.50f);
    const float microDetune = 1.0f + detuneSeed * (0.015f + 0.05f * wildness);
    return static_cast<float> (baseSrRatio * static_cast<double> (ratio * microDetune));
}

void BirdSamplerEngine::triggerVoice (const BirdClip& clip,
                                      const TrackerFrame& tracker,
                                      const Params& params,
                                      float voiceGain)
{
    if (clip.slices.empty() || clip.audio.getNumSamples() <= 0)
        return;

    // Find free voice or steal oldest
    int chosenIdx = 0;
    double maxProgress = -1.0;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        if (! voices[static_cast<size_t> (i)].active)
        {
            chosenIdx = i;
            break;
        }
        const auto& v = voices[static_cast<size_t> (i)];
        const double progress = (v.samplePos - v.sliceStart) / std::max (1, v.sliceEnd - v.sliceStart);
        if (progress > maxProgress)
        {
            maxProgress = progress;
            chosenIdx = i;
        }
    }

    const int numSlices = static_cast<int> (clip.slices.size());
    const int sliceIdx = params.wildness > 0.5f
                             ? static_cast<int> (nextRandomUnit() * static_cast<float> (numSlices)) % numSlices
                             : (nextSliceCursor++ % numSlices);

    const auto& slice = clip.slices[static_cast<size_t> (sliceIdx)];
    auto& voice = voices[static_cast<size_t> (chosenIdx)];
    voice.active = true;
    voice.sliceStart = slice.startSample;
    voice.sliceEnd = std::min (clip.audio.getNumSamples() - 2, slice.startSample + slice.lengthSamples);
    voice.samplePos = static_cast<double> (voice.sliceStart);
    voice.sliceNativeHz = slice.estimatedHz;
    voice.gain = voiceGain;

    const float pan = nextRandomSigned() * (0.18f + 0.78f * params.flockAmount);
    const float angle = (pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
    voice.panL = std::cos (angle);
    voice.panR = std::sin (angle);

    voice.playbackRate = computeMusicalPlaybackRate (slice.estimatedHz,
                                                     tracker.smoothedHz,
                                                     clip.sampleRate,
                                                     sr,
                                                     params.intervalMode,
                                                     params.pitchLock,
                                                     params.wildness,
                                                     nextRandomSigned());
}

void BirdSamplerEngine::processSample (const BirdClip* clip,
                                       const TrackerFrame& tracker,
                                       const Params& params,
                                       float& outL,
                                       float& outR)
{
    outL = 0.0f;
    outR = 0.0f;

    if (clip == nullptr || clip->audio.getNumSamples() < 16 || params.level <= 0.001f)
        return;

    const float dt = 1.0f / static_cast<float> (sr);
    const double beatSec = 60.0 / std::max (40.0, params.hostBpm);
    const float cadenceSec = params.tempoSync
                                 ? static_cast<float> (beatSec * (params.flockAmount > 0.6f ? 0.25 : 0.5))
                                 : (0.11f + (1.0f - params.flockAmount) * 0.34f);

    if (triggerTimerSec > 0.0f)
        triggerTimerSec -= dt;

    // 1. Trigger logic per mode
    if (params.triggerMode == Follow)
    {
        const float targetFollow = tracker.isSinging ? std::clamp (tracker.fastEnvelope * 3.8f, 0.15f, 1.0f) : 0.0f;
        followGainSmoothed += 0.003f * (targetFollow - followGainSmoothed);

        if (tracker.onsetTriggered)
        {
            triggerVoice (*clip, tracker, params, 0.85f);
            triggerTimerSec = cadenceSec;
        }
        else if (tracker.isSinging && triggerTimerSec <= 0.0f)
        {
            triggerVoice (*clip, tracker, params, 0.65f);
            triggerTimerSec = cadenceSec;
        }
    }
    else if (params.triggerMode == CallAndResponse)
    {
        // Stay mostly tucked while singing; burst into answering bird phrases in vocal/lead gaps!
        const float targetFollow = tracker.isSinging ? 0.08f : 1.0f;
        followGainSmoothed += 0.002f * (targetFollow - followGainSmoothed);

        if (tracker.phraseJustEnded)
        {
            pendingResponseCalls = 1 + static_cast<int> (params.flockAmount * 2.5f);
            triggerTimerSec = 0.03f;
        }

        if (! tracker.isSinging && pendingResponseCalls > 0 && triggerTimerSec <= 0.0f)
        {
            triggerVoice (*clip, tracker, params, 0.90f);
            --pendingResponseCalls;
            triggerTimerSec = cadenceSec * (0.65f + 0.5f * nextRandomUnit());
        }
    }
    else // Flock
    {
        const float inputBoost = std::clamp (0.45f + tracker.fastEnvelope * 3.0f, 0.45f, 1.15f);
        followGainSmoothed += 0.002f * (inputBoost - followGainSmoothed);

        if (tracker.onsetTriggered || triggerTimerSec <= 0.0f)
        {
            triggerVoice (*clip, tracker, params, tracker.onsetTriggered ? 0.90f : 0.68f);
            triggerTimerSec = cadenceSec * (0.55f + 0.8f * nextRandomUnit());
        }
    }

    // 2. Render active voices with linear interpolation + smooth edge fades
    const int numSamples = clip->audio.getNumSamples();
    const float* clipL = clip->audio.getReadPointer (0);
    const float* clipR = clip->audio.getNumChannels() > 1 ? clip->audio.getReadPointer (1) : clipL;

    float newestPosNorm = 0.0f;
    for (auto& v : voices)
    {
        if (! v.active)
            continue;

        // Dynamically glide pitch-locked voices with ongoing vocal melody
        if (params.pitchLock && params.intervalMode != NaturalPitch && tracker.pitchConfidence > 0.55f)
        {
            const float targetRate = computeMusicalPlaybackRate (v.sliceNativeHz,
                                                                 tracker.smoothedHz,
                                                                 clip->sampleRate,
                                                                 sr,
                                                                 params.intervalMode,
                                                                 true,
                                                                 params.wildness,
                                                                 0.0f);
            v.playbackRate += 0.0015 * (static_cast<double> (targetRate) - v.playbackRate);
        }

        const int idx0 = static_cast<int> (v.samplePos);
        if (idx0 >= v.sliceEnd)
        {
            v.active = false;
            continue;
        }

        const int idx1 = std::min (numSamples - 1, idx0 + 1);
        const float frac = static_cast<float> (v.samplePos - static_cast<double> (idx0));

        const float sL = clipL[idx0] + frac * (clipL[idx1] - clipL[idx0]);
        const float sR = clipR[idx0] + frac * (clipR[idx1] - clipR[idx0]);
        const float monoSample = 0.5f * (sL + sR);

        // Smooth 8 ms fade-in/out on grain edges to guarantee zero clicks
        const float progress = static_cast<float> (v.samplePos - v.sliceStart)
                               / static_cast<float> (std::max (1, v.sliceEnd - v.sliceStart));
        const float edgeEnv = std::min (std::min (1.0f, progress / 0.08f), std::min (1.0f, (1.0f - progress) / 0.12f));

        const float amp = v.gain * edgeEnv * followGainSmoothed * params.level;
        outL += monoSample * v.panL * amp;
        outR += monoSample * v.panR * amp;

        newestPosNorm = static_cast<float> (v.samplePos) / static_cast<float> (numSamples);
        v.samplePos += v.playbackRate;
        if (v.samplePos >= static_cast<double> (v.sliceEnd))
            v.active = false;
    }

    if (newestPosNorm > 0.0f)
        livePlayheadNorm.store (newestPosNorm, std::memory_order_relaxed);
}

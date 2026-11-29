#include "SyrinxEngine.h"

#include <algorithm>
#include <cmath>

namespace
{
struct TempoDivision
{
    const char* label;
    double cyclesPerBeat;
};

constexpr TempoDivision kTempoDivisions[] = {
    { "1/4",   1.0 },
    { "1/8",   2.0 },
    { "1/8T",  3.0 },
    { "1/16",  4.0 },
    { "1/16T", 6.0 },
    { "1/32",  8.0 }
};

double getTrillHz (float norm, bool tempoSync, double bpm)
{
    if (tempoSync)
    {
        const int idx = juce::jlimit (0, 5, static_cast<int> (std::floor (norm * 5.999f)));
        return (std::max (40.0, bpm) / 60.0) * kTempoDivisions[idx].cyclesPerBeat;
    }

    // Free organic bird trill range: 5 Hz (slow lark) -> 36 Hz (fast warbler)
    return 5.0 * std::pow (7.2, static_cast<double> (juce::jlimit (0.0f, 1.0f, norm)));
}
} // namespace

juce::String SyrinxEngine::formatTrillRate (float trillRateNorm, bool tempoSync)
{
    if (tempoSync)
    {
        const int idx = juce::jlimit (0, 5, static_cast<int> (std::floor (trillRateNorm * 5.999f)));
        return kTempoDivisions[idx].label;
    }

    const double hz = getTrillHz (trillRateNorm, false, 120.0);
    return juce::String (hz, 1) + " Hz";
}

void SyrinxEngine::prepare (double sampleRate, int maxChannels)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    numChannels = juce::jlimit (1, 2, maxChannels);

    juce::dsp::ProcessSpec spec { sr, 512, static_cast<juce::uint32> (numChannels) };

    formantFilterA.prepare (spec);
    formantFilterA.setType (juce::dsp::StateVariableTPTFilterType::bandpass);

    formantFilterB.prepare (spec);
    formantFilterB.setType (juce::dsp::StateVariableTPTFilterType::bandpass);

    whistleHpf.prepare (spec);
    whistleHpf.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    whistleHpf.setCutoffFrequency (420.0f);

    reset();
}

void SyrinxEngine::reset()
{
    for (auto& chBuf : pitchDelayBuf)
        chBuf.fill (0.0f);

    delayWritePos = 0;
    chirpEnv = 0.0f;
    chirpDirection = 1.0f;
    onsetCount = 0;
    trillPhase = 0.0;
    chaosPhase = 0.0;
    whistlePhaseA = 0.0;
    whistlePhaseB = 0.0;
    smoothedTargetHz = 880.0f;
    smoothedEnv = 0.0f;

    formantFilterA.reset();
    formantFilterB.reset();
    whistleHpf.reset();
}

float SyrinxEngine::readPitchDelay (int ch, float delaySamples) const
{
    const float clampedDelay = std::clamp (delaySamples, 1.0f, static_cast<float> (kDelayBufferSize - 4));
    const float readPos = static_cast<float> (delayWritePos) - clampedDelay;
    const int idx0 = static_cast<int> (std::floor (readPos)) & kDelayMask;
    const int idx1 = (idx0 + 1) & kDelayMask;
    const float frac = readPos - std::floor (readPos);

    const float s0 = pitchDelayBuf[static_cast<size_t> (ch)][static_cast<size_t> (idx0)];
    const float s1 = pitchDelayBuf[static_cast<size_t> (ch)][static_cast<size_t> (idx1)];
    return s0 + frac * (s1 - s0);
}

void SyrinxEngine::processSample (float& left,
                                  float& right,
                                  bool isStereo,
                                  const TrackerFrame& tracker,
                                  const Params& params)
{
    const float syrinxAmt = std::clamp (params.syrinxAmount, 0.0f, 1.0f);
    const float chirpAmt = std::clamp (params.chirpAmount, 0.0f, 1.0f);
    const float wild = std::clamp (params.wildness, 0.0f, 1.0f);

    if (syrinxAmt <= 0.001f && chirpAmt <= 0.001f)
    {
        // Keep delay buffer warm so automation fade-ins are click-free
        pitchDelayBuf[0][static_cast<size_t> (delayWritePos)] = left;
        if (isStereo)
            pitchDelayBuf[1][static_cast<size_t> (delayWritePos)] = right;
        delayWritePos = (delayWritePos + 1) & kDelayMask;
        return;
    }

    const float dt = 1.0f / static_cast<float> (sr);

    // 1. Trigger onset chirp scoop on vocal consonants / lead plucks
    if (tracker.onsetTriggered)
    {
        chirpEnv = 1.0f;
        ++onsetCount;
        // Musical mode scoops upward consistently; Wild alternates upward/downward biological chirps
        chirpDirection = (wild > 0.45f && (onsetCount % 3 == 0)) ? -1.0f : 1.0f;
    }
    else
    {
        chirpEnv *= std::exp (-dt / (0.045f + 0.080f * wild));
    }

    // 2. Trill & chaotic syrinx modulation phase
    const double baseTrillHz = getTrillHz (params.trillRateNorm, params.tempoSync, params.hostBpm);
    chaosPhase += juce::MathConstants<double>::twoPi * (1.7 + 4.3 * wild) * dt;
    if (chaosPhase >= juce::MathConstants<double>::twoPi)
        chaosPhase -= juce::MathConstants<double>::twoPi;

    const double jitter = 1.0 + static_cast<double> (wild * 0.28f) * std::sin (chaosPhase);
    const double trillHz = baseTrillHz * (params.tempoSync ? (1.0 + 0.12 * wild * std::sin (chaosPhase)) : jitter);

    trillPhase += juce::MathConstants<double>::twoPi * trillHz * dt;
    if (trillPhase >= juce::MathConstants<double>::twoPi)
        trillPhase -= juce::MathConstants<double>::twoPi;

    const float trillSine = static_cast<float> (std::sin (trillPhase));
    const float amFlutter = 1.0f - (0.35f * chirpAmt * (0.5f + 0.5f * wild)) * (0.5f - 0.5f * trillSine);

    // 3. Modulated delay line for pitch scoop + fast vibrato trill on the incoming track
    pitchDelayBuf[0][static_cast<size_t> (delayWritePos)] = left;
    if (isStereo)
        pitchDelayBuf[1][static_cast<size_t> (delayWritePos)] = right;

    const float baseDelayMs = 14.0f;
    // Chirp scoop sweeps delay downward (upward pitch spike) then relaxes back
    const float chirpSweepMs = chirpDirection * chirpEnv * (4.5f + 6.5f * wild) * chirpAmt;
    const float trillDepthMs = (0.35f + 1.45f * wild) * chirpAmt * (0.35f + 0.65f * tracker.fastEnvelope * 4.0f);
    const float delayMs = std::clamp (baseDelayMs - chirpSweepMs + trillDepthMs * trillSine, 1.5f, 42.0f);
    const float delaySamples = delayMs * 0.001f * static_cast<float> (sr);

    const float chirpedL = readPitchDelay (0, delaySamples) * amFlutter;
    const float chirpedR = (isStereo ? readPitchDelay (1, delaySamples) : chirpedL) * amFlutter;

    delayWritePos = (delayWritePos + 1) & kDelayMask;

    // 4. Track fundamental -> avian formant & dual-syrinx whistle targets
    float trackedHz = tracker.smoothedHz > 60.0f ? tracker.smoothedHz : 220.0f;
    if (! params.pitchLock && wild > 0.35f)
        trackedHz *= (1.0f + 0.35f * wild * static_cast<float> (std::sin (chaosPhase * 1.7)));

    // Bring vocal/lead pitch into bright avian formant register (~1.4 kHz - 4.8 kHz)
    float targetFormantA = trackedHz * (params.pitchLock ? 4.0f : 5.0f);
    while (targetFormantA < 1200.0f)
        targetFormantA *= 2.0f;
    while (targetFormantA > 4800.0f)
        targetFormantA *= 0.5f;

    targetFormantA *= (1.0f + chirpDirection * chirpEnv * 0.22f * chirpAmt + 0.06f * chirpAmt * trillSine);
    smoothedTargetHz += 0.015f * (targetFormantA - smoothedTargetHz);

    // Second syrinx voice: fifth or octave-plus avian harmonic
    const float syrinxRatio = params.pitchLock
                                  ? (wild > 0.55f ? 1.498f : 1.5f)
                                  : (1.33f + 0.45f * wild * (0.5f + 0.5f * static_cast<float> (std::sin (chaosPhase))));
    const float targetFormantB = std::clamp (smoothedTargetHz * syrinxRatio, 900.0f, static_cast<float> (sr * 0.42));
    const float clampedFormantA = std::clamp (smoothedTargetHz, 500.0f, static_cast<float> (sr * 0.42));

    const float qVal = 2.6f + 6.5f * syrinxAmt + 4.0f * wild;
    formantFilterA.setCutoffFrequency (clampedFormantA);
    formantFilterA.setResonance (qVal);
    formantFilterB.setCutoffFrequency (targetFormantB);
    formantFilterB.setResonance (qVal * 1.15f);

    // 5. Dual-membrane FM syrinx whistle driven by vocal/lead envelope
    smoothedEnv += 0.008f * (tracker.fastEnvelope - smoothedEnv);
    const float whistleGate = std::clamp (smoothedEnv * 3.8f, 0.0f, 1.0f);

    const float fmMod = static_cast<float> (std::sin (whistlePhaseB)) * (0.25f + 1.1f * wild) * (0.25f + 0.75f * chirpEnv);
    whistlePhaseA += juce::MathConstants<double>::twoPi * static_cast<double> (clampedFormantA * (1.0f + 0.14f * fmMod)) * dt;
    whistlePhaseB += juce::MathConstants<double>::twoPi * static_cast<double> (targetFormantB) * dt;
    if (whistlePhaseA >= juce::MathConstants<double>::twoPi)
        whistlePhaseA -= juce::MathConstants<double>::twoPi;
    if (whistlePhaseB >= juce::MathConstants<double>::twoPi)
        whistlePhaseB -= juce::MathConstants<double>::twoPi;

    const float whistleA = static_cast<float> (std::sin (whistlePhaseA));
    const float whistleB = static_cast<float> (std::sin (whistlePhaseB));
    const float syrinxWhistleL = (0.65f * whistleA + 0.45f * whistleB) * whistleGate * (0.14f + 0.16f * wild);
    const float syrinxWhistleR = (0.55f * whistleA + 0.55f * whistleB) * whistleGate * (0.14f + 0.16f * wild);

    // 6. Process track through dual syrinx resonators & blend smoothly
    const float hpL = whistleHpf.processSample (0, chirpedL);
    const float hpR = isStereo ? whistleHpf.processSample (1, chirpedR) : hpL;

    const float resL = formantFilterA.processSample (0, hpL) * 1.45f + formantFilterB.processSample (0, hpL) * 1.10f;
    const float resR = isStereo
                           ? (formantFilterA.processSample (1, hpR) * 1.45f + formantFilterB.processSample (1, hpR) * 1.10f)
                           : resL;

    // Crossfade from chirped track -> resonant syrinx vocal + bird whistle
    const float birdBodyMix = std::clamp (syrinxAmt * 0.85f, 0.0f, 1.0f);
    const float whistleMix = std::clamp (syrinxAmt * (0.30f + 0.55f * wild), 0.0f, 0.85f);

    const float outL = chirpedL * (1.0f - 0.55f * birdBodyMix) + resL * birdBodyMix + syrinxWhistleL * whistleMix;
    const float outR = chirpedR * (1.0f - 0.55f * birdBodyMix) + resR * birdBodyMix + syrinxWhistleR * whistleMix;

    // Blend with original dry input only proportionally to max(syrinxAmt, chirpAmt)
    const float activeBlend = std::clamp (std::max (syrinxAmt, chirpAmt * 0.65f), 0.0f, 1.0f);
    left = left * (1.0f - activeBlend) + outL * activeBlend;
    if (isStereo)
        right = right * (1.0f - activeBlend) + outR * activeBlend;
}

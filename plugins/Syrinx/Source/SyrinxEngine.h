#pragma once

#include <array>
#include <juce_dsp/juce_dsp.h>
#include "InputTracker.h"

/**
 * Track-to-Bird DSP Engine (Pure DSP, sample-free):
 *  - Onset Chirp Scoop + Tempo-Synced / Free Trill Pitch-Modulator
 *  - Dual-Voice Syrinx Resonator (avian formant filter pair + FM syrinx whistle)
 */
class SyrinxEngine
{
public:
    struct Params
    {
        float syrinxAmount = 0.45f;   // 0..1 overall track->bird transform blend
        float chirpAmount = 0.50f;    // 0..1 onset pitch scoop + trill depth
        float trillRateNorm = 0.45f;  // 0..1 (mapped to tempo division or free Hz)
        float wildness = 0.35f;       // 0..1 biological chaos, dual-voice spread & feathering
        bool pitchLock = true;
        bool tempoSync = true;
        double hostBpm = 120.0;
    };

    void prepare (double sampleRate, int maxChannels);
    void reset();

    /** Processes stereo/mono sample in-place according to tracker state and parameters. */
    void processSample (float& left,
                        float& right,
                        bool isStereo,
                        const TrackerFrame& tracker,
                        const Params& params);

    /** Human-readable readout of current trill rate (division or Hz). */
    static juce::String formatTrillRate (float trillRateNorm, bool tempoSync);

private:
    float readPitchDelay (int ch, float delaySamples) const;

    double sr = 44100.0;
    int numChannels = 2;

    // Circular buffer for smooth onset chirp pitch-scoop & trill modulation
    static constexpr int kDelayBufferSize = 4096;
    static constexpr int kDelayMask = kDelayBufferSize - 1;
    std::array<std::array<float, kDelayBufferSize>, 2> pitchDelayBuf {};
    int delayWritePos = 0;

    // Chirp envelope (decays quickly after onset) & trill LFO phase
    float chirpEnv = 0.0f;
    float chirpDirection = 1.0f;
    int onsetCount = 0;
    double trillPhase = 0.0;
    double chaosPhase = 0.0;

    // Dual-voice syrinx resonant formant filters (2 voices x 2 channels via separate L/R)
    juce::dsp::StateVariableTPTFilter<float> formantFilterA;
    juce::dsp::StateVariableTPTFilter<float> formantFilterB;
    juce::dsp::StateVariableTPTFilter<float> whistleHpf;

    // Syrinx dual-membrane FM whistle oscillators
    double whistlePhaseA = 0.0;
    double whistlePhaseB = 0.0;
    float smoothedTargetHz = 880.0f;
    float smoothedEnv = 0.0f;
};

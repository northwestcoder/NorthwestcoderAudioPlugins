#pragma once

#include <array>
#include <vector>
#include <juce_dsp/juce_dsp.h>
#include "BirdLibrary.h"

/**
 * Real-time STFT Cross-Synthesis / Spectral Morph Engine (4x Hann WOLA, 1024-pt FFT).
 * Carves the incoming vocal/lead spectrum using the bird clip's spectral envelope and whistling peaks
 * while keeping the track's phase and pitch contour intelligible.
 */
class SpectralMorphEngine
{
public:
    static constexpr int kFftOrder = 10;
    static constexpr int kFftSize = 1 << kFftOrder; // 1024
    static constexpr int kHopSize = kFftSize / 4;   // 256
    static constexpr int kNumBins = kFftSize / 2 + 1;

    SpectralMorphEngine();

    void prepare (double sampleRate, int maxChannels);
    void reset();

    /**
     * Processes one sample per channel through overlap-add STFT spectral morphing.
     * Note: introduces kFftSize samples of latency (reported to Logic via setLatencySamples).
     */
    void processSample (const BirdClip* clip,
                        float morphAmount,
                        float wildness,
                        float& left,
                        float& right,
                        bool isStereo);

private:
    void processFftFrame (const BirdClip* clip, float morphAmount, float wildness, bool isStereo);

    double sr = 44100.0;
    int numChannels = 2;

    juce::dsp::FFT fft;
    std::array<float, kFftSize> hannWindow {};

    // Per-channel circular input & output accumulation rings
    std::array<std::vector<float>, 2> inputRing;
    std::array<std::vector<float>, 2> outputRing;
    int ringPos = 0;
    int hopCounter = 0;

    // Read cursor into the active bird clip for spectral analysis
    double birdReadPos = 0.0;

    // Pre-allocated scratch buffers (zero allocations in audio callback)
    std::array<float, kFftSize * 2> trackFftBuf {};
    std::array<float, kFftSize * 2> birdFftBuf {};
    std::array<float, kNumBins> trackEnv {};
    std::array<float, kNumBins> birdEnv {};
    std::array<float, kNumBins> birdMag {};
};

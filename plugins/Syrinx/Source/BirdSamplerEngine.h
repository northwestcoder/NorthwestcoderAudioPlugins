#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include "BirdLibrary.h"
#include "InputTracker.h"

/**
 * Polyphonic Bird Audio Sampler & Flock Engine:
 *  - Plays segmented syllables or continuous textures from the active BirdClip
 *  - Supports Follow (sings with track), Call & Response (answers vocal/lead gaps), and Flock Scatter
 *  - Supports octave-folded Pitch Lock so bird recordings harmonize musically with vocals/leads
 */
class BirdSamplerEngine
{
public:
    enum TriggerMode
    {
        Follow = 0,
        CallAndResponse = 1,
        Flock = 2
    };

    enum IntervalMode
    {
        MinusOctave = 0,
        MinusFifth,
        Unison,
        PlusFifth,
        PlusOctave,
        NaturalPitch
    };

    struct Params
    {
        float level = 0.55f;
        float flockAmount = 0.35f;
        float wildness = 0.35f;
        int triggerMode = Follow;
        int intervalMode = Unison;
        bool pitchLock = true;
        bool tempoSync = true;
        double hostBpm = 120.0;
    };

    void prepare (double sampleRate);
    void reset();

    void processSample (const BirdClip* clip,
                        const TrackerFrame& tracker,
                        const Params& params,
                        float& outL,
                        float& outR);

    float getLivePlayheadNormalized() const noexcept { return livePlayheadNorm.load (std::memory_order_relaxed); }

private:
    struct Voice
    {
        bool active = false;
        double samplePos = 0.0;
        int sliceStart = 0;
        int sliceEnd = 0;
        double playbackRate = 1.0;
        float panL = 0.707f;
        float panR = 0.707f;
        float gain = 1.0f;
        float sliceNativeHz = 2200.0f;
    };

    void triggerVoice (const BirdClip& clip,
                       const TrackerFrame& tracker,
                       const Params& params,
                       float voiceGain);

    static float computeMusicalPlaybackRate (float clipNativeHz,
                                             float trackHz,
                                             double clipSampleRate,
                                             double hostSampleRate,
                                             int intervalMode,
                                             bool pitchLock,
                                             float wildness,
                                             float detuneSeed);

    double sr = 44100.0;
    static constexpr int kMaxVoices = 6;
    std::array<Voice, kMaxVoices> voices {};

    int nextSliceCursor = 0;
    uint32_t rngState = 0x9E3779B9u;
    float triggerTimerSec = 0.0f;
    int pendingResponseCalls = 0;
    float followGainSmoothed = 0.0f;
    std::atomic<float> livePlayheadNorm { 0.0f };

    float nextRandomSigned();
    float nextRandomUnit();
};

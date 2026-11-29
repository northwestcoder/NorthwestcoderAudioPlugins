#pragma once

#include <vector>

struct TrackerFrame
{
    float envelope = 0.0f;
    float fastEnvelope = 0.0f;
    float slowEnvelope = 0.0f;
    float detectedHz = 0.0f;
    float smoothedHz = 0.0f;
    float pitchConfidence = 0.0f;
    bool onsetTriggered = false;
    bool isSinging = false;
    bool phraseJustEnded = false;
    float gapDurationSeconds = 0.0f;
};

/**
 * Real-time monophonic pitch (YIN CMNDF), envelope, transient onset, and phrase-gap tracker
 * tuned for vocals and melodic lead instruments.
 */
class InputTracker
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Feeds one mono sample and updates envelope, onset, phrase state, and periodic pitch estimate. */
    TrackerFrame processSample (float monoSample);

    /** Offline pitch helper (e.g., for analyzing bird clip slices on load). */
    static float estimatePitchYin (const float* samples,
                                   int numSamples,
                                   double sampleRate,
                                   float minHz,
                                   float maxHz,
                                   float& outConfidence,
                                   std::vector<float>& scratchDiff);

private:
    double sr = 44100.0;

    // Envelope & onset detection
    float fastEnv = 0.0f;
    float slowEnv = 0.0f;
    float onsetThresholdEnv = 0.0f;
    float fastAtkCoeff = 0.0f;
    float fastRelCoeff = 0.0f;
    float slowAtkCoeff = 0.0f;
    float slowRelCoeff = 0.0f;
    float onsetCooldownSec = 0.0f;

    // Phrase / Call-and-Response tracking
    bool currentlySinging = false;
    float singHoldSec = 0.0f;
    float gapDurationSec = 10.0f;

    // YIN pitch ring buffer
    int yinWindowSize = 1024;
    int yinHopSize = 256;
    int writePos = 0;
    int hopCounter = 0;
    std::vector<float> ringBuffer;
    std::vector<float> contiguousBuffer;
    std::vector<float> yinScratch;

    float lastRawHz = 0.0f;
    float smoothedLogHz = 0.0f;
    float lastConfidence = 0.0f;
};

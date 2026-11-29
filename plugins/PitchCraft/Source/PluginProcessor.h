#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "AudioAnalyzer.h"
#include "MusicalScale.h"
#include "NoteModel.h"
#include "PhaseVocoderEngine.h"

class PitchCraftAudioProcessor final : public juce::AudioProcessor,
                                       private juce::Thread
{
public:
    enum class EngineMode : int
    {
        Grid = 0, // Melodyne-style loaded/captured note grid
        Live = 1  // Real-time Auto-Tune hybrid on input
    };

    struct LiveTrailPoint
    {
        float detectedMidi = 0.0f;
        float correctedMidi = 0.0f;
        bool voiced = false;
    };

    PitchCraftAudioProcessor();
    ~PitchCraftAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // --- Audio Loading & Transfer Capture ---
    bool loadAudioFile (const juce::File& file);
    juce::File findDefaultSampleFile() const;
    bool exportRenderedWav (const juce::File& destFile);
    void startTransferCapture();
    void stopTransferCaptureAndAnalyze();
    bool isTransferCapturing() const noexcept { return transferCapturing.load (std::memory_order_acquire); }

    bool isAnalyzing() const noexcept { return analyzing.load (std::memory_order_acquire); }
    float getAnalysisProgress() const noexcept { return analysisProgress.load (std::memory_order_relaxed); }
    bool hasLoadedAudio() const noexcept;
    juce::String getLoadedFileName() const;
    double getLoadedSampleRate() const noexcept { return sourceSampleRate.load (std::memory_order_relaxed); }
    int64_t getTotalEditSamples() const noexcept;

    // --- Transport Control ---
    void togglePlay();
    void setPlaying (bool shouldPlay);
    void stopAndRewind();
    void seekToFirstNote();
    void seekToSample (int64_t samplePos);
    bool isPlaying() const noexcept { return internalPlaying.load (std::memory_order_relaxed); }
    uint64_t getProcessBlockHeartbeat() const noexcept { return processBlockHeartbeat.load (std::memory_order_relaxed); }
    bool isHostPlaying() const noexcept { return lastHostPlaying.load (std::memory_order_relaxed); }
    void setLoopEnabled (bool enabled) noexcept { loopEnabled.store (enabled, std::memory_order_relaxed); }
    bool isLoopEnabled() const noexcept { return loopEnabled.load (std::memory_order_relaxed); }
    void setLoopRangeSamples (int64_t startSample, int64_t endSample) noexcept;
    int64_t getLoopStartSample() const noexcept { return loopStartSample.load (std::memory_order_relaxed); }
    int64_t getLoopEndSample() const noexcept { return loopEndSample.load (std::memory_order_relaxed); }
    int64_t getPlayheadSample() const noexcept { return playheadSample.load (std::memory_order_relaxed); }

    // --- Audition Note Slice ---
    void triggerAuditionSlice (int64_t editStartSample, int64_t editEndSample);

    // --- Note Project Access (Message Thread) ---
    pitchcraft::NoteProject& getProject() { return project; }
    const pitchcraft::NoteProject& getProject() const { return project; }
    void commitProjectChanges(); // Pushes fresh immutable snapshot to audio thread!
    void snapAllToSelectedScale (bool selectedOnly);
    void tightenPitchDrift (float targetDriftScale, bool selectedOnly);
    void removeAllVibrato (bool selectedOnly);
    void quantizeTimingToGrid (int gridSubdiv, bool selectedOnly);
    void autoDetectAndApplyKey();

    // --- Minimap Waveform Peaks (downsampled for UI) ---
    std::vector<float> getWaveformPeaks() const;
    int getSourceRevision() const noexcept { return sourceRevision.load (std::memory_order_acquire); }
    pitchcraft::KeyDetectionResult getDetectedKey() const noexcept;

    // --- Live Auto-Tune Telemetry ---
    std::vector<LiveTrailPoint> getLiveTrailSnapshot() const;

private:
    void run() override; // Background analysis thread
    void publishAudioAndSnapshot (std::shared_ptr<const juce::AudioBuffer<float>> buf,
                                  double sr,
                                  const juce::String& name,
                                  const juce::File& file,
                                  const pitchcraft::AudioAnalyzer::Result& res);
    void buildWaveformPeaks (const juce::AudioBuffer<float>& buf);

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioFormatManager formatManager;

    // Project & Snapshots
    pitchcraft::NoteProject project;
    mutable juce::SpinLock stateLock;
    std::shared_ptr<const juce::AudioBuffer<float>> activeAudioBuffer;
    std::shared_ptr<const pitchcraft::EngineSnapshot> activeSnapshot;
    std::vector<float> waveformPeaks;
    juce::File loadedFile;
    juce::String loadedFileName { "No Audio Loaded" };
    pitchcraft::KeyDetectionResult lastDetectedKey;

    // Pending audio for background analysis thread
    juce::CriticalSection pendingLock;
    std::shared_ptr<juce::AudioBuffer<float>> pendingBuffer;
    double pendingSampleRate = 48000.0;
    juce::String pendingName;
    juce::File pendingFile;

    std::atomic<bool> analyzing { false };
    std::atomic<bool> cancelAnalysis { false };
    std::atomic<float> analysisProgress { 0.0f };
    std::atomic<double> sourceSampleRate { 48000.0 };
    std::atomic<int> sourceRevision { 0 };

    // Transfer (live capture) buffer
    std::atomic<bool> transferCapturing { false };
    std::vector<float> transferL;
    std::vector<float> transferR;
    juce::CriticalSection transferLock;

    // DSP Engines
    pitchcraft::PhaseVocoderEngine gridVocoder;
    pitchcraft::PhaseVocoderEngine liveVocoder;
    juce::AudioBuffer<float> gridScratchBuffer;
    juce::AudioBuffer<float> dryScratchBuffer;

    // Transport State
    double hostSampleRate = 48000.0;
    std::atomic<bool> internalPlaying { false };
    std::atomic<bool> loopEnabled { true };
    std::atomic<int64_t> loopStartSample { 0 };
    std::atomic<int64_t> loopEndSample { 0 };
    std::atomic<int64_t> playheadSample { 0 };
    std::atomic<uint64_t> processBlockHeartbeat { 0 };
    std::atomic<bool> lastHostPlaying { false };
    bool wasHostPlaying = false;

    // Note slice audition state
    std::atomic<bool> auditionPending { false };
    std::atomic<int64_t> auditionStart { 0 };
    std::atomic<int64_t> auditionEnd { 0 };
    bool auditionActive = false;
    int64_t auditionCursor = 0;
    int64_t auditionStopAt = 0;

    // Live trail ring buffer for UI
    static constexpr int kLiveTrailSize = 256;
    std::array<LiveTrailPoint, kLiveTrailSize> liveTrail {};
    std::atomic<int> liveTrailWritePos { 0 };
    int liveTrailCounter = 0;

    // Cached APVTS pointers
    std::atomic<float>* modeParam          = nullptr;
    std::atomic<float>* rootKeyParam       = nullptr;
    std::atomic<float>* scaleParam         = nullptr;
    std::atomic<float>* bpmParam           = nullptr;
    std::atomic<float>* timeSigNumParam    = nullptr;
    std::atomic<float>* gridSubdivParam    = nullptr;
    std::atomic<float>* retuneSpeedParam   = nullptr;
    std::atomic<float>* globalPitchParam   = nullptr;
    std::atomic<float>* globalDriftParam   = nullptr;
    std::atomic<float>* globalVibratoParam = nullptr;
    std::atomic<float>* globalFormantParam = nullptr;
    std::atomic<float>* mixParam           = nullptr;
    std::atomic<float>* outputGainParam    = nullptr;
    std::atomic<float>* hostSyncParam      = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchCraftAudioProcessor)
};

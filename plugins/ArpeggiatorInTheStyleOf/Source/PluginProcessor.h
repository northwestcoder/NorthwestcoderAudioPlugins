#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_audio_processors/juce_audio_processors.h>
#include "ArtistStyles.h"
#include "StyleArpEngine.h"
#include "AuditionSynth.h"

struct NoteTelemetryEvent
{
    int midiNote = 60;
    int velocity = 96;
    float gateRatio = 0.8f;
    bool isRest = false;
    bool isGhost = false;
    bool isOrnament = false;
    arpstyle::TechniqueTag technique = arpstyle::TechniqueTag::ArpCell;
    double timeSeconds = 0.0;
};

class ArpeggiatorInTheStyleOfAudioProcessor final : public juce::AudioProcessor
{
public:
    ArpeggiatorInTheStyleOfAudioProcessor();
    ~ArpeggiatorInTheStyleOfAudioProcessor() override = default;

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

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Applies an artist preset (updates style + curated subdivision/variance/gate/swing/octaves)
    void applyArtistPreset (int artistIndex);

    // Virtual UI note control (lock-free atomic bitmasks for MIDI notes 0..127)
    void setUiChord (const int* notes, int count) noexcept;
    void setUiNoteState (int midiNote, bool isDown) noexcept;
    void clearUiNotes() noexcept;
    void triggerPanic() noexcept { pendingPanic.store (true, std::memory_order_release); }

    // Telemetry getters for Editor (safe on UI thread)
    uint64_t getUiNoteMaskLow() const noexcept  { return uiNoteMaskLow.load (std::memory_order_relaxed); }
    uint64_t getUiNoteMaskHigh() const noexcept { return uiNoteMaskHigh.load (std::memory_order_relaxed); }
    uint64_t getActivePoolMaskLow() const noexcept  { return activePoolMaskLow.load (std::memory_order_relaxed); }
    uint64_t getActivePoolMaskHigh() const noexcept { return activePoolMaskHigh.load (std::memory_order_relaxed); }

    int getLivePlayingNote() const noexcept { return livePlayingNote.load (std::memory_order_relaxed); }
    arpstyle::TechniqueTag getLiveTechnique() const noexcept
    {
        return static_cast<arpstyle::TechniqueTag> (liveTechnique.load (std::memory_order_relaxed));
    }
    float getLiveBpm() const noexcept { return liveBpm.load (std::memory_order_relaxed); }
    bool isLiveHostSynced() const noexcept { return liveHostSynced.load (std::memory_order_relaxed); }
    bool hasAudioOutputBus() const noexcept { return lastBlockHadAudioBus.load (std::memory_order_relaxed); }

    // Lock-free telemetry ring drain (returns number of new events copied)
    int drainTelemetryEvents (NoteTelemetryEvent* dest, int maxEvents, uint32_t& inOutReadCursor) const noexcept;
    uint32_t getTelemetryWriteCursor() const noexcept { return telemetryWriteCursor.load (std::memory_order_acquire); }

private:
    struct ActiveOutNote
    {
        bool active = false;
        int noteNumber = 0;
        int channel = 1;
        int samplesRemaining = 0;
    };

    struct DelayedNoteOn
    {
        bool active = false;
        int noteNumber = 0;
        int velocity = 96;
        int gateSamples = 1000;
        int delaySamples = 0;
    };

    void flushAllActiveNotes (juce::MidiBuffer& outMidi, int sampleOffset) noexcept;
    void emitNoteOnAt (juce::MidiBuffer& outMidi, int sampleOffset, int noteNumber, int velocity, int gateSamples) noexcept;
    void pushTelemetry (const arpstyle::StepOutput& step) noexcept;

    juce::AudioProcessorValueTreeState apvts;

    arpstyle::StyleArpEngine engine;
    arpstyle::AuditionSynth auditionSynth;

    double currentSampleRate = 44100.0;
    double elapsedSeconds = 0.0;
    double samplesUntilNextStep = 0.0;

    // Input note tracking (audio thread only)
    std::array<bool, 128> physicalHeld {};
    std::array<bool, 128> latchedNotes {};
    bool wasAnyInputActive = false;
    bool wasAnyPhysicalHeld = false;
    bool prevLatchState = false;
    int prevStyleIndex = -1;

    // Output MIDI note & swing delay tracking (audio thread only)
    std::array<ActiveOutNote, 64> activeOutNotes {};
    std::array<DelayedNoteOn, 16> delayedNoteOns {};
    juce::MidiBuffer workingMidi;
    arpstyle::NotePool notePool;

    // Lock-free UI virtual notes (0..63 in low, 64..127 in high)
    std::atomic<uint64_t> uiNoteMaskLow { 0 };
    std::atomic<uint64_t> uiNoteMaskHigh { 0 };
    std::atomic<bool> pendingPanic { false };

    // Live telemetry
    std::atomic<uint64_t> activePoolMaskLow { 0 };
    std::atomic<uint64_t> activePoolMaskHigh { 0 };
    std::atomic<int> livePlayingNote { -1 };
    std::atomic<int> liveTechnique { 0 };
    std::atomic<float> liveBpm { 112.0f };
    std::atomic<bool> liveHostSynced { false };
    std::atomic<bool> lastBlockHadAudioBus { false };

    static constexpr int kTelemetryRingSize = 64;
    std::array<NoteTelemetryEvent, kTelemetryRingSize> telemetryRing {};
    std::atomic<uint32_t> telemetryWriteCursor { 0 };

    // Cached APVTS parameter pointers
    std::atomic<float>* styleParam           = nullptr;
    std::atomic<float>* subdivisionParam     = nullptr;
    std::atomic<float>* varianceParam        = nullptr;
    std::atomic<float>* octaveSpanParam      = nullptr;
    std::atomic<float>* gateParam            = nullptr;
    std::atomic<float>* swingRubatoParam     = nullptr;
    std::atomic<float>* tempoParam           = nullptr;
    std::atomic<float>* hostSyncParam        = nullptr;
    std::atomic<float>* latchParam           = nullptr;
    std::atomic<float>* harmonizeSingleParam = nullptr;
    std::atomic<float>* auditionParam        = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArpeggiatorInTheStyleOfAudioProcessor)
};

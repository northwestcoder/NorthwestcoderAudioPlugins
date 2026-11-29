#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <juce_audio_formats/juce_audio_formats.h>

struct BirdSlice
{
    int startSample = 0;
    int lengthSamples = 0;
    float estimatedHz = 2200.0f;
    float pitchConfidence = 0.0f;
};

struct BirdClip
{
    juce::String name;
    juce::String sourcePath;
    bool isCustomFile = false;
    double sampleRate = 44100.0;
    juce::AudioBuffer<float> audio;
    std::vector<BirdSlice> slices;
    std::vector<float> waveformPreview; // 128 normalized peak bars in [0, 1]
    float medianHz = 2200.0f;
};

/**
 * Manages built-in synthetic bird presets and user-loaded audio files (.wav, .aiff, .mp3, .ogg, etc.).
 * Thread-safe, wait-free active clip access for the audio thread.
 */
class BirdLibrary
{
public:
    enum BuiltinPreset
    {
        SongbirdWarbler = 0,
        WoodlandThrush,
        MeadowLark,
        CanopyFlock,
        NightOwlLoon,
        CustomFile,
        NumPresets
    };

    BirdLibrary();
    ~BirdLibrary() = default;

    static juce::StringArray getPresetNames();

    /** Generates all 5 synthetic bird presets once at startup. */
    void initializeBuiltinPresets();

    /** Selects one of the built-in presets (message thread). */
    void selectBuiltinPreset (int presetIndex);

    /** Loads a user audio file from disk (message thread). Returns empty string on success or an error message. */
    juce::String loadAudioFile (const juce::File& file);

    /** Wait-free read from the audio thread. Never returns nullptr after initializeBuiltinPresets(). */
    const BirdClip* getActiveClip() const noexcept
    {
        return activeClip.load (std::memory_order_acquire);
    }

    int getCurrentPresetIndex() const noexcept { return currentPresetIndex.load (std::memory_order_relaxed); }

private:
    std::unique_ptr<BirdClip> createSyntheticPreset (int presetIndex) const;
    static void analyzeClipSlicesAndPreview (BirdClip& clip);

    juce::AudioFormatManager formatManager;
    std::vector<std::unique_ptr<BirdClip>> builtinClips;
    std::vector<std::unique_ptr<BirdClip>> loadedCustomClips;
    std::atomic<const BirdClip*> activeClip { nullptr };
    std::atomic<int> currentPresetIndex { SongbirdWarbler };
};

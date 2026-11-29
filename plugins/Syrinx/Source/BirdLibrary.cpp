#include "BirdLibrary.h"
#include "InputTracker.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPresetSampleRate = 44100.0;

float softLimit (float x)
{
    return std::tanh (x);
}
} // namespace

BirdLibrary::BirdLibrary()
{
    formatManager.registerBasicFormats();
    initializeBuiltinPresets();
}

juce::StringArray BirdLibrary::getPresetNames()
{
    return {
        "Songbird Warbler",
        "Woodland Thrush",
        "Meadow Lark",
        "Canopy Flock",
        "Night Owl & Loon",
        "Custom Audio File"
    };
}

void BirdLibrary::initializeBuiltinPresets()
{
    if (! builtinClips.empty())
        return;

    for (int i = 0; i < CustomFile; ++i)
        builtinClips.push_back (createSyntheticPreset (i));

    activeClip.store (builtinClips[0].get(), std::memory_order_release);
    currentPresetIndex.store (0, std::memory_order_release);
}

void BirdLibrary::selectBuiltinPreset (int presetIndex)
{
    if (builtinClips.empty())
        initializeBuiltinPresets();

    if (presetIndex >= 0 && presetIndex < static_cast<int> (builtinClips.size()))
    {
        activeClip.store (builtinClips[static_cast<size_t> (presetIndex)].get(), std::memory_order_release);
        currentPresetIndex.store (presetIndex, std::memory_order_release);
    }
    else if (presetIndex == CustomFile && ! loadedCustomClips.empty())
    {
        activeClip.store (loadedCustomClips.back().get(), std::memory_order_release);
        currentPresetIndex.store (CustomFile, std::memory_order_release);
    }
}

juce::String BirdLibrary::loadAudioFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return "File not found.";

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
        return "Unsupported audio format.";

    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return "Empty audio file.";

    // Cap loaded bird reference clips at 30 seconds to keep memory bounded and instant
    const int maxSamples = static_cast<int> (std::min<juce::int64> (reader->lengthInSamples,
                                                                     static_cast<juce::int64> (reader->sampleRate * 30.0)));
    const int numChannels = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));

    auto clip = std::make_unique<BirdClip>();
    clip->name = file.getFileNameWithoutExtension();
    clip->sourcePath = file.getFullPathName();
    clip->isCustomFile = true;
    clip->sampleRate = reader->sampleRate;
    clip->audio.setSize (2, maxSamples);
    clip->audio.clear();

    reader->read (&clip->audio, 0, maxSamples, 0, true, numChannels > 1);
    if (numChannels == 1)
        clip->audio.copyFrom (1, 0, clip->audio, 0, 0, maxSamples);

    // Normalize peak to -1 dBFS for consistent level matching against vocals/leads
    const float peak = clip->audio.getMagnitude (0, maxSamples);
    if (peak > 1e-5f)
        clip->audio.applyGain (0.89f / peak);

    analyzeClipSlicesAndPreview (*clip);

    const BirdClip* rawPtr = clip.get();
    loadedCustomClips.push_back (std::move (clip));
    activeClip.store (rawPtr, std::memory_order_release);
    currentPresetIndex.store (CustomFile, std::memory_order_release);
    return {};
}

std::unique_ptr<BirdClip> BirdLibrary::createSyntheticPreset (int presetIndex) const
{
    auto clip = std::make_unique<BirdClip>();
    clip->name = getPresetNames()[presetIndex];
    clip->isCustomFile = false;
    clip->sampleRate = kPresetSampleRate;

    constexpr double durationSec = 4.5;
    const int totalSamples = static_cast<int> (durationSec * kPresetSampleRate);
    clip->audio.setSize (2, totalSamples);
    clip->audio.clear();

    float* L = clip->audio.getWritePointer (0);
    float* R = clip->audio.getWritePointer (1);

    auto addNote = [&] (double startSec, double lenSec, double fStart, double fEnd,
                        double vibRate, double vibDepthRatio, double harmonic2Amp,
                        double pan, float gain)
    {
        const int s0 = std::max (0, static_cast<int> (startSec * kPresetSampleRate));
        const int nLen = std::min (totalSamples - s0, static_cast<int> (lenSec * kPresetSampleRate));
        if (nLen <= 16)
            return;

        const float panL = std::cos (static_cast<float> ((pan + 1.0) * 0.25 * juce::MathConstants<double>::pi));
        const float panR = std::sin (static_cast<float> ((pan + 1.0) * 0.25 * juce::MathConstants<double>::pi));

        double phase1 = 0.0;
        double phase2 = 0.0;
        for (int i = 0; i < nLen; ++i)
        {
            const double u = static_cast<double> (i) / static_cast<double> (nLen);
            // Smooth bird-syllable envelope (fast attack, arched body, soft tail)
            const double atk = std::min (1.0, u / 0.12);
            const double rel = std::pow (std::sin (juce::MathConstants<double>::pi * u), 0.55);
            const double env = atk * rel;

            const double baseFreq = fStart * std::pow (fEnd / std::max (20.0, fStart), u);
            const double vib = 1.0 + vibDepthRatio * std::sin (juce::MathConstants<double>::twoPi * vibRate * (static_cast<double> (i) / kPresetSampleRate));
            const double freq = baseFreq * vib;

            phase1 += juce::MathConstants<double>::twoPi * freq / kPresetSampleRate;
            // Syrinx second voice slightly detuned or fifth/octave whistle
            phase2 += juce::MathConstants<double>::twoPi * (freq * 1.498) / kPresetSampleRate;

            const float sample = static_cast<float> ((std::sin (phase1)
                                                      + harmonic2Amp * std::sin (phase2)
                                                      + 0.14 * std::sin (2.0 * phase1)) * env) * gain;

            L[s0 + i] += sample * panL;
            R[s0 + i] += sample * panR;
        }
    };

    switch (presetIndex)
    {
        case SongbirdWarbler:
        {
            // Rapid melodic chirps + fast warble phrases (musical high bird)
            const double notes[][4] = {
                { 0.08, 0.14, 2400, 3600 }, { 0.24, 0.12, 3100, 4200 }, { 0.39, 0.22, 3900, 2900 },
                { 0.72, 0.10, 2700, 4400 }, { 0.84, 0.10, 2900, 4600 }, { 0.96, 0.28, 3500, 4900 },
                { 1.45, 0.13, 3200, 2400 }, { 1.60, 0.16, 2600, 3900 }, { 1.82, 0.30, 3800, 3400 },
                { 2.35, 0.11, 2800, 4100 }, { 2.48, 0.11, 3100, 4500 }, { 2.61, 0.11, 3300, 4700 },
                { 2.75, 0.35, 4200, 2800 }, { 3.35, 0.18, 2500, 3800 }, { 3.58, 0.26, 3600, 4800 },
                { 3.92, 0.22, 3900, 2600 }
            };
            int idx = 0;
            for (const auto& n : notes)
            {
                addNote (n[0], n[1], n[2], n[3], 28.0, 0.06, 0.18, (idx % 2 == 0 ? -0.25 : 0.25), 0.55f);
                ++idx;
            }
            break;
        }

        case WoodlandThrush:
        {
            // Flute-like dual-syrinx ethereal harmonies & cascading notes
            addNote (0.10, 0.42, 1650, 1980, 14.0, 0.025, 0.52, -0.30, 0.50f);
            addNote (0.56, 0.38, 2200, 1760, 18.0, 0.030, 0.48,  0.22, 0.48f);
            addNote (1.12, 0.46, 1850, 2480, 22.0, 0.035, 0.55, -0.15, 0.50f);
            addNote (1.66, 0.35, 2640, 2100, 26.0, 0.040, 0.44,  0.30, 0.45f);
            addNote (2.25, 0.50, 1760, 2200, 16.0, 0.022, 0.58, -0.25, 0.50f);
            addNote (2.82, 0.40, 2340, 1960, 20.0, 0.032, 0.50,  0.18, 0.48f);
            addNote (3.45, 0.55, 1980, 2640, 24.0, 0.038, 0.52,  0.00, 0.48f);
            break;
        }

        case MeadowLark:
        {
            // Expressive upward whistles & bright staccato tweeps
            addNote (0.10, 0.28, 1900, 3800, 12.0, 0.02, 0.22, -0.2, 0.55f);
            addNote (0.44, 0.14, 3900, 2900,  0.0, 0.00, 0.15,  0.1, 0.50f);
            addNote (0.72, 0.34, 2200, 4400, 16.0, 0.03, 0.25,  0.2, 0.52f);
            addNote (1.28, 0.12, 3400, 4800,  0.0, 0.00, 0.12, -0.3, 0.52f);
            addNote (1.44, 0.12, 3600, 5000,  0.0, 0.00, 0.12,  0.3, 0.52f);
            addNote (1.68, 0.42, 4100, 2400, 19.0, 0.04, 0.28,  0.0, 0.52f);
            addNote (2.40, 0.30, 2100, 3900, 14.0, 0.02, 0.20, -0.2, 0.55f);
            addNote (2.80, 0.36, 3200, 4700, 22.0, 0.04, 0.25,  0.25, 0.52f);
            addNote (3.40, 0.44, 3800, 2600, 17.0, 0.03, 0.24, -0.1, 0.50f);
            break;
        }

        case CanopyFlock:
        {
            // Overlapping stereo bird calls across a wide forest canopy
            for (int i = 0; i < 26; ++i)
            {
                const double t = 0.06 + i * 0.165;
                const double pan = std::sin (i * 1.7) * 0.85;
                const double f0 = 2100.0 + ((i * 571) % 2300);
                const double f1 = f0 * (i % 3 == 0 ? 1.42 : (i % 3 == 1 ? 0.74 : 1.18));
                addNote (t, 0.11 + (i % 4) * 0.045, f0, f1, 24.0 + (i % 5) * 4.0, 0.05, 0.22, pan, 0.42f);
            }
            break;
        }

        case NightOwlLoon:
        default:
        {
            // Deep haunting hoots & tremolo wails (ideal for warm vocals & dark leads)
            addNote (0.12, 0.58, 440, 520,  6.5, 0.015, 0.12, -0.35, 0.60f);
            addNote (0.82, 0.65, 550, 410,  7.5, 0.025, 0.18,  0.25, 0.60f);
            addNote (1.75, 0.72, 660, 790, 10.5, 0.035, 0.25, -0.15, 0.55f);
            addNote (2.68, 0.55, 490, 390,  6.0, 0.018, 0.10,  0.30, 0.58f);
            addNote (3.42, 0.85, 587, 440,  9.0, 0.030, 0.20,  0.00, 0.58f);
            break;
        }
    }

    for (int i = 0; i < totalSamples; ++i)
    {
        L[i] = softLimit (L[i]);
        R[i] = softLimit (R[i]);
    }

    analyzeClipSlicesAndPreview (*clip);
    return clip;
}

void BirdLibrary::analyzeClipSlicesAndPreview (BirdClip& clip)
{
    const int numSamples = clip.audio.getNumSamples();
    if (numSamples <= 0)
        return;

    const float* L = clip.audio.getReadPointer (0);
    const float* R = clip.audio.getNumChannels() > 1 ? clip.audio.getReadPointer (1) : L;

    // 1. 128-bar waveform preview
    constexpr int kPreviewBars = 128;
    clip.waveformPreview.assign (kPreviewBars, 0.0f);
    const int samplesPerBar = std::max (1, numSamples / kPreviewBars);
    for (int b = 0; b < kPreviewBars; ++b)
    {
        const int start = b * samplesPerBar;
        const int end = std::min (numSamples, start + samplesPerBar);
        float peak = 0.0f;
        for (int i = start; i < end; ++i)
            peak = std::max (peak, 0.5f * (std::abs (L[i]) + std::abs (R[i])));
        clip.waveformPreview[static_cast<size_t> (b)] = std::clamp (peak, 0.0f, 1.0f);
    }

    // 2. Syllable / chirp slice segmentation using smoothed energy envelope
    clip.slices.clear();
    const int step = std::max (64, static_cast<int> (clip.sampleRate * 0.010)); // 10 ms frame
    const int minSliceLen = static_cast<int> (clip.sampleRate * 0.055);
    const int minSilenceGap = static_cast<int> (clip.sampleRate * 0.045);

    std::vector<float> pitchScratch;
    std::vector<float> monoWindow (2048, 0.0f);
    std::vector<float> validPitches;

    bool inSlice = false;
    int sliceStart = 0;
    int silenceSamples = 0;

    for (int pos = 0; pos < numSamples; pos += step)
    {
        const int end = std::min (numSamples, pos + step);
        float rmsSq = 0.0f;
        for (int i = pos; i < end; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            rmsSq += m * m;
        }
        const float rms = std::sqrt (rmsSq / static_cast<float> (end - pos));

        if (! inSlice && rms > 0.045f)
        {
            inSlice = true;
            sliceStart = std::max (0, pos - step);
            silenceSamples = 0;
        }
        else if (inSlice)
        {
            if (rms < 0.022f)
                silenceSamples += (end - pos);
            else
                silenceSamples = 0;

            if (silenceSamples >= minSilenceGap || end >= numSamples)
            {
                const int sliceEnd = end >= numSamples ? numSamples : std::max (sliceStart + minSliceLen, pos - silenceSamples / 2);
                const int sliceLen = sliceEnd - sliceStart;
                if (sliceLen >= minSliceLen)
                {
                    BirdSlice slice;
                    slice.startSample = sliceStart;
                    slice.lengthSamples = sliceLen;

                    const int analysisCenter = sliceStart + sliceLen / 2;
                    const int analysisLen = std::min (static_cast<int> (monoWindow.size()), sliceLen);
                    const int analysisStart = std::max (sliceStart, analysisCenter - analysisLen / 2);

                    for (int k = 0; k < analysisLen; ++k)
                        monoWindow[static_cast<size_t> (k)] = 0.5f * (L[analysisStart + k] + R[analysisStart + k]);

                    float conf = 0.0f;
                    const float hz = InputTracker::estimatePitchYin (monoWindow.data(),
                                                                       analysisLen,
                                                                       clip.sampleRate,
                                                                       250.0f,
                                                                       6500.0f,
                                                                       conf,
                                                                       pitchScratch);
                    if (hz > 0.0f && conf > 0.45f)
                    {
                        slice.estimatedHz = hz;
                        slice.pitchConfidence = conf;
                        validPitches.push_back (hz);
                    }

                    clip.slices.push_back (slice);
                }
                inSlice = false;
                silenceSamples = 0;
            }
        }
    }

    // Fallback: whole clip as one slice if no distinct silence-separated syllables found
    if (clip.slices.empty())
    {
        BirdSlice fallback;
        fallback.startSample = 0;
        fallback.lengthSamples = numSamples;
        const int analysisLen = std::min (static_cast<int> (monoWindow.size()), numSamples);
        for (int k = 0; k < analysisLen; ++k)
            monoWindow[static_cast<size_t> (k)] = 0.5f * (L[k] + R[k]);

        float conf = 0.0f;
        const float hz = InputTracker::estimatePitchYin (monoWindow.data(),
                                                           analysisLen,
                                                           clip.sampleRate,
                                                           250.0f,
                                                           6500.0f,
                                                           conf,
                                                           pitchScratch);
        fallback.estimatedHz = hz > 0.0f ? hz : 2200.0f;
        fallback.pitchConfidence = conf;
        clip.slices.push_back (fallback);
        clip.medianHz = fallback.estimatedHz;
    }
    else if (! validPitches.empty())
    {
        std::sort (validPitches.begin(), validPitches.end());
        clip.medianHz = validPitches[validPitches.size() / 2];
        for (auto& s : clip.slices)
        {
            if (s.pitchConfidence <= 0.45f)
                s.estimatedHz = clip.medianHz;
        }
    }
}

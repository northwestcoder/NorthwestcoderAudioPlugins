#pragma once

#include <array>
#include <cmath>
#include <vector>
#include <juce_core/juce_core.h>

namespace pitchcraft
{

enum class ScaleType : int
{
    Chromatic = 0,
    Major,
    NaturalMinor,
    HarmonicMinor,
    MelodicMinor,
    Dorian,
    Mixolydian,
    PentatonicMajor,
    PentatonicMinor,
    Blues,
    NumScales
};

inline const char* getKeyName (int keyIndex) noexcept
{
    static constexpr std::array<const char*, 12> names {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };
    return names[static_cast<size_t> (((keyIndex % 12) + 12) % 12)];
}

inline const char* getScaleName (ScaleType scale) noexcept
{
    switch (scale)
    {
        case ScaleType::Chromatic:       return "Chromatic";
        case ScaleType::Major:           return "Major";
        case ScaleType::NaturalMinor:    return "Natural Minor";
        case ScaleType::HarmonicMinor:   return "Harmonic Minor";
        case ScaleType::MelodicMinor:    return "Melodic Minor";
        case ScaleType::Dorian:          return "Dorian";
        case ScaleType::Mixolydian:      return "Mixolydian";
        case ScaleType::PentatonicMajor: return "Pentatonic Maj";
        case ScaleType::PentatonicMinor: return "Pentatonic Min";
        case ScaleType::Blues:           return "Blues";
        case ScaleType::NumScales:
        default:                         return "Chromatic";
    }
}

inline std::array<bool, 12> getScaleMask (int rootKey, ScaleType scale) noexcept
{
    static constexpr std::array<std::array<int, 12>, 10> masks {{
        { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, // Chromatic
        { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }, // Major
        { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 }, // Natural Minor
        { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1 }, // Harmonic Minor
        { 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 1 }, // Melodic Minor
        { 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0 }, // Dorian
        { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0 }, // Mixolydian
        { 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0 }, // Pentatonic Major
        { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0 }, // Pentatonic Minor
        { 1, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0 }  // Blues
    }};

    const int idx = juce::jlimit (0, static_cast<int> (ScaleType::NumScales) - 1, static_cast<int> (scale));
    const int root = ((rootKey % 12) + 12) % 12;

    std::array<bool, 12> out {};
    for (int i = 0; i < 12; ++i)
        out[static_cast<size_t> ((root + i) % 12)] = (masks[static_cast<size_t> (idx)][static_cast<size_t> (i)] != 0);
    return out;
}

inline bool isMidiInScale (int midiNote, int rootKey, ScaleType scale) noexcept
{
    const auto mask = getScaleMask (rootKey, scale);
    const int pc = ((midiNote % 12) + 12) % 12;
    return mask[static_cast<size_t> (pc)];
}

inline int snapMidiToScale (float midiFloat, int rootKey, ScaleType scale) noexcept
{
    const auto mask = getScaleMask (rootKey, scale);
    const int base = static_cast<int> (std::round (midiFloat));

    float bestDist = 1.0e9f;
    int bestMidi = base;

    for (int offset = -12; offset <= 12; ++offset)
    {
        const int cand = base + offset;
        const int pc = ((cand % 12) + 12) % 12;
        if (! mask[static_cast<size_t> (pc)])
            continue;

        const float d = std::abs (static_cast<float> (cand) - midiFloat);
        if (d < bestDist)
        {
            bestDist = d;
            bestMidi = cand;
        }
    }
    return bestMidi;
}

inline juce::String midiToNoteName (float midiFloat, bool includeCents = false)
{
    const int rounded = static_cast<int> (std::round (midiFloat));
    const int cents = static_cast<int> (std::round ((midiFloat - static_cast<float> (rounded)) * 100.0f));
    const int pc = ((rounded % 12) + 12) % 12;
    const int octave = (rounded / 12) - 1;

    juce::String name = juce::String (getKeyName (pc)) + juce::String (octave);
    if (includeCents)
        name << (cents >= 0 ? " +" : " ") << cents << "c";
    return name;
}

inline float hzToMidi (float hz) noexcept
{
    if (hz <= 1.0f)
        return 0.0f;
    return 69.0f + 12.0f * std::log2 (hz / 440.0f);
}

inline float midiToHz (float midi) noexcept
{
    return 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
}

struct KeyDetectionResult
{
    int rootKey = 0;
    ScaleType scale = ScaleType::Major;
    float confidence = 0.0f;
};

/** Weighted pitch-class correlation against Major and Natural Minor profiles. */
inline KeyDetectionResult detectKeyFromHistogram (const std::array<double, 12>& pcWeights) noexcept
{
    // Krumhansl-Schmuckler-inspired vocal weights
    static constexpr std::array<double, 12> majorProfile {
        6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
    };
    static constexpr std::array<double, 12> minorProfile {
        6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
    };

    double sumW = 0.0;
    for (double w : pcWeights)
        sumW += w;

    if (sumW <= 1.0e-6)
        return {};

    auto correlate = [&] (const std::array<double, 12>& prof, int root) -> double
    {
        double meanH = sumW / 12.0;
        double meanP = 0.0;
        for (double p : prof) meanP += p;
        meanP /= 12.0;

        double num = 0.0, denH = 0.0, denP = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            const double h = pcWeights[static_cast<size_t> ((root + i) % 12)] - meanH;
            const double p = prof[static_cast<size_t> (i)] - meanP;
            num += h * p;
            denH += h * h;
            denP += p * p;
        }
        return (denH > 1e-9 && denP > 1e-9) ? (num / std::sqrt (denH * denP)) : 0.0;
    };

    KeyDetectionResult best;
    double bestScore = -1.0e9;

    for (int root = 0; root < 12; ++root)
    {
        const double maj = correlate (majorProfile, root);
        if (maj > bestScore)
        {
            bestScore = maj;
            best.rootKey = root;
            best.scale = ScaleType::Major;
        }
        const double min = correlate (minorProfile, root);
        if (min > bestScore)
        {
            bestScore = min;
            best.rootKey = root;
            best.scale = ScaleType::NaturalMinor;
        }
    }

    best.confidence = static_cast<float> (juce::jlimit (0.0, 1.0, (bestScore + 1.0) * 0.5));
    return best;
}

} // namespace pitchcraft

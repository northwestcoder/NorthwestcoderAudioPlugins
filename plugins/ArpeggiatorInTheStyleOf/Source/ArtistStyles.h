#pragma once

#include <array>
#include <cstdint>
#include <juce_gui_basics/juce_gui_basics.h>

namespace arpstyle
{

enum class ArtistId : int
{
    Bach = 0,
    Mozart,
    Beethoven,
    Chopin,
    Debussy,
    Shostakovich,
    MilesDavis,
    JohnColtrane,
    MichaelBrecker,
    JanekGwizdala,
    Count
};

constexpr int kNumArtists = static_cast<int> (ArtistId::Count);

enum class SubdivisionId : int
{
    Half = 0,
    Quarter,
    QuarterTriplet,
    Eighth,
    EighthTriplet,
    DottedEighth,
    Sixteenth,
    SixteenthTriplet,
    ThirtySecond,
    Count
};

constexpr int kNumSubdivisions = static_cast<int> (SubdivisionId::Count);

struct SubdivisionSpec
{
    const char* shortLabel;
    const char* longName;
    double beatsPerStep;
};

inline constexpr std::array<SubdivisionSpec, kNumSubdivisions> kSubdivisions {{
    { "1/2",   "Half Note",         2.0 },
    { "1/4",   "Quarter Note",      1.0 },
    { "1/4T",  "Quarter Triplet",   2.0 / 3.0 },
    { "1/8",   "Eighth Note",       0.5 },
    { "1/8T",  "Eighth Triplet",    1.0 / 3.0 },
    { "1/8.",  "Dotted Eighth",     0.75 },
    { "1/16",  "Sixteenth Note",    0.25 },
    { "1/16T", "Sixteenth Triplet", 1.0 / 6.0 },
    { "1/32",  "Thirty-Second",     0.125 }
}};

struct ArtistProfile
{
    ArtistId id;
    const char* name;
    const char* shortName;
    const char* eraTag;
    const char* signatureTag;
    const char* varianceHint;
    uint32_t accentArgb;
    SubdivisionId defaultSubdivision;
    float defaultVariance;
    float defaultGate;
    float defaultSwingRubato;
    int defaultOctaves;
};

inline constexpr std::array<ArtistProfile, kNumArtists> kArtists {{
    {
        ArtistId::Bach,
        "J.S. Bach",
        "Bach",
        "Baroque • 1685",
        "Basso Pedal & Counterpoint",
        "Adds baroque turns, passing tones & voice inversion",
        0xFFE5A93C,
        SubdivisionId::Sixteenth,
        0.25f, 0.82f, 0.05f, 2
    },
    {
        ArtistId::Mozart,
        "W.A. Mozart",
        "Mozart",
        "Classical • 1756",
        "Alberti Bass & Galant Turns",
        "Injects upper appoggiaturas & pearly cadence scales",
        0xFFF2C14E,
        SubdivisionId::Sixteenth,
        0.22f, 0.72f, 0.08f, 2
    },
    {
        ArtistId::Beethoven,
        "L. van Beethoven",
        "Beethoven",
        "Sturm & Drang • 1770",
        "Heroic Surge & Sforzando",
        "Unleashes octave leaps, dim7 tension & sfz accents",
        0xFFE05246,
        SubdivisionId::EighthTriplet,
        0.36f, 0.86f, 0.12f, 3
    },
    {
        ArtistId::Chopin,
        "Frédéric Chopin",
        "Chopin",
        "Romantic • 1810",
        "Nocturne Rubato & Fioritura",
        "Expands harp 10ths, elastic rubato & chromatic runs",
        0xFFD988B9,
        SubdivisionId::Sixteenth,
        0.42f, 1.12f, 0.58f, 3
    },
    {
        ArtistId::Debussy,
        "Claude Debussy",
        "Debussy",
        "Impressionist • 1862",
        "Whole-Tone & 9th Shimmer",
        "Floats Lydian #11 / 9th halos & liquid cascades",
        0xFF4FB3A8,
        SubdivisionId::SixteenthTriplet,
        0.45f, 1.18f, 0.45f, 2
    },
    {
        ArtistId::Shostakovich,
        "Dmitri Shostakovich",
        "Shostakovich",
        "20th C. • 1906",
        "DSCH Motif & Staccatissimo",
        "Injects DSCH (D-Eb-C-B), tritones & sardonic spikes",
        0xFFC94A4A,
        SubdivisionId::Eighth,
        0.40f, 0.44f, 0.14f, 2
    },
    {
        ArtistId::MilesDavis,
        "Miles Davis",
        "Miles Davis",
        "Cool Modal • 1926",
        "Modal Space & Rests",
        "Shapes breath rests, Dorian 9/13s & laid-back pocket",
        0xFF5B8DEF,
        SubdivisionId::Eighth,
        0.48f, 0.76f, 0.64f, 2
    },
    {
        ArtistId::JohnColtrane,
        "John Coltrane",
        "John Coltrane",
        "Sheets of Sound • 1926",
        "1-2-3-5 & Giant Steps M3",
        "Triggers M3 key-cycle shifts & double-time flurries",
        0xFFFF8C42,
        SubdivisionId::Sixteenth,
        0.55f, 0.68f, 0.42f, 3
    },
    {
        ArtistId::MichaelBrecker,
        "Michael Brecker",
        "Michael Brecker",
        "Post-Bop Tenor • 1949",
        "Chromatic Enclosures & 4ths",
        "Weaves enclosures, quartal leaps & rapid bursts",
        0xFFA77BFF,
        SubdivisionId::Sixteenth,
        0.52f, 0.62f, 0.34f, 2
    },
    {
        ArtistId::JanekGwizdala,
        "Janek Gwizdala",
        "Janek Gwizdala",
        "Modern Fusion • Bass",
        "Ghost Pocket & 5/7 Groupings",
        "Locks muted ghost notes, low anchors & odd-tuplets",
        0xFF38D399,
        SubdivisionId::Sixteenth,
        0.45f, 0.65f, 0.30f, 2
    }
}};

enum class TechniqueTag : int
{
    ArpCell = 0,
    BassoContinuo,
    BaroqueTurn,
    AlbertiBass,
    GalantGrace,
    SturmSurge,
    Sforzando,
    RubatoWave,
    Fioritura,
    ModalWash,
    WholeToneHalo,
    DschMotif,
    BitonalSpike,
    ModalRest,
    LaidBackCell,
    SheetsOfSound,
    ColtraneCycle,
    QuartalLeap,
    Enclosure,
    DoubleTime,
    BassAnchor,
    GhostPocket
};

inline const char* techniqueLabel (TechniqueTag tag) noexcept
{
    switch (tag)
    {
        case TechniqueTag::ArpCell:       return "Arpeggio Cell";
        case TechniqueTag::BassoContinuo: return "Basso Continuo";
        case TechniqueTag::BaroqueTurn:   return "Baroque Turn";
        case TechniqueTag::AlbertiBass:   return "Alberti Bass";
        case TechniqueTag::GalantGrace:   return "Galant Appoggiatura";
        case TechniqueTag::SturmSurge:    return "Tempest Surge";
        case TechniqueTag::Sforzando:     return "Sforzando Peak";
        case TechniqueTag::RubatoWave:    return "Nocturne Rubato";
        case TechniqueTag::Fioritura:     return "Chromatic Fioritura";
        case TechniqueTag::ModalWash:     return "Impressionist Wash";
        case TechniqueTag::WholeToneHalo: return "Whole-Tone / #11 Halo";
        case TechniqueTag::DschMotif:     return "DSCH Cell";
        case TechniqueTag::BitonalSpike:  return "Grotesque Tritone";
        case TechniqueTag::ModalRest:     return "Miles Space (Rest)";
        case TechniqueTag::LaidBackCell:  return "Modal Behind-Beat";
        case TechniqueTag::SheetsOfSound: return "Sheets of Sound";
        case TechniqueTag::ColtraneCycle: return "Giant Steps M3 Cycle";
        case TechniqueTag::QuartalLeap:   return "Quartal Stack";
        case TechniqueTag::Enclosure:     return "Chromatic Enclosure";
        case TechniqueTag::DoubleTime:    return "Double-Time Flurry";
        case TechniqueTag::BassAnchor:    return "Fusion Bass Anchor";
        case TechniqueTag::GhostPocket:   return "Muted Ghost Pocket";
    }
    return "Arpeggio";
}

inline const ArtistProfile& getArtistProfile (int index) noexcept
{
    const int clamped = juce::jlimit (0, kNumArtists - 1, index);
    return kArtists[static_cast<size_t> (clamped)];
}

inline juce::StringArray getArtistChoices()
{
    juce::StringArray arr;
    for (const auto& a : kArtists)
        arr.add (juce::String::fromUTF8 (a.name));
    return arr;
}

inline juce::StringArray getSubdivisionChoices()
{
    juce::StringArray arr;
    for (const auto& s : kSubdivisions)
        arr.add (s.shortLabel);
    return arr;
}

inline juce::String detectChordName (const int* sortedNotes, int count)
{
    if (count <= 0)
        return "Hold Chord or Click Pads";

    static constexpr const char* kPitchNames[12] = {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };

    const int bass = sortedNotes[0];
    const int bassPc = ((bass % 12) + 12) % 12;

    if (count == 1)
        return juce::String (kPitchNames[bassPc]) + " (Single Note)";

    uint16_t mask = 0;
    for (int i = 0; i < count; ++i)
    {
        const int interval = (((sortedNotes[i] - bass) % 12) + 12) % 12;
        mask |= static_cast<uint16_t> (1u << interval);
    }

    auto has = [mask] (int iv) { return (mask & (1u << iv)) != 0; };

    const bool hasb3  = has (3);
    const bool has3   = has (4);
    const bool has4   = has (5);
    const bool hasb5  = has (6);
    const bool has5   = has (7);
    const bool has6   = has (9);
    const bool hasb7  = has (10);
    const bool has7   = has (11);
    const bool has2   = has (2);
    const bool hasb2  = has (1);
    const bool hasSh5 = has (8);

    juce::String quality;

    if (has3 && has5 && has7 && has2)       quality = "maj9";
    else if (has3 && has7 && has2)          quality = "maj9";
    else if (has3 && has5 && has7)          quality = "maj7";
    else if (hasb3 && has5 && hasb7 && has2) quality = "m9";
    else if (hasb3 && hasb7 && has4)        quality = "m11";
    else if (hasb3 && has5 && hasb7)        quality = "m7";
    else if (hasb3 && has5 && has7)         quality = "m(maj7)";
    else if (hasb3 && hasb5 && hasb7)       quality = "m7b5";
    else if (hasb3 && hasb5 && has6)        quality = "dim7";
    else if (has3 && hasb7 && hasb2)        quality = "7b9";
    else if (has3 && hasb7 && has2)         quality = "9";
    else if (has3 && hasb7 && has6)         quality = "13";
    else if (has3 && hasb7)                 quality = "7";
    else if (has3 && has5 && has2)          quality = "add9";
    else if (has3 && has5 && has6)          quality = "6";
    else if (hasb3 && has5 && has2)         quality = "m(add9)";
    else if (has3 && hasSh5)                quality = "aug";
    else if (hasb3 && hasb5)                quality = "dim";
    else if (has4 && has5 && ! has3 && ! hasb3) quality = "sus4";
    else if (has2 && has5 && ! has3 && ! hasb3) quality = "sus2";
    else if (has3)                          quality = hasb5 ? " (b5)" : "";
    else if (hasb3)                         quality = "m";
    else if (has5 && count == 2)            quality = "5";
    else                                    quality = " Cluster";

    if (hasb5 && (has3 || has7 || hasb7) && ! quality.contains ("b5"))
        quality += "#11";

    return juce::String (kPitchNames[bassPc]) + quality;
}

} // namespace arpstyle

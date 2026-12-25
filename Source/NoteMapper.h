#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>

struct KeySignature
{
    int fifths = 0;
    bool minor = false;
};

struct StaffNote
{
    int linespace;
    int letter;
    int alteration;
    int octave;
};

inline constexpr std::array<int, 7> letterSemitones { 0, 2, 4, 5, 7, 9, 11 };

inline int keyAlteration(KeySignature key, int letter)
{
    static constexpr std::array<int, 7> sharpOrder { 3, 0, 4, 1, 5, 2, 6 };
    static constexpr std::array<int, 7> flatOrder  { 6, 2, 5, 1, 4, 0, 3 };

    for (int i = 0; i < std::abs(key.fifths); ++i)
        if ((key.fifths > 0 ? sharpOrder : flatOrder)[(size_t)i] == letter)
            return key.fifths > 0 ? 1 : -1;
    return 0;
}

inline int majorTonic(KeySignature key)
{
    return ((key.fifths * 7) % 12 + 12) % 12;
}

inline StaffNote spellNote(int midiNote, KeySignature key)
{
    int pitchClass = midiNote % 12;
    int bestLetter = 0, bestAlteration = 0, bestScore = 1000;

    for (int letter = 0; letter < 7; ++letter)
    {
        int alteration = (pitchClass - letterSemitones[(size_t)letter] + 18) % 12 - 6;
        if (std::abs(alteration) > 1)
            continue;

        int score = std::abs(alteration - keyAlteration(key, letter)) * 3;
        if (score != 0 && alteration != 0)
            score += (alteration > 0) == (key.fifths >= 0) ? 1 : 2;

        if (score < bestScore)
        {
            bestScore = score;
            bestLetter = letter;
            bestAlteration = alteration;
        }
    }

    int naturalMidi = midiNote - bestAlteration;
    int octave = (int)std::floor(naturalMidi / 12.0) - 1;
    return { (octave - 4) * 7 + bestLetter, bestLetter, bestAlteration, octave };
}

inline KeySignature detectKey(const std::array<double, 12>& histogram, double& correlationOut)
{
    static constexpr std::array<double, 12> majorProfile { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static constexpr std::array<double, 12> minorProfile { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    auto correlate = [&](const std::array<double, 12>& profile, int tonic)
    {
        double meanH = 0, meanP = 0;
        for (int i = 0; i < 12; ++i) { meanH += histogram[(size_t)i]; meanP += profile[(size_t)i]; }
        meanH /= 12; meanP /= 12;

        double num = 0, denH = 0, denP = 0;
        for (int i = 0; i < 12; ++i)
        {
            double h = histogram[(size_t)((i + tonic) % 12)] - meanH;
            double p = profile[(size_t)i] - meanP;
            num += h * p; denH += h * h; denP += p * p;
        }
        return denH > 0 ? num / std::sqrt(denH * denP) : 0.0;
    };

    auto fifthsForMajorTonic = [](int tonic)
    {
        int fifths = (tonic * 7) % 12;
        return fifths > 6 ? fifths - 12 : fifths;
    };

    KeySignature best;
    correlationOut = -2.0;
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        double major = correlate(majorProfile, tonic);
        if (major > correlationOut) { correlationOut = major; best = { fifthsForMajorTonic(tonic), false }; }

        double minor = correlate(minorProfile, tonic);
        if (minor > correlationOut) { correlationOut = minor; best = { fifthsForMajorTonic((tonic + 3) % 12), true }; }
    }
    return best;
}

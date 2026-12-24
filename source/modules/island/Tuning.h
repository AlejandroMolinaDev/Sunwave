#pragma once

#include <array>
#include <cmath>

namespace sunwave::island
{

enum class Model { steel = 0, marimba, kalimba, bamboo };
inline constexpr int numModels = 4, numModes = 8;

/** Partials of each instrument (documented in docs/COMO_FUNCIONA.md; tests check them). */
struct ModelShape
{
    std::array<double, numModes> ratio;    // relative to the note
    std::array<float, numModes> weight;    // at Brightness 50 %
    double upperDamping;                   // how much faster high partials die
    double strikeMs;                       // length of the mallet's contact
};

inline constexpr std::array<ModelShape, numModels> modelShapes { {
    // Steel: almost harmonic, slightly stretched, strong octave and twelfth.
    { { 1.0, 2.002, 3.007, 4.016, 5.03, 6.05, 7.08, 8.12 }, { 1.0f, 0.75f, 0.5f, 0.32f, 0.22f, 0.15f, 0.1f, 0.07f }, 0.18, 0.5 },
    // Marimba: tuned bar, 1 : 3.9 : 9.2, highs die at once.
    { { 1.0, 3.9, 9.2, 16.2, 24.4, 33.6, 43.8, 55.0 }, { 1.0f, 0.4f, 0.18f, 0.08f, 0.04f, 0.02f, 0.01f, 0.005f }, 0.65, 1.4 },
    // Kalimba: plucked tine over a box, soft inharmonic partials.
    { { 1.0, 2.76, 5.4, 6.27, 8.93, 11.3, 13.3, 17.55 }, { 1.0f, 0.22f, 0.16f, 0.2f, 0.08f, 0.05f, 0.04f, 0.03f }, 0.4, 0.8 },
    // Bamboo: closed tube, odd partials, short.
    { { 1.0, 2.98, 4.95, 6.9, 8.82, 10.7, 12.6, 14.4 }, { 1.0f, 0.55f, 0.35f, 0.22f, 0.14f, 0.1f, 0.07f, 0.05f }, 0.5, 0.35 },
} };

enum class Tuning { follow = 0, key, midi };
inline constexpr int numScales = 6;

/** Bit n set: semitone n belongs to the scale. */
inline constexpr std::array<int, numScales> scaleMask {
    0b101010110101, 0b010110101101, 0b011010101101, 0b011010110101, 0b001010010101, 0b010010101001,
};
/** Four notes that sum up the scale, for polyphonic sources in Key mode. */
inline constexpr std::array<std::array<int, 4>, numScales> scaleChord { {
    { 0, 4, 7, 12 }, { 0, 3, 7, 12 }, { 0, 3, 7, 14 }, { 0, 4, 7, 10 }, { 0, 4, 7, 9 }, { 0, 3, 7, 10 },
} };

inline bool inScale (int note, int key, int scale) noexcept
{
    return (scaleMask[static_cast<std::size_t> (scale)] >> (((note - key) % 12 + 12) % 12) & 1) != 0;
}

/** Scale note closest to a (fractional) MIDI note. */
inline int nearestInScale (double note, int key, int scale) noexcept
{
    const int centre = static_cast<int> (std::lround (note));
    int best = centre;
    double distance = 1.0e9;
    for (int n = centre - 3; n <= centre + 3; ++n)
        if (inScale (n, key, scale) && std::abs (n - note) < distance)
        {
            distance = std::abs (n - note);
            best = n;
        }
    return best;
}

inline double noteToHz (double note) noexcept { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }
inline double hzToNote (double hz) noexcept { return 69.0 + 12.0 * std::log2 (hz / 440.0); }

} // namespace sunwave::island

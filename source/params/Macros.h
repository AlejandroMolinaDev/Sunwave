#pragma once

#include <algorithm>
#include <cmath>

namespace sunwave
{

/** SOURCE: what each kind of sound changes inside the modules (never the visible values). */
enum class SourceProfile { pluck = 0, keys, pad, lead, guitar, vocal };
inline constexpr int numSourceProfiles = 6;

struct SourceShape
{
    float islandSensitivity = 1.0f;   // multiplies
    float islandSympathetic = 0.0f;   // added to Strike
    float waveDrive = 1.0f;
    float breezeDepth = 1.0f, breezeSpread = 1.0f;
    int tideSlower = 1;               // cycles this many times longer
    float echoMix = 1.0f, echoDuckDb = 0.0f;
    float shoreDecay = 1.0f, shoreDuckDb = 0.0f, shorePreDelayMs = 0.0f;
    bool onlyWarmOrRound = false;     // Fold and Glass play as Warm
    bool tapeEcho = false;            // Clean plays as Tape
    bool followScale = false;         // ISLAND Follow plays as Key
    bool highPass = false, deEsser = false;
};

inline constexpr SourceShape sourceShapes[numSourceProfiles] {
    /* Pluck  */ { .islandSensitivity = 1.15f, .echoMix = 1.15f, .shorePreDelayMs = 12.0f },
    /* Keys   */ { .waveDrive = 0.7f, .breezeDepth = 0.85f, .shoreDecay = 0.8f },
    /* Pad    */ { .islandSympathetic = 0.6f, .breezeSpread = 1.3f, .tideSlower = 2, .shoreDecay = 1.4f },
    /* Lead   */ { .breezeDepth = 0.6f, .echoDuckDb = 5.0f, .shoreDuckDb = 4.0f },
    /* Guitar */ { .onlyWarmOrRound = true, .tapeEcho = true, .highPass = true },
    /* Vocal  */ { .onlyWarmOrRound = true, .followScale = true, .deEsser = true },
};

/** SUMMER (0 .. 1): share of each effect. A power curve keeps the first half of the knob subtle;
 *  exactly 0 at 0 and exactly 1 at 1. */
inline float summerAmount (float summer) noexcept
{
    return summer <= 0.0f ? 0.0f : summer >= 1.0f ? 1.0f : std::pow (summer, 1.4f);
}

/** Estimated loudness of the effects relative to the direct signal, for SUMMER's compensation. */
struct EffectLoudness
{
    float island = 0.0f, echo = 0.0f, echoFeedback = 0.0f, shore = 0.0f, tideVolume = 0.0f;   // at SUMMER 100 %

    [[nodiscard]] double at (double amount) const noexcept
    {
        auto power = [amount] (double mix, double gain) { return (mix * amount * gain) * (mix * amount * gain); };
        const double tide = std::abs (tideVolume) * amount;
        const double tremolo = (1.0 - 0.5 * tide) * (1.0 - 0.5 * tide) + tide * tide / 8.0;
        const double repeats = 1.0 / (1.0 - static_cast<double> (echoFeedback) * echoFeedback);
        return std::sqrt ((1.0 + power (island, 0.5)) * tremolo + power (echo, 0.9) * repeats + power (shore, 0.85));
    }

    /** Gain that keeps SUMMER 30 - 100 % as loud as 100 %, fading to exactly 1 at 0 %. */
    [[nodiscard]] float compensation (float summer) const noexcept
    {
        if (summer <= 0.0f || summer >= 1.0f)
            return 1.0f;
        const double g = std::clamp (at (1.0) / at (summerAmount (summer)), 0.5, 2.0);
        return static_cast<float> (std::pow (g, std::min (1.0, summer / 0.3)));
    }
};

} // namespace sunwave

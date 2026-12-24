#pragma once

#include "core/Transport.h"

namespace sunwave::tide
{

enum class Shape { sine = 0, triangle, swell, dembow, random };
inline constexpr int numShapes = 5;

/** Length of one cycle: `beats` quarter notes, or `bars` bars when bars > 0. */
struct Division
{
    const char* name;
    double beats;
    double bars;
};

/** Order of the tide_rate choice parameter (never reorder). */
inline constexpr Division divisions[] {
    { "1/16", 0.25, 0.0 },     { "1/8T", 1.0 / 3.0, 0.0 }, { "1/8", 0.5, 0.0 },   { "1/4T", 2.0 / 3.0, 0.0 },
    { "1/8D", 0.75, 0.0 },     { "1/4", 1.0, 0.0 },        { "1/4D", 1.5, 0.0 },  { "1/2", 2.0, 0.0 },
    { "1 bar", 0.0, 1.0 },     { "2 bars", 0.0, 2.0 },     { "4 bars", 0.0, 4.0 },
};
inline constexpr int numDivisions = static_cast<int> (sizeof (divisions) / sizeof (divisions[0]));

struct LfoSettings
{
    Shape shape = Shape::sine;
    bool sync = true;
    int division = 7;
    double rateHz = 1.0;    // only when sync is off
    int slower = 1;         // cycles this many times longer (Pad profile)
    double swing = 0.0;     // 0 .. 0.5: delay of every second step, as a fraction of the step
};

/** Shape value in [-1, 1]; every shape peaks (+1) at phase 0, i.e. on the beat. `ramp` is the
 *  length of the Dembow attack as a fraction of the cycle; it ends exactly on the hit. */
double shapeValue (Shape shape, double cycles, double ramp) noexcept;

/**
 * TIDE's low-frequency oscillator. In sync the phase is a pure function of the musical position
 * (never accumulated), so loops, jumps and renders always realign. Free (Hz) phase runs per
 * sample and is re-anchored to the song position when playback starts, jumps or loops.
 * Discontinuities (jumps, shape or rate changes) are bridged with a 5 ms decaying offset.
 */
class TideLfo
{
public:
    static constexpr double bridgeSeconds = 0.005;
    static constexpr double dembowAttackSeconds = 0.003;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void setSettings (const LfoSettings& s) noexcept;

    /** Writes the LFO for samples [first, first + n) of the block described by `t`. */
    void process (const TransportState& t, int first, int n, float* out) noexcept;

    /** Cycle count at the last sample (its fraction is the phase), for the UI. */
    [[nodiscard]] double cyclesNow() const noexcept { return lastCycles; }

private:
    LfoSettings settings;
    double sampleRate = 48000.0;
    double lastPpq = 0.0, lastOut = 0.0, freeCycles = 0.0, bridge = 0.0;
    int bridgeLeft = 0, bridgeLength = 240;
    double lastBeatsPerBar = 0.0, lastCycles = 0.0;
    bool started = false, changed = false;
};

} // namespace sunwave::tide

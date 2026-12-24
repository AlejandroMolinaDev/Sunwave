#include "modules/tide/TideLfo.h"

#include "core/MathUtils.h"
#include "core/dsp/Hash.h"

#include <algorithm>
#include <cmath>

namespace sunwave::tide
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr std::uint64_t randomSeed = 0x54494445;   // "TIDE"
    constexpr double swellFall = 0.2;                  // the wave breaks in 20 % of the cycle

    /** Delays every second step by `swing` steps, stretching/squeezing the time around it. */
    double applySwing (double steps, double swing) noexcept
    {
        const double pair = 2.0 * std::floor (0.5 * steps);
        const double f = steps - pair;
        const double middle = 1.0 + swing;
        return pair + (f < middle ? f / middle : 1.0 + (f - middle) / (2.0 - middle));
    }

    /** 3-3-2: hits on steps 0, 3 and 6 of 8, each one decaying until the next. */
    double dembow (double phase, double ramp) noexcept
    {
        const double pos = phase * 8.0;
        const double start = pos < 3.0 ? 0.0 : (pos < 6.0 ? 3.0 : 6.0);
        const double length = pos < 6.0 ? 3.0 : 2.0;
        const double left = 1.0 - (pos - start) / length;
        const double v = 2.0 * left * left - 1.0;
        const double attack = std::min (0.25, ramp * 8.0 / length);
        if (left >= attack)
            return v;
        const double a = 1.0 - left / attack;
        return v + (1.0 - v) * a * a * (3.0 - 2.0 * a);
    }
} // namespace

double shapeValue (Shape shape, double cycles, double ramp) noexcept
{
    const double phase = cycles - std::floor (cycles);
    switch (shape)
    {
        case Shape::sine:     return std::cos (2.0 * pi * phase);
        case Shape::triangle: return std::abs (4.0 * phase - 2.0) - 1.0;
        case Shape::swell:
            return phase < swellFall ? std::cos (pi * phase / swellFall)
                                     : -std::cos (pi * (phase - swellFall) / (1.0 - swellFall));
        case Shape::dembow:   return dembow (phase, ramp);
        case Shape::random:   return dsp::smoothNoise (randomSeed, cycles);
    }
    return 0.0;
}

void TideLfo::prepare (double sr) noexcept
{
    sampleRate = sr;
    bridgeLength = std::max (1, static_cast<int> (std::lround (bridgeSeconds * sr)));
    reset();
}

void TideLfo::reset() noexcept
{
    started = changed = false;
    bridgeLeft = 0;
    bridge = 0.0;
}

void TideLfo::setSettings (const LfoSettings& s) noexcept
{
    // The free rate may move without a bridge: its phase is continuous.
    if (s.shape != settings.shape || s.sync != settings.sync || s.division != settings.division || s.slower != settings.slower
        || ! exactlyEqual (s.swing, settings.swing))
        changed = true;
    settings = s;
}

void TideLfo::process (const TransportState& t, int first, int n, float* out) noexcept
{
    auto d = divisions[std::clamp (settings.division, 0, numDivisions - 1)];
    d.beats *= settings.slower;
    d.bars *= settings.slower;
    const double pps = t.ppqPerSample;
    const double beatsPerBar = t.beatsPerBar();
    const double cycleBeats = d.bars > 0.0 ? d.bars * beatsPerBar : d.beats;
    const double cyclesPerSample = settings.sync ? pps / cycleBeats : settings.rateHz / sampleRate;
    const double ramp = dembowAttackSeconds * sampleRate * cyclesPerSample;

    // Swing grid: Dembow swings its own 8 steps; slower cycles swing eighths (counted from each
    // bar line for bar-long cycles); faster ones, and free mode, swing whole cycles in pairs.
    const bool swingInBar = settings.sync && d.bars > 0.0 && settings.shape != Shape::dembow;
    const double stepsPerBar = 2.0 * beatsPerBar;
    const double stepsPerCycle = settings.shape == Shape::dembow ? 8.0
                               : settings.sync ? cycleBeats / std::min (cycleBeats, 0.5) : 1.0;

    // Another time signature renumbers the bars: long cycles may land on another phase.
    if (d.bars > 0.0 && settings.sync && ! exactlyEqual (beatsPerBar, lastBeatsPerBar))
        changed = true;
    lastBeatsPerBar = beatsPerBar;

    // Long cycles count bars, so they stay on the downbeat in any time signature.
    const double barIndex = std::floor (t.barStartPpq / beatsPerBar + 1.0e-6);

    for (int i = 0; i < n; ++i)
    {
        const double ppq = t.ppqAt (first + i);
        const double error = std::abs (ppq - (lastPpq + pps));
        lastPpq = ppq;

        if (! started || error > 0.05)
            freeCycles = ppq / pps / sampleRate * settings.rateHz;
        else
            freeCycles += settings.rateHz / sampleRate;

        double cycles = ! settings.sync ? freeCycles
                      : d.bars > 0.0    ? (barIndex + (ppq - t.barStartPpq) / beatsPerBar) / d.bars
                                        : ppq / d.beats;
        if (settings.swing > 0.0)
        {
            if (swingInBar)
            {
                const double bars = cycles * d.bars, bar = std::floor (bars);
                const double step = (bars - bar) * stepsPerBar;
                // The unpaired last eighth of an odd bar (5/8, 7/8) stays straight.
                const bool paired = 2.0 * std::floor (0.5 * step) + 2.0 <= stepsPerBar + 1.0e-9;
                cycles = (bar + (paired ? applySwing (step, settings.swing) : step) / stepsPerBar) / d.bars;
            }
            else
            {
                cycles = applySwing (cycles * stepsPerCycle, settings.swing) / stepsPerCycle;
            }
        }

        lastCycles = cycles;
        const double value = shapeValue (settings.shape, cycles, ramp);
        if (started && (changed || error > 4.0 * pps))
        {
            bridge = lastOut - value;
            bridgeLeft = bridgeLength;
        }
        started = true;
        changed = false;

        lastOut = value;
        if (bridgeLeft > 0)
            lastOut += bridge * static_cast<double> (bridgeLeft--) / static_cast<double> (bridgeLength);
        out[i] = static_cast<float> (lastOut);
    }
}

} // namespace sunwave::tide

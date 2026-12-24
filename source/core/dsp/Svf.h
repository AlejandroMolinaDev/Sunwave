#pragma once

#include <cmath>

namespace sunwave::dsp
{

/**
 * Linear trapezoidal state-variable filter (Zavalishin/Simper TPT form), double
 * precision. Stable under fast coefficient modulation; one structure gives
 * low-pass, high-pass and shelving responses via the output mix (m0, m1, m2).
 */
struct SvfCoeffs
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;
    double m0 = 1.0, m1 = 0.0, m2 = 0.0;   // y = m0 * x + m1 * band + m2 * low

    static constexpr double pi = 3.14159265358979323846;

    static SvfCoeffs make (double g, double k, double m0, double m1, double m2) noexcept
    {
        SvfCoeffs c;
        c.a1 = 1.0 / (1.0 + g * (g + k));
        c.a2 = g * c.a1;
        c.a3 = g * c.a2;
        c.m0 = m0;
        c.m1 = m1;
        c.m2 = m2;
        return c;
    }

    static double warp (double hz, double sampleRate) noexcept
    {
        const double f = hz < 0.49 * sampleRate ? hz : 0.49 * sampleRate;
        return std::tan (pi * f / sampleRate);
    }

    static SvfCoeffs lowPass (double hz, double sampleRate, double q) noexcept
    {
        return make (warp (hz, sampleRate), 1.0 / q, 0.0, 0.0, 1.0);
    }

    static SvfCoeffs highPass (double hz, double sampleRate, double q) noexcept
    {
        const double k = 1.0 / q;
        return make (warp (hz, sampleRate), k, 1.0, -k, -1.0);
    }

    /** Low shelf: gain applied below hz (dB). 0 dB is exactly the identity (m1 = m2 = 0). */
    static SvfCoeffs lowShelf (double hz, double sampleRate, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double k = 1.0 / q;
        return make (warp (hz, sampleRate) / std::sqrt (A), k, 1.0, k * (A - 1.0), A * A - 1.0);
    }

    /** High shelf: gain applied above hz (dB). 0 dB is exactly the identity. */
    static SvfCoeffs highShelf (double hz, double sampleRate, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double k = 1.0 / q;
        return make (warp (hz, sampleRate) * std::sqrt (A), k, A * A, k * (1.0 - A) * A, 1.0 - A * A);
    }
};

struct SvfState
{
    double ic1 = 0.0, ic2 = 0.0;

    void reset() noexcept { ic1 = ic2 = 0.0; }

    double process (double x, const SvfCoeffs& c) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
};

/** First-order DC blocker (high-pass around a few Hz), double precision. */
struct DcBlocker
{
    double r = 0.9997, x1 = 0.0, y1 = 0.0;

    void prepare (double sampleRate, double cutoffHz = 5.0) noexcept
    {
        r = std::exp (-2.0 * SvfCoeffs::pi * cutoffHz / sampleRate);
        reset();
    }
    void reset() noexcept { x1 = y1 = 0.0; }

    double process (double x) noexcept
    {
        const double y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

} // namespace sunwave::dsp

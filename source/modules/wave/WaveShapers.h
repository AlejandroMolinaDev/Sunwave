#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace sunwave::wave
{

/**
 * Static WAVE curves, shared by the DSP, the auto-gain calibration tool and the
 * UI visor. Everything is in double precision: ADAA subtracts antiderivative
 * values that can be large and close to each other.
 *
 * Every curve is "biased and re-centred": g(u) = (f(u + b) - f(b)) / f'(b), so
 * silence maps to silence exactly, and the small-signal gain is 1 whatever the
 * symmetry. The bias b comes from the Symmetry control (Warm also has a built-in
 * asymmetry, which is what makes it rich in even harmonics).
 */
inline constexpr double pi = 3.14159265358979323846;

enum class Curve { warm = 0, round = 1, fold = 2, glass = 3 };
inline constexpr int numCurves = 4;

/** Bias for a curve from the Symmetry control (-1..+1). */
inline double biasFor (Curve c, double symmetry) noexcept
{
    switch (c)
    {
        case Curve::warm:  return 0.35 + 0.45 * symmetry;   // built-in asymmetry -> even harmonics
        case Curve::round: return 0.45 * symmetry;
        case Curve::fold:  return 0.45 * symmetry;
        case Curve::glass: return 0.0;                      // Glass uses symmetry as even/odd balance
    }
    return 0.0;
}

// ---------------------------------------------------------------------------
// Base functions f, their derivative at the bias and their antiderivative F.
// ---------------------------------------------------------------------------
namespace detail
{
    /** log(cosh(x)), overflow-safe. */
    inline double logCosh (double x) noexcept
    {
        const double a = std::abs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942;
    }

    inline double f (Curve c, double v) noexcept
    {
        switch (c)
        {
            case Curve::warm: return std::tanh (v);
            case Curve::round:
            {
                const double a = std::clamp (v, -1.0, 1.0);
                return a - a * a * a / 3.0;
            }
            case Curve::fold: return (2.0 / pi) * std::sin (0.5 * pi * v);
            case Curve::glass: return v;
        }
        return v;
    }

    inline double F (Curve c, double v) noexcept
    {
        switch (c)
        {
            case Curve::warm: return logCosh (v);
            case Curve::round:
            {
                if (v > 1.0)
                    return (2.0 / 3.0) * v - 0.25;
                if (v < -1.0)
                    return -(2.0 / 3.0) * v - 0.25;
                const double v2 = v * v;
                return 0.5 * v2 - v2 * v2 / 12.0;
            }
            case Curve::fold: return -(4.0 / (pi * pi)) * std::cos (0.5 * pi * v);
            case Curve::glass: return 0.5 * v * v;
        }
        return 0.5 * v * v;
    }

    inline double slope (Curve c, double v) noexcept
    {
        switch (c)
        {
            case Curve::warm:
            {
                const double t = std::tanh (v);
                return 1.0 - t * t;
            }
            case Curve::round: return std::abs (v) < 1.0 ? 1.0 - v * v : 0.0;
            case Curve::fold: return std::cos (0.5 * pi * v);
            case Curve::glass: return 1.0;
        }
        return 1.0;
    }
} // namespace detail

/** Precomputed constants of one biased curve (recomputed when the symmetry changes). */
struct BiasedCurve
{
    Curve curve = Curve::warm;
    double b = 0.0, fb = 0.0, invSlope = 1.0;

    void set (Curve c, double symmetry) noexcept
    {
        curve = c;
        b = biasFor (c, symmetry);
        fb = detail::f (c, b);
        const double s = detail::slope (c, b);
        invSlope = s > 1.0e-6 ? 1.0 / s : 1.0;
    }

    /** g(u) = (f(u + b) - f(b)) / f'(b). */
    double g (double u) const noexcept { return (detail::f (curve, u + b) - fb) * invSlope; }

    /** Antiderivative of g: (F(u + b) - f(b) * u) / f'(b). */
    double G (double u) const noexcept { return (detail::F (curve, u + b) - fb * u) * invSlope; }
};

/**
 * First-order antiderivative anti-aliasing (ADAA1) for one curve and one channel:
 * y[n] = (G(u[n]) - G(u[n-1])) / (u[n] - u[n-1]). For a linear curve this is exactly the
 * two-tap average (u[n] + u[n-1]) / 2, i.e. a half-sample delay plus a gentle low-pass.
 */
struct Adaa1
{
    double u1 = 0.0, G1 = 0.0;

    void reset (const BiasedCurve& c, double u = 0.0) noexcept
    {
        u1 = u;
        G1 = c.G (u);
    }

    /** Use when the curve changed since the previous sample (time-varying bias). */
    double processVarying (const BiasedCurve& c, double u) noexcept
    {
        G1 = c.G (u1);
        return process (c, u);
    }

    double process (const BiasedCurve& c, double u) noexcept
    {
        const double Gu = c.G (u);
        const double du = u - u1;
        double y;
        if (std::abs (du) > 1.0e-6)
            y = (Gu - G1) / du;
        else
            y = c.g (0.5 * (u + u1));   // ill-conditioned: use the midpoint value
        u1 = u;
        G1 = Gu;
        return y;
    }
};

// ---------------------------------------------------------------------------
// Glass: Chebyshev harmonic synthesis
// ---------------------------------------------------------------------------
/**
 * Bell-like harmonic weights for T2..T6 (amplitude relative to the fundamental, at amount 1).
 * The signs only set each harmonic's phase, and they matter twice:
 *  - Crest factor: with all weights positive every T_k is +1 at the waveform peak and the
 *    harmonics add up there (+4.9 dB at amount 0.48).
 *  - DC: the even terms have a constant part, T2(0) = -1, T4(0) = +1, T6(0) = -1. A full-scale
 *    (envelope-normalised) sine has no DC, but while the signal is below the held envelope (note
 *    decays and ends) the output carries an offset of up to |w2 - w4 + w6| * amount * envelope
 *    that the DC blocker turns into a slow thump.
 * This pattern (found by exhaustive search, D-024) cuts that offset from 1.15 to 0.15 (worst case
 * during decays 0.44) at the cost of a little crest: +1.3 dB at amount 0.5, +3.9 dB at amount 1.
 */
inline constexpr std::array<double, 5> glassWeights { 0.50, -0.30, 0.40, -0.15, -0.25 };

/** Harmonic amount from the Drive control: 0 dB -> 0.12, +12 dB -> 0.48, capped at 1. */
inline double glassAmount (double driveDb) noexcept
{
    return std::min (1.0, 0.12 * std::pow (10.0, driveDb / 20.0));
}

/** Weights after the Symmetry even/odd balance (+1: more even harmonics, -1: more odd). */
inline std::array<double, 5> glassWeightsFor (double symmetry) noexcept
{
    auto w = glassWeights;
    for (size_t i = 0; i < w.size(); ++i)
    {
        const bool even = (i % 2) == 0;   // index 0 -> T2
        w[i] *= even ? 1.0 + 0.6 * symmetry : 1.0 - 0.6 * symmetry;
    }
    return w;
}

/** Sum_k w_k T_k(n) for k = 2..6, with n in [-1, 1] (Chebyshev recurrence). */
inline double chebyshevSum (double n, const std::array<double, 5>& w) noexcept
{
    double tPrev = 1.0, t = n, sum = 0.0;
    for (size_t k = 0; k < w.size(); ++k)
    {
        const double tNext = 2.0 * n * t - tPrev;
        tPrev = t;
        t = tNext;
        sum += w[k] * t;
    }
    return sum;
}

/**
 * Memoryless approximation of a whole curve at a given drive, for the UI visor and the
 * transfer-curve plot: Glass is shown for a full-scale (envelope-normalised) input.
 */
inline double transfer (Curve c, double x, double driveDb, double symmetry) noexcept
{
    const double drive = std::pow (10.0, driveDb / 20.0);
    if (c == Curve::glass)
    {
        const double n = std::clamp (x, -1.0, 1.0);
        return x + glassAmount (driveDb) * chebyshevSum (n, glassWeightsFor (symmetry));
    }
    BiasedCurve bc;
    bc.set (c, symmetry);
    return bc.g (drive * x);
}

} // namespace sunwave::wave

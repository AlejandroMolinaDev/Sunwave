#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace sunwave::dsp
{

/**
 * Fractional delay with a 16-point Kaiser-windowed sinc (table of 512 phases, interpolated):
 * flat to the top octave and free of the "zipper" hum that short interpolators add when the
 * delay moves (D-030). The history is mirrored so every read is one contiguous block.
 */
class SincTable
{
public:
    static constexpr int taps = 16, phases = 512;

    SincTable()
    {
        for (int p = 0; p <= phases; ++p)
        {
            const double frac = static_cast<double> (p) / phases;
            double sum = 0.0;
            std::array<double, taps> h {};
            for (int k = 0; k < taps; ++k)
            {
                const double x = k - (taps / 2 - 1) - frac;
                const double u = x / (taps / 2);
                const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
                h[static_cast<size_t> (k)] = std::abs (u) < 1.0 ? sinc * bessel (beta * std::sqrt (1.0 - u * u)) : 0.0;
                sum += h[static_cast<size_t> (k)];
            }
            for (int k = 0; k < taps; ++k)
                table[static_cast<size_t> (p * taps + k)] = static_cast<float> (h[static_cast<size_t> (k)] / sum);
        }
    }

    /** Reads between history[taps/2 - 1] and history[taps/2], at `frac` in [0, 1). */
    [[nodiscard]] float read (const float* history, double frac) const noexcept
    {
        const double scaled = frac * phases;
        const int p = std::min (phases - 1, static_cast<int> (scaled));
        const auto t = static_cast<float> (scaled - p);
        const float* a = table.data() + p * taps;
        const float* b = a + taps;
        float acc[4] {};
        for (int k = 0; k < taps; k += 4)
            for (int j = 0; j < 4; ++j)
                acc[j] += history[k + j] * (a[k + j] + t * (b[k + j] - a[k + j]));
        return (acc[0] + acc[1]) + (acc[2] + acc[3]);
    }

private:
    static constexpr double pi = 3.14159265358979323846, beta = 8.0;

    static double bessel (double x)   // modified Bessel I0
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 32; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    std::array<float, static_cast<size_t> ((phases + 1) * taps)> table {};
};

class SincDelay
{
public:
    static constexpr int minDelay = SincTable::taps / 2 + 1;   // samples

    void prepare (int maxDelaySamples)
    {
        size = 1;
        while (size < maxDelaySamples + SincTable::taps + 2)
            size <<= 1;
        data.assign (static_cast<size_t> (size + SincTable::taps), 0.0f);
        reset();
    }

    /** Forgets the history in constant time (clearing seconds of audio would stall the audio
     *  thread): until enough new samples arrive, reads that reach further back return silence. */
    void reset() noexcept { write = written = 0; }

    void push (float x) noexcept
    {
        write = (write + 1) & (size - 1);
        written = std::min (written + 1, size);
        data[static_cast<size_t> (write)] = x;
        if (write < SincTable::taps)
            data[static_cast<size_t> (write + size)] = x;
    }

    /** `delay` samples behind the last pushed one (minDelay .. prepared maximum). */
    [[nodiscard]] float read (const SincTable& sinc, double delay) const noexcept
    {
        const int whole = static_cast<int> (std::ceil (delay));
        if (whole + SincTable::taps / 2 > written)
            return 0.0f;
        const double frac = whole - delay;
        const int first = (write - whole - (SincTable::taps / 2 - 1)) & (size - 1);
        return sinc.read (data.data() + first, frac);
    }

private:
    std::vector<float> data;
    int size = 0, write = 0, written = 0;
};

} // namespace sunwave::dsp

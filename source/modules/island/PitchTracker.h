#pragma once

#include "core/dsp/Svf.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sunwave::island
{

/**
 * YIN pitch detector for monophonic sources, 55 Hz - 1.5 kHz. Works on a ~16 kHz copy; every 10 ms
 * it takes a snapshot and spreads the analysis over the following 10 ms, so the cost per sample is
 * constant. All timing counts input samples: the result does not depend on the block size.
 */
class PitchTracker
{
public:
    void prepare (double sampleRate) noexcept
    {
        factor = std::max (1, static_cast<int> (std::lround (sampleRate / 16000.0)));
        rate = sampleRate / factor;
        lowPass = dsp::SvfCoeffs::lowPass (3500.0, sampleRate, 0.7071);
        highPass = dsp::SvfCoeffs::highPass (45.0, sampleRate, 0.7071);
        reset();
    }

    void reset() noexcept
    {
        history.fill (0.0f);
        lp1.reset();
        lp2.reset();
        hp.reset();
        write = count = lag = 0;
        hz = 0.0;
        fresh = false;
    }

    /** Feeds one input sample; true when a new estimate is ready. */
    bool push (float x) noexcept
    {
        const double y = lp2.process (lp1.process (hp.process (x, highPass), lowPass), lowPass);
        if (++count < factor)
            return false;
        count = 0;
        history[static_cast<std::size_t> (write)] = static_cast<float> (y);
        write = (write + 1) % size;

        fresh = false;
        if (lag == 0)
        {
            for (int i = 0; i < size; ++i)
                frame[static_cast<std::size_t> (i)] = history[static_cast<std::size_t> ((write + i) % size)];
            sum = 0.0;
            difference[0] = 1.0f;
            lag = 1;
        }
        for (int k = 0; k < lagsPerSample && lag <= maxLag; ++k)
            analyseLag (lag++);
        if (lag > maxLag)
        {
            finish();
            lag = 0;
            fresh = true;
        }
        return fresh;
    }

    /** Last estimate in Hz; 0 if the signal has no clear single pitch, negative if the note is
     *  ending inside the analysed frame (nothing can be said about it). */
    [[nodiscard]] double frequency() const noexcept { return hz; }

private:
    static constexpr int window = 512, maxLag = 296, size = window + maxLag, lagsPerSample = 2;

    void analyseLag (int k) noexcept
    {
        float d = 0.0f;
        const float* a = frame.data();
        const float* b = a + k;
        for (int i = 0; i < window; ++i)
            d += (a[i] - b[i]) * (a[i] - b[i]);
        sum += d;
        difference[static_cast<std::size_t> (k)] = sum > 1.0e-9 ? static_cast<float> (d * k / sum) : 1.0f;
    }

    /** Vertex of the parabola through three points around a minimum. */
    double refine (int k) const noexcept
    {
        const auto i = static_cast<std::size_t> (k);
        const double a = difference[i - 1], b = difference[i], c = difference[i + 1], den = a - 2.0 * b + c;
        return den > 1.0e-12 ? k + 0.5 * (a - c) / den : k;
    }

    int localMinimum (int k) const noexcept
    {
        while (k > 2 && difference[static_cast<std::size_t> (k - 1)] < difference[static_cast<std::size_t> (k)])
            --k;
        while (k < maxLag - 1 && difference[static_cast<std::size_t> (k + 1)] < difference[static_cast<std::size_t> (k)])
            ++k;
        return k;
    }

    void finish() noexcept
    {
        hz = 0.0;
        float energy = 0.0f;
        for (int i = 0; i < window; ++i)
            energy += frame[static_cast<std::size_t> (i)] * frame[static_cast<std::size_t> (i)];
        if (energy < window * 1.0e-7f)   // below about -70 dBFS
            return;
        float end = 0.0f;
        for (int i = size - size / 8; i < size; ++i)
            end += frame[static_cast<std::size_t> (i)] * frame[static_cast<std::size_t> (i)];
        if (end * 8.0f < 0.02f * energy)
        {
            hz = -1.0;
            return;
        }
        const int minLag = static_cast<int> (rate / 1500.0);
        for (int k = minLag; k < maxLag; ++k)
            // Long periods need better evidence: a major triad almost repeats at its missing root.
            if (difference[static_cast<std::size_t> (k)] < (k * 130.0 < rate ? threshold : 0.4f * threshold))
            {
                k = localMinimum (k);
                double period = refine (k);
                // Short periods: measure several of them at once for a finer reading.
                for (int m = 2; m * period < maxLag - 2; m *= 2)
                    period = refine (localMinimum (static_cast<int> (std::lround (m * period)))) / m;
                hz = rate / period;
                return;
            }
    }

    static constexpr float threshold = 0.12f;
    std::array<float, size> history {}, frame {};
    std::array<float, maxLag + 2> difference {};
    dsp::SvfCoeffs lowPass, highPass;
    dsp::SvfState lp1, lp2, hp;
    double rate = 16000.0, sum = 0.0, hz = 0.0;
    int factor = 3, write = 0, count = 0, lag = 0;
    bool fresh = false;
};

} // namespace sunwave::island

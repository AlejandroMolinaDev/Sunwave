#pragma once

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace sunwave::dsp
{

/**
 * Linear-phase 2x / 4x oversampling with half-band equiripple FIRs: the same filters, latency and
 * output, bit for bit, as juce::dsp::Oversampling (filterHalfBandFIREquiripple, maximum quality).
 *
 * JUCE convolves one sample at a time while shifting its delay line. Here each tap is applied to a
 * whole run of samples before the next one: every sample still adds its taps in the same order (so
 * nothing changes in the result), but the inner loop is a plain vectorisable multiply-add.
 */
class FirOversampler
{
public:
    /** Allocates. factorLog2: 1 = 2x, 2 = 4x. */
    void prepare (int numChannels, int factorLog2, int maxBlock)
    {
        stages.assign (static_cast<size_t> (factorLog2), Stage {});
        int size = maxBlock;
        for (size_t n = 0; n < stages.size(); ++n)
        {
            // JUCE's maximum-quality design for its n-th stage.
            const float width = n == 0 ? 0.5f : 1.0f, relief = 10.0f * static_cast<float> (n);
            stages[n].up.design (0.10f * width, -90.0f + relief);
            stages[n].down.design (0.12f * width, -75.0f + relief);
            stages[n].prepare (numChannels, size);
            size *= 2;
        }
    }

    void reset() noexcept
    {
        for (auto& s : stages)
            s.reset();
    }

    /** Up + down, in base-rate samples. */
    [[nodiscard]] double latency() const noexcept
    {
        double total = 0.0, factor = 2.0;
        for (const auto& s : stages)
        {
            total += 0.5 * (s.up.order() + s.down.order()) / factor;
            factor *= 2.0;
        }
        return total;
    }

    /** The oversampled signal of a channel (n << factorLog2 samples), writable in place. */
    [[nodiscard]] float* channel (int c) noexcept { return stages.back().output[static_cast<size_t> (c)].data(); }

    void up (int c, const float* input, int n) noexcept
    {
        for (auto& s : stages)
        {
            s.processUp (static_cast<size_t> (c), input, n);
            input = s.output[static_cast<size_t> (c)].data();
            n *= 2;
        }
    }

    void down (int c, float* output, int n) noexcept
    {
        for (size_t k = stages.size(); k-- > 0;)
            stages[k].processDown (static_cast<size_t> (c), k == 0 ? output : stages[k - 1].output[static_cast<size_t> (c)].data(), n << k);
    }

private:
    static constexpr int run = 32;

    /** Half-band FIR: symmetric, zero at odd distances from the centre except the centre itself. */
    struct HalfBand
    {
        std::vector<float> taps;   // the even-indexed ones, first half
        float centre = 0.5f;

        void design (float transitionWidth, float stopbandDb)
        {
            const auto c = juce::dsp::FilterDesign<float>::designFIRLowpassHalfBandEquirippleMethod (transitionWidth, stopbandDb);
            const auto* raw = c->getRawCoefficients();
            const size_t half = (c->getFilterOrder() + 1) / 2;
            taps.clear();
            for (size_t k = 0; k < half; k += 2)
                taps.push_back (raw[k]);
            centre = raw[half];
        }

        [[nodiscard]] int order() const noexcept { return 2 * (2 * numTaps() - 1); }
        [[nodiscard]] int numTaps() const noexcept { return static_cast<int> (taps.size()); }
        /** Samples of the past the side taps reach. */
        [[nodiscard]] int reach() const noexcept { return 2 * numTaps() - 1; }

        /** x[-reach()] .. x[n - 1] must be readable; n <= run. */
        void convolve (const float* x, float* out, int n) const noexcept
        {
            float sum[run] {};
            const int last = reach();
            for (int k = 0; k < numTaps(); ++k)
            {
                const float tap = taps[static_cast<size_t> (k)];
                const float *oldest = x - last + k, *newest = x - k;
                if (n == run)
                    for (int i = 0; i < run; ++i)
                        sum[i] += (oldest[i] + newest[i]) * tap;
                else
                    for (int i = 0; i < n; ++i)
                        sum[i] += (oldest[i] + newest[i]) * tap;
            }
            std::copy (sum, sum + n, out);
        }
    };

    struct Stage
    {
        HalfBand up, down;
        std::vector<std::vector<float>> upLine, downEven, downOdd;   // history, then the block
        std::vector<std::vector<float>> output;
        int size = 0;

        void prepare (int numChannels, int maxBlock)
        {
            size = maxBlock;
            const auto chans = static_cast<size_t> (numChannels);
            const auto line = [&] (int history) { return std::vector<float> (static_cast<size_t> (history + maxBlock), 0.0f); };
            upLine.assign (chans, line (up.reach()));
            downEven.assign (chans, line (down.reach()));
            downOdd.assign (chans, line (down.numTaps()));
            output.assign (chans, std::vector<float> (static_cast<size_t> (2 * maxBlock), 0.0f));
        }

        void reset() noexcept
        {
            for (auto* group : { &upLine, &downEven, &downOdd, &output })
                for (auto& v : *group)
                    std::fill (v.begin(), v.end(), 0.0f);
        }

        static void keepHistory (std::vector<float>& line, int history, int n) noexcept
        {
            std::copy (line.begin() + n, line.begin() + n + history, line.begin());
        }

        void processUp (size_t c, const float* in, int n) noexcept
        {
            jassert (n <= size);
            const int history = up.reach();
            float* const x = upLine[c].data() + history;
            for (int i = 0; i < n; ++i)
                x[i] = 2.0f * in[i];
            float* out = output[c].data();
            const float* const centred = x - (up.numTaps() - 1);
            const float centre = up.centre;
            for (int start = 0; start < n; start += run)
            {
                const int len = std::min (run, n - start);
                float side[run];
                up.convolve (x + start, side, len);
                for (int i = 0; i < len; ++i)
                {
                    out[2 * (start + i)] = side[i];
                    out[2 * (start + i) + 1] = centred[start + i] * centre;
                }
            }
            keepHistory (upLine[c], history, n);
        }

        void processDown (size_t c, float* out, int n) noexcept
        {
            jassert (n <= size);
            const int history = down.reach(), oddHistory = down.numTaps();
            float* const even = downEven[c].data() + history;
            float* const odd = downOdd[c].data() + oddHistory;
            const float* const in = output[c].data();
            for (int i = 0; i < n; ++i)
            {
                even[i] = in[2 * i];
                odd[i] = in[2 * i + 1];
            }
            const float centre = down.centre;
            for (int start = 0; start < n; start += run)
            {
                const int len = std::min (run, n - start);
                float side[run];
                down.convolve (even + start, side, len);
                for (int i = 0; i < len; ++i)
                    out[start + i] = side[i] + odd[start + i - oddHistory] * centre;
            }
            keepHistory (downEven[c], history, n);
            keepHistory (downOdd[c], oddHistory, n);
        }
    };

    std::vector<Stage> stages;
};

} // namespace sunwave::dsp

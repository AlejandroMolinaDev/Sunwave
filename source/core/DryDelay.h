#pragma once

#include <algorithm>
#include <cstring>
#include <vector>

namespace sunwave
{

/**
 * Integer-sample delay used to align dry paths with the latency of the wet chain.
 *
 * Implementation: per channel, the last `delay` input samples are kept in a linear
 * history buffer (double-buffered), so a block is delayed with three block copies
 * (memcpy/memmove) and no per-sample work. The result is exactly
 * out[t] = in[t - delay]. Memory is allocated in prepare() only.
 *
 * Cost: O(n) per block when n >= delay; when the block is shorter than the delay it is
 * O(delay) (the history is shifted). Fine for the few-sample/one-millisecond latencies
 * used here; revisit if a long delay meets tiny host blocks (e.g. 16 samples).
 */
class DryDelay
{
public:
    void prepare (int numChannels, int maxDelaySamples)
    {
        const int channels = std::max (1, numChannels);
        capacity = std::max (0, maxDelaySamples);
        storage.assign (static_cast<size_t> (channels * 2 * capacity), 0.0f);
        active.assign (static_cast<size_t> (channels), 0);
        delay = std::min (delay, capacity);
    }

    /** Must be called outside the audio callback (or right after prepare). */
    void setDelay (int samples) noexcept
    {
        delay = std::clamp (samples, 0, capacity);
        reset();
    }

    void reset() noexcept
    {
        std::fill (storage.begin(), storage.end(), 0.0f);
        std::fill (active.begin(), active.end(), 0);
    }

    [[nodiscard]] int getDelay() const noexcept { return delay; }

    /** Writes `in` into the delay line and outputs the delayed signal. `in` and `out` may alias. */
    void process (int channel, const float* in, float* out, int numSamples) noexcept
    {
        if (delay == 0)
        {
            if (in != out)
                copy (out, in, numSamples);
            return;
        }

        const int d = delay;
        float* cur = history (channel, active[static_cast<size_t> (channel)]);
        float* nxt = history (channel, active[static_cast<size_t> (channel)] ^ 1);

        if (numSamples >= d)
        {
            copy (nxt, in + (numSamples - d), d);   // new history: the last d inputs (read before out is written)
            std::memmove (out + d, in, bytes (numSamples - d));   // overlap-safe when in == out
            copy (out, cur, d);                     // emit the previous history
        }
        else
        {
            copy (nxt, cur + numSamples, d - numSamples);   // keep the newest part of the old history
            copy (nxt + (d - numSamples), in, numSamples);  // append the block
            copy (out, cur, numSamples);                    // emit the oldest samples
        }
        active[static_cast<size_t> (channel)] ^= 1;
    }

    /** Same state update as process(), without producing output (keeps the line warm). */
    void write (int channel, const float* in, int numSamples) noexcept
    {
        if (delay == 0)
            return;

        const int d = delay;
        float* cur = history (channel, active[static_cast<size_t> (channel)]);
        float* nxt = history (channel, active[static_cast<size_t> (channel)] ^ 1);
        if (numSamples >= d)
        {
            copy (nxt, in + (numSamples - d), d);
        }
        else
        {
            copy (nxt, cur + numSamples, d - numSamples);
            copy (nxt + (d - numSamples), in, numSamples);
        }
        active[static_cast<size_t> (channel)] ^= 1;
    }

private:
    static size_t bytes (int n) noexcept { return sizeof (float) * static_cast<size_t> (n); }
    static void copy (float* dst, const float* src, int n) noexcept
    {
        if (n > 0)
            std::memcpy (dst, src, bytes (n));
    }

    float* history (int channel, int half) noexcept
    {
        return storage.data() + (channel * 2 + half) * capacity;
    }

    std::vector<float> storage;   // [channel][2][capacity]
    std::vector<int> active;      // which half holds the current history, per channel
    int capacity = 0, delay = 0;
};

} // namespace sunwave

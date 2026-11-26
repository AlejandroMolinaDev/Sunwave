#pragma once

#include <algorithm>
#include <vector>

namespace sunwave
{

/**
 * Integer-sample delay used to align the dry path of the global MIX with the
 * latency of the wet chain. Memory is allocated in prepare() only.
 */
class DryDelay
{
public:
    void prepare (int numChannels, int maxDelaySamples)
    {
        channels = std::max (1, numChannels);
        capacity = std::max (1, maxDelaySamples + 1);
        buffer.assign (static_cast<size_t> (channels * capacity), 0.0f);
        writePos.assign (static_cast<size_t> (channels), 0);
        delay = std::min (delay, maxDelaySamples);
    }

    /** Must be called outside the audio callback (or right after prepare). */
    void setDelay (int samples) noexcept
    {
        delay = std::clamp (samples, 0, capacity - 1);
        reset();
    }

    void reset() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        std::fill (writePos.begin(), writePos.end(), 0);
    }

    [[nodiscard]] int getDelay() const noexcept { return delay; }

    /** Writes `in` into the delay line and outputs the delayed signal. in and out may alias. */
    void process (int channel, const float* in, float* out, int numSamples) noexcept
    {
        if (delay == 0)
        {
            if (in != out)
                std::copy (in, in + numSamples, out);
            return;
        }

        float* line = buffer.data() + channel * capacity;
        int w = writePos[static_cast<size_t> (channel)];
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = in[i];
            int r = w - delay;
            if (r < 0)
                r += capacity;
            out[i] = line[r];
            line[w] = x;
            if (++w == capacity)
                w = 0;
        }
        writePos[static_cast<size_t> (channel)] = w;
    }

private:
    std::vector<float> buffer;
    std::vector<int> writePos;
    int channels = 1, capacity = 1, delay = 0;
};

} // namespace sunwave

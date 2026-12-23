#pragma once

#include "core/DryDelay.h"
#include "core/MathUtils.h"
#include "core/Module.h"
#include "core/Smoothing.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace sunwave
{

/**
 * Global MIX. The dry signal is delayed by the wet chain's latency so both
 * paths stay aligned. MIX 0 % outputs the (delayed) dry signal bit-exactly and
 * MIX 100 % outputs the wet signal bit-exactly.
 */
class DryWetMixer
{
public:
    static constexpr double rampSeconds = 0.020;
    static constexpr int rampChunk = 64;   // mix ramps are generated in stack chunks

    void prepare (double sampleRate, int numChannels, int maxBlock, int maxLatency)
    {
        blockCapacity = maxBlock;
        dry.assign (static_cast<size_t> (numChannels * maxBlock), 0.0f);
        delay.prepare (numChannels, maxLatency);
        smoother.prepare (sampleRate, rampSeconds);
    }

    void setLatency (int samples) noexcept { delay.setDelay (samples); }
    [[nodiscard]] int getLatency() const noexcept { return delay.getDelay(); }
    void reset() noexcept { delay.reset(); }

    void setTargetMix (float mix01) noexcept { smoother.setTarget (mix01); }
    void snapMix (float mix01) noexcept { smoother.snapTo (mix01); }

    /** Stores the (latency-aligned) dry copy of the block. Call before the wet chain runs. */
    void pushDry (const AudioView& io) noexcept
    {
        for (int c = 0; c < io.numChannels; ++c)
            delay.process (c, io.channel (c), dryChannel (c), io.numSamples);
    }

    /** Blends the stored dry block into the wet block (in place). */
    void mix (const AudioView& io) noexcept
    {
        if (io.numChannels <= 0)
            return;   // the smoother does not advance without channels (as before)

        const int n = io.numSamples;
        if (! smoother.isSmoothing())
        {
            const float m = smoother.getCurrent();
            if (exactlyEqual (m, 1.0f))
                return;
            if (exactlyEqual (m, 0.0f))
            {
                for (int c = 0; c < io.numChannels; ++c)
                    std::memcpy (io.channel (c), dryChannel (c), sizeof (float) * static_cast<size_t> (n));
                return;
            }
            for (int c = 0; c < io.numChannels; ++c)
                blend (io.channel (c), dryChannel (c), n, m);
            return;
        }

        // Ramp: generate the per-sample mix values once (same sequence as next() per
        // sample, kept for the whole block exactly as before), then blend every channel
        // with the same float expression in a vectorisable loop.
        for (int start = 0; start < n; start += rampChunk)
        {
            const int len = std::min (rampChunk, n - start);
            float m[rampChunk];
            for (int i = 0; i < len; ++i)
                m[i] = smoother.next();
            for (int c = 0; c < io.numChannels; ++c)
            {
                float* w = io.channel (c) + start;
                const float* d = dryChannel (c) + start;
                for (int i = 0; i < len; ++i)
                    w[i] = w[i] * m[i] + d[i] * (1.0f - m[i]);
            }
        }
    }

private:
    static void blend (float* wet, const float* dryIn, int n, float m) noexcept
    {
        const float dm = 1.0f - m;
        for (int i = 0; i < n; ++i)
            wet[i] = wet[i] * m + dryIn[i] * dm;
    }

    float* dryChannel (int c) noexcept { return dry.data() + c * blockCapacity; }

    std::vector<float> dry;
    DryDelay delay;
    LinearSmoother smoother;
    int blockCapacity = 0;
};

} // namespace sunwave

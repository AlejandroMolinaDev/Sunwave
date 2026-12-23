#pragma once

// Modules used only by tests to exercise the chain machinery before the real
// effect modules exist (latency alignment, PPQ-driven processing).

#include "core/Module.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace sunwave::test
{

/** Delays by N samples and inverts polarity; reports N samples of latency. */
class LatencyInvertModule final : public Module
{
public:
    explicit LatencyInvertModule (int latencyToUse) : n (latencyToUse) {}

    void prepare (const ProcessSpec& spec) override
    {
        lines.assign (static_cast<size_t> (spec.numChannels), std::vector<float> (static_cast<size_t> (n + 1), 0.0f));
        pos.assign (static_cast<size_t> (spec.numChannels), 0);
    }
    void reset() noexcept override
    {
        for (auto& l : lines)
            std::fill (l.begin(), l.end(), 0.0f);
        std::fill (pos.begin(), pos.end(), 0);
    }
    void process (const AudioView& io, const ProcessContext&) noexcept override
    {
        for (int c = 0; c < io.numChannels; ++c)
        {
            auto& line = lines[static_cast<size_t> (c)];
            int& p = pos[static_cast<size_t> (c)];
            float* x = io.channel (c);
            for (int i = 0; i < io.numSamples; ++i)
            {
                line[static_cast<size_t> (p)] = x[i];
                int r = p - n;
                if (r < 0)
                    r += n + 1;
                x[i] = -line[static_cast<size_t> (r)];
                p = (p + 1) % (n + 1);
            }
        }
    }
    int latencySamples() const noexcept override { return n; }

private:
    int n;
    std::vector<std::vector<float>> lines;
    std::vector<int> pos;
};

/** Tremolo whose phase comes only from the musical position (1 cycle per quarter note). */
class PpqTremoloModule final : public Module
{
public:
    void prepare (const ProcessSpec&) override {}
    void reset() noexcept override {}
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override
    {
        for (int i = 0; i < io.numSamples; ++i)
        {
            const double ppq = ctx.transport.ppqAt (i);
            const auto g = static_cast<float> (0.5 + 0.5 * std::sin (6.283185307179586 * ppq));
            for (int c = 0; c < io.numChannels; ++c)
                io.channel (c)[i] *= g;
        }
    }
};

} // namespace sunwave::test

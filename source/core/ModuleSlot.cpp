#include "core/ModuleSlot.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace sunwave
{

ModuleSlot::ModuleSlot (std::unique_ptr<Module> moduleToOwn)
    : module (std::move (moduleToOwn))
{
}

void ModuleSlot::prepare (const ProcessSpec& spec, float* sharedScratch)
{
    sampleRate = spec.sampleRate;
    maxBlock = spec.maxBlockSize;
    numChannels = spec.numChannels;

    if (sharedScratch != nullptr)
    {
        ownScratch.clear();
        ownScratch.shrink_to_fit();
        dryScratch = sharedScratch;
    }
    else
    {
        ownScratch.assign (static_cast<size_t> (maxBlock * numChannels), 0.0f);
        dryScratch = ownScratch.data();
    }

    gainStep = static_cast<float> (1.0 / std::max (1.0, std::round (fadeSeconds * sampleRate)));
    module->prepare (spec);

    // The bypass path must have the same latency as the module (constant latency, D-004).
    latency = std::max (0, module->latencySamples());
    // Tail modules are additive (out = in + wet); with latency the fade maths would not hold.
    assert (! (module->hasTail() && latency > 0));
    dryDelay.prepare (numChannels, latency);
    dryDelay.setDelay (latency);
    reset();
}

void ModuleSlot::reset() noexcept
{
    // After a reset the slot jumps straight to the requested state (no fade).
    state = enabledTarget ? State::on : State::off;
    gain = enabledTarget ? 1.0f : 0.0f;
    tailSamplesLeft = 0;
    dryDelay.reset();
    module->reset();
}

void ModuleSlot::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    // --- state transitions requested by the power switch -----------------
    if (enabledTarget)
    {
        if (state == State::off)
        {
            module->reset();
            gain = 0.0f;
            state = State::fadingIn;
        }
        else if (state == State::fadingOut || state == State::tail)
        {
            state = State::fadingIn;
        }
    }
    else if (state == State::on || state == State::fadingIn)
    {
        state = State::fadingOut;
    }

    const int chans = std::min (io.numChannels, numChannels);
    const int n = std::min (io.numSamples, maxBlock);

    if (state == State::off)
    {
        // Real bypass: the module is not called. Only its latency is kept.
        if (latency > 0)
            for (int c = 0; c < chans; ++c)
                dryDelay.process (c, io.channel (c), io.channel (c), n);
        return;
    }

    if (state == State::on)
    {
        // Keep the dry line warm for a later switch-off (state update only, no copy out).
        if (latency > 0)
            for (int c = 0; c < chans; ++c)
                dryDelay.write (c, io.channel (c), n);
        module->process (io, ctx);
        return;
    }

    crossfade (io, ctx);
}

void ModuleSlot::crossfade (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const int n = std::min (io.numSamples, maxBlock);
    const int chans = std::min (io.numChannels, numChannels);

    // Dry copy, aligned with the module's output.
    for (int c = 0; c < chans; ++c)
        dryDelay.process (c, io.channel (c), dryScratch + c * maxBlock, n);

    const float direction = state == State::fadingIn ? gainStep : (state == State::fadingOut ? -gainStep : 0.0f);
    const float startGain = gain;

    // Fade gain of sample i of this block (computed once per sample, shared by all channels).
    auto fillGains = [startGain, direction] (float* g, int first, int len) noexcept
    {
        for (int j = 0; j < len; ++j)
            g[j] = std::clamp (startGain + direction * static_cast<float> (first + j + 1), 0.0f, 1.0f);
    };

    const bool tailModule = module->hasTail();
    float g[fadeChunk];

    if (tailModule)
    {
        // Additive module: fade its input, keep its output (the tail) running.
        for (int start = 0; start < n; start += fadeChunk)
        {
            const int len = std::min (fadeChunk, n - start);
            fillGains (g, start, len);
            for (int c = 0; c < chans; ++c)
            {
                float* x = io.channel (c) + start;
                for (int j = 0; j < len; ++j)
                    x[j] *= g[j];
            }
        }
        module->process (io, ctx);
        for (int start = 0; start < n; start += fadeChunk)
        {
            const int len = std::min (fadeChunk, n - start);
            fillGains (g, start, len);
            for (int c = 0; c < chans; ++c)
            {
                float* x = io.channel (c) + start;
                const float* d = dryScratch + c * maxBlock + start;
                for (int j = 0; j < len; ++j)
                    x[j] += d[j] * (1.0f - g[j]);
            }
        }
    }
    else
    {
        module->process (io, ctx);
        for (int start = 0; start < n; start += fadeChunk)
        {
            const int len = std::min (fadeChunk, n - start);
            fillGains (g, start, len);
            for (int c = 0; c < chans; ++c)
            {
                float* x = io.channel (c) + start;
                const float* d = dryScratch + c * maxBlock + start;
                for (int j = 0; j < len; ++j)
                    x[j] = x[j] * g[j] + d[j] * (1.0f - g[j]);
            }
        }
    }

    gain = std::clamp (startGain + direction * static_cast<float> (n), 0.0f, 1.0f);   // == gain of sample n - 1

    if (state == State::fadingIn && gain >= 1.0f)
    {
        gain = 1.0f;
        state = State::on;
    }
    else if (state == State::fadingOut && gain <= 0.0f)
    {
        gain = 0.0f;
        if (tailModule)
        {
            state = State::tail;
            tailSamplesLeft = static_cast<long long> (std::ceil (module->tailSeconds() * sampleRate));
        }
        else
        {
            state = State::off;
        }
    }
    else if (state == State::tail)
    {
        tailSamplesLeft -= n;
        if (tailSamplesLeft <= 0)
        {
            state = State::off;
            module->reset();
        }
    }
}

} // namespace sunwave

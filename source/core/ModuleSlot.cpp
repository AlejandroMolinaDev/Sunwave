#include "core/ModuleSlot.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

namespace sunwave
{

ModuleSlot::ModuleSlot (std::unique_ptr<Module> moduleToOwn)
    : module (std::move (moduleToOwn))
{
}

void ModuleSlot::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    maxBlock = spec.maxBlockSize;
    numChannels = spec.numChannels;
    dryStorage.assign (static_cast<size_t> (maxBlock * numChannels), 0.0f);
    dryPointers.resize (static_cast<size_t> (numChannels));
    for (int c = 0; c < numChannels; ++c)
        dryPointers[static_cast<size_t> (c)] = dryStorage.data() + c * maxBlock;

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

void ModuleSlot::delayDry (const AudioView& io, bool inPlace) noexcept
{
    const int n = std::min (io.numSamples, maxBlock);
    const int chans = std::min (io.numChannels, numChannels);
    for (int c = 0; c < chans; ++c)
    {
        float* dst = inPlace ? io.channel (c) : dryPointers[static_cast<size_t> (c)];
        dryDelay.process (c, io.channel (c), dst, n);
    }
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

    if (state == State::off)
    {
        // Real bypass: the module is not called. Only its latency is kept.
        if (latency > 0)
            delayDry (io, true);
        return;
    }

    if (state == State::on)
    {
        if (latency > 0)
            delayDry (io, false);   // keep the dry line warm for a later switch-off
        module->process (io, ctx);
        return;
    }

    // --- crossfade / tail path --------------------------------------------
    const int n = std::min (io.numSamples, maxBlock);
    const int chans = std::min (io.numChannels, numChannels);
    delayDry (io, false);   // dry copy, aligned with the module's output

    const float direction = state == State::fadingIn ? gainStep : (state == State::fadingOut ? -gainStep : 0.0f);
    const float startGain = gain;
    auto gainAt = [startGain, direction] (int i) noexcept
    {
        return std::clamp (startGain + direction * static_cast<float> (i + 1), 0.0f, 1.0f);
    };

    const bool tailModule = module->hasTail();
    if (tailModule)
    {
        // Additive module: fade its input, keep its output (the tail) running.
        for (int c = 0; c < chans; ++c)
        {
            float* x = io.channel (c);
            for (int i = 0; i < n; ++i)
                x[i] *= gainAt (i);
        }
        module->process (io, ctx);
        for (int c = 0; c < chans; ++c)
        {
            float* x = io.channel (c);
            const float* d = dryPointers[static_cast<size_t> (c)];
            for (int i = 0; i < n; ++i)
                x[i] += d[i] * (1.0f - gainAt (i));
        }
    }
    else
    {
        module->process (io, ctx);
        for (int c = 0; c < chans; ++c)
        {
            float* x = io.channel (c);
            const float* d = dryPointers[static_cast<size_t> (c)];
            for (int i = 0; i < n; ++i)
            {
                const float g = gainAt (i);
                x[i] = x[i] * g + d[i] * (1.0f - g);
            }
        }
    }

    gain = gainAt (n - 1);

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

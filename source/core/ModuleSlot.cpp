#include "core/ModuleSlot.h"

#include <algorithm>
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
    reset();
}

void ModuleSlot::reset() noexcept
{
    // After a reset the slot jumps straight to the requested state (no fade).
    state = enabledTarget ? State::on : State::off;
    gain = enabledTarget ? 1.0f : 0.0f;
    tailSamplesLeft = 0;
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

    if (state == State::off)
        return;                                   // real bypass

    if (state == State::on)
    {
        module->process (io, ctx);
        return;
    }

    // --- crossfade / tail path --------------------------------------------
    const int n = std::min (io.numSamples, maxBlock);
    const int chans = std::min (io.numChannels, numChannels);
    for (int c = 0; c < chans; ++c)
        std::memcpy (dryPointers[static_cast<size_t> (c)], io.channel (c), sizeof (float) * static_cast<size_t> (n));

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

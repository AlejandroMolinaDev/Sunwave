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

    feedGain.assign (module->hasTail() ? static_cast<size_t> (maxBlock) : 0, 0.0f);
    levelGain = feedGain;

    fadeLength = static_cast<int> (std::max (1.0, std::round (fadeSeconds * sampleRate)));
    module->prepare (spec);

    // The bypass path must have the same latency as the module (constant latency, D-004).
    latency = std::max (0, module->latencySamples());
    // Tail modules are additive (out = in + wet); with latency the fade maths would not hold.
    assert (! (module->hasTail() && (latency > 0 || module->warmUpSamples() > 0)));
    dryDelay.prepare (numChannels, latency);
    dryDelay.setDelay (latency);
    reset();
}

void ModuleSlot::reset() noexcept
{
    // After a reset the slot jumps straight to the requested state (no fade).
    state = enabledTarget ? State::on : State::off;
    fadePos = enabledTarget ? fadeLength : 0;
    tailPlayed = 0;
    effectLevel = 1.0f;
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
            fadePos = -std::max (0, module->warmUpSamples());   // unheard until 0
            tailLength = 0;
            effectLevel = 1.0f;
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
        tailLength = 0;
    }

    const int chans = std::min (io.numChannels, numChannels);
    const int n = std::min (io.numSamples, maxBlock);

    inUse.store (state != State::off, std::memory_order_relaxed);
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

    if (module->hasTail())
        fadeTailModule (io, ctx);
    else
        crossfade (io, ctx);
}

void ModuleSlot::fadeTailModule (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const int n = std::min (io.numSamples, maxBlock);
    const int direction = state == State::fadingIn ? 1 : -1;
    // Settings can lengthen the tail while it rings.
    tailLength = std::max (tailLength, static_cast<long long> (std::ceil (module->tailSeconds() * sampleRate)));
    const long long fadeOut = std::clamp (tailLength / 4, 1LL, static_cast<long long> (5.0 * sampleRate));

    for (int i = 0; i < n; ++i)
    {
        fadePos = std::clamp (fadePos + direction, 0, fadeLength);
        tailPlayed = fadePos > 0 ? 0 : tailPlayed + 1;
        const long long left = std::max (0LL, tailLength - tailPlayed);
        feedGain[static_cast<size_t> (i)] = static_cast<float> (fadePos) / static_cast<float> (fadeLength);
        // Switching on again, or a tail that grows, brings a fading effect back smoothly.
        const float wanted = left >= fadeOut ? 1.0f : static_cast<float> (left) / static_cast<float> (fadeOut);
        const float step = 1.0f / static_cast<float> (fadeLength);
        effectLevel += std::clamp (wanted - effectLevel, -step, step);
        if (std::abs (wanted - effectLevel) < 1.0e-7f)
            effectLevel = wanted;
        levelGain[static_cast<size_t> (i)] = effectLevel;
    }

    ProcessContext fading = ctx;
    fading.feed = feedGain.data();
    fading.level = levelGain.data();
    module->process ({ io.channels, io.numChannels, n }, fading);

    if (state == State::fadingIn)
    {
        if (fadePos == fadeLength && effectLevel >= 1.0f)
            state = State::on;
    }
    else if (fadePos == 0)
    {
        state = State::tail;
        if (tailPlayed >= tailLength && effectLevel <= 0.0f)
        {
            state = State::off;
            module->reset();
        }
    }
}

void ModuleSlot::crossfade (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const int n = std::min (io.numSamples, maxBlock);
    const int chans = std::min (io.numChannels, numChannels);

    // Dry copy, aligned with the module's output.
    for (int c = 0; c < chans; ++c)
        dryDelay.process (c, io.channel (c), dryScratch + c * maxBlock, n);

    // The fade position is an integer sample count (0 .. fadeLength) and the gain is pos / length:
    // the same gain for the same sample whatever the host's block partition (D-026).
    const int direction = state == State::fadingIn ? 1 : (state == State::fadingOut ? -1 : 0);
    const int startPos = fadePos;
    const int length = fadeLength;

    // Fade gain of sample i of this block (computed once per sample, shared by all channels).
    auto fillGains = [startPos, direction, length] (float* g, int first, int len) noexcept
    {
        for (int j = 0; j < len; ++j)
        {
            const int pos = std::clamp (startPos + direction * (first + j + 1), 0, length);
            g[j] = static_cast<float> (pos) / static_cast<float> (length);
        }
    };

    float g[fadeChunk];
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

    // Position of sample n - 1 (a module switched off while still warming up goes straight to 0).
    fadePos = state == State::fadingIn ? std::min (startPos + n, length) : std::max (startPos + direction * n, 0);

    if (state == State::fadingIn && fadePos == length)
    {
        state = State::on;
    }
    else if (state == State::fadingOut && fadePos == 0)
    {
        state = State::off;
    }
}

} // namespace sunwave

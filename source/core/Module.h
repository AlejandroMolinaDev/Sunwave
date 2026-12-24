#pragma once

#include "core/Transport.h"

namespace sunwave
{

class MidiState;

/** Non-owning view of a multichannel block (channel pointers + sizes). */
struct AudioView
{
    float* const* channels = nullptr;
    int numChannels = 0;
    int numSamples = 0;

    [[nodiscard]] float* channel (int c) const noexcept { return channels[c]; }
};

/** Everything a module may read during one block besides its own parameters. */
struct ProcessContext
{
    const TransportState& transport;
    const MidiState& midi;
    int inputDelay = 0;   // samples since the audio of this block entered the plugin (upstream latency)

    // Tail modules only, while they fade (nullptr = 1): per-sample gain of what they take in, and
    // of the effect they add. They still see the whole signal, e.g. to keep ducking.
    const float* feed = nullptr;
    const float* level = nullptr;
};

struct ProcessSpec
{
    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    int numChannels = 2;
};

/**
 * Common interface of every effect stage of the chain (WAVE, ISLAND, BREEZE...).
 *
 * Contract:
 *  - prepare() may allocate; everything else is real-time safe (no allocation,
 *    locks, I/O or exceptions).
 *  - process() works in place and must not change the signal level when the
 *    module's own mix is 0 (so the global null tests stay exact).
 *  - Modules with tails (hasTail() == true) must be "additive": output = input + wet, never
 *    touching the input. They scale what enters the effect by ctx.feed and what leaves it by
 *    ctx.level; ModuleSlot uses those to switch them on and off and let the tail ring out.
 *  - Virtual calls happen once per block, never per sample.
 */
class Module
{
public:
    virtual ~Module() = default;

    virtual void prepare (const ProcessSpec& spec) = 0;
    virtual void reset() noexcept = 0;
    virtual void process (const AudioView& io, const ProcessContext& ctx) noexcept = 0;

    [[nodiscard]] virtual int latencySamples() const noexcept { return 0; }
    [[nodiscard]] virtual double tailSeconds() const noexcept { return 0.0; }
    [[nodiscard]] virtual bool hasTail() const noexcept { return false; }

    /** Samples the module must run unheard after being switched on (to fill its delay lines)
     *  before ModuleSlot fades it in. Not for tail modules, whose feed is faded instead. */
    [[nodiscard]] virtual int warmUpSamples() const noexcept { return 0; }
};

} // namespace sunwave

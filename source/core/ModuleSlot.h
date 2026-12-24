#pragma once

#include "core/DryDelay.h"
#include "core/Module.h"

#include <atomic>
#include <memory>
#include <vector>

namespace sunwave
{

/**
 * Wraps a Module with the on/off behaviour required by the SPEC:
 *  - switching on/off crossfades over 30 ms (no clicks);
 *  - when fully off, the module is not called at all (real bypass, ~0 CPU);
 *  - modules with tails keep ringing after being switched off: what they take in is faded
 *    out, and the effect fades away over the last quarter of its tail;
 *  - the module's latency is kept on the bypass path, so the chain latency
 *    never changes (the dry copy used for the crossfade is delayed too).
 */
class ModuleSlot
{
public:
    static constexpr double fadeSeconds = 0.030;

    enum class State { off, fadingIn, on, fadingOut, tail };

    explicit ModuleSlot (std::unique_ptr<Module> moduleToOwn);

    /**
     * Allocates the slot. `sharedScratch` (optional) is a buffer of at least
     * maxBlockSize * numChannels floats used for the dry copy during crossfades;
     * SignalChain shares one between all its slots (they run one after another),
     * so the chain needs one scratch block instead of one per module. Without it
     * the slot allocates its own.
     */
    void prepare (const ProcessSpec& spec, float* sharedScratch = nullptr);
    void reset() noexcept;

    /** Called once per block with the module's power switch. */
    void setEnabled (bool shouldBeEnabled) noexcept
    {
        enabledTarget = shouldBeEnabled;
        if (shouldBeEnabled)
            inUse.store (true, std::memory_order_relaxed);
    }

    void process (const AudioView& io, const ProcessContext& ctx) noexcept;

    [[nodiscard]] State getState() const noexcept { return state; }
    [[nodiscard]] bool isProcessing() const noexcept { return state != State::off; }
    [[nodiscard]] Module& getModule() noexcept { return *module; }
    [[nodiscard]] int latencySamples() const noexcept { return latency; }
    /** Tail while the slot is on or still ringing, 0 otherwise. Any thread. */
    [[nodiscard]] double tailSeconds() const noexcept { return inUse.load (std::memory_order_relaxed) ? module->tailSeconds() : 0.0; }

    /** Fades are computed in stack chunks of this many samples. */
    static constexpr int fadeChunk = 64;

private:
    void crossfade (const AudioView& io, const ProcessContext& ctx) noexcept;
    void fadeTailModule (const AudioView& io, const ProcessContext& ctx) noexcept;

    std::unique_ptr<Module> module;
    DryDelay dryDelay;
    int latency = 0;
    std::vector<float> ownScratch;     // used only when no shared scratch was given
    float* dryScratch = nullptr;       // [channel][maxBlock] dry copy for crossfades
    int maxBlock = 0, numChannels = 0;

    State state = State::off;
    bool enabledTarget = false;
    std::atomic<bool> inUse { false };
    int fadePos = 0;             // 0 = bypassed .. fadeLength = fully on; negative while warming up
    int fadeLength = 1;          // 30 ms in samples
    long long tailPlayed = 0, tailLength = 0;   // samples since the feed closed, and until silence
    float effectLevel = 1.0f;                    // follows the end of the tail, never faster than a fade
    std::vector<float> feedGain, levelGain;      // tail modules only
    double sampleRate = 48000.0;
};

} // namespace sunwave

#pragma once

#include "core/DryDelay.h"
#include "core/Module.h"

#include <memory>
#include <vector>

namespace sunwave
{

/**
 * Wraps a Module with the on/off behaviour required by the SPEC:
 *  - switching on/off crossfades over 30 ms (no clicks);
 *  - when fully off, the module is not called at all (real bypass, ~0 CPU);
 *  - modules with tails keep ringing after being switched off: their input is
 *    faded out but their output continues until the tail time has elapsed;
 *  - the module's latency is kept on the bypass path, so the chain latency
 *    never changes (the dry copy used for the crossfade is delayed too).
 */
class ModuleSlot
{
public:
    static constexpr double fadeSeconds = 0.030;

    enum class State { off, fadingIn, on, fadingOut, tail };

    explicit ModuleSlot (std::unique_ptr<Module> moduleToOwn);

    void prepare (const ProcessSpec& spec);
    void reset() noexcept;

    /** Called once per block with the module's power switch. */
    void setEnabled (bool shouldBeEnabled) noexcept { enabledTarget = shouldBeEnabled; }

    void process (const AudioView& io, const ProcessContext& ctx) noexcept;

    [[nodiscard]] State getState() const noexcept { return state; }
    [[nodiscard]] bool isProcessing() const noexcept { return state != State::off; }
    [[nodiscard]] Module& getModule() noexcept { return *module; }
    [[nodiscard]] int latencySamples() const noexcept { return latency; }
    [[nodiscard]] double tailSeconds() const noexcept { return module->tailSeconds(); }

private:
    void delayDry (const AudioView& io, bool inPlace) noexcept;

    std::unique_ptr<Module> module;
    DryDelay dryDelay;
    int latency = 0;
    std::vector<float> dryStorage;
    std::vector<float*> dryPointers;
    int maxBlock = 0, numChannels = 0;

    State state = State::off;
    bool enabledTarget = false;
    float gain = 0.0f;           // 0 = bypassed, 1 = fully on
    float gainStep = 1.0f;
    long long tailSamplesLeft = 0;
    double sampleRate = 48000.0;
};

} // namespace sunwave

#pragma once

#include "core/ModuleSlot.h"

#include <memory>
#include <vector>

namespace sunwave
{

/**
 * Fixed-order chain of module slots:
 * SOURCE > WAVE > ISLAND > BREEZE > TIDE > ECHO > SHORE (+SEA) > TONE > WIDTH.
 * Modules are added phase by phase; the order never changes at run time.
 * Slots are built on the message thread (constructor of the processor).
 * All slots share one crossfade scratch buffer: they run one after another.
 * Each slot gets the transport shifted back by the latency of the slots before it.
 */
class SignalChain
{
public:
    ModuleSlot& add (std::unique_ptr<Module> module);

    void prepare (const ProcessSpec& spec);
    void reset() noexcept;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept;

    [[nodiscard]] int latencySamples() const noexcept;
    [[nodiscard]] double tailSeconds() const noexcept;
    [[nodiscard]] int size() const noexcept { return static_cast<int> (slots.size()); }

private:
    std::vector<std::unique_ptr<ModuleSlot>> slots;
    std::vector<float> scratch;   // one crossfade scratch block shared by all slots
};

} // namespace sunwave

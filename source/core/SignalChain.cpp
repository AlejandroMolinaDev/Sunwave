#include "core/SignalChain.h"

namespace sunwave
{

ModuleSlot& SignalChain::add (std::unique_ptr<Module> module)
{
    slots.push_back (std::make_unique<ModuleSlot> (std::move (module)));
    return *slots.back();
}

void SignalChain::prepare (const ProcessSpec& spec)
{
    scratch.assign (slots.empty() ? 0 : static_cast<size_t> (spec.maxBlockSize * spec.numChannels), 0.0f);
    for (auto& s : slots)
        s->prepare (spec, scratch.data());
}

void SignalChain::reset() noexcept
{
    for (auto& s : slots)
        s->reset();
}

void SignalChain::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    // Each slot sees the musical time of the audio it is actually processing: the audio reaching
    // slot k left the input `upstream` samples ago (latency of the slots before it), so its PPQ is
    // shifted back by that much. After the host's delay compensation a tempo-synced effect then
    // lands exactly on the beat (SPEC 13: sync at the exact sample).
    int upstream = 0;
    for (auto& s : slots)
    {
        if (upstream == 0)
        {
            s->process (io, ctx);
        }
        else
        {
            const TransportState shifted = ctx.transport.atOffset (-upstream);
            const ProcessContext slotCtx { shifted, ctx.midi, ctx.inputDelay + upstream };
            s->process (io, slotCtx);
        }
        upstream += s->latencySamples();
    }
}

int SignalChain::latencySamples() const noexcept
{
    int total = 0;
    for (const auto& s : slots)
        total += s->latencySamples();
    return total;
}

double SignalChain::tailSeconds() const noexcept
{
    // Serial chain: tails add up (an echo feeding a reverb rings for both).
    double total = 0.0;
    for (const auto& s : slots)
        total += s->tailSeconds();
    return total;
}

} // namespace sunwave

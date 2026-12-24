#include "modules/wave/WaveModule.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sunwave::wave
{

/** Two engines (2x, 4x) and the crossfaded switch between them. */
class WaveModule::EngineModule final : public Module
{
public:
    void prepare (const ProcessSpec& spec) override
    {
        maxBlock = spec.maxBlockSize;
        numCh = spec.numChannels;
        for (int i = 0; i < 2; ++i)
            engines[i].prepare (spec.sampleRate, spec.maxBlockSize, spec.numChannels, i + 1);

        // Constant latency: the larger of the two padded latencies, for both factors.
        const double l = std::max (engines[0].naturalLatency(), engines[1].naturalLatency());
        latency = static_cast<int> (std::ceil (l - 1.0e-9));
        for (auto& e : engines)
            e.setTargetLatency (latency);

        scratch.assign (static_cast<size_t> (maxBlock * numCh), 0.0f);
        scratchPtrs.resize (static_cast<size_t> (numCh));
        for (int c = 0; c < numCh; ++c)
            scratchPtrs[static_cast<size_t> (c)] = scratch.data() + c * maxBlock;

        xfade.prepare (spec.sampleRate, ModuleSlot::fadeSeconds);
        warmUpSamples = static_cast<int> (0.2 * spec.sampleRate);
        active = requested.load();
        pending = -1;
    }

    void reset() noexcept override
    {
        for (auto& e : engines)
            e.reset();
        active = requested.load();
        pending = -1;
    }

    void process (const AudioView& io, const ProcessContext&) noexcept override
    {
        const int want = requested.load (std::memory_order_relaxed);
        if (pending >= 0 && want == active && warmLeft > 0)
            pending = -1;   // switched back during the warm-up: nothing was heard yet, cancel
        if (want != active && pending < 0)
        {
            pending = want;
            engines[pending].reset();
            engines[pending].snapToSettings (settings);
            engines[pending].copyAdaptiveStateFrom (engines[active]);   // same auto-gain trim: no level dip
            // Let the pending engine's filters fill and its DC blocker (5 Hz) settle before fading.
            warmLeft = latency + warmUpSamples;
            xfade.snapTo (0.0f);
        }

        if (pending < 0)
        {
            engines[active].process (io);
            return;
        }

        const int n = std::min (io.numSamples, maxBlock);
        const int chans = std::min (io.numChannels, numCh);
        for (int c = 0; c < chans; ++c)
            std::memcpy (scratchPtrs[static_cast<size_t> (c)], io.channel (c), sizeof (float) * static_cast<size_t> (n));
        engines[active].process (io);
        engines[pending].process ({ scratchPtrs.data(), chans, n });

        // The warm-up is counted in samples (not blocks) and the fade starts at that exact
        // sample, so the switch is independent of the host's block partition.
        for (int i = 0; i < n; ++i)
        {
            if (warmLeft > 0)
            {
                if (--warmLeft == 0)
                    xfade.setTarget (1.0f);
                continue;   // output: the active engine only
            }
            const float f = xfade.next();
            for (int c = 0; c < chans; ++c)
            {
                float* y = io.channel (c);
                const float target = scratchPtrs[static_cast<size_t> (c)][i];
                y[i] = f >= 1.0f ? target : y[i] + f * (target - y[i]);   // exact once the fade is over
            }
        }
        if (! xfade.isSmoothing() && xfade.getCurrent() >= 1.0f)
        {
            active = pending;
            pending = -1;
        }
    }

    [[nodiscard]] int latencySamples() const noexcept override { return latency; }

    void setSettings (const WaveSettings& s) noexcept
    {
        settings = s;
        engines[active].setSettings (s);
        if (pending >= 0)
            engines[pending].setSettings (s);
    }

    void snapToSettings (const WaveSettings& s) noexcept
    {
        settings = s;
        for (auto& e : engines)
            e.snapToSettings (s);
    }

    void setDriveModulation (const float* offsetsDb) noexcept
    {
        for (auto& e : engines)
            e.setDriveModulation (offsetsDb);
    }

    void request (int factorLog2) noexcept { requested.store (std::clamp (factorLog2, 1, 2) - 1, std::memory_order_relaxed); }


private:
    WaveEngine engines[2];
    WaveSettings settings;
    std::atomic<int> requested { 1 };   // index: 0 = 2x, 1 = 4x (default 4x)
    int active = 1, pending = -1, warmLeft = 0, latency = 0, maxBlock = 0, numCh = 2, warmUpSamples = 9600;
    LinearSmoother xfade;
    std::vector<float> scratch;
    std::vector<float*> scratchPtrs;
};

WaveModule::WaveModule()
    : engineSlot ([this]
      {
          auto e = std::make_unique<EngineModule>();
          engine = e.get();
          return e;
      }())
{
}

WaveModule::~WaveModule() = default;

void WaveModule::prepare (const ProcessSpec& spec)
{
    engineSlot.setEnabled (settings.mix > 0.0);
    engineSlot.prepare (spec);
    latency = engineSlot.latencySamples();
    scopeCooldown = static_cast<int> (spec.sampleRate / 30.0);
    tap.reset();
}

void WaveModule::reset() noexcept
{
    engineSlot.setEnabled (settings.mix > 0.0);
    engineSlot.reset();
    tap.reset();
}

void WaveModule::setSettings (const WaveSettings& s) noexcept
{
    settings = s;
    engine->setSettings (s);
}

void WaveModule::snapToSettings (const WaveSettings& s) noexcept
{
    settings = s;
    engine->snapToSettings (s);
}

void WaveModule::setOversamplingFactorLog2 (int factorLog2) noexcept
{
    engine->request (factorLog2);
}

void WaveModule::setDriveModulation (const float* offsetsDb) noexcept
{
    engine->setDriveModulation (offsetsDb);
}

void WaveModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    if (io.numChannels > 0)
        tap.push (io.channel (0), io.numSamples, scopeCooldown);

    // Mix 0 %: the engine slot fades out (30 ms, while WAVE's own mix ramps to 0 in 20 ms) to its
    // bit-exact delay-only bypass. Decided from the target, at the sample the change arrives:
    // independent of the block partition.
    engineSlot.setEnabled (settings.mix > 0.0);
    engineSlot.process (io, ctx);
}

} // namespace sunwave::wave

#pragma once

#include "core/ModuleSlot.h"
#include "core/ScopeTap.h"
#include "modules/wave/WaveEngine.h"

#include <atomic>

namespace sunwave::wave
{

/**
 * WAVE in the chain. Holds a 2x and a 4x engine (only the active one runs; a
 * factor change warms the other one up and crossfades), and an inner ModuleSlot
 * so that WAVE's Mix at exactly 0 % stops all processing and becomes the slot's
 * bit-exact latency-aligned bypass (SPEC: SUMMER 0 % null with WAVE Mix 0).
 * The latency is constant (D-004): the largest padded engine latency.
 */
class WaveModule final : public Module
{
public:
    WaveModule();
    ~WaveModule() override;

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;
    [[nodiscard]] int latencySamples() const noexcept override { return latency; }

    /** Audio thread, once per block. */
    void setSettings (const WaveSettings& s) noexcept;
    /** Applies settings without smoothing (prepare/reset). */
    void snapToSettings (const WaveSettings& s) noexcept;
    /** 1 = 2x, 2 = 4x. Takes effect at a block boundary with a crossfade; latency unchanged. */
    void setOversamplingFactorLog2 (int factorLog2) noexcept;

    /** Per-sample Drive offsets (dB) for the next process() call; nullptr = none (TIDE > Wave). */
    void setDriveModulation (const float* offsetsDb) noexcept;

    /** Input frames for the UI visor (lock-free). */
    ScopeTap& scope() noexcept { return tap; }

    [[nodiscard]] bool engineRunning() const noexcept { return engineSlot.isProcessing(); }

private:
    class EngineModule;
    EngineModule* engine = nullptr;   // owned by engineSlot
    ModuleSlot engineSlot;
    WaveSettings settings;
    ScopeTap tap;
    int latency = 0;
    int scopeCooldown = 1600;
};

} // namespace sunwave::wave

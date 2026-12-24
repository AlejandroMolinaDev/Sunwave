#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/Svf.h"
#include "modules/tide/TideLfo.h"

#include <array>
#include <atomic>

namespace sunwave::tide
{

enum class FilterType { lowPass = 0, bandPass, highPass };

struct TideSettings
{
    LfoSettings lfo;
    float volumeDepth = 0.0f, panDepth = 0.0f, filterDepth = 0.0f;   // bipolar, -1 .. +1
    FilterType filterType = FilterType::lowPass;
    bool steepFilter = false;                                         // 24 instead of 12 dB/oct
    float cutoffHz = 2000.0f, resonance = 0.2f;                       // resonance 0 .. 1
};

/**
 * TIDE: tempo-synced movement of a filter, the volume and the panning (its fourth destination,
 * WAVE's drive, is applied by the processor because WAVE comes earlier in the chain).
 * Every depth is bipolar; a destination at depth 0 is out of the signal path (the filter
 * leaves after resting there for 100 ms, so automation can cross 0 % without opening it), so with all depths
 * at 0 the module is a bit-exact pass-through.
 */
class TideModule final : public Module
{
public:
    static constexpr double filterOctaves = 4.0;   // cutoff swing at 100 % depth
    static constexpr double rampSeconds = 0.020;

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;

    void setSettings (const TideSettings& s) noexcept { apply (s, false); }
    void snapSettings (const TideSettings& s) noexcept { apply (s, true); }

    /** Last LFO value (-1 .. +1), for the UI light. */
    [[nodiscard]] float currentValue() const noexcept { return uiValue.load (std::memory_order_relaxed); }

    [[nodiscard]] double currentCycles() const noexcept { return uiCycles.load (std::memory_order_relaxed); }

private:
    static constexpr int chunk = 64;

    void apply (const TideSettings& s, bool snap) noexcept;
    void processFilter (const AudioView& io, int start, int n, const float* lfo) noexcept;

    struct Channel { dsp::SvfState gentle, steepA, steepB; };
    std::array<Channel, 2> ch {};
    TideLfo lfo;
    LinearSmoother volume, pan, filter, filterBlend, steep, cutoffOctave, resonance;
    LinearSmoother lowWeight, bandWeight, highWeight;
    int filterRest = 0, filterRestLimit = 4800;   // samples spent at depth 0 (see processFilter)
    double sampleRate = 48000.0;
    std::atomic<float> uiValue { 0.0f };
    std::atomic<double> uiCycles { 0.0 };
};

} // namespace sunwave::tide

#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/Ducker.h"
#include "core/dsp/Svf.h"

#include <array>
#include <cstdint>

namespace sunwave::sea
{

struct SeaSettings
{
    float levelDb = -30.0f;       // level of the crest of a wave
    double balance = 0.3;         // 0 = only waves, 1 = only wind
    bool sync = false;
    double waveSeconds = 8.0;     // free: 4 .. 20 s
    int waveBars = 2;             // synced: the wave breaks on the bar line
    double distance = 0.4;        // 0 .. 1
    double width = 0.7;           // 0 .. 1
    float duckDb = 6.0f;
    float amount = 1.0f;          // SUMMER macro
};

/**
 * SEA: generated waves and wind, no samples. Each wave rises as dull rumble, breaks with an
 * opening low-pass and dissolves into high-passed foam; two sets of waves overlap. The noise is a
 * hash of its position and the variations a hash of the wave number, so the same place of the
 * song always sounds the same. It only adds to the wet signal, and ducks under the source.
 */
class SeaModule final : public Module
{
public:
    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;
    [[nodiscard]] bool hasTail() const noexcept override { return true; }
    [[nodiscard]] double tailSeconds() const noexcept override { return 0.1; }

    void setSettings (const SeaSettings& s) noexcept { apply (s, false); }
    void snapSettings (const SeaSettings& s) noexcept { apply (s, true); }

private:
    static constexpr int interval = 32, numSets = 2;

    void apply (const SeaSettings& s, bool snap) noexcept;
    void updateControls (double cycles, bool snap) noexcept;

    struct Filter { dsp::SvfState body, foam; };
    std::array<std::array<Filter, 2>, numSets> waves {};
    std::array<dsp::SvfCoeffs, numSets> bodyC, foamC;
    std::array<double, numSets> bodyOctave {};   // glided cut-off of each wave
    std::array<float, numSets> bodyGain {}, foamGain {}, bodyStep {}, foamStep {};
    std::array<dsp::SvfState, 2> wind {}, far1 {}, far2 {}, rumble {};
    dsp::SvfCoeffs windC, farC, rumbleC;
    float windGain = 0.0f, windStep = 0.0f;

    SeaSettings settings;
    LinearSmoother level, width, balance;
    dsp::Ducker ducker;
    double freeCycles = 0.0, windTime = 0.0;
    std::int64_t noisePosition = 0;
    int phase = 0;
    bool fresh = true, wasPlaying = false;
    double sampleRate = 48000.0;
};

} // namespace sunwave::sea

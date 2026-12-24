#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/Svf.h"

namespace sunwave
{

/**
 * WIDTH: mid/side width 0..200 %. With Mono Bass on (default, D-022) the side signal
 * is high-passed at 120 Hz (Linkwitz-Riley 24 dB/oct), so the low end is mono.
 * Width 100 % with Mono Bass off is a bit-exact pass-through. Mono layouts are untouched.
 */
class WidthModule final : public Module
{
public:
    static constexpr double crossoverHz = 120.0;
    static constexpr double rampSeconds = 0.020, monoBassFadeSeconds = 0.030;

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;

    void setSettings (float widthPercent, bool monoBass) noexcept;
    void snapSettings (float widthPercent, bool monoBass) noexcept;

private:
    dsp::SvfCoeffs hp;
    dsp::SvfState hp1, hp2;   // two Butterworth stages = LR4
    LinearSmoother width, monoBass;
    bool neutral = true;
};

} // namespace sunwave

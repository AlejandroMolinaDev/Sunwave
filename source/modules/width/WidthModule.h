#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/Svf.h"

namespace sunwave
{

/**
 * WIDTH: mid/side width 0..200 %. With Mono Bass on (default, D-022) the side signal
 * is high-passed at 120 Hz (Linkwitz-Riley 24 dB/oct, HP4) and the mid goes through the matching
 * LR4 allpass (LP4 + HP4), so mid and side keep the same phase above the crossover and the low
 * end is mono. Width 100 % with Mono Bass off is a bit-exact pass-through (decided per sample).
 * Mono layouts are untouched.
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
    dsp::SvfCoeffs hp, lp;
    dsp::SvfState sideHp1, sideHp2;               // side: HP4 (two Butterworth stages)
    dsp::SvfState midHp1, midHp2, midLp1, midLp2; // mid: LP4 + HP4 = LR4 allpass
    LinearSmoother width, monoBass;
    bool neutral = true;
};

} // namespace sunwave

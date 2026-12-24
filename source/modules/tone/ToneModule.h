#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/Svf.h"

#include <array>

namespace sunwave
{

/**
 * TONE: SUNLIGHT tilt around 1 kHz (lows -S dB, highs +S dB, S in -6..+6; the pivot
 * stays at 0 dB) and Air, a 10 kHz high shelf (0..+6 dB). Both at exactly 0 dB
 * (settled) are a bit-exact pass-through, which the global null tests rely on.
 */
class ToneModule final : public Module
{
public:
    static constexpr double pivotHz = 1000.0, tiltQ = 0.5;
    static constexpr double airHz = 10000.0, airQ = 0.7071;
    static constexpr double rampSeconds = 0.020;
    static constexpr int coeffInterval = 16;   // coefficients follow the smoothed gains every 16 samples

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;

    void setGains (float sunlightDb, float airDb) noexcept;
    void snapGains (float sunlightDb, float airDb) noexcept;

private:
    void updateCoeffs (double sunlightDb, double airDb) noexcept;

    struct Channel { dsp::SvfState low, high, air; };
    std::array<Channel, 2> ch {};
    dsp::SvfCoeffs lowC, highC, airC;
    LinearSmoother sunlight, air;
    double sampleRate = 48000.0;
    bool neutral = true;   // filters idle (bit-exact bypass)
    int phase = 0;         // position inside the current coefficient interval
};

} // namespace sunwave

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
    /** De-esser of the Vocal source profile: tames the 5.5 kHz+ band when it jumps out. */
    void setDeEsser (bool on, bool snap) noexcept { snap ? deEss.snapTo (on ? 1.0f : 0.0f) : deEss.setTarget (on ? 1.0f : 0.0f); }
    void snapGains (float sunlightDb, float airDb) noexcept;

private:
    void updateCoeffs (double sunlightDb, double airDb) noexcept;

    struct Channel { dsp::SvfState low, high, air; };
    std::array<Channel, 2> ch {};
    dsp::SvfCoeffs lowC, highC, airC;
    void processDeEsser (const AudioView& io) noexcept;

    LinearSmoother sunlight, air, deEss;
    std::array<dsp::SvfState, 2> sibilance, deEssShelf;   // detector band, and the shelf that turns it down
    dsp::SvfCoeffs sibilanceC, deEssC;
    int deEssPhase = 0;
    double highLevel = 0.0, fullLevel = 0.0, attack = 0.0, release = 0.0;
    double sampleRate = 48000.0;
    bool neutral = true;   // filters idle (bit-exact bypass)
    int phase = 0;         // position inside the current coefficient interval
};

} // namespace sunwave

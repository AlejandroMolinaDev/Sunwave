#pragma once

#include "core/MathUtils.h"
#include "core/Smoothing.h"

#include <algorithm>
#include <cmath>

namespace sunwave::dsp
{

/**
 * Lowers an effect while the source plays and lets it come back in the gaps. The detector is a
 * peak follower on the input (5 ms attack, 120 ms release); the full amount is reached at -12 dBFS
 * and nothing happens below -40 dBFS. The gain is refreshed every 16 samples (absolute positions).
 */
class Ducker
{
public:
    void prepare (double sampleRate) noexcept
    {
        attack = 1.0 - std::exp (-1.0 / (0.005 * sampleRate));
        release = 1.0 - std::exp (-1.0 / (0.120 * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        envelope = 0.0;
        phase = 0;
        gain.snapTo (1.0f);
    }

    void setAmountDb (float db) noexcept { amountDb = db; }

    /** `level`: absolute input value of this sample (loudest channel). */
    float next (float level) noexcept
    {
        envelope += (level > envelope ? attack : release) * (level - envelope);
        if (phase == 0)
        {
            const double db = 20.0 * std::log10 (std::max (envelope, 1.0e-6));
            const double x = std::clamp ((db + 40.0) / 28.0, 0.0, 1.0);
            const float target = exactlyEqual (amountDb, 0.0f) ? 1.0f
                               : static_cast<float> (std::pow (10.0, -amountDb * x * x * (3.0 - 2.0 * x) / 20.0));
            if (! exactlyEqual (target, gain.getTarget()))
                gain.rampTo (target, interval);
        }
        phase = (phase + 1) % interval;
        return gain.next();
    }

private:
    static constexpr int interval = 16;
    LinearSmoother gain;
    double envelope = 0.0, attack = 0.0, release = 0.0;
    float amountDb = 0.0f;
    int phase = 0;
};

} // namespace sunwave::dsp

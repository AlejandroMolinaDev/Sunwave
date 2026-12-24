#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"

#include <algorithm>
#include <cmath>

namespace sunwave
{

/**
 * Output safety limiter (D-025): ceiling -0.3 dBFS (sample peak), no lookahead (no
 * latency). Stereo-linked peak envelope with instant attack and 80 ms release; the
 * gain follows a soft knee from -1 dBFS to the ceiling. Because the envelope is never
 * below the current sample, |out| <= ceiling always. Below the knee the gain is exactly
 * 1 and the signal is untouched (bit-exact). On/off crossfades over 30 ms.
 */
class SoftLimiter
{
public:
    static constexpr double kneeDb = -1.0, ceilingDb = -0.3, releaseSeconds = 0.080;
    static constexpr double maxHeldEnvelope = 16.0;   // +24 dBFS

    void prepare (double sampleRate) noexcept
    {
        release = std::exp (-1.0 / (releaseSeconds * sampleRate));
        blend.prepare (sampleRate, 0.030);
        reset();
    }

    void reset() noexcept { env = 0.0; }

    void setEnabled (bool on) noexcept { blend.setTarget (on ? 1.0f : 0.0f); }
    void snapEnabled (bool on) noexcept { blend.snapTo (on ? 1.0f : 0.0f); }

    static double kneeGainFor (double e) noexcept
    {
        constexpr double k0 = 0.89125093813374556;   // -1 dBFS
        constexpr double c = 0.96605087898981337;    // -0.3 dBFS
        if (e <= k0)
            return 1.0;
        const double out = k0 + (c - k0) * std::tanh ((e - k0) / (c - k0));
        return out / e;
    }

    void process (const AudioView& io) noexcept
    {
        if (! blend.isSmoothing() && exactlyEqual (blend.getCurrent(), 0.0f))
        {
            env = 0.0;
            return;
        }

        const int chans = std::min (io.numChannels, 2);
        for (int i = 0; i < io.numSamples; ++i)
        {
            double peak = 0.0;
            for (int c = 0; c < chans; ++c)
                peak = std::max (peak, static_cast<double> (std::abs (io.channel (c)[i])));
            const float b = blend.next();
            if (exactlyEqual (b, 0.0f))
            {
                env = 0.0;   // fully off: no state (decided per sample, partition-independent)
                continue;
            }
            // The current peak always counts in full (the ceiling holds for any input); only
            // the held part is bounded, so a garbage sample releases like a +24 dBFS peak.
            env = std::max (peak, std::min (env * release, maxHeldEnvelope));
            const double g = kneeGainFor (env);
            if (g < 1.0)
            {
                const double gain = 1.0 + static_cast<double> (b) * (g - 1.0);
                for (int c = 0; c < chans; ++c)
                    io.channel (c)[i] = static_cast<float> (io.channel (c)[i] * gain);
            }
        }
    }

    [[nodiscard]] double envelope() const noexcept { return env; }

private:
    LinearSmoother blend;
    double env = 0.0, release = 0.9997;
};

} // namespace sunwave

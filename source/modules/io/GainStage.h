#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"

#include <cmath>

namespace sunwave
{

/** Smoothed gain (INPUT / OUTPUT). Bit-exact pass-through when the gain is exactly 1. */
class GainStage
{
public:
    static constexpr double rampSeconds = 0.020;

    void prepare (double sampleRate) noexcept { smoother.prepare (sampleRate, rampSeconds); }

    static float dbToGain (float db) noexcept
    {
        return exactlyEqual (db, 0.0f) ? 1.0f : std::pow (10.0f, db / 20.0f);
    }

    void setTargetDb (float db) noexcept { smoother.setTarget (dbToGain (db)); }
    void snapToDb (float db) noexcept { smoother.snapTo (dbToGain (db)); }

    void process (const AudioView& io) noexcept
    {
        if (! smoother.isSmoothing())
        {
            const float g = smoother.getCurrent();
            if (exactlyEqual (g, 1.0f))
                return;
            for (int c = 0; c < io.numChannels; ++c)
            {
                float* x = io.channel (c);
                for (int i = 0; i < io.numSamples; ++i)
                    x[i] *= g;
            }
            return;
        }

        // Ramp: the same gain sequence is applied to every channel.
        LinearSmoother local = smoother;
        for (int c = 0; c < io.numChannels; ++c)
        {
            local = smoother;
            float* x = io.channel (c);
            for (int i = 0; i < io.numSamples; ++i)
                x[i] *= local.next();
        }
        smoother = local;
    }

    [[nodiscard]] float currentGain() const noexcept { return smoother.getCurrent(); }

private:
    LinearSmoother smoother;
};

} // namespace sunwave

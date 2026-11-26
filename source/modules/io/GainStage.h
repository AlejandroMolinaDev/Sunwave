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

    /**
     * Values within 0.001 dB of 0 are treated as exactly unity. Host/parameter maths can
     * leave tiny residues (e.g. FMA contraction on arm64 turns the 0 dB default into
     * 3.6e-7 dB), which would break the bit-exact pass-through. 0.001 dB is inaudible
     * and far below the 0.01 dB parameter step.
     */
    static float dbToGain (float db) noexcept
    {
        return std::abs (db) < 1.0e-3f ? 1.0f : std::pow (10.0f, db / 20.0f);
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

#pragma once

#include "core/MathUtils.h"
#include "core/Module.h"
#include "core/Smoothing.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace sunwave
{

/** Smoothed gain (INPUT / OUTPUT). Bit-exact pass-through when the gain is exactly 1. */
class GainStage
{
public:
    static constexpr double rampSeconds = 0.020;

    /** Ramps are generated in stack chunks of this size (no heap scratch needed). */
    static constexpr int rampChunk = 64;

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

    /** Called once per block; the dB -> gain conversion (std::pow) only runs when the value changed. */
    void setTargetDb (float db) noexcept
    {
        if (exactlyEqual (db, lastTargetDb))
            return;
        lastTargetDb = db;
        smoother.setTarget (dbToGain (db));
    }

    void snapToDb (float db) noexcept
    {
        lastTargetDb = db;
        smoother.snapTo (dbToGain (db));
    }

    void process (const AudioView& io) noexcept
    {
        if (io.numChannels <= 0)
            return;   // nothing to scale: the smoother does not advance (as before)

        int start = 0;
        const int n = io.numSamples;

        // Ramp: one smoother pass generates the gain sequence shared by every channel
        // (the same values, in the same order, as calling next() per sample), then each
        // channel is multiplied by it in a vectorisable loop.
        while (start < n && smoother.isSmoothing())
        {
            const int len = std::min (rampChunk, n - start);
            float g[rampChunk];
            for (int i = 0; i < len; ++i)
                g[i] = smoother.next();
            for (int c = 0; c < io.numChannels; ++c)
            {
                float* x = io.channel (c) + start;
                for (int i = 0; i < len; ++i)
                    x[i] *= g[i];
            }
            start += len;
        }

        if (start >= n)
            return;

        // Constant gain (also the rest of a block in which the ramp ended: x * g with the
        // settled g is exactly what next() would have produced). The unity shortcut is only
        // taken for whole blocks: inside a block where a ramp to 1.0 just ended, x * 1.0f is
        // still applied, because under DAZ/FTZ that multiply flushes denormals and skipping it
        // would change those output bits.
        const float g = smoother.getCurrent();
        if (start == 0 && exactlyEqual (g, 1.0f))
            return;
        for (int c = 0; c < io.numChannels; ++c)
        {
            float* x = io.channel (c) + start;
            for (int i = 0; i < n - start; ++i)
                x[i] *= g;
        }
    }

    [[nodiscard]] float currentGain() const noexcept { return smoother.getCurrent(); }

private:
    LinearSmoother smoother;
    float lastTargetDb = std::numeric_limits<float>::quiet_NaN();   // never equal: first call converts
};

} // namespace sunwave

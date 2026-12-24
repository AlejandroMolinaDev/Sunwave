#pragma once

#include <algorithm>
#include <cmath>

#include "core/MathUtils.h"

namespace sunwave
{

/**
 * Linear per-sample parameter smoother.
 *
 * Deterministic and block-size independent: the value after N samples only
 * depends on N, never on how the N samples were split into blocks. When the
 * ramp ends the value is set to the target exactly (bit-exact settle), which
 * the null tests rely on.
 */
class LinearSmoother
{
public:
    void prepare (double sampleRate, double rampSeconds) noexcept
    {
        rampLength = std::max (1, static_cast<int> (std::lround (sampleRate * rampSeconds)));
        snapTo (target);
    }

    void snapTo (float value) noexcept
    {
        current = target = value;
        step = 0.0f;
        remaining = 0;
    }

    void setTarget (float value) noexcept
    {
        if (exactlyEqual (value, target))
            return;

        target = value;
        remaining = rampLength;
        step = (target - current) / static_cast<float> (rampLength);
    }

    /** Ramps to `value` in exactly `n` samples (modulation refreshed every n samples). */
    void rampTo (float value, int n) noexcept
    {
        target = value;
        remaining = std::max (1, n);
        step = (target - current) / static_cast<float> (remaining);
    }

    float next() noexcept
    {
        if (remaining > 0)
        {
            if (--remaining == 0)
                current = target;
            else
                current += step;
        }
        return current;
    }

    /** Advances n samples at once (used when a stage can skip per-sample work). */
    void skip (int n) noexcept
    {
        if (remaining <= 0)
            return;

        if (n >= remaining)
        {
            current = target;
            remaining = 0;
        }
        else
        {
            for (int i = 0; i < n; ++i)
                current += step;
            remaining -= n;
        }
    }

    [[nodiscard]] bool isSmoothing() const noexcept { return remaining > 0; }
    [[nodiscard]] float getCurrent() const noexcept { return current; }
    [[nodiscard]] float getTarget() const noexcept { return target; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int remaining = 0;
    int rampLength = 1;
};

} // namespace sunwave

#pragma once

#include <cmath>
#include <limits>

namespace sunwave
{

/** Replaces NaN/Inf with 0 and flushes denormals to 0. Returns true if anything was fixed. */
inline bool sanitize (float* data, int numSamples) noexcept
{
    bool fixed = false;
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = data[i];
        if (! std::isfinite (x))
        {
            data[i] = 0.0f;
            fixed = true;
        }
        else if (std::abs (x) > 0.0f && std::abs (x) < std::numeric_limits<float>::min())
        {
            data[i] = 0.0f;
        }
    }
    return fixed;
}

} // namespace sunwave

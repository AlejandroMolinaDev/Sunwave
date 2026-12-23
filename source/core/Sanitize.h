#pragma once

#include "core/MathUtils.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <limits>

namespace sunwave
{

/**
 * Keeps x when it is a finite normal number or +-0; returns +0 for NaN, +-Inf and
 * denormals. Written as a single select (no branches) so loops over it vectorise.
 *
 * Note on denormals: with the audio thread's ScopedNoDenormals (DAZ/FTZ) active,
 * comparisons see a denormal as 0, so a denormal coming from the host is kept as-is.
 * That is harmless: every arithmetic operation of ours flushes it anyway.
 */
[[nodiscard]] inline float sanitizeSample (float x) noexcept
{
    const float a = std::abs (x);
    const bool keep = (a <= std::numeric_limits<float>::max())
                      && (a >= std::numeric_limits<float>::min() || exactlyEqual (a, 0.0f));
    return keep ? x : 0.0f;
}

/** Replaces NaN/Inf (and, outside DAZ, denormals) with 0, in place. Branch-free, vectorisable. */
inline void sanitize (float* data, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
        data[i] = sanitizeSample (data[i]);
}

/** sanitize() followed by the peak magnitude of the cleaned block (SIMD min/max scan). */
[[nodiscard]] inline float sanitizeAndPeak (float* data, int numSamples) noexcept
{
    if (numSamples <= 0)
        return 0.0f;
    sanitize (data, numSamples);
    const auto range = juce::FloatVectorOperations::findMinAndMax (data, numSamples);
    return juce::jmax (-range.getStart(), range.getEnd());
}

} // namespace sunwave

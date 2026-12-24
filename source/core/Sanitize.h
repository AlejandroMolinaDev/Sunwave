#pragma once

#include "core/MathUtils.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace sunwave
{

/**
 * Keeps x when it is a finite normal number or +-0; returns +0 for NaN, +-Inf and
 * denormals. Written as a single select (no branches) so loops over it vectorise.
 *
 * Note on denormals: with the audio thread's ScopedNoDenormals (DAZ/FTZ) active, whether a
 * host denormal survives depends on how the CPU compares denormals (x86 DAZ sees them as 0, so
 * they are kept; Apple arm64 FZ compares them as-is, so they are zeroed). That is exactly how
 * the original branchy loop behaved too (tests/unit/test_equivalence.cpp checks it). Either
 * way our arithmetic flushes denormals, so they cannot slow our DSP down.
 */
/** Largest magnitude let through (+60 dBFS). Anything louder is garbage, not audio: a single
 *  sample of e.g. 3e38 would overflow the oversampling filters and latch NaN into filter states. */
inline constexpr float sanitizeLimit = 1000.0f;

[[nodiscard]] inline float sanitizeSample (float x) noexcept
{
    const float a = std::abs (x);
    const bool keep = (a <= std::numeric_limits<float>::max())
                      && (a >= std::numeric_limits<float>::min() || exactlyEqual (a, 0.0f));
    return keep ? std::clamp (x, -sanitizeLimit, sanitizeLimit) : 0.0f;
}

/** Replaces NaN/Inf (and, outside DAZ, denormals) with 0 and clamps to +-sanitizeLimit, in place.
 *  Branch-free, vectorisable. Audio within +-1000 is untouched bit for bit. */
inline void sanitize (float* data, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
        data[i] = sanitizeSample (data[i]);
}

/**
 * sanitize() and the peak magnitude of the block in a single pass. The peak is taken from the
 * input as received (like AudioBuffer::getMagnitude before cleaning): +-Inf report Inf, so the
 * meters still show a clip, and NaN counts as 0. It is computed on the bit patterns: for
 * non-NaN floats |x| orders like its 31-bit pattern, and an integer max reduction vectorises.
 */
[[nodiscard]] inline float sanitizeAndPeak (float* data, int numSamples) noexcept
{
    // Signed 32-bit: every |x| pattern (<= 0x7fffffff) is a non-negative int32, and a signed
    // max reduction vectorises on plain SSE2 (an unsigned one needs SSE4.1).
    constexpr std::int32_t absMask = 0x7fffffff, infBits = 0x7f800000;
    std::int32_t peakBits = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = data[i];
        const std::int32_t a = std::bit_cast<std::int32_t> (x) & absMask;
        const std::int32_t m = a > infBits ? 0 : a;   // NaN -> 0
        peakBits = m > peakBits ? m : peakBits;
        data[i] = sanitizeSample (x);
    }
    return std::bit_cast<float> (peakBits);
}

} // namespace sunwave

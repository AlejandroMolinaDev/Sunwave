#pragma once

#include <cmath>
#include <cstdint>

namespace sunwave::dsp
{

/** Stateless deterministic randomness in [-1, 1): same seed and index, same value (SplitMix64). */
inline double hashBipolar (std::uint64_t seed, std::int64_t index) noexcept
{
    std::uint64_t z = seed * 0x9e3779b97f4a7c15ull + static_cast<std::uint64_t> (index) * 0xd1b54a32d192ed03ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    z ^= z >> 31;
    return static_cast<double> (z >> 11) * (2.0 / 9007199254740992.0) - 1.0;
}

/** Smooth random curve through hashBipolar() at integer positions (continuous slope, no steps). */
inline double smoothNoise (std::uint64_t seed, double position) noexcept
{
    const double cycle = std::floor (position);
    const double t = position - cycle;
    const auto index = static_cast<std::int64_t> (cycle);
    const double a = hashBipolar (seed, index), b = hashBipolar (seed, index + 1);
    return a + (b - a) * t * t * (3.0 - 2.0 * t);
}

} // namespace sunwave::dsp

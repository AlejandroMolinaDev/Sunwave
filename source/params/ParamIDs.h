#pragma once

namespace sunwave::params
{

/**
 * Stable, versioned host parameter IDs. NEVER rename or reuse an ID: hosts
 * (and FL Studio projects) store automation by ID. New parameters get the
 * version of the release that introduced them. See docs/PARAMETERS.md.
 */
inline constexpr int versionPhase1 = 1;

namespace id
{
    inline constexpr const char* inputGain  = "input_gain";
    inline constexpr const char* outputGain = "output_gain";
    inline constexpr const char* mix        = "mix";
} // namespace id

namespace range
{
    inline constexpr float gainMinDb = -24.0f;
    inline constexpr float gainMaxDb = 24.0f;
} // namespace range

} // namespace sunwave::params

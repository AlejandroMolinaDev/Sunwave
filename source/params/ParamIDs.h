#pragma once

namespace sunwave::params
{

/**
 * Stable, versioned host parameter IDs. NEVER rename or reuse an ID: hosts
 * (and FL Studio projects) store automation by ID. New parameters get the
 * version of the release that introduced them. See docs/PARAMETERS.md.
 */
inline constexpr int versionPhase1 = 1;
inline constexpr int versionPhase2 = 2;

namespace id
{
    inline constexpr const char* inputGain  = "input_gain";
    inline constexpr const char* outputGain = "output_gain";
    inline constexpr const char* mix        = "mix";

    // Phase 2: WAVE
    inline constexpr const char* waveOn       = "wave_on";
    inline constexpr const char* waveCurve    = "wave_curve";
    inline constexpr const char* waveDrive    = "wave_drive";
    inline constexpr const char* waveSymmetry = "wave_symmetry";
    inline constexpr const char* waveTone     = "wave_tone";
    inline constexpr const char* waveMorph    = "wave_morph";
    inline constexpr const char* waveMix      = "wave_mix";
    inline constexpr const char* waveAutoGain = "wave_autogain";

    // Phase 2: TONE
    inline constexpr const char* toneOn       = "tone_on";
    inline constexpr const char* toneSunlight = "tone_sunlight";
    inline constexpr const char* toneAir      = "tone_air";

    // Phase 2: WIDTH
    inline constexpr const char* widthOn       = "width_on";
    inline constexpr const char* widthAmount   = "width_amount";
    inline constexpr const char* widthMonoBass = "width_monobass";

    // Phase 2: output limiter
    inline constexpr const char* limiterOn = "limiter_on";
} // namespace id

/** WAVE curves, in the order of the wave_curve choice parameter (never reorder). */
enum class WaveCurve { warm = 0, round = 1, fold = 2, glass = 3 };

namespace range
{
    inline constexpr float gainMinDb = -24.0f;
    inline constexpr float gainMaxDb = 24.0f;

    inline constexpr float driveMaxDb = 24.0f;
    inline constexpr float toneMinHz = 1000.0f;
    inline constexpr float toneMaxHz = 20000.0f;   // 20 kHz = filter open (bypassed)
    inline constexpr float sunlightMaxDb = 6.0f;
    inline constexpr float airMaxDb = 6.0f;
    inline constexpr float widthMaxPercent = 200.0f;
} // namespace range

} // namespace sunwave::params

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
inline constexpr int versionPhase3 = 3;
inline constexpr int versionPhase4 = 4;
inline constexpr int versionPhase5 = 5;
inline constexpr int versionPhase6 = 6;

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

    // Phase 3: BREEZE
    inline constexpr const char* breezeOn        = "breeze_on";
    inline constexpr const char* breezeVoices    = "breeze_voices";
    inline constexpr const char* breezeRate      = "breeze_rate";
    inline constexpr const char* breezeDepth     = "breeze_depth";
    inline constexpr const char* breezeSpread    = "breeze_spread";
    inline constexpr const char* breezeMix       = "breeze_mix";
    inline constexpr const char* breezeWow       = "breeze_wow";
    inline constexpr const char* breezeWowRate   = "breeze_wow_rate";
    inline constexpr const char* breezeFlutter   = "breeze_flutter";

    // Phase 3: TIDE
    inline constexpr const char* tideOn          = "tide_on";
    inline constexpr const char* tideDepth       = "tide_depth";
    inline constexpr const char* tideShape       = "tide_shape";
    inline constexpr const char* tideSync        = "tide_sync";
    inline constexpr const char* tideRate        = "tide_rate";
    inline constexpr const char* tideRateHz      = "tide_rate_hz";
    inline constexpr const char* tideSwing       = "tide_swing";
    inline constexpr const char* tideVolume      = "tide_volume_depth";
    inline constexpr const char* tidePan         = "tide_pan_depth";
    inline constexpr const char* tideWave        = "tide_wave_depth";
    inline constexpr const char* tideFilter      = "tide_filter_depth";
    inline constexpr const char* tideFilterType  = "tide_filter_type";
    inline constexpr const char* tideFilterSlope = "tide_filter_slope";
    inline constexpr const char* tideCutoff      = "tide_cutoff";
    inline constexpr const char* tideResonance   = "tide_resonance";

    // Phase 4: ECHO
    inline constexpr const char* echoOn          = "echo_on";
    inline constexpr const char* echoMode        = "echo_mode";
    inline constexpr const char* echoSync        = "echo_sync";
    inline constexpr const char* echoTime        = "echo_time";
    inline constexpr const char* echoTimeMs      = "echo_time_ms";
    inline constexpr const char* echoFeedback    = "echo_feedback";
    inline constexpr const char* echoPingPong    = "echo_pingpong";
    inline constexpr const char* echoTone        = "echo_tone";
    inline constexpr const char* echoDuck        = "echo_duck";
    inline constexpr const char* echoSend        = "echo_send";
    inline constexpr const char* echoMix         = "echo_mix";

    // Phase 4: SHORE
    inline constexpr const char* shoreOn         = "shore_on";
    inline constexpr const char* shoreSpace      = "shore_space";
    inline constexpr const char* shoreDecay      = "shore_decay";
    inline constexpr const char* shoreSize       = "shore_size";
    inline constexpr const char* shorePreDelaySync = "shore_predelay_sync";
    inline constexpr const char* shorePreDelay   = "shore_predelay";
    inline constexpr const char* shoreDamping    = "shore_damping";
    inline constexpr const char* shoreDuck       = "shore_duck";
    inline constexpr const char* shoreMix        = "shore_mix";

    // Phase 5: ISLAND
    inline constexpr const char* islandOn        = "island_on";
    inline constexpr const char* islandModel     = "island_model";
    inline constexpr const char* islandTuning    = "island_tuning";
    inline constexpr const char* islandKey       = "island_key";
    inline constexpr const char* islandScale     = "island_scale";
    inline constexpr const char* islandHold      = "island_hold";
    inline constexpr const char* islandExcite    = "island_excite";
    inline constexpr const char* islandSensitivity = "island_sensitivity";
    inline constexpr const char* islandDecay     = "island_decay";
    inline constexpr const char* islandBrightness = "island_brightness";
    inline constexpr const char* islandOctave    = "island_octave";
    inline constexpr const char* islandSpread    = "island_spread";
    inline constexpr const char* islandMix       = "island_mix";

    // Phase 6: SOURCE, scene and macros
    inline constexpr const char* source          = "source";
    inline constexpr const char* scene           = "scene";
    inline constexpr const char* summer          = "summer";
    inline constexpr const char* sunset          = "sunset";

    // Phase 6: SEA
    inline constexpr const char* seaOn           = "sea_on";
    inline constexpr const char* seaLevel        = "sea_level";
    inline constexpr const char* seaBalance      = "sea_balance";
    inline constexpr const char* seaSync         = "sea_sync";
    inline constexpr const char* seaTime         = "sea_time";
    inline constexpr const char* seaBars         = "sea_bars";
    inline constexpr const char* seaDistance     = "sea_distance";
    inline constexpr const char* seaWidth        = "sea_width";
    inline constexpr const char* seaDuck         = "sea_duck";
} // namespace id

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

    inline constexpr float wowMaxCents = 25.0f;
    inline constexpr float tideWaveMaxDb = 12.0f;   // Drive swing at 100 % Wave depth
} // namespace range

} // namespace sunwave::params

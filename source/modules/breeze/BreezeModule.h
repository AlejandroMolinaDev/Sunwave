#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/DelayGlide.h"
#include "core/dsp/SincDelay.h"

#include <array>

namespace sunwave::breeze
{

struct BreezeSettings
{
    int voices = 3;            // 2 .. 4
    float rateHz = 0.5f;
    float depth = 0.35f;       // 0 .. 1
    float spread = 0.5f;       // 0 .. 1: stereo width, detune and rate differences between voices
    float mix = 0.5f;          // 0 .. 1, ensemble against the direct signal (constant power)
    float wowCents = 0.0f;     // Sway: 0 .. 25
    float wowRateHz = 0.6f;
    float flutter = 0.0f;      // 0 .. 1 (up to ~4 cents)
};

/**
 * BREEZE: ensemble of 2-4 modulated voices (5-25 ms) plus Sway, a tape-like vibrato of the whole
 * signal (direct and voices). With Mix, Wow and Flutter at 0 it is a bit-exact pass-through.
 *
 * The LFOs run freely (Hz) and are anchored to the song position when playback starts, so every
 * render from the same point is identical; loops do not disturb them (a chorus that jumped at
 * each loop would click). The slow random drift is a hash of its cycle number, not a stateful RNG.
 */
class BreezeModule final : public Module
{
public:
    static constexpr int maxVoices = 4;
    static constexpr double lineSeconds = 0.065;   // 25 ms voices + 2 x 11.6 ms of wow + margin

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;

    /** The voices keep sounding for the length of the delay line after the input stops. */
    [[nodiscard]] double tailSeconds() const noexcept override { return lineSeconds; }
    [[nodiscard]] int warmUpSamples() const noexcept override { return quietLimit; }

    void setSettings (const BreezeSettings& s) noexcept { apply (s, false); }
    void snapSettings (const BreezeSettings& s) noexcept { apply (s, true); }

private:
    struct Voice
    {
        double phase = 0.0;    // cycles, 0 .. 1
        LinearSmoother gain, pan;
        std::array<float, 2> level {}, levelStep {};   // gain into each side
    };

    void apply (const BreezeSettings& s, bool snap) noexcept;
    void anchor (double seconds) noexcept;
    void updateControls (int steps, bool jump) noexcept;

    dsp::SincTable sinc;
    std::array<dsp::SincDelay, 2> line;
    std::array<Voice, maxVoices> voice;
    LinearSmoother rate, spread, mix, wowRate, swayBlend;
    dsp::DelayGlide amplitudeMs, wowMs, flutterMs;
    float lawMix = 0.0f, dryGain = 1.0f, wetGain = 0.0f;   // constant-power law for `lawMix`
    double drift = 0.0, wowPhase = 0.0, flutterPhase = 0.0;

    // Read positions are bridged when the LFOs are re-anchored while something is sounding.
    std::array<double, maxVoices + 1> delay {}, delayStep {}, bridge {};
    static constexpr int interval = 16;   // samples between LFO updates
    int controlLeft = 0;
    int bridgeLeft = 0, bridgeLength = 1;
    int quietSamples = 0, quietLimit = 1;

    double sampleRate = 48000.0;
    bool needsAnchor = true, wasPlaying = false;
};

} // namespace sunwave::breeze

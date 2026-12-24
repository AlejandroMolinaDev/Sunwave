#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/DelayGlide.h"
#include "core/dsp/Ducker.h"
#include "core/dsp/SincDelay.h"
#include "core/dsp/Svf.h"

#include <array>
#include <atomic>
#include <vector>

namespace sunwave::echo
{

/** Length of a synced echo: `beats` quarter notes, or bars. */
struct Division
{
    const char* name;
    double beats;
    double bars;
};

/** Order of the echo_time choice parameter (never reorder). */
inline constexpr Division divisions[] {
    { "1/16T", 1.0 / 6.0, 0.0 }, { "1/16", 0.25, 0.0 },      { "1/16D", 0.375, 0.0 }, { "1/8T", 1.0 / 3.0, 0.0 },
    { "1/8", 0.5, 0.0 },         { "1/8D", 0.75, 0.0 },      { "1/4T", 2.0 / 3.0, 0.0 }, { "1/4", 1.0, 0.0 },
    { "1/4D", 1.5, 0.0 },        { "1/2T", 4.0 / 3.0, 0.0 }, { "1/2", 2.0, 0.0 },     { "1/2D", 3.0, 0.0 },
    { "1 bar", 0.0, 1.0 },
};
inline constexpr int numDivisions = static_cast<int> (sizeof (divisions) / sizeof (divisions[0]));

enum class Mode { clean = 0, tape, dub };

/**
 * The character of the loop. A mode is only a set of these amounts, so changing mode (or moving
 * from Clean to Tape with SUNSET) glides from one sound to the other without crossfading echoes.
 */
struct Character
{
    double lowPassHz = 20000.0;   // ceiling for Tone, applied on every repeat
    double highPassHz = 20.0;
    double saturation = 0.0;      // 0 .. 1
    double wowMs = 0.0;           // delay modulation
    double spring = 0.0;          // 0 .. 1, short dispersive all-pass
};

Character characterFor (Mode mode) noexcept;
Character blend (const Character& a, const Character& b, double t) noexcept;

struct EchoSettings
{
    bool sync = true;
    int division = 5;
    double timeMs = 350.0;
    Character character;
    float feedback = 0.35f;     // 0 .. 0.95
    bool pingPong = false;
    double toneHz = 8000.0;
    float duckDb = 0.0f;
    float sendToShore = 1.0f;   // 0 .. 1
    float mix = 0.3f;           // level of the repeats; the direct signal is never touched
};

/** What SHORE must leave out of its input: the part of the echoes that is not sent to it. */
struct EchoBus
{
    std::array<const float*, 2> withheld { nullptr, nullptr };   // nullptr: nothing to leave out
};

/**
 * ECHO: tempo-synced or free delay with three characters, ping-pong, ducking and a send amount to
 * SHORE. Additive (output = input + repeats), so repeats ring out after it is switched off.
 */
class EchoModule final : public Module
{
public:
    static constexpr double maxSeconds = 6.0;   // longer synced times are halved until they fit

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;
    [[nodiscard]] bool hasTail() const noexcept override { return true; }
    [[nodiscard]] double tailSeconds() const noexcept override { return tail.load (std::memory_order_relaxed); }

    void setSettings (const EchoSettings& s) noexcept { apply (s, false); }
    void snapSettings (const EchoSettings& s) noexcept { apply (s, true); }

    /** Call before the chain runs; valid after process() until the next block. */
    void clearBus() noexcept { bus.withheld = { nullptr, nullptr }; }
    [[nodiscard]] const EchoBus& getBus() const noexcept { return bus; }

private:
    static constexpr int interval = 16;   // samples between coefficient updates (absolute positions)
    static constexpr int springStages = 5;

    struct Channel
    {
        dsp::SincDelay line;
        dsp::SvfState lowPass, highPass;
        std::array<std::vector<float>, springStages> spring;
        std::array<int, springStages> springPos {};
    };

    void apply (const EchoSettings& s, bool snap) noexcept;
    double targetDelay (const TransportState& t) const noexcept;
    void updateTail (double seconds) noexcept;
    float runSpring (Channel& c, float x) noexcept;

    dsp::SincTable sinc;
    std::array<Channel, 2> ch;
    dsp::Ducker ducker;
    EchoSettings settings;
    LinearSmoother feedback, pingPong, mix, withhold, saturation, spring, lowOctave, highOctave;
    dsp::DelayGlide wowMs, wowMotion, glide;
    dsp::SvfCoeffs lowC, highC;

    // Read position: Clean crossfades to a new time, characters with wow glide like a tape motor.
    double delay = 0.0, nextDelay = 0.0;
    int fadeLeft = 0, fadeLength = 1;
    bool gliding = false, fresh = true, wasPlaying = false;
    double wowPhase = 0.0, filterDelay = 0.0;
    int phase = 0;

    std::array<std::vector<float>, 2> withheldData;
    EchoBus bus;
    std::atomic<double> tail { 0.0 };
    double sampleRate = 48000.0;
    int maxDelay = 0;
};

} // namespace sunwave::echo

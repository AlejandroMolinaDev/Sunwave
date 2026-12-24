#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/DelayGlide.h"
#include "core/dsp/Ducker.h"
#include "core/dsp/SincDelay.h"
#include "core/dsp/Svf.h"
#include "modules/echo/EchoModule.h"

#include <array>
#include <atomic>
#include <vector>

namespace sunwave::shore
{

enum class Space { openAir = 0, cabana, cove, plate };
inline constexpr int numSpaces = 4;

/** Order of the shore_predelay_sync choice parameter (never reorder); 0 beats = use milliseconds. */
struct PreDelay
{
    const char* name;
    double beats;
};
inline constexpr PreDelay preDelays[] { { "Free", 0.0 }, { "1/64", 1.0 / 16.0 }, { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 },
                                        { "1/16", 0.25 }, { "1/8", 0.5 } };
inline constexpr int numPreDelays = static_cast<int> (sizeof (preDelays) / sizeof (preDelays[0]));

struct ShoreSettings
{
    Space space = Space::openAir;
    double decaySeconds = 2.0;    // RT60 below the damping band
    double size = 0.5;            // 0 .. 1
    int preDelaySync = 0;
    double preDelayMs = 20.0;
    double damping = 0.5;         // 0 .. 1: 0 = highs last as long as the rest
    float duckDb = 0.0f;
    float mix = 0.25f;            // level of the reverb; the direct signal is never touched
};

/**
 * SHORE: eight-line feedback delay network with input diffusion, early reflections, slow
 * modulation and a two-band decay. The four spaces are sets of constants (size, tone, early
 * level, damping), changed behind a short fade of the reverb. Additive: output = input + reverb.
 */
class ShoreModule final : public Module
{
public:
    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;
    [[nodiscard]] bool hasTail() const noexcept override { return true; }
    [[nodiscard]] double tailSeconds() const noexcept override { return tail.load (std::memory_order_relaxed); }

    void setSettings (const ShoreSettings& s) noexcept { apply (s, false); }
    void snapSettings (const ShoreSettings& s) noexcept { apply (s, true); }

    /** ECHO's bus: the withheld part of the repeats stays out of the reverb. */
    void setEchoBus (const echo::EchoBus* b) noexcept { echoBus = b; }

private:
    static constexpr int numLines = 8, numDiffusers = 4, numTaps = 7;
    static constexpr int interval = 32;   // samples between control updates (absolute positions)

    /** Circular buffer with a 4-point read (the loop filter hides its small treble loss). */
    struct Line
    {
        std::vector<float> data;
        int mask = 0, write = 0, written = 0;

        void prepare (int maxDelay);
        void clear() noexcept { written = 0; }   // constant time: older samples read as silence
        void push (float x) noexcept
        {
            data[static_cast<size_t> (write = (write + 1) & mask)] = x;
            written = written < mask ? written + 1 : mask;
        }
        [[nodiscard]] float at (int delay) const noexcept
        {
            return delay < written ? data[static_cast<size_t> ((write - delay) & mask)] : 0.0f;
        }
        [[nodiscard]] float read (double delay) const noexcept;
    };

    void apply (const ShoreSettings& s, bool snap) noexcept;
    void updateControls (bool snap) noexcept;
    void clearNetwork() noexcept;

    std::array<Line, numLines> line;
    std::array<std::array<Line, numDiffusers>, 2> diffuser;
    std::array<int, numDiffusers> diffuserDelay {};
    std::array<Line, 2> early;
    dsp::SincTable sinc;
    std::array<dsp::SincDelay, 2> preDelay;
    dsp::DelayGlide preDelayGlide, sizeGlide;
    std::array<dsp::SvfState, 2> inputHigh, inputLow;
    dsp::SvfCoeffs inputHighC, inputLowC;

    ShoreSettings settings;
    Space current = Space::openAir;       // sounding now (follows settings.space behind a fade)
    LinearSmoother mix, spaceFade;
    dsp::Ducker ducker;

    std::array<double, numLines> length {}, lengthStep {}, lfo {};
    std::array<float, numLines> lowGain {}, highGain {}, lowStep {}, highStep {}, split {};
    double decay = 2.0, damping = 0.5;    // glided once per interval
    float splitCoeff = 0.5f, outputGain = 1.0f, outputStep = 0.0f, earlyGain = 0.0f, diffusion = 0.6f;
    std::array<int, numTaps> tapDelay {};
    int phase = 0;
    bool fresh = true;

    const echo::EchoBus* echoBus = nullptr;
    std::atomic<double> tail { 0.0 };
    double sampleRate = 48000.0;
};

} // namespace sunwave::shore

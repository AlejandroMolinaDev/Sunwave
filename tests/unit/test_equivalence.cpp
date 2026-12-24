// Bit-exact equivalence tests for the real-time DSP primitives.
//
// Each primitive is compared against a deliberately naive scalar reference
// written here, so that optimised implementations (block copies, precomputed
// ramps, vectorised loops) can be proven to change nothing, down to the bit.
#include "core/DryDelay.h"
#include "core/ModuleSlot.h"
#include "core/Sanitize.h"
#include "core/Smoothing.h"
#include "midi/MidiState.h"
#include "modules/io/DryWetMixer.h"
#include "modules/io/GainStage.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <vector>

using namespace sunwave;

namespace
{

using Rng = std::mt19937;
using Stereo = std::array<std::vector<float>, 2>;

int randomInt (Rng& rng, int lo, int hi)
{
    return std::uniform_int_distribution<int> (lo, hi) (rng);
}

std::vector<float> noise (Rng& rng, int n)
{
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
    std::vector<float> v (static_cast<size_t> (n));
    for (auto& x : v)
        x = dist (rng);
    return v;
}

Stereo stereoNoise (Rng& rng, int n)
{
    auto left = noise (rng, n);
    auto right = noise (rng, n);
    return { std::move (left), std::move (right) };
}

/** Index of the first sample whose bit pattern differs, or -1 if all are identical. */
int firstMismatch (const float* a, const float* b, int n)
{
    if (n == 0 || std::memcmp (a, b, sizeof (float) * static_cast<size_t> (n)) == 0)
        return -1;
    for (int i = 0; i < n; ++i)
        if (std::bit_cast<std::uint32_t> (a[i]) != std::bit_cast<std::uint32_t> (b[i]))
            return i;
    return -1;
}

//==============================================================================
/** Reference integer delay line: out[t] = in[t - delay], zeros before the start. */
struct ReferenceDelay
{
    int delay = 0;
    std::vector<float> history;

    void reset() { history.clear(); }

    float push (float x)
    {
        history.push_back (x);
        const int t = static_cast<int> (history.size()) - 1;
        return t >= delay ? history[static_cast<size_t> (t - delay)] : 0.0f;
    }
};

/** Reference sanitiser, defined on the bit pattern (independent of the FPU mode). */
float referenceSanitize (float x)
{
    const auto bits = std::bit_cast<std::uint32_t> (x);
    const auto exponent = bits & 0x7f800000u;
    const auto mantissa = bits & 0x007fffffu;
    if (exponent == 0x7f800000u)          // Inf or NaN
        return 0.0f;
    if (exponent == 0u && mantissa != 0u) // denormal
        return 0.0f;
    return std::clamp (x, -sunwave::sanitizeLimit, sunwave::sanitizeLimit);   // garbage-level values (phase 2)
}

std::vector<float> specialValues()
{
    using L = std::numeric_limits<float>;
    const float largestDenormal = std::bit_cast<float> (0x007fffffu);
    return { 0.0f, -0.0f,
             L::quiet_NaN(), -L::quiet_NaN(), L::signaling_NaN(),
             std::bit_cast<float> (0x7fffffffu), std::bit_cast<float> (0xff800001u),
             L::infinity(), -L::infinity(),
             L::denorm_min(), -L::denorm_min(), largestDenormal, -largestDenormal,
             L::min(), -L::min(), L::max(), -L::max(),
             1.0f, -1.0f, 1.0e-30f, -0.5f };
}

float referenceDbToGain (float db)
{
    return std::abs (db) < 1.0e-3f ? 1.0f : std::pow (10.0f, db / 20.0f);
}

//==============================================================================
/** Stateless module: out = in * -0.5. Counts calls. */
class ScaleModule final : public Module
{
public:
    void prepare (const ProcessSpec&) override {}
    void reset() noexcept override {}
    void process (const AudioView& io, const ProcessContext&) noexcept override
    {
        ++calls;
        for (int c = 0; c < io.numChannels; ++c)
            for (int i = 0; i < io.numSamples; ++i)
                io.channel (c)[i] *= -0.5f;
    }

    int calls = 0;
};

/** Pure delay of N samples with polarity inversion, reporting N samples of latency. */
class DelayInvertModule final : public Module
{
public:
    explicit DelayInvertModule (int latencyToUse) : n (latencyToUse) {}

    void prepare (const ProcessSpec&) override { reset(); }
    void reset() noexcept override
    {
        for (auto& line : lines)
        {
            line.delay = n;
            line.reset();
        }
    }
    void process (const AudioView& io, const ProcessContext&) noexcept override
    {
        ++calls;
        for (int c = 0; c < io.numChannels; ++c)
            for (int i = 0; i < io.numSamples; ++i)
                io.channel (c)[i] = -lines[static_cast<size_t> (c)].push (io.channel (c)[i]);
    }
    int latencySamples() const noexcept override { return n; }

    int calls = 0;

private:
    int n;
    std::array<ReferenceDelay, 2> lines; // test-only: allocates, fine here
};

/**
 * Scalar model of ModuleSlot for non-tail modules that are either "* -0.5"
 * (latency 0) or "delay by N and invert" (latency N). Fade gain = integer position / length
 * (D-026, block-partition independent; it replaced start + step * (i + 1) in phase 2).
 */
struct ReferenceSlot
{
    ReferenceSlot (double sampleRate, int latencyToUse, int channelsToUse)
        : latency (latencyToUse), channels (channelsToUse),
          length (static_cast<int> (std::round (0.030 * sampleRate)))
    {
        for (int c = 0; c < 2; ++c)
            dry[static_cast<size_t> (c)].delay = moduleLine[static_cast<size_t> (c)].delay = latency;
    }

    using State = ModuleSlot::State;

    void reset()
    {
        state = enabled ? State::on : State::off;
        fadePos = enabled ? length : 0;
        for (auto& d : dry)
            d.reset();
        for (auto& m : moduleLine)
            m.reset();
    }

    void process (Stereo& io, int pos, int n)
    {
        if (enabled)
        {
            if (state == State::off)
            {
                for (auto& m : moduleLine)
                    m.reset();
                fadePos = 0;
                state = State::fadingIn;
            }
            else if (state == State::fadingOut)
                state = State::fadingIn;
        }
        else if (state == State::on || state == State::fadingIn)
            state = State::fadingOut;

        const bool moduleRuns = state != State::off;
        const bool fading = state == State::fadingIn || state == State::fadingOut;
        const int direction = state == State::fadingIn ? 1 : -1;
        const int startPos = fadePos;
        auto posAt = [&] (int i) { return std::clamp (startPos + direction * (i + 1), 0, length); };
        auto gainAt = [&] (int i) { return static_cast<float> (posAt (i)) / static_cast<float> (length); };

        if (moduleRuns)
            ++moduleCalls;

        for (int c = 0; c < channels; ++c)
        {
            for (int i = 0; i < n; ++i)
            {
                float& x = io[static_cast<size_t> (c)][static_cast<size_t> (pos + i)];
                const float delayedDry = dry[static_cast<size_t> (c)].push (x);
                if (! moduleRuns)
                {
                    x = delayedDry;
                    continue;
                }
                const float wet = latency > 0 ? -moduleLine[static_cast<size_t> (c)].push (x) : x * -0.5f;
                if (! fading)
                {
                    x = wet;
                    continue;
                }
                const float g = gainAt (i);
                x = wet * g + delayedDry * (1.0f - g);
            }
        }

        if (fading)
        {
            fadePos = posAt (n - 1);
            if (state == State::fadingIn && fadePos == length)
                state = State::on;
            else if (state == State::fadingOut && fadePos == 0)
                state = State::off;
        }
    }

    int latency, channels;
    int length;
    int fadePos = 0;
    bool enabled = false;
    State state = State::off;
    int moduleCalls = 0;
    std::array<ReferenceDelay, 2> dry, moduleLine;
};

} // namespace

//==============================================================================
TEST_CASE ("DryDelay matches a reference delay line", "[equivalence][drydelay]")
{
    constexpr int total = 8000;

    for (int delay : { 0, 1, 2, 3, 7, 37, 64, 127, 128, 300, 511, 512 })
    {
        for (int maxDelay : { delay, std::max (delay, 512), 8192 })
        {
            for (bool inPlace : { false, true })
            {
                CAPTURE (delay, maxDelay, inPlace);
                Rng rng (static_cast<Rng::result_type> (1000 + delay * 17 + maxDelay + (inPlace ? 1 : 0)));

                DryDelay d;
                d.prepare (2, maxDelay);
                d.setDelay (delay);
                REQUIRE (d.getDelay() == delay);

                const auto input = stereoNoise (rng, total);

                // Channels are driven independently, each with its own block sizes.
                for (int c = 0; c < 2; ++c)
                {
                    CAPTURE (c);
                    ReferenceDelay ref { delay, {} };
                    const auto& in = input[static_cast<size_t> (c)];
                    std::vector<float> out (total, 123.0f), expected (total, 0.0f);
                    for (int i = 0; i < total; ++i)
                        expected[static_cast<size_t> (i)] = ref.push (in[static_cast<size_t> (i)]);

                    for (int pos = 0; pos < total;)
                    {
                        // Alternate between blocks around/below the delay and large ones.
                        const int limit = randomInt (rng, 0, 1) == 0 ? std::max (1, delay + 2) : 1024;
                        const int n = std::min (randomInt (rng, 1, limit), total - pos);
                        if (inPlace)
                        {
                            std::copy_n (in.data() + pos, n, out.data() + pos);
                            d.process (c, out.data() + pos, out.data() + pos, n);
                        }
                        else
                        {
                            d.process (c, in.data() + pos, out.data() + pos, n);
                        }
                        pos += n;
                    }
                    REQUIRE (firstMismatch (out.data(), expected.data(), total) == -1);
                }
            }
        }
    }
}

TEST_CASE ("DryDelay reset, setDelay and prepare mid-stream restart from silence", "[equivalence][drydelay]")
{
    Rng rng (2024);
    DryDelay d;
    d.prepare (2, 512);
    d.setDelay (37);
    std::array<ReferenceDelay, 2> ref { ReferenceDelay { 37, {} }, ReferenceDelay { 37, {} } };

    int maximum = 512;
    for (int block = 0; block < 600; ++block)
    {
        CAPTURE (block);
        const int action = randomInt (rng, 0, 19);
        if (action == 0)
        {
            d.reset();
            for (auto& r : ref)
                r.reset();
        }
        else if (action <= 2)
        {
            const int choices[] = { 0, 1, 7, 64, 128, 300, 511, 512 };
            const int requested = action == 1 ? choices[randomInt (rng, 0, 7)] : randomInt (rng, -8, 600);
            const int delay = std::clamp (requested, 0, maximum); // setDelay clamps
            d.setDelay (requested);
            REQUIRE (d.getDelay() == delay);
            for (auto& r : ref)
                r = ReferenceDelay { delay, {} };
        }
        else if (action == 3 && block % 3 == 0)
        {
            // Re-prepare keeps the delay (clamped to the new maximum); setDelay follows.
            maximum = randomInt (rng, 0, 1024);
            const int delay = std::min (d.getDelay(), maximum);
            d.prepare (2, maximum);
            REQUIRE (d.getDelay() == delay);
            d.setDelay (delay);
            for (auto& r : ref)
                r = ReferenceDelay { delay, {} };
        }

        const int n = randomInt (rng, 0, 1) == 0 ? randomInt (rng, 1, 48) : randomInt (rng, 1, 1024);
        const bool inPlace = randomInt (rng, 0, 1) == 0;
        for (int c = 0; c < 2; ++c)
        {
            const auto in = noise (rng, n);
            std::vector<float> out = inPlace ? in : std::vector<float> (static_cast<size_t> (n), 123.0f);
            std::vector<float> expected;
            for (float x : in)
                expected.push_back (ref[static_cast<size_t> (c)].push (x));
            d.process (c, inPlace ? out.data() : in.data(), out.data(), n);
            REQUIRE (firstMismatch (out.data(), expected.data(), n) == -1);
        }
    }
}

//==============================================================================
TEST_CASE ("sanitize matches the reference on special values at every position", "[equivalence][sanitize]")
{
    const auto specials = specialValues();
    Rng rng (7);

    for (int length = 0; length <= 67; ++length)
    {
        for (int shift = 0; shift < static_cast<int> (specials.size()); ++shift)
        {
            for (int offset = 0; offset < 4; ++offset) // different pointer alignments
            {
                CAPTURE (length, shift, offset);
                auto data = noise (rng, length + offset + 8);
                for (int i = 0; i < length; ++i)
                    if (i % 3 != 2 || shift % 2 == 0)
                        data[static_cast<size_t> (offset + i)] =
                            specials[static_cast<size_t> (i + shift) % specials.size()];

                auto expected = data; // samples outside [offset, offset + length) must not change
                for (int i = 0; i < length; ++i)
                    expected[static_cast<size_t> (offset + i)] = referenceSanitize (expected[static_cast<size_t> (offset + i)]);

                sanitize (data.data() + offset, length);
                REQUIRE (firstMismatch (data.data(), expected.data(), static_cast<int> (data.size())) == -1);
            }
        }
    }

    // A single special value in an otherwise clean block, at every position.
    for (float special : specials)
    {
        for (int position = 0; position < 67; ++position)
        {
            auto data = noise (rng, 67);
            data[static_cast<size_t> (position)] = special;
            auto expected = data;
            expected[static_cast<size_t> (position)] = referenceSanitize (special);
            sanitize (data.data(), 67);
            CAPTURE (position, std::bit_cast<std::uint32_t> (special));
            REQUIRE (firstMismatch (data.data(), expected.data(), 67) == -1);
        }
    }
}

TEST_CASE ("sanitize matches the reference on large random bit patterns", "[equivalence][sanitize]")
{
    Rng rng (99);
    const auto specials = specialValues();

    for (int round = 0; round < 50; ++round)
    {
        CAPTURE (round);
        const int n = randomInt (rng, 1, 20000);
        std::vector<float> data (static_cast<size_t> (n));
        for (auto& x : data)
        {
            const int kind = randomInt (rng, 0, 9);
            if (kind == 0)
                x = specials[static_cast<size_t> (randomInt (rng, 0, static_cast<int> (specials.size()) - 1))];
            else if (kind <= 3)
                x = std::bit_cast<float> (static_cast<std::uint32_t> (rng())); // any bit pattern
            else
                x = static_cast<float> (randomInt (rng, -100000, 100000)) * 1.0e-5f;
        }
        auto expected = data;
        for (auto& x : expected)
            x = referenceSanitize (x);
        sanitize (data.data(), n);
        REQUIRE (firstMismatch (data.data(), expected.data(), n) == -1);
    }
}

/** The original (pre-optimisation) sanitize loop, float comparisons with branches (+ the phase-2 clamp). */
static void originalSanitize (float* data, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = data[i];
        if (! std::isfinite (x))
            data[i] = 0.0f;
        else if (std::abs (x) > 0.0f && std::abs (x) < std::numeric_limits<float>::min())
            data[i] = 0.0f;
        else
            data[i] = std::clamp (x, -sunwave::sanitizeLimit, sunwave::sanitizeLimit);   // added in phase 2
    }
}

TEST_CASE ("sanitize with denormals disabled matches the original code bit for bit", "[equivalence][sanitize]")
{
    // With FTZ/DAZ active (as in processBlock) whether a denormal survives depends on how the
    // CPU's float comparisons treat denormals (x86 DAZ: seen as 0 -> kept; Apple arm64 FZ:
    // compared as-is -> zeroed). The optimised select must behave like the original branchy
    // loop on every platform, so the reference is that loop, run under the same DAZ state.
    const juce::ScopedNoDenormals noDenormals;
    auto data = specialValues();
    auto expected = data;
    sanitize (data.data(), static_cast<int> (data.size()));
    originalSanitize (expected.data(), static_cast<int> (expected.size()));

    for (size_t i = 0; i < data.size(); ++i)
    {
        CAPTURE (i, std::bit_cast<std::uint32_t> (specialValues()[i]));
        CHECK (std::bit_cast<std::uint32_t> (data[i]) == std::bit_cast<std::uint32_t> (expected[i]));
        // NaN/Inf are always removed and normal values always kept, whatever the platform.
        const auto in = std::bit_cast<std::uint32_t> (specialValues()[i]);
        const bool denormal = (in & 0x7f800000u) == 0u && (in & 0x007fffffu) != 0u;
        if (! denormal)
            CHECK (std::bit_cast<std::uint32_t> (data[i]) == std::bit_cast<std::uint32_t> (referenceSanitize (specialValues()[i])));
    }
}

//==============================================================================
TEST_CASE ("GainStage matches a per-sample LinearSmoother reference", "[equivalence][gain]")
{
    const float dbChoices[] = { 0.0f, 3.6e-7f, -3.6e-7f, -24.0f, 24.0f, -6.0f, 0.5f, -0.01f };

    for (double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        for (int channels : { 1, 2 })
        {
            CAPTURE (sampleRate, channels);
            Rng rng (static_cast<Rng::result_type> (sampleRate) + static_cast<Rng::result_type> (channels));

            GainStage stage;
            stage.prepare (sampleRate);
            stage.snapToDb (0.0f);
            LinearSmoother ref;
            ref.prepare (sampleRate, 0.020);
            ref.snapTo (1.0f);

            int rampBlocks = 0, constantBlocks = 0, unityBlocks = 0;
            for (int block = 0; block < 1500; ++block)
            {
                CAPTURE (block);
                // Frequent changes early on (mid-ramp retargets), rarer later (settled gain).
                if (randomInt (rng, 0, block % 500 < 150 ? 2 : 39) == 0)
                {
                    const float db = randomInt (rng, 0, 2) == 0
                                         ? static_cast<float> (randomInt (rng, -2400, 2400)) * 0.01f
                                         : dbChoices[randomInt (rng, 0, 7)];
                    if (randomInt (rng, 0, 14) == 0)
                    {
                        stage.snapToDb (db);
                        ref.snapTo (referenceDbToGain (db));
                    }
                    else
                    {
                        stage.setTargetDb (db);
                        ref.setTarget (referenceDbToGain (db));
                    }
                }

                const int sizeKind = randomInt (rng, 0, 199);
                const int n = sizeKind == 0 ? 0
                              : sizeKind == 1 ? randomInt (rng, 4096, 9000) // no maximum block in prepare()
                              : sizeKind < 60 ? randomInt (rng, 1, 9)
                                              : randomInt (rng, 1, 700);

                auto data = stereoNoise (rng, n);
                auto expected = data;

                const bool ramp = ref.isSmoothing();
                const float constant = ref.getCurrent();
                if (ramp)
                {
                    ++rampBlocks;
                    for (int i = 0; i < n; ++i)
                    {
                        const float g = ref.next();
                        for (int c = 0; c < channels; ++c)
                            expected[static_cast<size_t> (c)][static_cast<size_t> (i)] *= g;
                    }
                }
                else if (constant != 1.0f)
                {
                    ++constantBlocks;
                    for (int c = 0; c < channels; ++c)
                        for (float& x : expected[static_cast<size_t> (c)])
                            x *= constant;
                }
                else
                {
                    ++unityBlocks;
                }

                float* ptrs[] = { data[0].data(), data[1].data() };
                stage.process ({ ptrs, channels, n });

                // The second buffer must stay untouched when processing mono.
                for (int c = 0; c < 2; ++c)
                    REQUIRE (firstMismatch (data[static_cast<size_t> (c)].data(),
                                            expected[static_cast<size_t> (c)].data(), n) == -1);
                const float got = stage.currentGain(), want = ref.getCurrent();
                REQUIRE (firstMismatch (&got, &want, 1) == -1);
            }
            CHECK (rampBlocks > 50);
            CHECK (constantBlocks > 50);
            CHECK (unityBlocks > 10);
        }
    }
}

TEST_CASE ("GainStage at unity leaves every bit pattern untouched", "[equivalence][gain]")
{
    for (float db : { 0.0f, 3.6e-7f, -3.6e-7f })
    {
        CAPTURE (db);
        GainStage stage;
        stage.prepare (48000.0);
        stage.snapToDb (db);

        auto left = specialValues();
        auto right = specialValues();
        std::reverse (right.begin(), right.end());
        const auto wantLeft = left, wantRight = right;
        float* ptrs[] = { left.data(), right.data() };
        const int n = static_cast<int> (left.size());
        stage.process ({ ptrs, 2, n });

        CHECK (firstMismatch (left.data(), wantLeft.data(), n) == -1);
        CHECK (firstMismatch (right.data(), wantRight.data(), n) == -1);
    }
}

//==============================================================================
TEST_CASE ("DryWetMixer matches a per-sample reference", "[equivalence][mixer]")
{
    constexpr int maxBlock = 512;
    const float mixChoices[] = { 0.0f, 1.0f, 0.5f, 0.3f, 0.999f, 0.001f };

    for (int latency : { 0, 5, 37 })
    {
        for (int channels : { 1, 2 })
        {
            CAPTURE (latency, channels);
            Rng rng (static_cast<Rng::result_type> (500 + latency * 3 + channels));

            DryWetMixer mixer;
            mixer.prepare (48000.0, channels, maxBlock, 64);
            mixer.setLatency (latency);
            REQUIRE (mixer.getLatency() == latency);
            mixer.snapMix (1.0f);

            LinearSmoother ref;
            ref.prepare (48000.0, 0.020);
            ref.snapTo (1.0f);
            std::array<ReferenceDelay, 2> dryRef { ReferenceDelay { latency, {} }, ReferenceDelay { latency, {} } };

            int ramps = 0, full = 0, none = 0, partial = 0;
            for (int block = 0; block < 2000; ++block)
            {
                CAPTURE (block);
                if (randomInt (rng, 0, block % 400 < 100 ? 2 : 29) == 0)
                {
                    const float m = randomInt (rng, 0, 4) == 0
                                        ? static_cast<float> (randomInt (rng, 0, 1000)) * 0.001f
                                        : mixChoices[randomInt (rng, 0, 5)];
                    if (randomInt (rng, 0, 14) == 0)
                    {
                        mixer.snapMix (m);
                        ref.snapTo (m);
                    }
                    else
                    {
                        mixer.setTargetMix (m);
                        ref.setTarget (m);
                    }
                }
                if (randomInt (rng, 0, 299) == 0)
                {
                    mixer.reset();
                    for (auto& d : dryRef)
                        d.reset();
                }

                const int n = randomInt (rng, 0, 3) == 0 ? randomInt (rng, 1, 40) : randomInt (rng, 1, maxBlock);
                auto data = stereoNoise (rng, n);   // dry input
                const auto wet = stereoNoise (rng, n);

                std::array<std::vector<float>, 2> dry;
                for (int c = 0; c < channels; ++c)
                    for (float x : data[static_cast<size_t> (c)])
                        dry[static_cast<size_t> (c)].push_back (dryRef[static_cast<size_t> (c)].push (x));

                float* ptrs[] = { data[0].data(), data[1].data() };
                mixer.pushDry ({ ptrs, channels, n });
                for (int c = 0; c < channels; ++c) // the "wet chain" overwrites the block
                    std::copy (wet[static_cast<size_t> (c)].begin(), wet[static_cast<size_t> (c)].end(),
                               data[static_cast<size_t> (c)].begin());
                auto expected = data;

                if (ref.isSmoothing())
                {
                    ++ramps;
                    for (int i = 0; i < n; ++i)
                    {
                        const float m = ref.next();
                        for (size_t c = 0; c < static_cast<size_t> (channels); ++c)
                        {
                            const float w = expected[c][static_cast<size_t> (i)];
                            const float d = dry[c][static_cast<size_t> (i)];
                            expected[c][static_cast<size_t> (i)] = w * m + d * (1.0f - m);
                        }
                    }
                }
                else
                {
                    const float m = ref.getCurrent();
                    if (m == 1.0f)
                        ++full;
                    else if (m == 0.0f)
                    {
                        ++none;
                        for (size_t c = 0; c < static_cast<size_t> (channels); ++c)
                            expected[c] = dry[c];
                    }
                    else
                    {
                        ++partial;
                        for (size_t c = 0; c < static_cast<size_t> (channels); ++c)
                            for (size_t i = 0; i < static_cast<size_t> (n); ++i)
                            {
                                const float w = expected[c][i];
                                const float d = dry[c][i];
                                expected[c][i] = w * m + d * (1.0f - m);
                            }
                    }
                }

                mixer.mix ({ ptrs, channels, n });
                for (int c = 0; c < channels; ++c)
                    REQUIRE (firstMismatch (data[static_cast<size_t> (c)].data(),
                                            expected[static_cast<size_t> (c)].data(), n) == -1);
            }
            CHECK (ramps > 50);
            CHECK (full > 20);
            CHECK (none > 20);
            CHECK (partial > 20);
        }
    }
}

//==============================================================================
TEST_CASE ("ModuleSlot crossfades and bypass match a scalar reference", "[equivalence][moduleslot]")
{
    constexpr int maxBlock = 512;

    for (double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        for (int latency : { 0, 9 })
        {
            for (int channels : { 1, 2 })
            {
                CAPTURE (sampleRate, latency, channels);
                Rng rng (static_cast<Rng::result_type> (sampleRate) + static_cast<Rng::result_type> (latency * 10 + channels));

                std::unique_ptr<Module> owned;
                int* calls = nullptr;
                if (latency > 0)
                {
                    auto m = std::make_unique<DelayInvertModule> (latency);
                    calls = &m->calls;
                    owned = std::move (m);
                }
                else
                {
                    auto m = std::make_unique<ScaleModule>();
                    calls = &m->calls;
                    owned = std::move (m);
                }
                ModuleSlot slot (std::move (owned));
                slot.prepare ({ sampleRate, maxBlock, channels });
                REQUIRE (slot.latencySamples() == latency);

                ReferenceSlot ref (sampleRate, latency, channels);
                const TransportState transport {};
                const MidiState midi {};
                const ProcessContext ctx { transport, midi };

                std::array<int, 5> visited {};
                int reversals = 0;
                for (int block = 0; block < 3000; ++block)
                {
                    CAPTURE (block);
                    if (randomInt (rng, 0, block % 600 < 200 ? 3 : 24) == 0)
                    {
                        ref.enabled = ! ref.enabled;
                        slot.setEnabled (ref.enabled);
                        if (ref.state == ModuleSlot::State::fadingIn || ref.state == ModuleSlot::State::fadingOut)
                            ++reversals;
                    }
                    if (randomInt (rng, 0, 499) == 0)
                    {
                        slot.reset();
                        ref.reset();
                    }

                    const int n = randomInt (rng, 0, 3) == 0 ? randomInt (rng, 1, 16) : randomInt (rng, 1, maxBlock);
                    auto data = stereoNoise (rng, n);
                    auto expected = data;
                    ref.process (expected, 0, n);

                    float* ptrs[] = { data[0].data(), data[1].data() };
                    slot.process ({ ptrs, channels, n }, ctx);

                    for (int c = 0; c < 2; ++c)
                        REQUIRE (firstMismatch (data[static_cast<size_t> (c)].data(),
                                                expected[static_cast<size_t> (c)].data(), n) == -1);
                    REQUIRE (slot.getState() == ref.state);
                    REQUIRE (*calls == ref.moduleCalls); // real bypass: not called while off
                    ++visited[static_cast<size_t> (ref.state)];
                }
                CHECK (visited[static_cast<size_t> (ModuleSlot::State::off)] > 20);
                CHECK (visited[static_cast<size_t> (ModuleSlot::State::fadingIn)] > 20);
                CHECK (visited[static_cast<size_t> (ModuleSlot::State::on)] > 20);
                CHECK (visited[static_cast<size_t> (ModuleSlot::State::fadingOut)] > 20);
                CHECK (reversals > 5);
            }
        }
    }
}

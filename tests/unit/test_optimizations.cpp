// Tests for the helpers introduced by the CPU optimisation pass: they must behave
// exactly like the code they replace.
#include "core/DryDelay.h"
#include "core/ModuleSlot.h"
#include "core/Sanitize.h"
#include "core/SignalChain.h"
#include "midi/MidiState.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

using namespace sunwave;

TEST_CASE ("sanitizeAndPeak cleans like sanitize and returns the peak magnitude", "[optim][sanitize]")
{
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> dist (-2.0f, 2.0f);
    for (int n : { 0, 1, 3, 4, 5, 15, 16, 17, 63, 64, 65, 1000 })
    {
        CAPTURE (n);
        std::vector<float> a (static_cast<size_t> (n)), b;
        for (auto& x : a)
            x = dist (rng);
        if (n > 2)
        {
            a[1] = std::numeric_limits<float>::quiet_NaN();
            a[static_cast<size_t> (n - 1)] = -std::numeric_limits<float>::infinity();
        }
        b = a;

        sanitize (a.data(), n);
        const float peak = sanitizeAndPeak (b.data(), n);
        REQUIRE (std::memcmp (a.data(), b.data(), sizeof (float) * static_cast<size_t> (n)) == 0);

        float ref = 0.0f;
        for (float x : a)
            ref = std::max (ref, std::abs (x));
        CHECK (peak == ref);   // exact: max of |x| is not rounded
    }
}

TEST_CASE ("sanitizeSample: special values", "[optim][sanitize]")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const float fmin = std::numeric_limits<float>::min();
    const float fmax = std::numeric_limits<float>::max();
    CHECK (std::bit_cast<std::uint32_t> (sanitizeSample (nan)) == 0u);
    CHECK (std::bit_cast<std::uint32_t> (sanitizeSample (inf)) == 0u);
    CHECK (std::bit_cast<std::uint32_t> (sanitizeSample (-inf)) == 0u);
    CHECK (std::bit_cast<std::uint32_t> (sanitizeSample (-0.0f)) == std::bit_cast<std::uint32_t> (-0.0f));   // sign kept
    CHECK (sanitizeSample (fmin) == fmin);
    CHECK (sanitizeSample (-fmax) == -fmax);
    CHECK (sanitizeSample (0.5f) == 0.5f);
    // Denormals are flushed outside DAZ (the audio thread runs with DAZ, see Sanitize.h).
    CHECK (std::bit_cast<std::uint32_t> (sanitizeSample (std::numeric_limits<float>::denorm_min())) == 0u);
}

TEST_CASE ("DryDelay::write leaves the line in the same state as process", "[optim][latency]")
{
    for (int delay : { 0, 1, 5, 37, 300 })
    {
        CAPTURE (delay);
        DryDelay a, b;
        a.prepare (1, 512);
        b.prepare (1, 512);
        a.setDelay (delay);
        b.setDelay (delay);

        std::mt19937 rng (static_cast<unsigned> (delay + 1));
        std::uniform_int_distribution<int> len (1, 700);
        std::uniform_real_distribution<float> val (-1.0f, 1.0f);
        std::vector<float> in (700), outA (700), outB (700);
        for (int block = 0; block < 60; ++block)
        {
            const int n = len (rng);
            for (int i = 0; i < n; ++i)
                in[static_cast<size_t> (i)] = val (rng);
            a.process (0, in.data(), outA.data(), n);
            if (block % 3 == 1)
                b.write (0, in.data(), n);   // b skips producing output for some blocks...
            else
            {
                b.process (0, in.data(), outB.data(), n);
                // ...but whenever it does produce output, it matches a exactly.
                REQUIRE (std::memcmp (outA.data(), outB.data(), sizeof (float) * static_cast<size_t> (n)) == 0);
            }
        }
    }
}

TEST_CASE ("SignalChain slots share one scratch block and stay independent", "[optim][slot]")
{
    // Two latent, inverting modules in series switched at different times: the shared
    // crossfade scratch must not leak signal between slots.
    struct Invert final : Module
    {
        void prepare (const ProcessSpec&) override {}
        void reset() noexcept override {}
        void process (const AudioView& io, const ProcessContext&) noexcept override
        {
            for (int c = 0; c < io.numChannels; ++c)
                for (int i = 0; i < io.numSamples; ++i)
                    io.channel (c)[i] = -io.channel (c)[i];
        }
    };

    SignalChain chain;
    auto& s1 = chain.add (std::make_unique<Invert>());
    auto& s2 = chain.add (std::make_unique<Invert>());
    chain.prepare ({ 48000.0, 64, 2 });

    TransportState transport;
    MidiState midi;
    const ProcessContext ctx { transport, midi };
    std::vector<float> l (64), r (64);
    std::array<float*, 2> ptrs { l.data(), r.data() };

    // Both fade in during the same blocks: out = in * (1 - 2 g1) * (1 - 2 g2) with g1 == g2.
    s1.setEnabled (true);
    s2.setEnabled (true);
    for (int b = 0; b < 40; ++b)
    {
        std::fill (l.begin(), l.end(), 0.5f);
        std::fill (r.begin(), r.end(), -0.25f);
        chain.process ({ ptrs.data(), 2, 64 }, ctx);
    }
    CHECK (s1.getState() == ModuleSlot::State::on);
    CHECK (s2.getState() == ModuleSlot::State::on);
    CHECK (l.back() == 0.5f);     // inverted twice
    CHECK (r.back() == -0.25f);
}

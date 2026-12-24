// Tests for the helpers introduced by the CPU optimisation pass: they must behave
// exactly like the code they replace.
#include "core/DryDelay.h"
#include "core/ModuleSlot.h"
#include "core/Sanitize.h"
#include "core/SignalChain.h"
#include "midi/MidiState.h"
#include "core/dsp/FirOversampler.h"
#include "modules/io/DryWetMixer.h"
#include "modules/io/GainStage.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <catch2/catch_approx.hpp>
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

        const std::vector<float> raw = a;
        sanitize (a.data(), n);
        const float peak = sanitizeAndPeak (b.data(), n);
        REQUIRE (std::memcmp (a.data(), b.data(), sizeof (float) * static_cast<size_t> (n)) == 0);

        // Peak of the input as received (like getMagnitude): Inf reports Inf, NaN counts as 0.
        float ref = 0.0f;
        for (float x : raw)
            if (! std::isnan (x))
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
    CHECK (sanitizeSample (-fmax) == -sanitizeLimit);   // garbage-level values are clamped (+60 dBFS)
    CHECK (sanitizeSample (3.0e38f) == sanitizeLimit);
    CHECK (sanitizeSample (1000.5f) == sanitizeLimit);
    CHECK (sanitizeSample (-999.75f) == -999.75f);      // anything up to +-1000 is untouched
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

// ---------------------------------------------------------------------------
// Old (pre-optimisation) implementations, verbatim in behaviour, used as references
// under DAZ/FTZ with denormal input (where a skipped x * 1.0f would show).
// ---------------------------------------------------------------------------
namespace
{
    struct OldGainStage
    {
        LinearSmoother smoother;
        void prepare (double sr) { smoother.prepare (sr, GainStage::rampSeconds); }
        void setTargetDb (float db) { smoother.setTarget (GainStage::dbToGain (db)); }
        void snapToDb (float db) { smoother.snapTo (GainStage::dbToGain (db)); }
        void process (const AudioView& io)
        {
            if (! smoother.isSmoothing())
            {
                const float g = smoother.getCurrent();
                if (g == 1.0f)
                    return;
                for (int c = 0; c < io.numChannels; ++c)
                    for (int i = 0; i < io.numSamples; ++i)
                        io.channel (c)[i] *= g;
                return;
            }
            LinearSmoother local = smoother;
            for (int c = 0; c < io.numChannels; ++c)
            {
                local = smoother;
                for (int i = 0; i < io.numSamples; ++i)
                    io.channel (c)[i] *= local.next();
            }
            smoother = local;
        }
    };

    std::vector<float> denormalSignal (int n, unsigned seed)
    {
        std::mt19937 rng (seed);
        std::uniform_int_distribution<int> kind (0, 3);
        std::uniform_real_distribution<float> val (-1.0f, 1.0f);
        std::vector<float> v (static_cast<size_t> (n));
        for (auto& x : v)
        {
            switch (kind (rng))
            {
                case 0: x = 1.0e-40f; break;
                case 1: x = -std::numeric_limits<float>::denorm_min(); break;
                case 2: x = -0.0f; break;
                default: x = val (rng); break;
            }
        }
        return v;
    }
} // namespace

TEST_CASE ("GainStage under DAZ/FTZ matches the original code, incl. ramps ending at unity mid-block", "[optim][gain][daz]")
{
    const juce::ScopedNoDenormals noDenormals;
    std::mt19937 rng (42);
    std::uniform_int_distribution<int> blockLen (1, 900);
    const float targets[] = { 0.0f, -6.0f, 0.0f, 3.5f, 0.0f, 0.0f, -24.0f, 0.0f };

    for (int channels : { 1, 2 })
    {
        CAPTURE (channels);
        GainStage now;
        OldGainStage old;
        now.prepare (48000.0);
        old.prepare (48000.0);
        now.snapToDb (-6.0f);
        old.snapToDb (-6.0f);

        for (int block = 0; block < 400; ++block)
        {
            if (block % 7 == 0)
            {
                const float t = targets[static_cast<size_t> ((block / 7) % 8)];
                now.setTargetDb (t);
                old.setTargetDb (t);
            }
            const int n = blockLen (rng);
            std::vector<std::vector<float>> a, b;
            for (int c = 0; c < channels; ++c)
            {
                a.push_back (denormalSignal (n, static_cast<unsigned> (block * 2 + c)));
                b.push_back (a.back());
            }
            std::vector<float*> pa, pb;
            for (int c = 0; c < channels; ++c)
            {
                pa.push_back (a[static_cast<size_t> (c)].data());
                pb.push_back (b[static_cast<size_t> (c)].data());
            }
            now.process ({ pa.data(), channels, n });
            old.process ({ pb.data(), channels, n });
            for (int c = 0; c < channels; ++c)
                REQUIRE (std::memcmp (a[static_cast<size_t> (c)].data(), b[static_cast<size_t> (c)].data(),
                                      sizeof (float) * static_cast<size_t> (n)) == 0);
        }
    }
}

TEST_CASE ("DryWetMixer under DAZ/FTZ with denormal input matches the original blend", "[optim][mix][daz]")
{
    const juce::ScopedNoDenormals noDenormals;
    DryWetMixer mixer;
    mixer.prepare (48000.0, 1, 1024, 5);
    mixer.setLatency (5);
    LinearSmoother ref;
    ref.prepare (48000.0, DryWetMixer::rampSeconds);
    mixer.snapMix (1.0f);
    ref.snapTo (1.0f);

    DryDelay refDelay;
    refDelay.prepare (1, 5);
    refDelay.setDelay (5);

    std::mt19937 rng (9);
    std::uniform_int_distribution<int> blockLen (1, 1024);
    const float targets[] = { 0.3f, 1.0f, 0.0f, 0.75f, 1.0f };
    for (int block = 0; block < 300; ++block)
    {
        if (block % 9 == 0)
        {
            mixer.setTargetMix (targets[static_cast<size_t> ((block / 9) % 5)]);
            ref.setTarget (targets[static_cast<size_t> ((block / 9) % 5)]);
        }
        const int n = blockLen (rng);
        auto wet = denormalSignal (n, static_cast<unsigned> (block + 100));
        auto input = wet;   // the "dry" is the same signal before the (empty) wet chain
        std::vector<float> dry (static_cast<size_t> (n));
        refDelay.process (0, input.data(), dry.data(), n);

        // Reference: the original per-sample formula and fast paths.
        std::vector<float> expected = wet;
        if (! ref.isSmoothing())
        {
            const float m = ref.getCurrent();
            if (m == 0.0f)
                expected = dry;
            else if (m != 1.0f)
                for (int i = 0; i < n; ++i)
                    expected[static_cast<size_t> (i)] = expected[static_cast<size_t> (i)] * m + dry[static_cast<size_t> (i)] * (1.0f - m);
        }
        else
            for (int i = 0; i < n; ++i)
            {
                const float m = ref.next();
                expected[static_cast<size_t> (i)] = expected[static_cast<size_t> (i)] * m + dry[static_cast<size_t> (i)] * (1.0f - m);
            }

        float* ch[] = { input.data() };
        const AudioView io { ch, 1, n };
        mixer.pushDry (io);
        std::copy (wet.begin(), wet.end(), input.begin());   // wet == input here
        mixer.mix (io);
        REQUIRE (std::memcmp (input.data(), expected.data(), sizeof (float) * static_cast<size_t> (n)) == 0);
    }
}

TEST_CASE ("The oversampler matches JUCE's bit for bit, whatever the block size", "[wave][optim]")
{
    for (int log2 : { 1, 2 })
    {
        CAPTURE (log2);
        juce::dsp::Oversampling<float> reference (2, static_cast<size_t> (log2), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
        reference.initProcessing (512);
        dsp::FirOversampler own;
        own.prepare (2, log2, 512);
        CHECK (own.latency() == Catch::Approx (static_cast<double> (reference.getLatencyInSamples())).margin (1.0e-6));
        juce::Random random (7);
        for (int pass = 0; pass < 2; ++pass)
        {
            for (const int n : { 512, 1, 31, 32, 33, 128, 7, 500, 64, 3 })
            {
                CAPTURE (pass, n);
                juce::AudioBuffer<float> a (2, n);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                        a.setSample (c, i, 2.0f * random.nextFloat() - 1.0f);
                juce::AudioBuffer<float> b (a);
                juce::dsp::AudioBlock<float> block (a);
                auto up = reference.processSamplesUp (block);
                for (int c = 0; c < 2; ++c)
                {
                    own.up (c, b.getReadPointer (c), n);
                    CHECK (std::memcmp (up.getChannelPointer (static_cast<size_t> (c)), own.channel (c), sizeof (float) * static_cast<size_t> (n << log2)) == 0);
                }
                reference.processSamplesDown (block);
                for (int c = 0; c < 2; ++c)
                {
                    own.down (c, b.getWritePointer (c), n);
                    CHECK (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * static_cast<size_t> (n)) == 0);
                }
            }
            reference.reset();
            own.reset();
        }
    }
}

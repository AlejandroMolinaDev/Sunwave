// TONE (SUNLIGHT tilt, Air), WIDTH (M/S, Mono Bass, correlation) and the output limiter.
#include "helpers/AllocGuard.h"
#include "helpers/Analysis.h"
#include "helpers/TestHost.h"
#include "modules/limiter/SoftLimiter.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <thread>

using namespace sunwave;
using namespace sunwave::test;
using Catch::Matchers::WithinAbs;
namespace id = sunwave::params::id;

namespace
{
    constexpr double sr = 48000.0;
    constexpr int skip = 12000, window = 48000, total = skip + window + 2000;

    /** Gain (dB) the plugin applies to a sine at `f` with the given parameter values (latency-aligned). */
    double gainAt (double f, const std::vector<std::pair<const char*, float>>& params, int channel = 0)
    {
        TestHost host;
        host.setParam (id::limiterOn, 0.0f);
        for (const auto& [pid, v] : params)
            host.setParam (pid, v);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        auto y = sine (2, total + lat, f, 0.1, sr);
        host.process (y);
        return toDb (toneAmplitude (y.getReadPointer (channel) + skip + lat, window, f, sr) / 0.1);
    }
} // namespace

// ---------------------------------------------------------------------------
// TONE
// ---------------------------------------------------------------------------
TEST_CASE ("SUNLIGHT tilts around 1 kHz by +-S dB", "[tone]")
{
    for (float s : { 6.0f, -6.0f, 3.0f })
    {
        CAPTURE (s);
        const std::vector<std::pair<const char*, float>> p { { id::toneOn, 1.0f }, { id::toneSunlight, s } };
        CHECK_THAT (gainAt (30.0, p), WithinAbs (-s, 0.5));
        CHECK_THAT (gainAt (1000.0, p), WithinAbs (0.0, 0.5));
        CHECK_THAT (gainAt (18000.0, p), WithinAbs (s, 0.5));
    }
}

TEST_CASE ("Air lifts the top octave and leaves the mids", "[tone]")
{
    const std::vector<std::pair<const char*, float>> p { { id::toneOn, 1.0f }, { id::toneAir, 6.0f } };
    CHECK_THAT (gainAt (18000.0, p), WithinAbs (6.0, 0.6));
    CHECK_THAT (gainAt (1000.0, p), WithinAbs (0.0, 0.3));
}

TEST_CASE ("TONE at 0 dB / 0 dB is a bit-exact null (module on)", "[tone][null]")
{
    TestHost host;
    host.setParam (id::toneOn, 1.0f);
    host.prepare (sr, 512);
    const auto in = makeTestSignal (2, 24000, sr, 3);
    auto y = in;
    host.process (y);
    CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
}

TEST_CASE ("Identity values stay bit-exact with float residues (arm64 FMA, host rounding)", "[tone][width][null]")
{
    // On arm64 JUCE's snap-to-interval is fused into an FMA: Sunlight's 0 dB default arrives as
    // -1.34e-7 (reproduced on x86 with -mfma -ffp-contract=fast). Inject such residues directly.
    TestHost host;
    host.setParam (id::toneOn, 1.0f);
    host.setParam (id::widthOn, 1.0f);
    host.setParam (id::widthMonoBass, 0.0f);
    host.setParam (id::waveOn, 1.0f);
    host.setParam (id::waveMix, 0.0f);
    auto& state = host.proc->getState();
    state.getRawParameterValue (id::toneSunlight)->store (-1.34110451e-7f);
    state.getRawParameterValue (id::toneAir)->store (2.0e-7f);
    state.getRawParameterValue (id::widthAmount)->store (100.0f + 7.6e-6f);
    state.getRawParameterValue (id::waveMorph)->store (3.0e-7f);
    host.prepare (sr, 512);
    const auto in = makeTestSignal (2, 24000, sr, 5);
    auto y = in;
    host.process (y);
    CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
}

// ---------------------------------------------------------------------------
// WIDTH
// ---------------------------------------------------------------------------
namespace
{
    /** Renders L = s, R = -s (pure side) at f and returns the output side amplitude (dB re input side). */
    double sideGainAt (double f, float widthPercent, bool monoBass)
    {
        TestHost host;
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::widthOn, 1.0f);
        host.setParam (id::widthAmount, widthPercent);
        host.setParam (id::widthMonoBass, monoBass ? 1.0f : 0.0f);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        auto y = sine (2, total + lat, f, 0.1, sr);
        y.applyGain (1, 0, y.getNumSamples(), -1.0f);
        host.process (y);
        std::vector<float> side (static_cast<size_t> (window));
        for (int i = 0; i < window; ++i)
            side[static_cast<size_t> (i)] = 0.5f * (y.getSample (0, skip + lat + i) - y.getSample (1, skip + lat + i));
        return toDb (toneAmplitude (side.data(), window, f, sr) / 0.1);
    }
} // namespace

TEST_CASE ("WIDTH: Mono Bass keeps the lows mono, width scales the side above", "[width]")
{
    CHECK (sideGainAt (40.0, 150.0f, true) < -24.0);                         // LR4 at 120 Hz: lows mono
    CHECK_THAT (sideGainAt (3000.0, 150.0f, true), WithinAbs (toDb (1.5), 0.2));
    CHECK_THAT (sideGainAt (3000.0, 200.0f, false), WithinAbs (toDb (2.0), 0.05));
    CHECK_THAT (sideGainAt (40.0, 200.0f, false), WithinAbs (toDb (2.0), 0.05)); // Mono Bass off: no filter
}

TEST_CASE ("WIDTH 0 % is exactly mono, 100 % without Mono Bass is a bit-exact null", "[width][null]")
{
    const auto in = makeTestSignal (2, 24000, sr, 8);
    {
        TestHost host;
        host.setParam (id::widthOn, 1.0f);
        host.setParam (id::widthAmount, 0.0f);
        host.setParam (id::widthMonoBass, 0.0f);
        host.prepare (sr, 512);
        auto y = in;
        host.process (y);
        CHECK (std::memcmp (y.getReadPointer (0), y.getReadPointer (1), sizeof (float) * 24000) == 0);
    }
    {
        TestHost host;
        host.setParam (id::widthOn, 1.0f);
        host.setParam (id::widthAmount, 100.0f);
        host.setParam (id::widthMonoBass, 0.0f);
        host.prepare (sr, 512);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
}

TEST_CASE ("Correlation meter: mono +1, inverted -1, uncorrelated ~0", "[width][meter]")
{
    auto corrFor = [] (int kind)
    {
        TestHost host;
        host.setParam (id::limiterOn, 0.0f);
        host.prepare (sr, 512);
        auto y = makeTestSignal (2, 48000, sr, 9);   // independent noise per channel (+ different sines)
        if (kind == 0)
            y.copyFrom (1, 0, y, 0, 0, 48000);
        else if (kind == 1)
        {
            y.copyFrom (1, 0, y, 0, 0, 48000);
            y.applyGain (1, 0, 48000, -1.0f);
        }
        else
        {
            // pure independent noise
            std::mt19937 rng (77);
            std::normal_distribution<float> nd (0.0f, 0.1f);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 48000; ++i)
                    y.setSample (c, i, nd (rng));
        }
        host.process (y);
        return host.proc->getUiSnapshot().correlation.load();
    };
    CHECK_THAT (corrFor (0), WithinAbs (1.0, 1.0e-3));
    CHECK_THAT (corrFor (1), WithinAbs (-1.0, 1.0e-3));
    CHECK_THAT (corrFor (2), WithinAbs (0.0, 0.1));
}

// ---------------------------------------------------------------------------
// Limiter
// ---------------------------------------------------------------------------
TEST_CASE ("Limiter: never above -0.3 dBFS, transparent below -1 dBFS, off = bypass", "[limiter]")
{
    const float ceiling = std::pow (10.0f, -0.3f / 20.0f);
    {
        TestHost host;   // limiter on by default
        auto y = sine (2, 48000, 220.0, 4.0, sr);   // +12 dBFS
        host.process (y);
        CHECK (y.getMagnitude (0, 48000) <= ceiling * (1.0f + 1.0e-6f));
    }
    {
        TestHost host;
        const auto in = sine (2, 48000, 220.0, 0.88, sr);   // -1.1 dBFS: below the knee
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
    {
        TestHost host;
        host.setParam (id::limiterOn, 0.0f);
        host.prepare (sr, 512);
        const auto in = sine (2, 48000, 220.0, 4.0, sr);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
}

TEST_CASE ("Limiter recovers to unity after a loud burst", "[limiter]")
{
    TestHost host;
    auto burst = sine (2, 4800, 220.0, 3.0, sr);
    host.process (burst);
    juce::AudioBuffer<float> quiet = sine (2, 96000, 440.0, 0.2, sr);
    auto y = quiet;
    host.process (y);
    // 2 s later the envelope is far below the knee: the tail must be bit-exact again.
    const int lat = host.proc->getLatencySamples();
    const auto expected = delayedBy (quiet, lat);
    CHECK (std::memcmp (y.getReadPointer (0) + 48000, expected.getReadPointer (0) + 48000, sizeof (float) * 48000) == 0);
    CHECK (SoftLimiter::kneeGainFor (0.5) == 1.0);
}

// ---------------------------------------------------------------------------
// Everything on: real-time safety and determinism
// ---------------------------------------------------------------------------
namespace
{
    void allOn (TestHost& host)
    {
        host.setParam (id::waveOn, 1.0f);
        host.setParam (id::waveCurve, 3.0f);
        host.setParam (id::waveDrive, 15.0f);
        host.setParam (id::waveMorph, 30.0f);
        host.setParam (id::waveTone, 8000.0f);
        host.setParam (id::toneOn, 1.0f);
        host.setParam (id::toneSunlight, 2.5f);
        host.setParam (id::toneAir, 3.0f);
        host.setParam (id::widthOn, 1.0f);
        host.setParam (id::widthAmount, 140.0f);
        host.setParam (id::mix, 80.0f);
    }
} // namespace

TEST_CASE ("No allocations with every module on, curve and factor changes, oversized blocks", "[robustness][realtime][phase2]")
{
    for (int numIn : { 1, 2 })
    {
        CAPTURE (numIn);
        TestHost host (numIn, 2, sr, 512);
        allOn (host);
        host.prepare (sr, 512);
        auto buffer = makeTestSignal (2, 2048, sr, 1);
        juce::MidiBuffer midi;
        midi.ensureSize (256);
        host.proc->processBlock (buffer, midi);   // warm-up

        auto* curve = host.proc->getState().getParameter (id::waveCurve);
        auto* sym = host.proc->getState().getParameter (id::waveSymmetry);
        long allocations = 0;
        {
            ScopedAllocCounter counter;
            for (int i = 0; i < 60; ++i)
            {
                if (i % 10 == 3)
                    host.proc->setOversampling (i % 20 == 3 ? 2 : 4);   // factor switch (warm-up + fade)
                host.proc->processBlock (buffer, midi);
            }
            allocations = counter.allocations();
        }
        CHECK (allocations == 0);
        juce::ignoreUnused (curve, sym);

        // Parameter writes come from the host thread; measure the blocks right after them.
        curve->setValueNotifyingHost (curve->convertTo0to1 (2.0f));
        sym->setValueNotifyingHost (0.9f);
        {
            ScopedAllocCounter counter;
            for (int i = 0; i < 20; ++i)
                host.proc->processBlock (buffer, midi);
            CHECK (counter.allocations() == 0);
        }
    }
}

TEST_CASE ("Every module on: block-size invariance and parallel instances", "[robustness][blocks][phase2]")
{
    auto run = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, sr, 512);
        allOn (host);
        host.prepare (sr, 512);
        auto b = makeTestSignal (2, 48000, sr, 14);
        host.processRange (b, 0, 20000, sizes);
        host.setParam (id::toneSunlight, -4.0f);
        host.setParam (id::waveDrive, 6.0f);
        host.processRange (b, 20000, 28000, sizes);
        return b;
    };
    const auto ref = run ({});
    std::mt19937 rng (17);
    std::uniform_int_distribution<int> dist (1, 3000);
    CHECK (bitIdentical (ref, run ([&] { return dist (rng); })));

    std::vector<juce::AudioBuffer<float>> results (4);
    std::vector<std::thread> threads;
    for (size_t i = 0; i < 4; ++i)
        threads.emplace_back ([&, i] { results[i] = run ({}); });
    for (auto& t : threads)
        t.join();
    for (const auto& r : results)
        CHECK (bitIdentical (r, ref));
}

TEST_CASE ("Parameter changes at odd positions: output does not depend on the block partition", "[robustness][blocks][phase2]")
{
    // Changes land at odd sample positions (not multiples of any chunk), so split chunks, ramps
    // ending mid-chunk and settle-to-bypass decisions are all exercised.
    struct Change { int at; const char* param; float value; };
    const std::vector<Change> changes {
        { 1001, id::waveSymmetry, -1.0f }, { 2963, id::waveSymmetry, 1.0f },   // ramps ending inside split chunks
        { 7777, id::toneSunlight, 0.0f },  { 8000, id::toneAir, 0.0f },        // TONE settles to bypass
        { 11113, id::widthAmount, 100.0f }, { 11114, id::widthMonoBass, 0.0f }, // WIDTH settles to identity
        { 15013, id::waveCurve, 0.0f },     { 15601, id::waveCurve, 2.0f },     // second change during the fade
        { 19997, id::waveMix, 0.0f },       { 26003, id::waveMix, 70.0f },      // WAVE Mix to 0 and back
        { 30011, id::toneAir, 4.0f },       { 33331, id::limiterOn, 0.0f },     // TONE wakes up mid-interval
        { 36007, id::widthAmount, 160.0f },
    };
    int factor = 4;
    auto run = [&] (std::function<int()> sizes)
    {
        TestHost host (2, 2, sr, 512);
        allOn (host);
        host.proc->setOversampling (factor);
        host.prepare (sr, 512);
        auto b = makeTestSignal (2, 44100, sr, 23);
        int pos = 0;
        for (const auto& c : changes)
        {
            host.processRange (b, pos, c.at - pos, sizes);
            pos = c.at;
            host.setParam (c.param, c.value);
        }
        host.processRange (b, pos, b.getNumSamples() - pos, sizes);
        return b;
    };
    for (int f : { 4, 2 })   // chunks of 16 and 32 base samples
    {
        CAPTURE (f);
        factor = f;
        const auto ref = run ({});
        std::mt19937 rng (29);
        std::uniform_int_distribution<int> dist (1, 700);
        CHECK (bitIdentical (ref, run ([&] { return dist (rng); })));
        CHECK (bitIdentical (ref, run ([] { return 1; })));
        CHECK (bitIdentical (ref, run ([] { return 61; })));
    }
}

TEST_CASE ("Mono Bass: no phase rotation between mid and side above the crossover", "[width]")
{
    // A left-only signal must stay left-only at width 100 % with Mono Bass on (above the lows):
    // mid goes through the LR4 allpass that matches the side's high-pass.
    for (double f : { 1000.0, 3000.0, 8000.0 })
    {
        CAPTURE (f);
        TestHost host;
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::widthOn, 1.0f);
        host.setParam (id::widthAmount, 100.0f);
        host.setParam (id::widthMonoBass, 1.0f);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        auto y = sine (2, total + lat, f, 0.1, sr);
        y.clear (1, 0, y.getNumSamples());
        host.process (y);
        const double left = toneAmplitude (y.getReadPointer (0) + skip + lat, window, f, sr);
        const double right = toneAmplitude (y.getReadPointer (1) + skip + lat, window, f, sr);
        CHECK_THAT (toDb (left / 0.1), WithinAbs (0.0, 0.01));
        CHECK (toDb (right / 0.1) < -60.0);
    }
}

TEST_CASE ("A garbage sample (huge or infinite) does not silence the plugin", "[robustness][phase2]")
{
    // Sanitize clamps it to +60 dBFS; WAVE's filters, the Glass envelope, the auto-gain trim and
    // the limiter's held envelope must all recover (no NaN latch, no seconds-long release).
    for (int at : { 1000, 48000 })   // during the auto-gain warm-up and in steady state
        // (inf is sanitised to 0: it only has to stay finite; the others are clamped to +-1000.)
        for (float garbage : { 3.0e38f, -1.0e30f, 5000.0f, std::numeric_limits<float>::infinity() })
            for (float inputDb : { 0.0f, 6.0f })
            {
                CAPTURE (at, garbage, inputDb);
                auto run = [&] (bool spike)
                {
                    TestHost host;
                    allOn (host);
                    host.setParam (id::inputGain, inputDb);
                    host.prepare (sr, 512);
                    auto y = sine (2, at + 48000, 330.0, 0.2, sr);
                    if (spike)
                        y.setSample (0, at, garbage);
                    host.process (y);
                    return y;
                };
                const auto clean = run (false), hit = run (true);
                for (int c = 0; c < 2; ++c)
                {
                    for (int i = 0; i < hit.getNumSamples(); ++i)
                        REQUIRE (std::isfinite (hit.getSample (c, i)));
                    // Half a second later the output is back to normal.
                    const double a = rms (clean.getReadPointer (c) + at + 24000, 24000);
                    const double b = rms (hit.getReadPointer (c) + at + 24000, 24000);
                    CHECK_THAT (toDb (b / a), WithinAbs (0.0, 0.5));
                }
            }
}

TEST_CASE ("Mono layout with every module on", "[robustness][phase2]")
{
    TestHost host (1, 1, sr, 512);
    allOn (host);
    host.setParam (id::limiterOn, 0.0f);
    host.prepare (sr, 512);
    const int lat = host.proc->getLatencySamples();
    CHECK (lat == 60);
    auto y = sine (1, 48000, 440.0, 0.3, sr);
    host.process (y);
    for (int i = 0; i < y.getNumSamples(); ++i)
        REQUIRE (std::isfinite (y.getSample (0, i)));
    CHECK (rms (y.getReadPointer (0) + 24000, 24000) > 0.05);
}


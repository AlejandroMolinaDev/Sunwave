// TIDE: exact musical timing (beats, 3-3-2, loops, jumps), destinations, nulls and robustness.
#include "helpers/AllocGuard.h"
#include "helpers/Analysis.h"
#include "helpers/TestHost.h"
#include "modules/tide/TideLfo.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace sunwave;
using namespace sunwave::test;
using Catch::Matchers::WithinAbs;
namespace id = sunwave::params::id;

namespace
{
    constexpr double sr = 48000.0;
    constexpr double beatSamples = sr * 60.0 / 94.0;   // FakePlayHead runs at 94 BPM
    enum { rate16 = 0, rate8 = 2, rate4 = 5, rate2 = 7, rateBar = 8 };

    juce::AudioBuffer<float> constant (int channels, int n, float v)
    {
        juce::AudioBuffer<float> b (channels, n);
        for (int c = 0; c < channels; ++c)
            juce::FloatVectorOperations::fill (b.getWritePointer (c), v, n);
        return b;
    }

    /** TIDE as a tremolo at 100 %: with a constant input the output shows the LFO itself. */
    void tremolo (TestHost& host, float shape, float rate)
    {
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::tideOn, 1.0f);
        host.setParam (id::tideShape, shape);
        host.setParam (id::tideRate, rate);
        host.setParam (id::tideVolume, 100.0f);
    }

    /** LFO value (-1 .. 1) recovered from the output for the input sample `i` (0.5 constant in). */
    double lfoAt (const juce::AudioBuffer<float>& out, int latency, int i)
    {
        return 2.0 * out.getSample (0, i + latency) / 0.5 - 1.0;
    }
} // namespace

TEST_CASE ("TIDE is on the beat to the sample, latency included", "[tide][sync]")
{
    TestHost host;
    tremolo (host, 0.0f, rate4);
    host.playHead.ppq = 0.0;
    host.prepare (sr, 512);
    const int lat = host.proc->getLatencySamples();
    REQUIRE (lat == 60);
    auto y = constant (2, 200000, 0.5f);
    host.process (y);

    double worst = 0.0;
    for (int i = 0; i < 200000 - lat; ++i)
        worst = std::max (worst, std::abs (lfoAt (y, lat, i) - std::cos (twoPi * i / beatSamples)));
    // One sample late would already give 2e-4.
    CHECK (worst < 2.0e-5);
}

TEST_CASE ("Dembow follows 3-3-2 in sixteenths, and swing delays the odd steps", "[tide][sync]")
{
    for (float swing : { 0.0f, 30.0f })
    {
        CAPTURE (swing);
        TestHost host;
        tremolo (host, 3.0f, rate2);
        host.setParam (id::tideSwing, swing);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        const int n = static_cast<int> (8.0 * beatSamples);
        auto y = constant (2, n + lat, 0.5f);
        host.process (y);

        const double s16 = beatSamples / 4.0;
        for (int pattern = 0; pattern < 3; ++pattern)
            for (double step : { 0.0, 3.0 + swing * 0.01, 6.0 })
            {
                const double hit = (pattern * 8 + step) * s16;
                if (hit < 200.0)
                    continue;
                int peak = 0;
                double best = -2.0;
                for (int i = static_cast<int> (hit - 0.4 * s16); i < static_cast<int> (hit + 0.4 * s16); ++i)
                    if (lfoAt (y, lat, i) > best)
                    {
                        best = lfoAt (y, lat, i);
                        peak = i;
                    }
                CAPTURE (pattern, step, hit, peak);
                CHECK (std::abs (peak - hit) <= 1.0);
                CHECK (best > 0.99);
                CHECK (lfoAt (y, lat, static_cast<int> (hit - 0.004 * sr)) < -0.8);   // closed just before the hit
            }
    }
}

TEST_CASE ("After a loop or a jump TIDE realigns, and the bridge does not click", "[tide][sync]")
{
    // A 1.5-beat loop against a 1-beat cycle: every wrap lands on another phase.
    for (int block : { 32, 512, 777 })
    {
        CAPTURE (block);
        TestHost host;
        tremolo (host, 0.0f, rate4);
        host.playHead.looping = true;
        host.playHead.loopStart = 4.0;
        host.playHead.loopEnd = 5.5;
        host.playHead.ppq = 4.0;
        host.prepare (sr, block);
        const int lat = host.proc->getLatencySamples();
        const int n = 160000;
        auto y = constant (2, n + lat, 0.5f);
        host.process (y);

        const double loopSamples = 1.5 * beatSamples;
        double worst = 0.0, step = 0.0;
        for (int i = 1; i < n; ++i)
        {
            const double inLoop = std::fmod (static_cast<double> (i), loopSamples);
            if (inLoop > 0.0055 * sr && inLoop < loopSamples - 2.0)
                worst = std::max (worst, std::abs (lfoAt (y, lat, i) - std::cos (twoPi * inLoop / beatSamples)));
            step = std::max (step, std::abs (lfoAt (y, lat, i) - lfoAt (y, lat, i - 1)));
        }
        CHECK (worst < 5.0e-4);
        CHECK (step < 0.012);   // 2 / 240 samples of bridge + the LFO's own slope
    }

    TestHost host;
    tremolo (host, 2.0f, rateBar);
    host.prepare (sr, 512);
    const int lat = host.proc->getLatencySamples();
    auto y = constant (2, 96000 + 512, 0.5f);
    host.processRange (y, 0, 48128);
    host.playHead.ppq = 33.7;   // user jump
    host.processRange (y, 48128, y.getNumSamples() - 48128);
    for (int i : { 48128 + 260, 60000, 90000 })
    {
        const double ppq = 33.7 + (i - 48128) / beatSamples;
        CHECK_THAT (lfoAt (y, lat, i), WithinAbs (tide::shapeValue (tide::Shape::swell, ppq / 4.0, 0.0), 5.0e-4));
    }
}

TEST_CASE ("Audio delayed by the chain keeps the position it was played at across a loop", "[transport][tide]")
{
    for (int block : { 32, 480 })
    {
        CAPTURE (block);
        const double pps = 94.0 / 60.0 / sr;
        TransportTracker t;
        t.prepare (sr);
        FakePlayHead h;
        h.looping = true;
        h.loopStart = 8.0;
        h.loopEnd = 8.0 + 1000.5 * pps;
        h.ppq = 8.0;
        for (int pos = 0; pos < 4000; pos += block)
        {
            const auto s = t.update (HostTimeInfo::fromPlayHead (&h), block).atOffset (-60);
            for (int i = 0; i < block; i += 7)
            {
                const int played = pos + i - 60;
                if (played < 0)
                    continue;
                CAPTURE (played);
                CHECK_THAT (s.ppqAt (i), WithinAbs (8.0 + std::fmod (played, 1000.5) * pps, 1.0e-9));
            }
            h.advance (block);
        }
    }
}

TEST_CASE ("TIDE renders twice bit-identically with the random shape; partitions agree", "[tide][blocks]")
{
    auto run = [] (std::function<int()> sizes, float sync)
    {
        TestHost host (2, 2, sr, 512);
        tremolo (host, 4.0f, rate8);
        host.setParam (id::tideSync, sync);
        host.setParam (id::tideRateHz, 5.0f);
        host.setParam (id::tidePan, -60.0f);
        host.setParam (id::tideFilter, 50.0f);
        host.setParam (id::waveOn, 1.0f);
        host.setParam (id::tideWave, 80.0f);
        host.playHead.ppq = 17.3;
        host.prepare (sr, 512);
        auto y = makeTestSignal (2, 48000, sr, 7);
        host.processRange (y, 0, 20011, sizes);
        host.setParam (id::tideShape, 3.0f);
        host.setParam (id::tideWave, 0.0f);
        host.setParam (id::tideFilter, 0.0f);
        host.processRange (y, 20011, 48000 - 20011, sizes);
        return y;
    };
    for (float sync : { 1.0f, 0.0f })
    {
        CAPTURE (sync);
        const auto ref = run ({}, sync);
        CHECK (bitIdentical (ref, run ({}, sync)));
        // The host reports its position once per block, so other partitions round it differently
        // in the last bits: equal to far below audibility instead of bit for bit.
        std::mt19937 rng (5);
        std::uniform_int_distribution<int> dist (1, 900);
        for (const auto& sizes : { std::function<int()> ([&] { return dist (rng); }), std::function<int()> ([] { return 1; }) })
        {
            const auto other = run (sizes, sync);
            float diff = 0.0f;
            for (int i = 0; i < 48000; ++i)
                diff = std::max (diff, std::abs (ref.getSample (0, i) - other.getSample (0, i)));
            CHECK (diff < 1.0e-6f);
        }
    }
}

TEST_CASE ("TIDE with every depth at 0 is a bit-exact null", "[tide][null]")
{
    TestHost host;
    host.setParam (id::tideOn, 1.0f);
    host.setParam (id::tideVolume, 0.0f);
    host.proc->getState().getRawParameterValue (id::tidePan)->store (-7.6e-6f);   // arm64 residue (D-027)
    host.prepare (sr, 512);
    const auto in = makeTestSignal (2, 24000, sr, 3);
    auto y = in;
    host.process (y);
    CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
}

TEST_CASE ("TIDE destinations: pan keeps the power, the filter opens on the beat, Wave moves the drive", "[tide]")
{
    SECTION ("pan")
    {
        TestHost host;
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::tideOn, 1.0f);
        host.setParam (id::tideVolume, 0.0f);
        host.setParam (id::tidePan, 100.0f);
        host.setParam (id::tideRate, rate4);
        host.prepare (sr, 512);
        auto y = constant (2, 60000, 0.5f);
        host.process (y);
        float lo = 1.0f, hi = 0.0f;
        for (int i = 100; i < 60000; ++i)
        {
            const float l = y.getSample (0, i), r = y.getSample (1, i);
            REQUIRE (std::abs (l * l + r * r - 0.5f) < 1.0e-5f);
            lo = std::min (lo, l);
            hi = std::max (hi, l);
        }
        CHECK (lo < 0.01f);
        CHECK (hi > 0.70f);
    }
    SECTION ("filter types and slopes")
    {
        // The LFO is held near its crest (4 bars per cycle), so the cutoff is base x 2^(4 x depth).
        auto gainAt = [] (double f, float type, float slope)
        {
            TestHost host;
            host.setParam (id::limiterOn, 0.0f);
            host.setParam (id::tideOn, 1.0f);
            host.setParam (id::tideVolume, 0.0f);
            host.setParam (id::tideFilter, 25.0f);       // one octave up at the crest
            host.setParam (id::tideCutoff, 1000.0f);     // -> 2 kHz
            host.setParam (id::tideResonance, 0.0f);
            host.setParam (id::tideFilterType, type);
            host.setParam (id::tideFilterSlope, slope);
            host.setParam (id::tideRate, 10.0f);
            host.prepare (sr, 512);
            auto y = sine (2, 9600, f, 0.1, sr);
            host.process (y);
            return toDb (toneAmplitude (y.getReadPointer (0) + 2400, 7200, f, sr) / 0.1);
        };
        CHECK_THAT (gainAt (200.0, 0.0f, 0.0f), WithinAbs (0.0, 0.2));
        CHECK_THAT (gainAt (2000.0, 0.0f, 0.0f), WithinAbs (-3.0, 0.6));
        CHECK_THAT (gainAt (8000.0, 0.0f, 0.0f), WithinAbs (-24.5, 2.0));   // 2 octaves x 12 dB (warped)
        CHECK (gainAt (8000.0, 0.0f, 1.0f) < -46.0);
        CHECK_THAT (gainAt (8000.0, 2.0f, 0.0f), WithinAbs (0.0, 0.3));
        CHECK (gainAt (500.0, 2.0f, 1.0f) < -44.0);
        CHECK_THAT (gainAt (2000.0, 1.0f, 0.0f), WithinAbs (0.0, 0.3));
        CHECK (gainAt (200.0, 1.0f, 0.0f) < -15.0);
    }
    SECTION ("wave drive")
    {
        // Harmonics of a saturated sine: stronger at the crest of the LFO than at its trough.
        TestHost host (1, 1, sr, 512);
        tremolo (host, 0.0f, rateBar);
        host.setParam (id::tideVolume, 0.0f);
        host.setParam (id::tideWave, 100.0f);
        host.setParam (id::waveOn, 1.0f);
        host.setParam (id::waveCurve, 1.0f);
        host.setParam (id::waveDrive, 12.0f);
        host.prepare (sr, 512);
        const int bar = static_cast<int> (4 * beatSamples);
        auto y = sine (1, 2 * bar + 8000, 220.0, 0.25, sr);
        host.process (y);
        auto thirdDb = [&] (int centre)
        {
            const float* x = y.getReadPointer (0) + centre - 4000;
            return toDb (toneAmplitude (x, 8000, 660.0, sr) / toneAmplitude (x, 8000, 220.0, sr));
        };
        CHECK (thirdDb (bar) > thirdDb (bar + bar / 2) + 6.0);
    }
}

TEST_CASE ("TIDE: no clicks when its settings change, no allocations, mono works", "[tide][realtime]")
{
    TestHost host (1, 1, sr, 256);
    tremolo (host, 0.0f, rate2);
    host.setParam (id::tideFilter, 40.0f);
    host.setParam (id::waveOn, 1.0f);
    host.setParam (id::tideWave, 50.0f);
    host.prepare (sr, 256);
    auto y = sine (1, 120000, 220.0, 0.25, sr);
    const std::vector<std::pair<const char*, float>> changes {
        { id::tideShape, 2.0f }, { id::tideRate, 5.0f }, { id::tideFilterType, 2.0f }, { id::tideFilterSlope, 1.0f },
        { id::tideSync, 0.0f }, { id::tideVolume, -70.0f }, { id::tideFilter, 0.0f }, { id::tideWave, 0.0f }, { id::tideOn, 0.0f },
    };
    int pos = 12000;
    host.processRange (y, 0, pos);
    for (const auto& [pid, v] : changes)
    {
        host.setParam (pid, v);
        ScopedAllocCounter guard;
        host.processRange (y, pos, 12000);
        CHECK (guard.allocations() == 0);
        pos += 12000;
    }
    for (int i = 0; i < 120000; ++i)
        REQUIRE (std::isfinite (y.getSample (0, i)));
    CHECK (maxSecondDifference (y.getReadPointer (0), 3000, 120000) < 0.02);
}

TEST_CASE ("TIDE bars: odd meters keep the downbeat, a new time signature does not step", "[tide][sync]")
{
    SECTION ("7/8 with swing: every downbeat is a crest")
    {
        TestHost host;
        tremolo (host, 0.0f, rateBar);
        host.setParam (id::tideSwing, 50.0f);
        host.playHead.sigNum = 7;
        host.playHead.sigDen = 8;
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        const double bar = 3.5 * beatSamples;
        const int n = static_cast<int> (4.5 * bar);
        auto y = constant (2, n + lat, 0.5f);
        host.process (y);
        for (int k = 1; k <= 4; ++k)
            CHECK (lfoAt (y, lat, static_cast<int> (std::lround (k * bar))) > 0.9999);
    }
    for (float rate : { 9.0f, 10.0f })   // 2 and 4 bars
    {
        CAPTURE (rate);
        TestHost host;
        tremolo (host, 0.0f, rate);
        host.playHead.ppq = 11.0;
        host.prepare (sr, 64);
        auto y = constant (2, 96000, 0.5f);
        const int change = static_cast<int> (beatSamples) / 64 * 64;
        host.processRange (y, 0, change);
        host.playHead.sigNum = 3;
        host.processRange (y, change, 96000 - change);
        float step = 0.0f;
        for (int i = 200; i < 96000; ++i)
            step = std::max (step, std::abs (y.getSample (0, i) - y.getSample (0, i - 1)));
        CHECK (step < 0.004f);
    }
}

TEST_CASE ("TIDE: switches while it modulates do not click, and Depth scales every destination", "[tide]")
{
    SECTION ("auto-gain toggled while the drive is modulated")
    {
        for (float curve : { 0.0f, 1.0f })
        {
            CAPTURE (curve);
            TestHost host (1, 1, sr, 256);
            tremolo (host, 0.0f, rate2);
            host.setParam (id::tideVolume, 0.0f);
            host.setParam (id::tideWave, 1.0f);
            host.setParam (id::waveOn, 1.0f);
            host.setParam (id::waveCurve, curve);
            host.setParam (id::waveDrive, 24.0f);
            host.prepare (sr, 256);
            auto y = sine (1, 72000, 220.0, 0.02, sr);
            host.processRange (y, 0, 36055);
            host.setParam (id::waveAutoGain, 0.0f);
            host.processRange (y, 36055, 72000 - 36055);
            const float* x = y.getReadPointer (0);
            const double steady = std::max (maxSecondDifference (x, 24000, 36000), maxSecondDifference (x, 60000, 72000));
            CHECK (maxSecondDifference (x, 36055, 40000) < 1.5 * steady + 1.0e-4);
        }
    }
    SECTION ("filter depth automated through 0 % keeps filtering")
    {
        TestHost host (1, 1, sr, 128);
        tremolo (host, 0.0f, 10.0f);
        host.setParam (id::tideVolume, 0.0f);
        host.setParam (id::tideFilter, 10.0f);
        host.setParam (id::tideCutoff, 200.0f);
        host.setParam (id::tideResonance, 0.0f);
        host.prepare (sr, 128);
        auto y = sine (1, 48000, 5000.0, 0.5, sr);
        host.processRange (y, 0, 24000);
        host.setParam (id::tideFilter, 0.0f);
        host.processRange (y, 24000, 1280);
        host.setParam (id::tideFilter, -10.0f);
        host.processRange (y, 25280, 48000 - 25280);
        CHECK (toDb (y.getMagnitude (0, 12000, 36000) / 0.5) < -40.0);
    }
    SECTION ("depth 0 is a null")
    {
        TestHost host;
        tremolo (host, 3.0f, rate2);
        host.setParam (id::tideFilter, 50.0f);
        host.setParam (id::tidePan, 50.0f);
        host.setParam (id::tideDepth, 0.0f);
        host.prepare (sr, 512);
        const auto in = makeTestSignal (2, 24000, sr, 4);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
    SECTION ("free mode: Wave's LFO stays in phase with TIDE's after a rate change")
    {
        auto run = [] (bool early)
        {
            TestHost host (1, 1, sr, 512);
            tremolo (host, 0.0f, rate2);
            host.setParam (id::tideVolume, 0.0f);
            host.setParam (id::tideSync, 0.0f);
            host.setParam (id::waveOn, 1.0f);
            host.setParam (id::tideWave, early ? 80.0f : 0.0f);
            host.prepare (sr, 512);
            auto y = sine (1, 144384, 220.0, 0.1, sr);
            host.processRange (y, 0, 38400);
            host.setParam (id::tideRateHz, 1.7f);
            host.processRange (y, 38400, 38400);
            host.setParam (id::tideWave, 80.0f);
            host.processRange (y, 76800, 144384 - 76800);
            return y;
        };
        const auto a = run (true), b = run (false);
        float diff = 0.0f;   // the 400 ms auto-gain memory is the only other difference
        for (int i = 134384; i < 144384; ++i)
            diff = std::max (diff, std::abs (a.getSample (0, i) - b.getSample (0, i)));
        CHECK (diff < 0.003f);
    }
}

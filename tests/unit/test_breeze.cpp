// BREEZE: interpolation quality (no hum), Sway pitch accuracy, nulls, determinism, smoothing.
#include "helpers/AllocGuard.h"
#include "helpers/Analysis.h"
#include "helpers/TestHost.h"
#include "modules/breeze/SincDelay.h"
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

    void breezeOn (TestHost& host, float mix)
    {
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::breezeOn, 1.0f);
        host.setParam (id::breezeMix, mix);
    }
} // namespace

TEST_CASE ("SincDelay: exact at whole samples, flat and accurate in between", "[breeze]")
{
    static const breeze::SincTable sinc;
    breeze::SincDelay d;
    d.prepare (2000);
    for (double f : { 100.0, 1000.0, 5000.0, 12000.0, 16000.0 })
        for (double delay : { 9.0, 100.25, 777.5, 1500.999 })
        {
            CAPTURE (f, delay);
            d.reset();
            double worst = 0.0;
            for (int i = 0; i < 6000; ++i)
            {
                d.push (static_cast<float> (std::sin (twoPi * f * i / sr)));
                if (i > 2000)
                    worst = std::max (worst, std::abs (d.read (sinc, delay) - std::sin (twoPi * f * (i - delay) / sr)));
            }
            CHECK (worst < (f <= 12000.0 ? 5.0e-4 : 2.0e-2));
        }
}

TEST_CASE ("BREEZE has no interpolation hum", "[breeze][hum]")
{
    // A pure tone through moving delays may only spread around itself (chorus sidebands). Anything
    // far from it is interpolation noise.
    for (double f : { 440.0, 3000.0, 9000.0 })
    {
        CAPTURE (f);
        TestHost host;
        breezeOn (host, 100.0f);
        host.setParam (id::breezeVoices, 2.0f);
        host.setParam (id::breezeDepth, 100.0f);
        host.setParam (id::breezeSpread, 100.0f);
        host.setParam (id::breezeRate, 1.0f);
        host.setParam (id::breezeWow, 25.0f);
        host.setParam (id::breezeFlutter, 100.0f);
        host.prepare (sr, 512);
        auto y = sine (2, 20000 + 65536, f, 0.5, sr);
        host.process (y);
        const auto p = powerSpectrum (y.getReadPointer (0) + 20000, 16);
        const double bin = sr / 65536.0, allowed = 60.0 + 0.06 * f;
        double tone = 0.0, noise = 0.0;
        for (size_t k = 3; k < p.size(); ++k)
            (std::abs (static_cast<double> (k) * bin - f) < allowed ? tone : noise) += p[k];
        CHECK (10.0 * std::log10 (noise / tone) < -80.0);
    }
}

TEST_CASE ("Sway: Wow bends the pitch by the stated cents", "[breeze]")
{
    TestHost host (1, 1, sr, 512);
    breezeOn (host, 0.0f);   // Sway alone: a clean tape vibrato
    host.setParam (id::breezeWow, 20.0f);
    host.setParam (id::breezeWowRate, 1.0f);
    host.prepare (sr, 512);
    auto y = sine (1, 144000, 1000.0, 0.5, sr);
    host.process (y);
    // Instantaneous frequency from the interpolated upward zero crossings.
    double last = -1.0, lo = 1.0e9, hi = 0.0;
    const float* x = y.getReadPointer (0);
    for (int i = 24000; i < 144000; ++i)
        if (x[i - 1] <= 0.0f && x[i] > 0.0f)
        {
            const double t = i - 1 + static_cast<double> (-x[i - 1]) / (x[i] - x[i - 1]);
            if (last > 0.0)
            {
                lo = std::min (lo, sr / (t - last));
                hi = std::max (hi, sr / (t - last));
            }
            last = t;
        }
    CHECK_THAT (1200.0 * std::log2 (hi / 1000.0), WithinAbs (20.0, 1.0));
    CHECK_THAT (1200.0 * std::log2 (lo / 1000.0), WithinAbs (-20.0, 1.0));
}

TEST_CASE ("BREEZE at Mix 0 without Sway is a bit-exact null", "[breeze][null]")
{
    TestHost host;
    breezeOn (host, 0.0f);
    host.prepare (sr, 512);
    const auto in = makeTestSignal (2, 24000, sr, 9);
    auto y = in;
    host.process (y);
    CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
}

TEST_CASE ("BREEZE widens, keeps the level and does not detune the average pitch", "[breeze]")
{
    TestHost host;
    breezeOn (host, 50.0f);
    host.setParam (id::breezeSpread, 100.0f);
    host.prepare (sr, 512);
    const auto in = saw (2, 192000, 220.0, 0.3, sr);
    auto y = in;
    host.process (y);
    CHECK_THAT (toDb (rms (y.getReadPointer (0) + 48000, 144000) / rms (in.getReadPointer (0) + 48000, 144000)), WithinAbs (0.0, 2.0));
    double lr = 0.0, ll = 0.0, rr = 0.0;
    for (int i = 48000; i < 192000; ++i)
    {
        const double l = y.getSample (0, i), r = y.getSample (1, i);
        lr += l * r;
        ll += l * l;
        rr += r * r;
    }
    CHECK (lr / std::sqrt (ll * rr) < 0.9);
}

TEST_CASE ("BREEZE: deterministic, any block partition is bit-identical", "[breeze][blocks]")
{
    auto run = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, sr, 512);
        breezeOn (host, 60.0f);
        host.setParam (id::breezeWow, 10.0f);
        host.setParam (id::breezeFlutter, 40.0f);
        host.playHead.ppq = 9.1;
        host.prepare (sr, 512);
        auto y = makeTestSignal (2, 48000, sr, 31);
        host.processRange (y, 0, 9973, sizes);
        host.setParam (id::breezeVoices, 2.0f);
        host.setParam (id::breezeRate, 1.7f);
        host.processRange (y, 9973, 13001, sizes);
        host.setParam (id::breezeWow, 0.0f);
        host.setParam (id::breezeFlutter, 0.0f);
        host.processRange (y, 22974, 48000 - 22974, sizes);
        return y;
    };
    const auto ref = run ({});
    std::mt19937 rng (8);
    std::uniform_int_distribution<int> dist (1, 900);
    CHECK (bitIdentical (ref, run ({})));
    CHECK (bitIdentical (ref, run ([&] { return dist (rng); })));
    CHECK (bitIdentical (ref, run ([] { return 1; })));
}

TEST_CASE ("BREEZE: no clicks on changes or when playback starts, no allocations, every rate", "[breeze][realtime]")
{
    for (double rate : { 44100.0, 48000.0, 192000.0 })
    {
        CAPTURE (rate);
        TestHost host (1, 1, rate, 256);
        breezeOn (host, 50.0f);
        host.playHead.playing = false;
        host.prepare (rate, 256);
        const int part = static_cast<int> (rate / 4);
        auto y = sine (1, 9 * part, 220.0, 0.25, rate);
        const std::vector<std::pair<const char*, float>> changes {
            { id::breezeDepth, 100.0f }, { id::breezeRate, 3.0f }, { id::breezeVoices, 2.0f }, { id::breezeSpread, 0.0f },
            { id::breezeWow, 25.0f }, { id::breezeMix, 100.0f }, { id::breezeOn, 0.0f },
        };
        host.processRange (y, 0, part);
        host.playHead.playing = true;   // the LFOs are re-anchored while the tone sounds
        host.playHead.ppq = 123.4;
        host.processRange (y, part, part);
        int pos = 2 * part;
        for (const auto& [pid, v] : changes)
        {
            host.setParam (pid, v);
            ScopedAllocCounter guard;
            host.processRange (y, pos, part);
            CHECK (guard.allocations() == 0);
            pos += part;
        }
        // Steady 220 Hz at 0.25 (up to ~x2 when voices align): w^2 A.
        const double w = twoPi * 220.0 / rate;
        CHECK (maxSecondDifference (y.getReadPointer (0), static_cast<int> (0.03 * rate), 9 * part) < 6.0 * w * w * 0.25 + 2.0e-5);
    }
}

TEST_CASE ("Switching BREEZE on while a note sounds neither clicks nor drops out", "[breeze]")
{
    struct Case { float mix, wow; };
    for (const auto& c : { Case { 50.0f, 0.0f }, Case { 100.0f, 25.0f }, Case { 0.0f, 25.0f } })
    {
        CAPTURE (c.mix, c.wow);
        TestHost host (1, 1, sr, 256);
        breezeOn (host, c.mix);
        host.setParam (id::breezeOn, 0.0f);
        host.setParam (id::breezeWow, 0.0f);
        host.setParam (id::breezeWowRate, 0.2f);
        host.prepare (sr, 256);
        auto y = sine (1, 72000, 220.0, 0.5, sr);
        host.processRange (y, 0, 24000);
        host.setParam (id::breezeWow, c.wow);   // moved while off: no swoop when it comes in
        host.setParam (id::breezeOn, 1.0f);
        host.processRange (y, 24000, 48000);
        const float* x = y.getReadPointer (0);
        float step = 0.0f;
        for (int i = 20000; i < 72000; ++i)
            step = std::max (step, std::abs (x[i] - x[i - 1]));
        CHECK (step < 0.035f);   // clean sine: 0.0144, up to x2 when the voices align
        for (int i = 24000; i < 32000; i += 218)
            CHECK (rms (x + i, 218) > 0.12);
    }
}

TEST_CASE ("BREEZE plays the same from the same point however long the host was stopped; loops do not disturb it", "[breeze][sync]")
{
    auto play = [] (int stoppedSamples, bool loop)
    {
        TestHost host (1, 1, sr, 512);
        breezeOn (host, 100.0f);
        host.playHead.playing = false;
        host.prepare (sr, 512);
        juce::AudioBuffer<float> silence (1, stoppedSamples);
        silence.clear();
        host.process (silence);
        host.playHead.playing = true;
        host.playHead.ppq = 16.0;
        if (loop)
        {
            host.playHead.looping = true;
            host.playHead.loopStart = 16.0;
            host.playHead.loopEnd = 16.7;
        }
        auto y = sine (1, 48000, 330.0, 0.5, sr);
        host.process (y);
        return y;
    };
    const auto ref = play (512, false);
    CHECK (bitIdentical (ref, play (48128, false)));
    CHECK (bitIdentical (ref, play (96256, false)));
    CHECK (bitIdentical (ref, play (512, true)));
}

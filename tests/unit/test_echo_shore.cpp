// ECHO and SHORE: exact repeat times, feedback stability, decay times, spaces, ducking, send,
// tails, nulls, determinism and click-free changes.
#include "helpers/AllocGuard.h"
#include "helpers/Analysis.h"
#include "helpers/TestHost.h"
#include "modules/echo/EchoModule.h"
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
    constexpr double beatSamples = sr * 60.0 / 94.0;

    void echoOn (TestHost& host, float mix = 100.0f)
    {
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::echoOn, 1.0f);
        host.setParam (id::echoMix, mix);
        host.setParam (id::echoTone, 20000.0f);
    }

    void shoreOn (TestHost& host, float space, float decay, float mix = 100.0f)
    {
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::shoreOn, 1.0f);
        host.setParam (id::shoreSpace, space);
        host.setParam (id::shoreDecay, decay);
        host.setParam (id::shoreMix, mix);
        host.setParam (id::shorePreDelay, 0.0f);
    }

    juce::AudioBuffer<float> impulse (int channels, int n, float v = 0.5f)
    {
        juce::AudioBuffer<float> b (channels, n);
        b.clear();
        for (int c = 0; c < channels; ++c)
            b.setSample (c, 0, v);
        return b;
    }

    int peakNear (const float* x, int centre, int radius)
    {
        int best = centre - radius;
        for (int i = centre - radius; i <= centre + radius; ++i)
            if (std::abs (x[i]) > std::abs (x[best]))
                best = i;
        return best;
    }

    double energy (const juce::AudioBuffer<float>& b, int from, int to)
    {
        double e = 0.0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = from; i < to; ++i)
                e += static_cast<double> (b.getSample (c, i)) * b.getSample (c, i);
        return e;
    }

    /** RT60 from the Schroeder integral, fitted between -5 and -35 dB. */
    double rt60 (const juce::AudioBuffer<float>& b, int start)
    {
        const int n = b.getNumSamples();
        std::vector<double> tail (static_cast<size_t> (n + 1), 0.0);
        for (int i = n - 1; i >= 0; --i)
            tail[static_cast<size_t> (i)] = tail[static_cast<size_t> (i + 1)] + std::pow (b.getSample (0, i), 2.0) + std::pow (b.getSample (1, i), 2.0);
        const double total = tail[static_cast<size_t> (start)];
        int a = start, z = start;
        while (tail[static_cast<size_t> (a)] > total * std::pow (10.0, -0.5)) ++a;
        while (tail[static_cast<size_t> (z)] > total * std::pow (10.0, -3.5)) ++z;
        return 2.0 * (z - a) / sr;
    }
} // namespace

TEST_CASE ("ECHO repeats land on the sample, synced and free, at the stated feedback", "[echo][sync]")
{
    struct Case { float sync, division, ms; double samples; };
    for (const auto& c : { Case { 1, 5, 0, 0.75 * beatSamples }, Case { 1, 3, 0, beatSamples / 3.0 }, Case { 1, 12, 0, 4.0 * beatSamples },
                           Case { 0, 0, 250.0f, 12000.0 }, Case { 0, 0, 10.0f, 480.0 } })
    {
        CAPTURE (c.sync, c.division, c.ms);
        TestHost host;
        echoOn (host);
        host.setParam (id::echoSync, c.sync);
        host.setParam (id::echoTime, c.division);
        host.setParam (id::echoTimeMs, c.ms);
        host.setParam (id::echoFeedback, 50.0f);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        auto y = impulse (2, static_cast<int> (3.5 * c.samples) + 400);
        host.process (y);
        const float* x = y.getReadPointer (0);
        CHECK (x[lat] == 0.5f);
        for (int k = 1; k <= 3; ++k)
        {
            CAPTURE (k);
            CHECK (std::abs (peakNear (x, lat + static_cast<int> (std::lround (k * c.samples)), 100) - lat - k * c.samples) <= 1.0);
        }
        // Energy of each repeat: feedback 50 % = -6 dB per repeat (the 20 Hz high-pass is negligible).
        auto repeat = [&] (int k) { const int m = lat + static_cast<int> (k * c.samples); return energy (y, m - 100, m + 100); };
        CHECK_THAT (10.0 * std::log10 (repeat (2) / repeat (1)), WithinAbs (-6.0, 1.0));
    }
}

TEST_CASE ("ECHO: ping-pong alternates sides; the send decides what reaches SHORE", "[echo]")
{
    SECTION ("ping-pong")
    {
        TestHost host;
        echoOn (host);
        host.setParam (id::echoSync, 0.0f);
        host.setParam (id::echoTimeMs, 100.0f);
        host.setParam (id::echoFeedback, 70.0f);
        host.setParam (id::echoPingPong, 1.0f);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        auto y = impulse (2, 24000);
        host.process (y);
        for (int k = 1; k <= 4; ++k)
        {
            const int at = lat + 4800 * k;
            const float l = y.getMagnitude (0, at - 50, 100), r = y.getMagnitude (1, at - 50, 100);
            CAPTURE (k, l, r);
            CHECK ((k % 2 == 1 ? l > 100.0f * r : r > 100.0f * l));
        }
    }
    SECTION ("send")
    {
        auto reverbOfEchoes = [] (float send)
        {
            TestHost host;
            echoOn (host);
            shoreOn (host, 3.0f, 1.0f);
            host.setParam (id::echoSync, 0.0f);
            host.setParam (id::echoTimeMs, 1500.0f);
            host.setParam (id::echoFeedback, 0.0f);
            host.setParam (id::echoSend, send);
            host.prepare (sr, 512);
            auto y = impulse (2, 96000);
            host.process (y);
            return energy (y, 72000 + 2000, 96000);   // after the single repeat at 1.5 s
        };
        const double full = reverbOfEchoes (100.0f), half = reverbOfEchoes (50.0f), none = reverbOfEchoes (0.0f);
        CHECK_THAT (10.0 * std::log10 (half / full), WithinAbs (-6.0, 0.7));
        CHECK (none < full * 1.0e-4);
    }
}

TEST_CASE ("ECHO Dub at 95 % feedback stays bounded for a minute with a hot input", "[echo][robustness]")
{
    TestHost host;
    echoOn (host);
    host.setParam (id::echoMode, 2.0f);
    host.setParam (id::echoTime, 1.0f);
    host.setParam (id::echoFeedback, 95.0f);
    host.setParam (id::inputGain, 12.0f);
    host.prepare (sr, 512);
    auto y = makeTestSignal (2, 48000 * 5, sr, 2);
    for (int part = 0; part < 12; ++part)   // 60 s: the same 5 s of loud signal over and over
    {
        auto b = y;
        host.process (b);
        const float peak = b.getMagnitude (0, b.getNumSamples());
        CAPTURE (part);
        REQUIRE (std::isfinite (peak));
        CHECK (peak < 2.0f + 4.0f * 0.7f);   // loop ceiling (+6 dBFS) on top of the direct signal
    }
}

TEST_CASE ("SHORE decays in the stated time in every space", "[shore]")
{
    for (float space : { 0.0f, 1.0f, 2.0f, 3.0f })
        for (float decay : { 0.6f, 2.5f })
        {
            CAPTURE (space, decay);
            TestHost host;
            shoreOn (host, space, decay);
            host.setParam (id::shoreDamping, 0.0f);
            host.prepare (sr, 512);
            auto y = impulse (2, static_cast<int> (sr * (1.3 * decay + 0.3)));
            host.process (y);
            const double measured = rt60 (y, host.proc->getLatencySamples() + 2400);
            CHECK (measured > 0.85 * decay);
            CHECK (measured < 1.15 * decay);
        }
}

TEST_CASE ("SHORE spaces: Open Air has less early energy and fewer lows than Cabana, Cove is the darkest", "[shore]")
{
    auto response = [] (float space)
    {
        TestHost host;
        shoreOn (host, space, 1.5f);
        host.prepare (sr, 512);
        auto y = impulse (2, 96000);
        host.process (y);
        y.applyGain (0, host.proc->getLatencySamples() + 1, 0.0f);   // drop the direct impulse
        return y;
    };
    std::array<juce::AudioBuffer<float>, 4> y;
    for (int s = 0; s < 4; ++s)
        y[static_cast<size_t> (s)] = response (static_cast<float> (s));
    auto earlyShare = [] (const juce::AudioBuffer<float>& b) { return energy (b, 0, 2400) / energy (b, 0, 96000); };
    CHECK (earlyShare (y[0]) < 0.5 * earlyShare (y[1]));

    auto share = [] (const juce::AudioBuffer<float>& b, double lo, double hi)
    {
        const auto p = powerSpectrum (b.getReadPointer (0), 16);
        double in = 0.0, all = 0.0;
        for (size_t k = 1; k < p.size(); ++k)
        {
            const double f = static_cast<double> (k) * sr / 65536.0;
            all += p[k];
            if (f >= lo && f < hi)
                in += p[k];
        }
        return in / all;
    };
    CHECK (share (y[0], 20.0, 150.0) < 0.5 * share (y[1], 20.0, 150.0));
    CHECK (share (y[2], 5000.0, 20000.0) < share (y[1], 5000.0, 20000.0));
    CHECK (share (y[3], 5000.0, 20000.0) > share (y[1], 5000.0, 20000.0));
}

TEST_CASE ("ECHO and SHORE: Mix 0 is a bit-exact null, tails ring after switching off, ducking lowers only the effect", "[echo][shore]")
{
    SECTION ("null")
    {
        TestHost host;
        echoOn (host, 0.0f);
        shoreOn (host, 1.0f, 2.0f, 0.0f);
        host.prepare (sr, 512);
        const auto in = makeTestSignal (2, 24000, sr, 6);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
    SECTION ("tails")
    {
        TestHost host;
        CHECK (host.proc->getTailLengthSeconds() == 0.0);
        echoOn (host);
        shoreOn (host, 2.0f, 3.0f);
        host.setParam (id::echoFeedback, 60.0f);
        host.prepare (sr, 512);
        auto y = sine (2, 24000, 300.0, 0.3, sr);
        host.process (y);
        CHECK (host.proc->getTailLengthSeconds() > 1.5 * (3.0 + 3.0));
        host.setParam (id::echoOn, 0.0f);
        host.setParam (id::shoreOn, 0.0f);
        juce::AudioBuffer<float> after (2, 48000);
        after.clear();
        host.process (after);
        CHECK (rms (after.getReadPointer (0) + 24000, 9600) > 1.0e-3);
        after.clear();
        for (int s = 0; s < 14; ++s)   // the tail ends and the modules really stop
        {
            after.clear();
            host.process (after);
        }
        CHECK (after.getMagnitude (0, 48000) == 0.0f);
        CHECK (host.proc->getTailLengthSeconds() == 0.0);
    }
    SECTION ("ducking")
    {
        for (const char* duck : { id::echoDuck, id::shoreDuck })
        {
            auto run = [duck] (float db)
            {
                TestHost host;
                duck == id::echoDuck ? echoOn (host) : shoreOn (host, 3.0f, 2.0f);
                host.setParam (id::echoTime, 7.0f);
                host.setParam (duck, db);
                host.prepare (sr, 512);
                auto y = sine (2, 96000, 440.0, 0.5, sr);
                y.clear (0, 60000, 36000);
                y.clear (1, 60000, 36000);
                auto in = delayedBy (y, host.proc->getLatencySamples());
                host.process (y);
                for (int c = 0; c < 2; ++c)
                    y.addFrom (c, 0, in, c, 0, 96000, -1.0f);   // the effect alone (both are additive)
                return y;
            };
            const auto open = run (0.0f), ducked = run (12.0f);
            const float* a = open.getReadPointer (0);
            const float* b = ducked.getReadPointer (0);
            CHECK_THAT (toDb (rms (b + 48000, 9600) / rms (a + 48000, 9600)), WithinAbs (-12.0, 0.3));   // while playing
            CHECK (toDb (rms (b + 88000, 4800) / rms (a + 88000, 4800)) > -1.0);                           // in the gap
        }
    }
}

TEST_CASE ("ECHO and SHORE: any block partition is bit-identical", "[echo][shore][blocks]")
{
    auto run = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, sr, 512);
        echoOn (host, 60.0f);
        shoreOn (host, 1.0f, 1.2f, 50.0f);
        host.setParam (id::echoMode, 1.0f);
        host.setParam (id::echoDuck, 9.0f);
        host.setParam (id::echoSend, 40.0f);
        host.setParam (id::shoreDuck, 6.0f);
        host.prepare (sr, 512);
        auto y = makeTestSignal (2, 48000, sr, 12);
        host.processRange (y, 0, 9973, sizes);
        host.setParam (id::echoMode, 0.0f);
        host.setParam (id::echoTime, 2.0f);
        host.setParam (id::shoreSpace, 2.0f);
        host.processRange (y, 9973, 13001, sizes);
        host.setParam (id::echoMode, 2.0f);
        host.setParam (id::echoPingPong, 1.0f);
        host.setParam (id::shoreSize, 90.0f);
        host.setParam (id::shorePreDelaySync, 2.0f);
        host.processRange (y, 22974, 48000 - 22974, sizes);
        return y;
    };
    const auto ref = run ({});
    std::mt19937 rng (4);
    std::uniform_int_distribution<int> dist (1, 900);
    CHECK (bitIdentical (ref, run ({})));
    CHECK (bitIdentical (ref, run ([&] { return dist (rng); })));
    CHECK (bitIdentical (ref, run ([] { return 1; })));
}

TEST_CASE ("ECHO and SHORE: changes do not click or allocate, mono and every rate work, no DC", "[echo][shore][realtime]")
{
    for (double rate : { 44100.0, 48000.0, 192000.0 })
    {
        CAPTURE (rate);
        TestHost host (1, 1, rate, 256);
        echoOn (host, 50.0f);
        shoreOn (host, 0.0f, 1.0f, 50.0f);
        host.setParam (id::echoFeedback, 40.0f);
        host.setParam (id::echoTime, 1.0f);
        host.prepare (rate, 256);
        const std::vector<std::pair<const char*, float>> changes {
            { id::echoTime, 3.0f }, { id::echoMode, 1.0f }, { id::echoTime, 1.0f }, { id::echoMode, 2.0f }, { id::echoMode, 0.0f },
            { id::echoSync, 0.0f }, { id::shoreSpace, 1.0f }, { id::shoreSpace, 3.0f }, { id::shoreSize, 100.0f }, { id::shorePreDelay, 120.0f },
            { id::shoreDecay, 4.0f }, { id::echoMix, 0.0f }, { id::shoreOn, 0.0f }, { id::shoreOn, 1.0f }, { id::echoOn, 0.0f },
        };
        const int part = static_cast<int> (rate * 0.3);
        auto y = sine (1, (static_cast<int> (changes.size()) + 2) * part, 220.0, 0.2, rate);
        for (int i = 0; i < part / 4; ++i)   // soft start: onsets of the source are not clicks of ours
            y.setSample (0, i, y.getSample (0, i) * static_cast<float> (i) / static_cast<float> (part / 4));
        host.processRange (y, 0, 2 * part);
        int pos = 2 * part;
        for (const auto& [pid, v] : changes)
        {
            host.setParam (pid, v);
            ScopedAllocCounter guard;
            host.processRange (y, pos, part);
            CHECK (guard.allocations() == 0);
            pos += part;
        }
        const double w = twoPi * 220.0 / rate;
        CHECK (maxSecondDifference (y.getReadPointer (0), 2, y.getNumSamples()) < 6.0 * w * w * 0.2 + 2.0e-4);
        CHECK (std::abs (mean (y.getReadPointer (0), y.getNumSamples())) < 1.0e-3);
    }
}

TEST_CASE ("Tape repeats stay on the grid on average, Clean follows tempo ramps without combing", "[echo][sync]")
{
    SECTION ("tape")
    {
        TestHost host;
        echoOn (host);
        host.setParam (id::echoMode, 1.0f);
        host.setParam (id::echoSync, 0.0f);
        host.setParam (id::echoTimeMs, 250.0f);
        host.setParam (id::echoFeedback, 90.0f);
        host.prepare (sr, 512);
        const int lat = host.proc->getLatencySamples();
        auto y = impulse (2, 110000);
        host.process (y);
        for (int k : { 1, 4, 8 })   // wow moves each repeat by up to 0.45 ms, in both directions
        {
            const int at = lat + 12000 * k;
            CAPTURE (k);
            CHECK (std::abs (peakNear (y.getReadPointer (0), at, 400) - at) < 24 + 22 * std::min (k, 3));
        }
    }
    SECTION ("tempo ramp")
    {
        TestHost host (1, 1, sr, 512);
        echoOn (host);
        host.setParam (id::echoFeedback, 0.0f);
        host.prepare (sr, 512);
        const auto in = sine (1, 192000, 880.0, 0.3, sr);
        auto y = in;
        for (int pos = 0; pos < 192000; pos += 512)
        {
            host.playHead.bpm = 94.0 + 10.0 * pos / sr;   // 10 BPM per second
            host.processRange (y, pos, std::min (512, 192000 - pos));
        }
        const auto dry = delayedBy (in, host.proc->getLatencySamples());
        y.addFrom (0, 0, dry, 0, 0, 192000, -1.0f);
        for (int i = 60000; i < 190000; i += 2400)
            CHECK (toDb (rms (y.getReadPointer (0) + i, 1200) / (0.3 * std::sqrt (0.5))) > -1.5);
    }
}

TEST_CASE ("Switching off: ducking stays, withheld echoes stay out, the tail fades to silence at an exact sample", "[echo][shore]")
{
    SECTION ("ducking")
    {
        for (const char* duck : { id::echoDuck, id::shoreDuck })
        {
            TestHost host;
            const bool echo = duck == id::echoDuck;
            echo ? echoOn (host) : shoreOn (host, 3.0f, 8.0f);
            host.setParam (id::echoTime, 7.0f);
            host.setParam (id::echoFeedback, 90.0f);
            host.setParam (duck, 12.0f);
            host.prepare (sr, 512);
            const auto in = sine (2, 120000, 440.0, 0.5, sr);
            auto y = in;
            host.processRange (y, 0, 72000);
            host.setParam (echo ? id::echoOn : id::shoreOn, 0.0f);
            host.processRange (y, 72000, 48000);
            const auto dry = delayedBy (in, host.proc->getLatencySamples());
            y.addFrom (0, 0, dry, 0, 0, 120000, -1.0f);
            CHECK (rms (y.getReadPointer (0) + 90000, 9600) < 1.35 * rms (y.getReadPointer (0) + 60000, 9600));
        }
    }
    SECTION ("send 0 %, SHORE off")
    {
        TestHost host;
        echoOn (host);
        shoreOn (host, 3.0f, 1.0f);
        host.setParam (id::echoMix, 30.0f);
        host.setParam (id::echoSend, 0.0f);
        host.setParam (id::echoFeedback, 60.0f);
        host.setParam (id::echoTime, 1.0f);
        auto run = [&host] (bool shore)
        {
            host.setParam (id::shoreOn, shore ? 1.0f : 0.0f);
            host.prepare (sr, 512);
            auto y = makeTestSignal (2, 144000, sr, 8);
            host.processRange (y, 0, 48000);
            host.setParam (id::shoreOn, 0.0f);
            host.processRange (y, 48000, 96000);
            return y;
        };
        auto with = run (true);
        const auto without = run (false);
        with.addFrom (0, 0, without, 0, 0, 144000, -1.0f);   // the reverb alone
        CHECK (toDb (rms (with.getReadPointer (0) + 100000, 9600) / rms (with.getReadPointer (0) + 40000, 7000)) < -45.0);
    }
    SECTION ("end of the tail")
    {
        auto run = [] (std::function<int()> sizes)
        {
            TestHost host;
            echoOn (host);
            host.setParam (id::echoSync, 0.0f);
            host.setParam (id::echoTimeMs, 50.0f);
            host.setParam (id::echoFeedback, 60.0f);
            host.prepare (sr, 512);
            auto y = makeTestSignal (2, 96000, sr, 8);
            for (int c = 0; c < 2; ++c)
                y.clear (c, 24000, 72000);
            host.processRange (y, 0, 24000, sizes);
            host.setParam (id::echoOn, 0.0f);
            host.processRange (y, 24000, 72000, sizes);
            return y;
        };
        const auto y = run ({});
        int last = 95999;
        while (last > 0 && exactlyEqual (y.getSample (0, last), 0.0f))
            --last;
        CHECK (last > 48000);
        CHECK (last < 80000);
        CHECK (y.getMagnitude (0, last - 200, 200) < 1.0e-4f);
        std::mt19937 rng (4);
        std::uniform_int_distribution<int> dist (1, 900);
        CHECK (bitIdentical (y, run ([&] { return dist (rng); })));
    }
}

TEST_CASE ("SHORE: the level does not depend on Decay, and no mode stands out", "[shore]")
{
    for (float space : { 0.0f, 1.0f, 2.0f, 3.0f })
    {
        CAPTURE (space);
        std::vector<double> levels;
        for (float decay : { 0.4f, 1.0f, 3.0f })
        {
            TestHost host;
            shoreOn (host, space, decay);
            host.prepare (sr, 512);
            juce::AudioBuffer<float> in (2, 48000 * 4);   // noise: a pure tone may sit on a mode or between two
            std::mt19937 rng (5);
            for (int i = 0; i < in.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    in.setSample (c, i, 0.4f * (static_cast<float> (rng()) / 4294967296.0f - 0.5f));
            auto y = in;
            host.process (y);
            const auto dry = delayedBy (in, host.proc->getLatencySamples());
            y.addFrom (0, 0, dry, 0, 0, y.getNumSamples(), -1.0f);
            levels.push_back (toDb (rms (y.getReadPointer (0) + 144000, 48000) / rms (in.getReadPointer (0) + 144000, 48000)));
        }
        CAPTURE (levels[0], levels[1], levels[2]);
        CHECK (*std::max_element (levels.begin(), levels.end()) - *std::min_element (levels.begin(), levels.end()) < 3.0);
        CHECK (levels[1] > -9.0);
        CHECK (levels[1] < 2.0);
    }
}

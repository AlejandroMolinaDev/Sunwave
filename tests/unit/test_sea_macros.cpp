// SEA, SOURCE profiles, the SUMMER and SUNSET macros and the eight scenes.
#include "helpers/AllocGuard.h"
#include "helpers/Analysis.h"
#include "helpers/SignalGen.h"
#include "helpers/TestHost.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>

using namespace sunwave;
using namespace sunwave::test;
using Catch::Matchers::WithinAbs;
namespace id = sunwave::params::id;

namespace
{
    constexpr double sr = 48000.0;
    constexpr double beatSamples = sr * 60.0 / 94.0;

    juce::AudioBuffer<float> source (const char* wanted, double seconds)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (seconds * sr));
        b.clear();
        for (const auto& [name, s] : standardInputs (sr))
            if (name == wanted)
                for (int i = 0; i < b.getNumSamples(); ++i)   // repeated to the requested length
                {
                    b.setSample (0, i, s.left[static_cast<size_t> (i) % s.left.size()]);
                    b.setSample (1, i, s.right[static_cast<size_t> (i) % s.right.size()]);
                }
        return b;
    }

    double loudness (const juce::AudioBuffer<float>& b, int from)
    {
        const int n = b.getNumSamples() - from;
        return toDb (std::sqrt (0.5 * (std::pow (rms (b.getReadPointer (0) + from, n), 2.0) + std::pow (rms (b.getReadPointer (1) + from, n), 2.0))));
    }

    double centroid (const juce::AudioBuffer<float>& b, int from)
    {
        double num = 0.0, den = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int start = from; start + 8192 <= b.getNumSamples(); start += 8192)
            {
                const auto p = powerSpectrum (b.getReadPointer (c) + start, 13);
                for (size_t k = 1; k < p.size(); ++k)
                {
                    num += std::sqrt (p[k]) * static_cast<double> (k) * sr / 8192.0;
                    den += std::sqrt (p[k]);
                }
            }
        return num / den;
    }

    void seaOn (TestHost& host, float levelDb = -20.0f)
    {
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::seaOn, 1.0f);
        host.setParam (id::seaLevel, levelDb);
        host.setParam (id::seaDuck, 0.0f);
    }

    juce::AudioBuffer<float> silence (double seconds)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (seconds * sr));
        b.clear();
        return b;
    }
} // namespace

TEST_CASE ("SEA: crests near the stated level, no DC, breathing like waves, breaking on the bar when synced", "[sea]")
{
    SECTION ("level and movement")
    {
        for (float distance : { 0.0f, 40.0f })
            for (float balance : { 0.0f, 100.0f })
            {
                CAPTURE (distance, balance);
                TestHost host;
                seaOn (host);
                host.setParam (id::seaTime, 5.0f);
                host.setParam (id::seaDistance, distance);
                host.setParam (id::seaBalance, balance);
                host.prepare (sr, 512);
                auto y = silence (15.0);
                host.process (y);
                double lo = 1.0, hi = 0.0;
                for (int i = 24000; i + 9600 < y.getNumSamples(); i += 4800)
                {
                    lo = std::min (lo, rms (y.getReadPointer (0) + i, 9600));
                    hi = std::max (hi, rms (y.getReadPointer (0) + i, 9600));
                }
                CHECK (toDb (hi) > -29.0);
                CHECK (toDb (hi) < -15.0);
                CHECK (toDb (hi / lo) > (balance > 50.0f ? 2.0 : 6.0));
                CHECK (std::abs (mean (y.getReadPointer (0), y.getNumSamples())) < 1.0e-4);
            }
    }
    SECTION ("sync")
    {
        TestHost host;
        seaOn (host);
        host.setParam (id::seaSync, 1.0f);
        host.setParam (id::seaBars, 0.0f);
        host.setParam (id::seaBalance, 0.0f);
        host.setParam (id::seaDistance, 0.0f);
        host.prepare (sr, 512);
        auto y = silence (12.0);
        host.process (y);
        for (int bar = 1; bar <= 3; ++bar)   // the brightness jumps when the wave breaks
        {
            const int at = static_cast<int> (4.0 * bar * beatSamples) + 60;
            auto bright = [&] (int from) { std::vector<float> d (4800); for (int i = 1; i < 4800; ++i) d[static_cast<size_t> (i)] = y.getSample (0, from + i) - y.getSample (0, from + i - 1); return rms (d.data(), 4800); };
            CAPTURE (bar);
            CHECK (bright (at + 1500) > 3.0 * bright (at - 5000));
        }
    }
}

TEST_CASE ("SEA: ducks under the synth, stays out at MIX 0, renders twice the same", "[sea][blocks]")
{
    SECTION ("ducking")
    {
        auto run = [] (float duck)
        {
            TestHost host;
            seaOn (host);
            host.setParam (id::seaDuck, duck);
            host.prepare (sr, 512);
            const auto in = sine (2, 96000, 440.0, 0.5, sr);
            auto y = in;
            host.process (y);
            const auto dry = delayedBy (in, host.proc->getLatencySamples());
            y.addFrom (0, 0, dry, 0, 0, 96000, -1.0f);
            return rms (y.getReadPointer (0) + 48000, 48000);
        };
        CHECK_THAT (toDb (run (12.0f) / run (0.0f)), WithinAbs (-12.0, 0.5));
    }
    SECTION ("mix 0")
    {
        TestHost host;
        seaOn (host, -12.0f);
        host.setParam (id::mix, 0.0f);
        host.prepare (sr, 512);
        const auto in = makeTestSignal (2, 24000, sr, 2);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
    SECTION ("deterministic")
    {
        for (float sync : { 0.0f, 1.0f })
        {
            auto run = [sync] (std::function<int()> sizes)
            {
                TestHost host;
                seaOn (host);
                host.setParam (id::seaSync, sync);
                host.playHead.ppq = 37.25;
                host.prepare (sr, 512);
                auto y = silence (2.0);
                host.process (y, sizes);
                return y;
            };
            const auto ref = run ({});
            CHECK (bitIdentical (ref, run ({})));
            const auto other = run ([] { return 77; });
            float diff = 0.0f;
            for (int i = 0; i < ref.getNumSamples(); ++i)
                diff = std::max (diff, std::abs (ref.getSample (0, i) - other.getSample (0, i)));
            CHECK (diff < 1.0e-6f);
        }
    }
}

TEST_CASE ("SUMMER: 0 % is a bit-exact null with every effect on, 30-100 % keeps the loudness", "[macros][null]")
{
    SECTION ("null")
    {
        TestHost host;
        host.proc->applyScene (1);
        for (const char* on : { id::islandOn, id::breezeOn, id::tideOn, id::echoOn, id::shoreOn, id::seaOn })
            host.setParam (on, 1.0f);
        host.setParam (id::breezeWow, 12.0f);
        host.setParam (id::tideFilter, 60.0f);
        for (const char* off : { id::waveOn, id::toneOn, id::widthOn })
            host.setParam (off, 0.0f);
        host.setParam (id::summer, 0.0f);
        host.prepare (sr, 512);
        const auto in = makeTestSignal (2, 48000, sr, 2);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
    SECTION ("loudness")
    {
        for (int scene = 1; scene <= 8; ++scene)
        {
            std::vector<double> levels;
            const auto in = source ("chords", 8.0);
            for (float summer : { 100.0f, 65.0f, 30.0f })
            {
                TestHost host;
                host.setParam (id::limiterOn, 0.0f);
                host.proc->applyScene (scene);
                host.setParam (id::summer, summer);
                host.prepare (sr, 512);
                auto y = in;
                host.process (y);
                levels.push_back (loudness (y, 96000));
            }
            CAPTURE (scene, levels[0], levels[1], levels[2]);
            CHECK (std::abs (levels[1] - levels[0]) < 2.0);
            CHECK (std::abs (levels[2] - levels[0]) < 2.0);
        }
    }
}

TEST_CASE ("SUNSET darkens step by step from 0 to 100 %", "[macros]")
{
    for (int scene : { 1, 5, 7 })
        for (const char* what : { "pluck", "chords" })
        {
            const auto in = source (what, 6.0);
            double last = 1.0e9;
            for (float sunset : { 0.0f, 20.0f, 40.0f, 60.0f, 80.0f, 100.0f })
            {
                TestHost host;
                host.proc->applyScene (scene);
                host.setParam (id::sunset, sunset);
                host.prepare (sr, 512);
                auto y = in;
                host.process (y);
                const double c = centroid (y, 48000);
                CAPTURE (scene, what, sunset, c, last);
                CHECK (c < last);
                last = c;
            }
        }
}

TEST_CASE ("Scenes: complete, respect locks and the song's settings, and a project keeps its edits", "[scenes][state]")
{
    TestHost host;
    host.setParam (id::inputGain, 3.0f);
    host.setParam (id::islandKey, 6.0f);
    host.setParam (id::echoTimeMs, 777.0f);
    host.proc->getLocks().set (id::shoreMix, true);
    host.setParam (id::shoreMix, 11.0f);
    host.setParam (id::scene, 4.0f);   // as a host automation would
    host.proc->applyPendingScene();
    auto value = [&host] (const char* pid) { return host.proc->getState().getRawParameterValue (pid)->load(); };
    CHECK (value (id::echoMode) == 2.0f);
    CHECK (value (id::shoreSpace) == 2.0f);
    CHECK_THAT (value (id::echoTimeMs), WithinAbs (350.0, 0.1));   // not part of the scene: default
    CHECK_THAT (value (id::shoreMix), WithinAbs (11.0, 0.05));     // locked
    CHECK_THAT (value (id::inputGain), WithinAbs (3.0, 0.01));     // belongs to the song
    CHECK (value (id::islandKey) == 6.0f);

    host.setParam (id::echoFeedback, 20.0f);   // edited after choosing the scene
    juce::MemoryBlock state;
    host.proc->getStateInformation (state);
    TestHost other;
    other.proc->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    other.proc->applyPendingScene();
    CHECK_THAT (other.proc->getState().getRawParameterValue (id::echoFeedback)->load(), WithinAbs (20.0, 0.05));
    CHECK (other.proc->getLocks().contains (id::shoreMix));

    // Every value in every scene exists and is inside its range.
    for (const auto& s : presets::factoryScenes())
        for (const auto& [pid, v] : s.values)
        {
            CAPTURE (s.name, pid, v);
            auto* p = host.proc->getState().getParameter (pid);
            REQUIRE (p != nullptr);
            CHECK_THAT (p->convertFrom0to1 (p->convertTo0to1 (v)), WithinAbs (v, 0.02 + 1.0e-3 * std::abs (v)));
            CHECK_FALSE (presets::belongsToSong (pid));
        }
}

TEST_CASE ("Scenes sound clearly different from each other", "[scenes]")
{
    const auto in = source ("keys", 6.0);
    std::vector<std::vector<double>> bands;
    for (int scene = 1; scene <= 8; ++scene)
    {
        TestHost host;
        host.proc->applyScene (scene);
        host.prepare (sr, 512);
        auto y = in;
        host.process (y);
        // Third-octave-like profile of mid and side, in dB.
        std::vector<double> profile;
        for (float sign : { 1.0f, -1.0f })
        {
            std::vector<float> x (131072);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = 0.5f * (y.getSample (0, 96000 + static_cast<int> (i)) + sign * y.getSample (1, 96000 + static_cast<int> (i)));
            const auto p = powerSpectrum (x.data(), 17);
            for (double f = 100.0; f < 12000.0; f *= 1.6)
            {
                double e = 1.0e-9;
                for (size_t k = static_cast<size_t> (f * 131072 / sr); k < static_cast<size_t> (1.6 * f * 131072 / sr); ++k)
                    e += p[k];
                profile.push_back (10.0 * std::log10 (e));
            }
        }
        bands.push_back (profile);
    }
    for (size_t a = 0; a < bands.size(); ++a)
        for (size_t b = a + 1; b < bands.size(); ++b)
        {
            double d = 0.0;
            for (size_t k = 0; k < bands[a].size(); ++k)
                d += std::pow (bands[a][k] - bands[b][k], 2.0) / static_cast<double> (bands[a].size());
            CAPTURE (a + 1, b + 1);
            CHECK (std::sqrt (d) > 2.5);
        }
}

TEST_CASE ("SOURCE: Vocal keeps to warm curves and tames sibilance; profiles switch without clicks or allocations", "[source][realtime]")
{
    SECTION ("curves")
    {
        auto run = [] (float profile, float curve)
        {
            TestHost host;
            host.setParam (id::source, profile);
            host.setParam (id::waveOn, 1.0f);
            host.setParam (id::waveCurve, curve);
            host.prepare (sr, 512);
            auto y = makeTestSignal (2, 24000, sr, 2);
            host.process (y);
            return y;
        };
        CHECK (bitIdentical (run (5.0f, 3.0f), run (5.0f, 0.0f)));    // Glass plays as Warm
        CHECK_FALSE (bitIdentical (run (5.0f, 1.0f), run (5.0f, 0.0f)));   // Round stays Round
    }
    SECTION ("de-esser")
    {
        auto gain = [] (double f)
        {
            TestHost host;
            host.setParam (id::source, 5.0f);
            host.setParam (id::toneOn, 1.0f);
            host.prepare (sr, 512);
            auto y = sine (2, 48000, f, 0.4, sr);
            host.process (y);
            return toDb (rms (y.getReadPointer (0) + 24000, 24000) / (0.4 * std::sqrt (0.5)));
        };
        CHECK_THAT (gain (300.0), WithinAbs (0.0, 0.1));
        CHECK (gain (8000.0) < -4.0);
    }
    SECTION ("switching")
    {
        TestHost host;
        host.proc->applyScene (1);
        host.prepare (sr, 256);
        auto y = sine (2, 96000, 220.0, 0.2, sr);
        host.processRange (y, 0, 24000);
        int pos = 24000;
        for (const auto& [pid, v] : std::vector<std::pair<const char*, float>> { { id::source, 4.0f }, { id::source, 5.0f }, { id::source, 2.0f }, { id::summer, 40.0f }, { id::sunset, 80.0f }, { id::seaOn, 1.0f } })
        {
            host.setParam (pid, v);
            ScopedAllocCounter guard;
            host.processRange (y, pos, 12000);
            CHECK (guard.allocations() == 0);
            pos += 12000;
        }
        CHECK (maxSecondDifference (y.getReadPointer (0), 2000, 96000) < 0.05);
    }
}

TEST_CASE ("SUNSET changes the colour, not the level", "[macros]")
{
    for (const char* what : { "pluck", "chords", "pad" })
    {
        const auto in = source (what, 4.0);
        std::vector<double> levels;
        for (float sunset : { 0.0f, 50.0f, 100.0f })
        {
            TestHost host;
            host.setParam (id::limiterOn, 0.0f);
            host.setParam (id::sunset, sunset);
            host.prepare (sr, 512);
            auto y = in;
            host.process (y);
            levels.push_back (loudness (y, 24000));
        }
        CAPTURE (what, levels[0], levels[1], levels[2]);
        CHECK (std::abs (levels[1] - levels[0]) < 2.0);
        CHECK (std::abs (levels[2] - levels[0]) < 2.0);
    }
}

TEST_CASE ("reset() leaves nothing behind: silence stays silent in every profile", "[source][state]")
{
    for (float profile = 0.0f; profile < 6.0f; profile += 1.0f)
    {
        CAPTURE (profile);
        TestHost host;
        host.proc->applyScene (1);
        host.setParam (id::source, profile);
        host.prepare (sr, 512);
        auto y = sine (2, 24000, 82.0, 0.5, sr);
        host.process (y);
        host.proc->reset();
        auto quiet = silence (0.5);
        host.process (quiet);
        CHECK (quiet.getMagnitude (0, quiet.getNumSamples()) < 1.0e-6f);
    }
}

TEST_CASE ("A project saved before its new scene was applied still gets it", "[scenes][state]")
{
    TestHost host;
    host.setParam (id::scene, 4.0f);   // chosen, not applied yet
    juce::MemoryBlock state;
    host.proc->getStateInformation (state);
    TestHost other;
    other.proc->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    other.proc->applyPendingScene();
    CHECK (other.proc->getState().getRawParameterValue (id::echoMode)->load() == 2.0f);
}

TEST_CASE ("SEA does not jump when playback starts", "[sea]")
{
    TestHost host;
    seaOn (host);
    host.setParam (id::seaTime, 4.0f);
    host.playHead.playing = false;
    host.prepare (sr, 512);
    auto y = silence (3.0);
    host.processRange (y, 0, 72192);
    host.playHead.playing = true;
    host.playHead.ppq = 21.0;
    host.processRange (y, 72192, y.getNumSamples() - 72192);
    double most = 0.0;
    for (int i = 48000; i < 120000; i += 480)
        most = std::max (most, std::abs (toDb (rms (y.getReadPointer (0) + i + 480, 960) / rms (y.getReadPointer (0) + i, 960))));
    CHECK (most < 8.0);
}

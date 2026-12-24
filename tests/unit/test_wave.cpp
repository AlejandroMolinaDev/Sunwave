// WAVE (phase 2): curves, harmonics, auto-gain, aliasing, latency, nulls, smoothing.
#include "helpers/Analysis.h"
#include "helpers/SignalGen.h"
#include "helpers/TestHost.h"
#include "modules/wave/AutoGainTable.h"
#include "modules/wave/WaveEngine.h"
#include "modules/wave/WaveShapers.h"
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

    struct WaveConfig
    {
        int curve = 0;                // 0 warm, 1 round, 2 fold, 3 glass
        float driveDb = 12.0f, symmetry = 0.0f, toneHz = 20000.0f, morph = 0.0f, mix = 100.0f, globalMix = 100.0f;
        bool autoGain = true, waveOn = true;
        int oversampling = 4;
    };

    void apply (TestHost& host, const WaveConfig& c)
    {
        host.setParam (id::waveOn, c.waveOn ? 1.0f : 0.0f);
        host.setParam (id::waveCurve, static_cast<float> (c.curve));
        host.setParam (id::waveDrive, c.driveDb);
        host.setParam (id::waveSymmetry, c.symmetry);
        host.setParam (id::waveTone, c.toneHz);
        host.setParam (id::waveMorph, c.morph);
        host.setParam (id::waveMix, c.mix);
        host.setParam (id::waveAutoGain, c.autoGain ? 1.0f : 0.0f);
        host.setParam (id::mix, c.globalMix);
        host.setParam (id::limiterOn, 0.0f);   // measure WAVE alone
        host.proc->setOversampling (c.oversampling);
    }

    /** Renders `input` through the plugin and returns the output re-aligned by the reported latency. */
    juce::AudioBuffer<float> render (const WaveConfig& c, const juce::AudioBuffer<float>& input, int block = 512)
    {
        TestHost host (input.getNumChannels(), input.getNumChannels(), sr, block);
        apply (host, c);
        host.prepare (sr, block);
        const int latency = host.proc->getLatencySamples();
        juce::AudioBuffer<float> io (input.getNumChannels(), input.getNumSamples() + latency);
        io.clear();
        for (int ch = 0; ch < input.getNumChannels(); ++ch)
            io.copyFrom (ch, 0, input, ch, 0, input.getNumSamples());
        host.process (io);
        juce::AudioBuffer<float> out (input.getNumChannels(), input.getNumSamples());
        for (int ch = 0; ch < input.getNumChannels(); ++ch)
            out.copyFrom (ch, 0, io, ch, latency, input.getNumSamples());
        return out;
    }

    /** Steady-state analysis window: skip 0.25 s, then 1 s (1 Hz bins). */
    constexpr int skip = 12000, window = 48000, total = skip + window + 2000;

    double harmonicDb (const juce::AudioBuffer<float>& y, double f0, int k)
    {
        return toDb (toneAmplitude (y.getReadPointer (0) + skip, window, f0 * k, sr));
    }
} // namespace

TEST_CASE ("Warm: even harmonics dominate (H2 > H3)", "[wave][harmonics]")
{
    const auto in = sine (1, total, 220.0, 0.25, sr);   // -12 dBFS
    const auto y = render ({ .curve = 0, .driveDb = 12.0f }, in);
    const double h1 = harmonicDb (y, 220.0, 1), h2 = harmonicDb (y, 220.0, 2), h3 = harmonicDb (y, 220.0, 3);
    INFO ("H1 " << h1 << "  H2 " << h2 - h1 << " dB  H3 " << h3 - h1 << " dB");
    CHECK (h2 > h3);
    CHECK (h2 - h1 > -40.0);   // clearly audible even harmonic
}

TEST_CASE ("Glass: harmonics 2..6 follow the bell weights at any level", "[wave][harmonics]")
{
    // Peak control: the signed weights keep the crest factor close to the input's (see WaveShapers.h).
    {
        const auto in = sine (1, total, 220.0, 0.25, sr);
        const auto y = render ({ .curve = 3, .driveDb = 12.0f, .autoGain = false }, in);
        CHECK (toDb (y.getMagnitude (0, skip, window) / 0.25) < 1.5);
    }
    const double amount = wave::glassAmount (12.0);
    for (double amplitude : { 0.063, 0.25, 0.7 })   // -24, -12, -3 dBFS: envelope-normalised
    {
        CAPTURE (amplitude);
        const auto in = sine (1, total, 220.0, amplitude, sr);
        const auto y = render ({ .curve = 3, .driveDb = 12.0f }, in);
        const double h1 = harmonicDb (y, 220.0, 1);
        for (int k = 2; k <= 6; ++k)
        {
            CAPTURE (k);
            const double expected = toDb (amount * std::abs (wave::glassWeights[static_cast<size_t> (k - 2)]));
            CHECK_THAT (harmonicDb (y, 220.0, k) - h1, WithinAbs (expected, 1.0));
        }
        CHECK (harmonicDb (y, 220.0, 9) - h1 < -50.0);   // nothing above the 6th harmonic
    }
}

TEST_CASE ("Round reduces the high harmonics of a bright source", "[wave][harmonics]")
{
    const auto in = saw (1, total, 220.0, 0.3, sr);
    const auto round = render ({ .curve = 1, .driveDb = 12.0f }, in);
    const auto warm = render ({ .curve = 0, .driveDb = 12.0f }, in);
    auto highRatioDb = [] (const juce::AudioBuffer<float>& b)
    {
        double hi = 0.0;
        for (int k = 10; k <= 40; ++k)
            hi += std::pow (toneAmplitude (b.getReadPointer (0) + skip, window, 220.0 * k, sr), 2.0);
        return 10.0 * std::log10 (hi) - harmonicDb (b, 220.0, 1);
    };
    const double inHi = highRatioDb (in), roundHi = highRatioDb (round), warmHi = highRatioDb (warm);
    INFO ("high/fundamental: input " << inHi << " dB, Round " << roundHi << " dB, Warm " << warmHi << " dB");
    CHECK (roundHi < inHi - 6.0);
    CHECK (roundHi < warmHi - 6.0);
}

TEST_CASE ("Fold: harmonic content grows with drive", "[wave][harmonics]")
{
    const auto in = sine (1, total, 220.0, 0.25, sr);
    double previous = -1.0;
    for (float drive : { 0.0f, 6.0f, 12.0f, 18.0f, 24.0f })
    {
        CAPTURE (drive);
        const auto y = render ({ .curve = 2, .driveDb = drive }, in);
        // Energy-weighted mean harmonic number (spectral centroid in harmonics).
        double num = 0.0, den = 0.0;
        for (int k = 1; k <= 60; ++k)
        {
            const double a = toneAmplitude (y.getReadPointer (0) + skip, window, 220.0 * k, sr);
            num += k * a * a;
            den += a * a;
        }
        const double centroid = num / den;
        INFO ("centroid " << centroid);
        CHECK (centroid > previous);
        previous = centroid;
    }
}

TEST_CASE ("Auto-gain keeps the level within +-1.5 dB", "[wave][autogain]")
{
    REQUIRE_FALSE (wave::autogain::isProvisional());
    const auto sources = standardInputs (sr);
    for (int curve = 0; curve < 4; ++curve)
        for (float drive : { 0.0f, 6.0f, 12.0f, 18.0f, 24.0f })
            for (const auto& [name, signal] : sources)
            {
                if (name == "chords")
                    continue;   // pluck, keys, pad, lead (SPEC test list)
                CAPTURE (curve, drive, name);
                juce::AudioBuffer<float> in (2, static_cast<int> (signal.left.size()));
                in.copyFrom (0, 0, signal.left.data(), in.getNumSamples());
                in.copyFrom (1, 0, signal.right.data(), in.getNumSamples());
                const auto y = render ({ .curve = curve, .driveDb = drive }, in);
                const double ratio = toDb (rms (y.getReadPointer (0), y.getNumSamples()) / rms (in.getReadPointer (0), in.getNumSamples()));
                CHECK_THAT (ratio, WithinAbs (0.0, 1.5));
            }
}

TEST_CASE ("Aliasing at 4x stays below the measured thresholds", "[wave][aliasing]")
{
    // Measured with linear-phase FIR 4x + ADAA1 (D-021, docs/DECISIONS.md D-024): worst case over
    // fundamentals 1009 / 3001 / 7001 / 10007 Hz (prime: fs is not a multiple of f0, so aliases
    // cannot hide on harmonic bins) at -6 dBFS. Thresholds = measured + 3 dB (regression guard).
    struct Case { int curve; float drive; double thresholdDb; };
    const Case cases[] = { { 0, 12.0f, -52.0 }, { 1, 12.0f, -65.0 }, { 2, 12.0f, -80.0 }, { 3, 12.0f, -84.0 },
                           { 0, 24.0f, -34.0 }, { 1, 24.0f, -56.0 }, { 2, 24.0f, -45.0 }, { 3, 24.0f, -84.0 } };
    for (const auto& c : cases)
        for (double f0 : { 1009.0, 3001.0, 7001.0, 10007.0 })
        {
            CAPTURE (c.curve, c.drive, f0);
            const auto in = sine (1, 65536 + skip + 2000, f0, 0.5, sr);
            const auto y = render ({ .curve = c.curve, .driveDb = c.drive }, in);
            const double ratio = aliasingRatioDb (y.getReadPointer (0) + skip, 16, f0, sr);
            INFO ("aliasing " << ratio << " dB");
            CHECK (ratio < c.thresholdDb);
        }
}

TEST_CASE ("WAVE latency: measured equals reported for 2x and 4x", "[wave][latency]")
{
    for (int os : { 2, 4 })
    {
        CAPTURE (os);
        // Small broadband signal (linear region of the curve): cross-correlate input and output.
        auto in = makeTestSignal (1, 24000, sr, 5);
        in.applyGain (0.01f);
        TestHost host (1, 1, sr, 512);
        apply (host, { .curve = 0, .driveDb = 0.0f, .oversampling = os });
        host.prepare (sr, 512);
        auto y = in;
        host.process (y);
        int best = -1;
        double bestCorr = -1.0;
        for (int lag = 0; lag < 200; ++lag)
        {
            double c = 0.0;
            for (int i = 4000; i < 20000; ++i)
                c += static_cast<double> (in.getSample (0, i)) * y.getSample (0, i + lag);
            if (c > bestCorr)
            {
                bestCorr = c;
                best = lag;
            }
        }
        CHECK (best == host.proc->getLatencySamples());
    }
}

TEST_CASE ("WAVE Mix 0 % and WAVE off are bit-exact nulls (latency-aligned)", "[wave][null]")
{
    const auto in = makeTestSignal (2, 24000, sr, 11);
    for (bool waveOn : { true, false })
    {
        CAPTURE (waveOn);
        TestHost host;
        apply (host, { .curve = 3, .driveDb = 24.0f, .mix = 0.0f, .waveOn = waveOn });
        host.prepare (sr, 512);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }

    // Automating WAVE Mix to 0 % ends in the exact null once the ramp and the fade are over.
    TestHost host;
    apply (host, { .curve = 0, .driveDb = 18.0f, .mix = 100.0f });
    host.prepare (sr, 512);
    auto y = in;
    host.processRange (y, 0, 4800);
    host.setParam (id::waveMix, 0.0f);
    host.processRange (y, 4800, 24000 - 4800);
    const auto expected = delayedBy (in, host.proc->getLatencySamples());
    const int settled = 4800 + 4800;   // 20 ms ramp + 30 ms fade, with margin
    for (int c = 0; c < 2; ++c)
        CHECK (std::memcmp (y.getReadPointer (c) + settled, expected.getReadPointer (c) + settled,
                            sizeof (float) * static_cast<size_t> (24000 - settled)) == 0);
}

TEST_CASE ("Morph 100 % equals Round", "[wave][morph]")
{
    const auto in = saw (1, 24000, 330.0, 0.3, sr);
    const auto morphed = render ({ .curve = 0, .driveDb = 12.0f, .morph = 100.0f }, in);
    const auto round = render ({ .curve = 1, .driveDb = 12.0f }, in);
    double maxDiff = 0.0;
    for (int i = 0; i < 24000; ++i)
        maxDiff = std::max (maxDiff, static_cast<double> (std::abs (morphed.getSample (0, i) - round.getSample (0, i))));
    CHECK (maxDiff < 1.0e-5);
}

TEST_CASE ("No clicks when WAVE parameters, the curve or the factor change", "[wave][smoothing]")
{
    const int n = 48000 * 2;
    const auto in = sine (1, n, 220.0, 0.25, sr);
    TestHost host (1, 1, sr, 256);
    apply (host, { .curve = 0, .driveDb = 6.0f });
    host.prepare (sr, 256);

    struct Event { int at; const char* param; float value; int os; };
    const std::vector<Event> events {
        { 9600, id::waveDrive, 24.0f, 0 },   { 19200, id::waveSymmetry, 0.9f, 0 }, { 28800, id::waveCurve, 3.0f, 0 },
        { 38400, id::waveTone, 1500.0f, 0 }, { 48000, id::waveMorph, 70.0f, 0 },   { 57600, id::waveCurve, 2.0f, 0 },
        { 67200, nullptr, 0.0f, 2 },         { 76800, id::waveMix, 35.0f, 0 },     { 86400, id::waveCurve, 1.0f, 0 }
    };
    auto y = in;
    int pos = 0;
    for (const auto& e : events)
    {
        host.processRange (y, pos, e.at - pos);
        pos = e.at;
        if (e.param != nullptr)
            host.setParam (e.param, e.value);
        else
            host.proc->setOversampling (e.os);
    }
    host.processRange (y, pos, n - pos);

    const int lat = host.proc->getLatencySamples();
    const float* out = y.getReadPointer (0);
    for (const auto& e : events)
    {
        CAPTURE (e.at, e.param != nullptr ? e.param : "oversampling");
        const int t = e.at + lat;
        const double before = maxSecondDifference (out, t - 960, t);
        const double after = maxSecondDifference (out, t + 2880, t + 4800);   // new steady state
        const double transition = maxSecondDifference (out, t, t + 2880);
        CHECK (transition <= 1.5 * std::max (before, after) + 1.0e-4);
    }
    CHECK (host.proc->getLatencySamples() == lat);   // factor change: same latency
}

TEST_CASE ("No DC with maximum asymmetry", "[wave][dc]")
{
    const auto in = sine (1, total, 220.0, 0.5, sr);
    for (int curve = 0; curve < 4; ++curve)
    {
        CAPTURE (curve);
        const auto y = render ({ .curve = curve, .driveDb = 24.0f, .symmetry = 1.0f }, in);
        CHECK (std::abs (mean (y.getReadPointer (0) + skip, window)) < 1.0e-3);
    }
}

TEST_CASE ("WAVE stays finite and bounded on extreme input", "[wave][robustness]")
{
    juce::AudioBuffer<float> in (2, 24000);
    for (int i = 0; i < 24000; ++i)
    {
        const float sq = (i / 50) % 2 == 0 ? 1.0f : -1.0f;
        in.setSample (0, i, sq);
        in.setSample (1, i, (i % 7) * 0.3f - 0.9f);
    }
    for (int curve = 0; curve < 4; ++curve)
        for (float sym : { -1.0f, 0.0f, 1.0f })
        {
            CAPTURE (curve, sym);
            const auto y = render ({ .curve = curve, .driveDb = 24.0f, .symmetry = sym, .autoGain = false }, in);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 24000; ++i)
                {
                    const float v = y.getSample (c, i);
                    REQUIRE (std::isfinite (v));
                    REQUIRE (std::abs (v) < 8.0f);
                }
        }
}

TEST_CASE ("Global MIX 50 % stays coherent with WAVE on (linear-phase oversampling)", "[wave][phase]")
{
    // In the linear region (-60 dBFS) WAVE is ~transparent: dry + wet at 50 % must not comb.
    for (int os : { 4, 2 })
        for (double f : { 1000.0, 5000.0, 10000.0, 15000.0, 18000.0 })
        {
            CAPTURE (os, f);
            const auto in = sine (1, total, f, 0.001, sr);
            const auto y = render ({ .curve = 0, .driveDb = 0.0f, .globalMix = 50.0f, .oversampling = os }, in);
            const double ratio = toDb (toneAmplitude (y.getReadPointer (0) + skip, window, f, sr) / 0.001);
            // ADAA's droop is compensated (4-tap linear-phase FIR): flat up to 18 kHz.
            CHECK (ratio > (os == 4 ? -0.1 : -0.35));
            CHECK (ratio < (os == 4 ? 0.1 : 0.35));
        }
}

TEST_CASE ("WAVE output does not depend on the block partition", "[wave][blocks]")
{
    auto run = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, sr, 512);
        apply (host, { .curve = 0, .driveDb = 15.0f, .morph = 30.0f });
        host.prepare (sr, 512);
        auto b = makeTestSignal (2, 48000, sr, 21);
        host.processRange (b, 0, 12000, sizes);
        host.setParam (id::waveCurve, 3.0f);
        host.processRange (b, 12000, 36000, sizes);
        return b;
    };
    const auto ref = run ({});
    std::mt19937 rng (3);
    std::uniform_int_distribution<int> dist (1, 2048);
    CHECK (bitIdentical (ref, run ([&] { return dist (rng); })));
    CHECK (bitIdentical (ref, run ([] { return 1; })));
}

TEST_CASE ("Switching 2x <-> 4x while playing: no DC thump, no level dip", "[wave][smoothing]")
{
    // Asymmetric, heavily driven: the curve makes DC that the new engine's blocker must already
    // have removed, and the auto-gain trim must carry over.
    const int n = 48000 * 3;
    const auto in = sine (1, n, 100.0, 0.5, sr);
    for (int to : { 2, 4 })
    {
        CAPTURE (to);
        TestHost host (1, 1, sr, 256);
        apply (host, { .curve = 0, .driveDb = 24.0f, .symmetry = 1.0f, .oversampling = to == 2 ? 4 : 2 });
        host.prepare (sr, 256);
        auto y = in;
        host.processRange (y, 0, 48000);
        host.proc->setOversampling (to);
        host.processRange (y, 48000, n - 48000);

        const int lat = host.proc->getLatencySamples();
        const float* out = y.getReadPointer (0) + lat;
        const double steady = rms (out + 36000, 9600);
        // 20 ms windows = 2 periods of 100 Hz: the mean is the DC, the RMS the level.
        for (int t = 48000; t < 48000 + 24000; t += 960)
        {
            CAPTURE (t);
            CHECK (std::abs (mean (out + t, 960)) < 2.0e-3);
            CHECK_THAT (toDb (rms (out + t, 960) / steady), WithinAbs (0.0, 0.25));
        }
    }
}

TEST_CASE ("Glass: no thump when a note ends (the envelope outlives the signal)", "[wave][harmonics]")
{
    // A burst, then silence: the Glass envelope holds/releases over ~150 ms after the signal is
    // gone, while the even Chebyshev terms sit at their constant part T_k(0).
    auto in = sine (1, 48000, 440.0, 0.5, sr);
    in.clear (0, 12000, 36000);
    const auto y = render ({ .curve = 3, .driveDb = 18.0f, .autoGain = false }, in);
    double peakAfter = 0.0;
    for (int i = 12000 + 240; i < 48000; ++i)   // 5 ms after the end (filter ringing)
        peakAfter = std::max (peakAfter, static_cast<double> (std::abs (y.getSample (0, i))));
    // Even harmonics always carry DC while the signal is below the held envelope; the weights'
    // signs keep it at |w2 - w4 + w6| = 0.15 of amount * envelope (it was 1.15: a 0.54 thump here).
    CHECK (peakAfter < 0.2 * wave::glassAmount (18.0) * 0.5);
}

TEST_CASE ("No click when the curve changes to or from Round with Morph up, or twice in a row", "[wave][smoothing]")
{
    // Morph blends each curve with Round before the curve crossfade; a change to Round used to
    // drop the old curve's Morph at once (a step of m * (old - round)). A second change during
    // the 30 ms fade waits for it instead of cutting the oldest curve.
    struct Case { float morph; std::vector<std::pair<int, float>> changes; };
    const std::vector<Case> cases {
        { 70.0f, { { 24055, 1.0f } } },                       // Warm -> Round at a waveform peak
        { 70.0f, { { 24055, 1.0f }, { 40055, 2.0f } } },      // ... and Round -> Fold
        { 0.0f, { { 24055, 3.0f }, { 24355, 2.0f } } },       // Warm -> Glass -> Fold within 30 ms
        { 40.0f, { { 24055, 3.0f }, { 24355, 1.0f } } },
    };
    for (const auto& cs : cases)
    {
        CAPTURE (cs.morph, cs.changes.size(), cs.changes.back().second);
        const int n = 48000;
        auto y = sine (1, n, 220.0, 0.3, sr);
        TestHost host (1, 1, sr, 128);
        apply (host, { .curve = 0, .driveDb = 12.0f, .morph = cs.morph });
        host.prepare (sr, 128);
        int pos = 0;
        for (const auto& [at, curve] : cs.changes)
        {
            host.processRange (y, pos, at - pos);
            pos = at;
            host.setParam (id::waveCurve, curve);
        }
        host.processRange (y, pos, n - pos);

        const int lat = host.proc->getLatencySamples();
        const float* out = y.getReadPointer (0);
        const int t = cs.changes.front().first + lat, tEnd = cs.changes.back().first + lat;
        const double transition = maxSecondDifference (out, t, tEnd + 2880);

        // Bound: the steady state of every curve involved (an intermediate curve can be brighter
        // than the first and the last), each rendered on its own with the same settings.
        double steady = 0.0;
        std::vector<float> curves { 0.0f };
        for (const auto& ch : cs.changes)
            curves.push_back (ch.second);
        for (float cv : curves)
        {
            const auto z = render ({ .curve = static_cast<int> (cv), .driveDb = 12.0f, .morph = cs.morph }, sine (1, 24000, 220.0, 0.3, sr));
            steady = std::max (steady, maxSecondDifference (z.getReadPointer (0), 12000, 24000));
        }
        CAPTURE (transition, steady);
        CHECK (transition <= 1.5 * steady + 1.0e-4);
    }
}

TEST_CASE ("WAVE natural latency fits the constant 60 samples at every rate", "[wave][latency]")
{
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int factorLog2 : { 1, 2 })
        {
            CAPTURE (rate, factorLog2);
            wave::WaveEngine e;
            e.prepare (rate, 512, 2, factorLog2);
            CHECK (e.naturalLatency() <= 60.0);
            // The padding must land on a whole oversampled sample.
            const double padOs = (60.0 - e.naturalLatency()) * e.factor();
            CHECK (std::abs (padOs - std::round (padOs)) < 1.0e-9);
        }
}

TEST_CASE ("Auto-gain keeps measuring a sustained hot input (above +12 dBFS)", "[wave][autogain]")
{
    // Only isolated spikes pause the measurement; a hot signal from the start must not latch it.
    const auto in = sine (1, 96000, 220.0, 0.5, sr);
    WaveConfig c { .curve = 3, .driveDb = 6.0f };
    TestHost host (1, 1, sr, 512);
    apply (host, c);
    host.setParam (id::inputGain, 24.0f);   // WAVE sees peaks of ~7.9 (+18 dBFS)
    host.prepare (sr, 512);
    auto y = in;
    host.process (y);
    const int lat = host.proc->getLatencySamples();
    const double inRms = rms (in.getReadPointer (0) + 48000, 48000) * std::pow (10.0, 24.0 / 20.0);
    const double outRms = rms (y.getReadPointer (0) + 48000 + lat, 48000 - lat);
    CHECK_THAT (toDb (outRms / inRms), WithinAbs (0.0, 1.5));
}

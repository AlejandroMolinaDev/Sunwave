// ISLAND: tuning in Key, Follow and MIDI, partials of each model, strikes, stability, key detection.
#include "helpers/AllocGuard.h"
#include "helpers/Analysis.h"
#include "helpers/SignalGen.h"
#include "helpers/TestHost.h"
#include "modules/island/IslandModule.h"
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

    void islandOn (TestHost& host, float tuning, float excite)
    {
        host.setParam (id::limiterOn, 0.0f);
        host.setParam (id::islandOn, 1.0f);
        host.setParam (id::islandTuning, tuning);
        host.setParam (id::islandExcite, excite);
        host.setParam (id::islandMix, 100.0f);
        host.setParam (id::islandDecay, 4.0f);
    }

    /** What ISLAND adds: output minus the latency-aligned input. */
    juce::AudioBuffer<float> effectOf (TestHost& host, const juce::AudioBuffer<float>& in,
                                       const std::function<void (juce::MidiBuffer&, int, int)>& midi = {})
    {
        auto y = in;
        host.process (y, {}, midi);
        const auto dry = delayedBy (in, host.proc->getLatencySamples());
        for (int c = 0; c < y.getNumChannels(); ++c)
            y.addFrom (c, 0, dry, c, 0, y.getNumSamples(), -1.0f);
        return y;
    }

    /** Frequency of the strongest spectral peak between lo and hi (parabolic, 1.37 s window). */
    double peakHz (const float* x, double lo, double hi)
    {
        const auto p = powerSpectrum (x, 16);
        const double bin = sr / 65536.0;
        size_t best = static_cast<size_t> (lo / bin);
        for (size_t k = best; k < static_cast<size_t> (hi / bin); ++k)
            if (p[k] > p[best])
                best = k;
        const double a = std::log (p[best - 1]), b = std::log (p[best]), c = std::log (p[best + 1]);
        return (static_cast<double> (best) + 0.5 * (a - c) / (a - 2 * b + c)) * bin;
    }

    double cents (double hz, double reference) { return 1200.0 * std::log2 (hz / reference); }

    juce::AudioBuffer<float> hit (int n, double hz, double amplitude = 0.6)   // short decaying blip after 0.1 s
    {
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        for (int i = 4800; i < n; ++i)
            for (int c = 0; c < 2; ++c)
                b.setSample (c, i, static_cast<float> (amplitude * std::exp (-(i - 4800) / 4000.0) * std::sin (twoPi * hz * (i - 4800) / sr)));
        return b;
    }
} // namespace

TEST_CASE ("ISLAND Key: resonances are notes of the scale within 5 cents", "[island]")
{
    for (int scale = 0; scale < island::numScales; ++scale)
    {
        CAPTURE (scale);
        TestHost host;
        islandOn (host, 1.0f, 1.0f);
        host.setParam (id::islandKey, 6.0f);   // F#
        host.setParam (id::islandScale, static_cast<float> (scale));
        host.setParam (id::islandModel, 1.0f);
        host.prepare (sr, 512);
        juce::AudioBuffer<float> noise (2, 48000 + 65536);
        std::mt19937 rng (1);
        noise.clear();   // one second of noise, then the resonators ring alone
        for (int i = 0; i < 47000; ++i)
            for (int c = 0; c < 2; ++c)
                noise.setSample (c, i, (static_cast<float> (rng()) / 4294967296.0f - 0.5f) * 0.6f);
        const auto y = effectOf (host, noise);
        for (int v = 0; v < 4; ++v)
        {
            const int note = 54 + island::scaleChord[static_cast<size_t> (scale)][static_cast<size_t> (v)];
            CAPTURE (note);
            CHECK (island::inScale (note, 6, scale));
            const double hz = island::noteToHz (note);
            CHECK (std::abs (cents (peakHz (y.getReadPointer (0) + 48000, hz * 0.975, hz * 1.025), hz)) < 5.0);
        }
    }
}

TEST_CASE ("ISLAND Follow: the resonator locks to the source within 10 cents", "[island]")
{
    for (double f : { 82.4, 220.0, 233.7, 659.3, 1318.5 })
    {
        CAPTURE (f);
        TestHost host;
        islandOn (host, 0.0f, 0.0f);
        host.prepare (sr, 512);
        auto in = hit (4800 + 9600 + 65536, f);
        for (int i = 4800; i < 9600; ++i)   // hold the note 100 ms so its pitch is clear, then stop
            for (int c = 0; c < 2; ++c)
                in.setSample (c, i, static_cast<float> (0.5 * std::sin (twoPi * f * (i - 4800) / sr)));
        for (int c = 0; c < 2; ++c)
            in.clear (c, 9600, in.getNumSamples() - 9600);
        const auto y = effectOf (host, in);
        CHECK (std::abs (cents (peakHz (y.getReadPointer (0) + 14400, f * 0.9, f * 1.1), f)) < 10.0);
    }
}

TEST_CASE ("ISLAND MIDI: voices follow the notes at their sample, Hold keeps them", "[island][midi]")
{
    for (float hold : { 0.0f, 1.0f })
    {
        CAPTURE (hold);
        TestHost host;
        islandOn (host, 2.0f, 0.0f);
        host.setParam (id::islandHold, hold);
        host.prepare (sr, 512);
        auto midi = [] (juce::MidiBuffer& m, int start, int len)
        {
            auto at = [&] (int time, const juce::MidiMessage& msg) { if (time >= start && time < start + len) m.addEvent (msg, time - start); };
            at (4700, juce::MidiMessage::noteOn (1, 57, 0.8f));
            at (4700, juce::MidiMessage::noteOn (1, 64, 0.8f));
            at (30000, juce::MidiMessage::noteOff (1, 57));
            at (30000, juce::MidiMessage::noteOff (1, 64));
        };
        const auto y = effectOf (host, hit (4800 + 4800 + 65536, 1000.0), midi);
        for (int note : { 57, 64 })
        {
            const double hz = island::noteToHz (note);
            CAPTURE (note);
            CHECK (std::abs (cents (peakHz (y.getReadPointer (0) + 9600, hz * 0.95, hz * 1.05), hz)) < 5.0);
        }
        // A second attack after the keys are up strikes only what Hold kept.
        const auto again = effectOf (host, hit (4800 + 65536, 1000.0));
        const double a = rms (y.getReadPointer (0) + 9600, 9600), b = rms (again.getReadPointer (0) + 9600, 9600);
        CHECK ((hold > 0.5f ? b > 0.7 * a : b < 0.4 * a));
    }
}

TEST_CASE ("ISLAND models: partials at the documented ratios, Marimba damps its highs", "[island]")
{
    for (int model = 0; model < island::numModels; ++model)
    {
        TestHost host;
        islandOn (host, 2.0f, 0.0f);
        host.setParam (id::islandModel, static_cast<float> (model));
        host.setParam (id::islandBrightness, 100.0f);
        host.prepare (sr, 512);
        const auto y = effectOf (host, hit (4800 + 2400 + 65536, 3000.0), [] (juce::MidiBuffer& m, int start, int)
        {
            if (start == 0)
                m.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
        });
        const auto& shape = island::modelShapes[static_cast<size_t> (model)];
        for (size_t k = 0; k < 4; ++k)
        {
            const double hz = 220.0 * shape.ratio[k];
            CAPTURE (model, k);
            CHECK (std::abs (cents (peakHz (y.getReadPointer (0) + 7200, hz * 0.96, hz * 1.04), hz)) < 6.0);
        }
    }
}

TEST_CASE ("ISLAND strikes on attacks only, stays bounded at full excitation, and can be null", "[island][robustness]")
{
    SECTION ("a steady tone does not strike, an attack does")
    {
        TestHost host;
        islandOn (host, 1.0f, 0.0f);
        host.setParam (id::islandDecay, 0.2f);
        host.prepare (sr, 512);
        auto in = sine (2, 144000, 220.0, 0.3, sr);
        for (int c = 0; c < 2; ++c)
            in.applyGain (c, 96000, 48000, 1.0f);
        const auto y = effectOf (host, in);
        CHECK (y.getMagnitude (0, 0, 9600) > 0.05f);
        CHECK (y.getMagnitude (0, 48000, 96000) < 1.0e-4f);
    }
    SECTION ("full excitation")
    {
        for (float model : { 0.0f, 3.0f })
            for (float excite : { 0.0f, 1.0f })
            {
                TestHost host;
                islandOn (host, 1.0f, excite);
                host.setParam (id::islandModel, model);
                host.setParam (id::islandSensitivity, 100.0f);
                host.setParam (id::islandBrightness, 100.0f);
                host.setParam (id::inputGain, 24.0f);
                host.prepare (sr, 512);
                auto in = makeTestSignal (2, 240000, sr, 3);
                const auto y = effectOf (host, in);   // (the input gain makes this "wet + dry", still bounded)
                const float peak = y.getMagnitude (0, y.getNumSamples());
                CHECK (std::isfinite (peak));
                CHECK (peak < 2.0f + 0.65f * 17.0f);
            }
    }
    SECTION ("Mix 0")
    {
        TestHost host;
        islandOn (host, 0.0f, 1.0f);
        host.setParam (id::islandMix, 0.0f);
        host.prepare (sr, 512);
        const auto in = makeTestSignal (2, 24000, sr, 3);
        auto y = in;
        host.process (y);
        CHECK (bitIdentical (y, delayedBy (in, host.proc->getLatencySamples())));
    }
}

TEST_CASE ("ISLAND: any block partition is bit-identical, MIDI included", "[island][blocks][midi]")
{
    auto run = [] (std::function<int()> sizes, float tuning)
    {
        TestHost host (2, 2, sr, 512);
        islandOn (host, tuning, 0.0f);
        host.prepare (sr, 512);
        juce::AudioBuffer<float> y (2, 60000);
        const auto pluck = standardInputs (sr)[0].signal;
        for (int i = 0; i < 60000; ++i)
        {
            y.setSample (0, i, pluck.left[static_cast<size_t> (i)]);
            y.setSample (1, i, pluck.right[static_cast<size_t> (i)]);
        }
        host.process (y, sizes, [] (juce::MidiBuffer& m, int start, int len)
        {
            for (int k = 0; k < 12; ++k)
                for (bool on : { true, false })
                    if (const int time = k * 4999 + (on ? 7 : 4000); time >= start && time < start + len)
                        m.addEvent (on ? juce::MidiMessage::noteOn (1, 50 + 3 * k, 0.7f) : juce::MidiMessage::noteOff (1, 50 + 3 * k), time - start);
        });
        return y;
    };
    for (float tuning : { 0.0f, 1.0f, 2.0f })
    {
        CAPTURE (tuning);
        const auto ref = run ({}, tuning);
        std::mt19937 rng (6);
        std::uniform_int_distribution<int> dist (1, 900);
        CHECK (bitIdentical (ref, run ([&] { return dist (rng); }, tuning)));
        CHECK (bitIdentical (ref, run ([] { return 1; }, tuning)));
    }
}

TEST_CASE ("ISLAND: changes do not click or allocate, mono and every rate work", "[island][realtime]")
{
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        CAPTURE (rate);
        TestHost host (1, 1, rate, 256);
        islandOn (host, 1.0f, 1.0f);
        host.prepare (rate, 256);
        const std::vector<std::pair<const char*, float>> changes {
            { id::islandKey, 2.0f }, { id::islandScale, 3.0f }, { id::islandModel, 1.0f }, { id::islandOctave, 2.0f }, { id::islandTuning, 0.0f },
            { id::islandDecay, 0.3f }, { id::islandBrightness, 90.0f }, { id::islandExcite, 0.0f }, { id::islandMix, 20.0f }, { id::islandOn, 0.0f },
        };
        const int part = static_cast<int> (rate * 0.2);
        auto y = sine (1, (static_cast<int> (changes.size()) + 1) * part, 220.0, 0.1, rate);
        host.processRange (y, 0, part);
        int pos = part;
        for (const auto& [pid, v] : changes)
        {
            host.setParam (pid, v);
            ScopedAllocCounter guard;
            host.processRange (y, pos, part);
            CHECK (guard.allocations() == 0);
            pos += part;
        }
        float step = 0.0f;
        for (int i = part / 2; i < y.getNumSamples(); ++i)
            step = std::max (step, std::abs (y.getSample (0, i) - y.getSample (0, i - 1)));
        CHECK (step < 0.03f * static_cast<float> (48000.0 / rate) + 0.01f);
    }
}

TEST_CASE ("Listen finds the key of a chord progression", "[island][key]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        CAPTURE (rate);
        TestHost host (2, 2, rate, 512);
        auto& listener = host.proc->getKeyListener();
        CHECK (listener.finish().root == -1);   // nothing recorded
        for (const auto& [name, s] : standardInputs (rate))
            if (name == "chords")
            {
                juce::AudioBuffer<float> b (2, static_cast<int> (s.left.size()));
                b.copyFrom (0, 0, s.left.data(), b.getNumSamples());
                b.copyFrom (1, 0, s.right.data(), b.getNumSamples());
                listener.start();
                host.process (b);
            }
        CHECK (listener.progress() > 0.5f);
        const auto key = listener.finish();
        CHECK (key.root == 6);   // F# minor
        CHECK (key.minor);
        host.proc->applyDetectedKey (key);
        CHECK (host.proc->getState().getRawParameterValue (id::islandKey)->load() == 6.0f);
        CHECK (host.proc->getState().getRawParameterValue (id::islandScale)->load() == 1.0f);
    }
}

namespace
{
    /** Repeated plucks (saw-like, tau 0.2 s) on the given notes. */
    juce::AudioBuffer<float> plucks (const std::vector<int>& notes, int step, double gate, double tau = 0.2)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (notes.size() + 2) * step);
        b.clear();
        for (size_t k = 0; k < notes.size(); ++k)
        {
            const double hz = island::noteToHz (notes[k]);
            const int length = static_cast<int> (gate * step);
            for (int i = 0; i < length + 480; ++i)
            {
                const double env = std::min (1.0, i / 96.0) * std::exp (-i / (tau * sr)) * (i < length ? 1.0 : 1.0 - (i - length) / 480.0);
                double x = 0.0;
                for (int h = 1; h <= 8; ++h)
                    x += std::sin (twoPi * hz * h * i / sr) / h;
                const int at = static_cast<int> (k + 1) * step + i;
                for (int c = 0; c < 2 && at < b.getNumSamples(); ++c)
                    b.addSample (c, at, static_cast<float> (0.3 * env * x));
            }
        }
        return b;
    }

    double levelAt (const juce::AudioBuffer<float>& y, int from, int n, double hz) { return toDb (toneAmplitude (y.getReadPointer (0) + from, n, hz, sr)); }
} // namespace

TEST_CASE ("ISLAND Strike catches repeated plucks at the default sensitivity", "[island]")
{
    for (double bpm : { 95.0, 110.0, 130.0 })
        for (int divisor : { 4, 2 })
        {
            const int step = static_cast<int> (sr * 60.0 / bpm / divisor);
            TestHost host;
            islandOn (host, 2.0f, 0.0f);
            host.setParam (id::islandDecay, 0.12f);   // short: every strike shows on its own
            host.setParam (id::islandOctave, 2.0f);
            host.prepare (sr, 512);
            const std::vector<int> notes (24, 57);
            const auto y = effectOf (host, plucks (notes, step, 0.9), [] (juce::MidiBuffer& m, int start, int)
            {
                if (start == 0)
                    m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            });
            int hits = 0;
            for (size_t k = 0; k < notes.size(); ++k)
            {
                const int at = static_cast<int> (k + 1) * step + 60;
                hits += y.getMagnitude (0, at, 2400) > 3.0f * y.getMagnitude (0, at - 480, 480) + 0.02f ? 1 : 0;
            }
            CAPTURE (bpm, divisor, hits);
            CHECK (hits >= 22);
        }
}

TEST_CASE ("ISLAND strikes the note being played, not the one just left", "[island]")
{
    SECTION ("Key: first pluck")
    {
        TestHost host;
        islandOn (host, 1.0f, 0.0f);   // A minor
        host.prepare (sr, 512);
        const auto y = effectOf (host, plucks ({ 62 }, 24000, 0.9));
        CHECK (levelAt (y, 34000, 12000, island::noteToHz (62)) > levelAt (y, 34000, 12000, island::noteToHz (60)) + 20.0);
    }
    SECTION ("MIDI: note-on together with its attack")
    {
        TestHost host;
        islandOn (host, 2.0f, 0.0f);
        host.setParam (id::islandDecay, 0.3f);
        host.prepare (sr, 512);
        const auto y = effectOf (host, plucks ({ 57, 64 }, 48000, 0.9), [] (juce::MidiBuffer& m, int start, int len)
        {
            auto at = [&] (int time, const juce::MidiMessage& msg) { if (time >= start && time < start + len) m.addEvent (msg, time - start); };
            at (48000, juce::MidiMessage::noteOn (1, 57, 0.8f));
            at (95990, juce::MidiMessage::noteOff (1, 57));
            at (96000, juce::MidiMessage::noteOn (1, 64, 0.8f));
        });
        CHECK (levelAt (y, 97000, 9600, island::noteToHz (64)) > levelAt (y, 97000, 9600, island::noteToHz (57)) + 20.0);
    }
}

TEST_CASE ("ISLAND MIDI bookkeeping: notes already down, Hold phrases, stealing", "[island][midi]")
{
    struct Ev { int time; int note; bool on; };
    auto voicesAfter = [] (const std::vector<Ev>& events, float hold, int switchToMidiAt, int block)
    {
        TestHost host (2, 2, sr, block);
        islandOn (host, switchToMidiAt > 0 ? 1.0f : 2.0f, 0.0f);
        host.setParam (id::islandHold, hold);
        host.prepare (sr, block);
        juce::AudioBuffer<float> b (2, 24000);
        b.clear();
        juce::MidiBuffer midi;
        for (int pos = 0; pos < 24000; pos += block)
        {
            const int len = std::min (block, 24000 - pos);
            if (switchToMidiAt > 0 && pos >= switchToMidiAt)
                host.setParam (id::islandTuning, 2.0f);
            midi.clear();
            for (const auto& e : events)
                if (e.time >= pos && e.time < pos + len)
                    midi.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, 0.7f) : juce::MidiMessage::noteOff (1, e.note), e.time - pos);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, len);
            host.proc->processBlock (view, midi);
        }
        std::multiset<int> notes;
        for (int v = 0; v < 4; ++v)
            if (const int n = host.proc->getIsland().voiceNote (v); n >= 0)
                notes.insert (n);
        return notes;
    };
    using Notes = std::multiset<int>;
    for (int block : { 64, 512, 1024 })
    {
        CAPTURE (block);
        CHECK (voicesAfter ({ { 100, 60, true }, { 200, 64, true } }, 0.0f, 12000, block) == Notes { 60, 64 });
        // Hold: a legato line keeps only its last note, a chord stays until the next one.
        CHECK (voicesAfter ({ { 100, 60, true }, { 5000, 60, false }, { 5100, 64, true }, { 9000, 64, false }, { 9100, 67, true }, { 12000, 67, false } }, 1.0f, 0, block) == Notes { 67 });
        CHECK (voicesAfter ({ { 100, 60, true }, { 110, 64, true }, { 5000, 60, false }, { 5010, 64, false } }, 1.0f, 0, block) == Notes { 60, 64 });
        // Five keys: the last four sound; releasing one brings the first back.
        const std::vector<Ev> five { { 100, 50, true }, { 200, 53, true }, { 300, 57, true }, { 400, 60, true }, { 500, 64, true } };
        CHECK (voicesAfter (five, 0.0f, 0, block) == Notes { 53, 57, 60, 64 });
        auto four = five;
        four.push_back ({ 9000, 64, false });
        CHECK (voicesAfter (four, 0.0f, 0, block) == Notes { 50, 53, 57, 60 });
    }
}

TEST_CASE ("ISLAND: Brightness changes the colour, not the level", "[island]")
{
    for (int model = 0; model < island::numModels; ++model)
    {
        std::vector<double> levels;
        for (float bright : { 0.0f, 50.0f, 100.0f })
        {
            TestHost host;
            islandOn (host, 2.0f, 0.0f);
            host.setParam (id::islandModel, static_cast<float> (model));
            host.setParam (id::islandBrightness, bright);
            host.setParam (id::islandDecay, 1.0f);
            host.prepare (sr, 512);
            const auto y = effectOf (host, hit (24000, 400.0), [] (juce::MidiBuffer& m, int start, int)
            {
                if (start == 0)
                    m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            });
            levels.push_back (toDb (y.getMagnitude (0, 24000)));
        }
        CAPTURE (model, levels[0], levels[1], levels[2]);
        CHECK (*std::max_element (levels.begin(), levels.end()) - *std::min_element (levels.begin(), levels.end()) < 7.0);
    }
}

TEST_CASE ("Switching an effect back on while its tail fades does not jump in level", "[echo][slot]")
{
    TestHost host (1, 1, sr, 256);
    host.setParam (id::limiterOn, 0.0f);
    host.setParam (id::echoOn, 1.0f);
    host.setParam (id::echoSync, 0.0f);
    host.setParam (id::echoTimeMs, 100.0f);
    host.setParam (id::echoFeedback, 90.0f);
    host.setParam (id::echoMix, 100.0f);
    host.prepare (sr, 256);
    auto y = sine (1, 480000, 200.0, 0.5, sr);
    y.clear (0, 48000, 432000);
    host.processRange (y, 0, 60000);
    host.setParam (id::echoOn, 0.0f);
    host.processRange (y, 60000, 250000);   // into the fading quarter of the 6.7 s tail
    host.setParam (id::echoOn, 1.0f);
    host.processRange (y, 310000, 170000);
    const double before = rms (y.getReadPointer (0) + 300000, 4800), after = rms (y.getReadPointer (0) + 311500, 4800);
    CHECK (before > 1.0e-6);
    CHECK (maxSecondDifference (y.getReadPointer (0), 309000, 313000) < 40.0 * std::max (before, after) * std::pow (twoPi * 200.0 / sr, 2.0) + 1.0e-6);
}

TEST_CASE ("ISLAND Strike: a held chord strikes when it starts, not on its beating", "[island]")
{
    struct Case { std::vector<double> notes; float sensitivity; int most; };
    for (const auto& c : { Case { { 48, 57, 60, 64 }, 50.0f, 6 }, Case { { 45, 52, 55, 60 }, 50.0f, 12 }, Case { { 28 }, 50.0f, 1 }, Case { { 69 }, 80.0f, 2 } })
    {
        CAPTURE (c.notes[0], c.sensitivity);
        TestHost host;
        islandOn (host, 2.0f, 0.0f);
        host.setParam (id::source, 1.0f);
        host.setParam (id::islandDecay, 0.06f);
        host.setParam (id::islandOctave, 2.0f);
        host.setParam (id::islandSensitivity, c.sensitivity);
        host.prepare (sr, 512);
        juce::AudioBuffer<float> in (2, 384000);
        in.clear();
        for (int i = 4800; i < in.getNumSamples(); ++i)   // two detuned saws per note, 8 s
        {
            double x = 0.0;
            for (double n : c.notes)
                for (double detune : { -0.08, 0.08 })
                    for (int h = 1; h <= 12; ++h)
                        x += std::sin (twoPi * h * island::noteToHz (n + detune) * (i / sr + 0.013 * n)) / h;
            for (int ch = 0; ch < 2; ++ch)
                in.setSample (ch, i, static_cast<float> (0.12 * std::min (1.0, (i - 4800) / 480.0) * x / static_cast<double> (c.notes.size())));
        }
        const auto y = effectOf (host, in, [] (juce::MidiBuffer& m, int start, int)
        {
            if (start == 0)
                m.addEvent (juce::MidiMessage::noteOn (1, 72, 0.8f), 0);
        });
        int strikes = 0;
        for (int at = 480; at + 480 < y.getNumSamples(); at += 480)
            if (y.getMagnitude (0, at, 480) > 3.0f * y.getMagnitude (0, at - 480, 480) + 0.003f)
                ++strikes;
        CAPTURE (strikes);
        CHECK (strikes >= 1);
        CHECK (strikes <= c.most);
    }
}

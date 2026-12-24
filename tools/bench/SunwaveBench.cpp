// SunwaveBench: CPU benchmark and bit-exact regression dump for the processor.
//
//   SunwaveBench --bench [seconds]   time processBlock() for typical scenarios
//   SunwaveBench --dump <file>       render deterministic scenarios and write every
//                                    output sample (raw float32) to <file>
//
// The dump is used as a golden null test across refactors: build the tool at the
// old and the new commit, dump both and compare the files byte by byte (`cmp`).
// Scenarios cover fast paths, smoothing ramps, automation at fixed sample positions,
// random block sizes, oversized blocks, mono>stereo, NaN/Inf/denormal input,
// a latent module switching on/off (ModuleSlot fades + dry alignment) and a
// PPQ-driven module across a host loop.
#include "helpers/TestHost.h"
#include "helpers/TestModules.h"
#include "params/ParamIDs.h"

#if __has_include("modules/wave/WaveEngine.h")
 #include "modules/wave/WaveEngine.h"
 #define SUNWAVE_HAS_WAVE 1
#endif

#include <juce_events/juce_events.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace sunwave;
using namespace sunwave::test;
namespace id = sunwave::params::id;

namespace
{
    // ------------------------------------------------------------------ test modules
    // Defined here (not in tests/helpers) so this file also builds against older commits.

    /** Additive single-tap echo (out = in + 0.5 * in[n - 700]): a module with a tail. */
    class TailEchoModule final : public Module
    {
    public:
        static constexpr int delay = 700;
        void prepare (const ProcessSpec& spec) override
        {
            lines.assign (static_cast<size_t> (spec.numChannels), std::vector<float> (delay, 0.0f));
            pos = 0;
            sampleRate = spec.sampleRate;
        }
        void reset() noexcept override
        {
            for (auto& l : lines)
                std::fill (l.begin(), l.end(), 0.0f);
            pos = 0;
        }
        void process (const AudioView& io, const ProcessContext& ctx) noexcept override
        {
            int p = pos;
            for (int i = 0; i < io.numSamples; ++i)
            {
                for (int c = 0; c < io.numChannels; ++c)
                {
                    float& slot = lines[static_cast<size_t> (c)][static_cast<size_t> (p)];
                    const float delayed = slot;
                    slot = io.channel (c)[i] * (ctx.feed != nullptr ? ctx.feed[i] : 1.0f);
                    io.channel (c)[i] += 0.5f * delayed * (ctx.level != nullptr ? ctx.level[i] : 1.0f);
                }
                p = (p + 1) % delay;
            }
            pos = p;
        }
        bool hasTail() const noexcept override { return true; }
        double tailSeconds() const noexcept override { return 1.5 * delay / sampleRate; }

    private:
        std::vector<std::vector<float>> lines;
        int pos = 0;
        double sampleRate = 48000.0;
    };

    /** Plain gain module (no latency, no tail). */
    class ScaleModule final : public Module
    {
    public:
        void prepare (const ProcessSpec&) override {}
        void reset() noexcept override {}
        void process (const AudioView& io, const ProcessContext&) noexcept override
        {
            for (int c = 0; c < io.numChannels; ++c)
                for (int i = 0; i < io.numSamples; ++i)
                    io.channel (c)[i] *= 0.7f;
        }
    };

    // ------------------------------------------------------------------ scenarios
    struct Automation
    {
        int atSample;
        const char* param;     // nullptr: toggle module slot `slot` instead
        float value;
        int slot = 0;
    };

    struct Scenario
    {
        std::string name;
        int numIn = 2, numOut = 2;
        double sampleRate = 48000.0;
        int preparedBlock = 512;
        int minBlock = 0, maxBlock = 0;          // 0 = always preparedBlock; else random sizes
        int lengthSamples = 96000;
        float inputDb = 0.0f, outputDb = 0.0f, mixPercent = 100.0f;
        int latentModule = 0;                    // > 0: LatencyInvertModule with this latency
        bool ppqModule = false;
        bool injectSpecials = false;             // NaN / Inf / denormals in the input
        bool hostLoop = false;
        bool chainOfThree = false;               // tail echo + latent(13) + scale, all toggled
        bool denormalBed = false;                // every 3rd input sample is a denormal
        std::vector<Automation> automation;
    };

    std::vector<Scenario> regressionScenarios()
    {
        std::vector<Scenario> s;
        s.push_back ({ .name = "defaults" });
        s.push_back ({ .name = "static_gains_mix", .inputDb = 5.3f, .outputDb = -7.1f, .mixPercent = 37.0f });
        s.push_back ({ .name = "automation_random_blocks", .minBlock = 1, .maxBlock = 4096,
                       .automation = { { 9000, id::inputGain, 6.0f }, { 9000, id::mix, 40.0f },
                                       { 30000, id::outputGain, -9.0f }, { 30000, id::mix, 85.0f },
                                       { 61000, id::mix, 0.0f }, { 80000, id::inputGain, -12.5f } } });
        s.push_back ({ .name = "mono_to_stereo", .numIn = 1, .mixPercent = 55.0f, .automation = { { 20000, id::mix, 100.0f } } });
        s.push_back ({ .name = "mono_to_mono", .numIn = 1, .numOut = 1, .inputDb = -3.0f, .mixPercent = 70.0f });
        s.push_back ({ .name = "oversized_blocks", .preparedBlock = 128, .minBlock = 1000, .maxBlock = 3000,
                       .inputDb = 2.0f, .mixPercent = 63.0f, .automation = { { 40000, id::outputGain, 4.0f } } });
        s.push_back ({ .name = "specials", .mixPercent = 50.0f, .injectSpecials = true });
        s.push_back ({ .name = "latent_module_toggle", .minBlock = 16, .maxBlock = 700, .mixPercent = 60.0f,
                       .latentModule = 37,
                       .automation = { { 10000, nullptr, 0.0f }, { 10500, nullptr, 1.0f }, { 30000, nullptr, 0.0f },
                                       { 50000, nullptr, 1.0f }, { 70000, id::mix, 0.0f } } });
        s.push_back ({ .name = "ppq_module_loop", .minBlock = 50, .maxBlock = 1500, .ppqModule = true, .hostLoop = true });
        s.push_back ({ .name = "specials_mix100_ramp_to_unity", .minBlock = 1, .maxBlock = 1500, .inputDb = -6.0f,
                       .outputDb = -3.0f, .mixPercent = 100.0f, .injectSpecials = true, .denormalBed = true,
                       .automation = { { 5000, id::inputGain, 0.0f }, { 23000, id::outputGain, 0.0f },
                                       { 47000, id::inputGain, 2.0f }, { 52000, id::inputGain, 0.0f } } });
        s.push_back ({ .name = "chain_tail_latent_stereo", .minBlock = 1, .maxBlock = 512, .mixPercent = 80.0f,
                       .chainOfThree = true,
                       .automation = { { 3000, nullptr, 1.0f, 0 }, { 3000, nullptr, 1.0f, 1 }, { 9000, nullptr, 1.0f, 2 },
                                       { 20000, nullptr, 0.0f, 0 }, { 20500, nullptr, 0.0f, 1 }, { 41000, nullptr, 1.0f, 1 },
                                       { 41000, nullptr, 0.0f, 2 }, { 60000, nullptr, 1.0f, 0 }, { 60300, nullptr, 0.0f, 0 },
                                       { 75000, id::mix, 30.0f } } });
        s.push_back ({ .name = "chain_tail_latent_mono", .numIn = 1, .numOut = 1, .minBlock = 1, .maxBlock = 300,
                       .mixPercent = 100.0f, .injectSpecials = true, .chainOfThree = true,
                       .automation = { { 0, nullptr, 1.0f, 0 }, { 0, nullptr, 1.0f, 1 }, { 12000, nullptr, 0.0f, 0 },
                                       { 30000, nullptr, 1.0f, 2 }, { 30000, nullptr, 0.0f, 1 }, { 64000, nullptr, 1.0f, 0 } } });
        s.push_back ({ .name = "sr_44100", .sampleRate = 44100.0, .preparedBlock = 256, .inputDb = 1.5f, .mixPercent = 80.0f });
        s.push_back ({ .name = "sr_96000", .sampleRate = 96000.0, .preparedBlock = 1024, .outputDb = -1.5f, .mixPercent = 25.0f });
        return s;
    }

    juce::AudioBuffer<float> makeInput (const Scenario& sc)
    {
        auto b = makeTestSignal (2, sc.lengthSamples, sc.sampleRate, 4321);
        juce::AudioBuffer<float> in (sc.numIn, sc.lengthSamples);
        for (int c = 0; c < sc.numIn; ++c)
            in.copyFrom (c, 0, b, c, 0, sc.lengthSamples);
        if (sc.denormalBed)
            for (int i = 1; i < sc.lengthSamples; i += 3)
                for (int c = 0; c < sc.numIn; ++c)
                    in.setSample (c, i, (i & 1) != 0 ? 1.0e-40f : -2.0e-41f);
        if (sc.injectSpecials)
        {
            const float specials[] = { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                                       -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::denorm_min(),
                                       -1.0e-40f, -0.0f, std::numeric_limits<float>::max() };
            for (int i = 0; i < sc.lengthSamples; i += 997)
                for (int c = 0; c < sc.numIn; ++c)
                    in.setSample (c, i, specials[static_cast<size_t> ((i / 997 + c) % 7)]);
        }
        return in;
    }

    /** Renders one scenario through a fresh processor. Returns numOut channels. */
    bool shiftAutomationByLatency = false;   // --shift-automation

    juce::AudioBuffer<float> renderScenario (const Scenario& sc)
    {
        TestHost host (sc.numIn, sc.numOut, sc.sampleRate, sc.preparedBlock);
        host.playHead.bpm = 94.0;
        host.playHead.ppq = 2.0;
        if (sc.hostLoop)
        {
            host.playHead.looping = true;
            host.playHead.loopStart = 0.0;
            host.playHead.loopEnd = 4.0;
        }

        std::vector<ModuleSlot*> slots;
        if (sc.latentModule > 0)
            slots.push_back (&host.addModule (std::make_unique<LatencyInvertModule> (sc.latentModule)));
        if (sc.ppqModule)
            host.addModule (std::make_unique<PpqTremoloModule>());
        if (sc.chainOfThree)
        {
            slots.push_back (&host.addModule (std::make_unique<TailEchoModule>()));
            slots.push_back (&host.addModule (std::make_unique<LatencyInvertModule> (13)));
            slots.push_back (&host.addModule (std::make_unique<ScaleModule>()));
            for (auto* sl : slots)
                sl->setEnabled (false);
        }

        host.setParam (id::inputGain, sc.inputDb);
        host.setParam (id::outputGain, sc.outputDb);
        host.setParam (id::mix, sc.mixPercent);
        // Phase-1 regression: the phase-2 output limiter (if this build has it) is switched off,
        // all phase-2 modules default to off.
        if (auto* lim = host.proc->getState().getParameter ("limiter_on"))
            lim->setValueNotifyingHost (0.0f);
        host.prepare (sc.sampleRate, sc.preparedBlock);   // snap smoothers to the initial values

        // The output is latency-compensated (phase 2 has a constant latency, phase 1 had none):
        // the input is padded with `latency` zeros and the first `latency` output samples dropped.
        const int latency = host.proc->getLatencySamples();
        const int totalLength = sc.lengthSamples + latency;
        const auto input = makeInput (sc);
        juce::AudioBuffer<float> io (juce::jmax (sc.numIn, sc.numOut), totalLength);
        io.clear();
        for (int c = 0; c < sc.numIn; ++c)
            io.copyFrom (c, 0, input, c, 0, sc.lengthSamples);

        // Automation timing: an event acts on the audio that is at its stage at that moment.
        // Phase 2 adds WAVE's constant latency in front of every stage after INPUT; the test
        // modules' own latency existed in phase 1 too. So, for the phase-1 comparison, every
        // event after INPUT (test-module toggles, MIX, OUTPUT) moves later by the latency phase 2
        // added: the total minus the test modules' (read after prepare, when it is reported).
        int testModulesLatency = 0;
        for (auto* sl : slots)
            testModulesLatency += sl->latencySamples();
        const int addedLatency = latency - testModulesLatency;
        std::vector<Automation> automation = sc.automation;
        if (shiftAutomationByLatency)
            for (auto& a : automation)
                if (a.param == nullptr || std::string (a.param) != id::inputGain)
                    a.atSample += addedLatency;
        std::stable_sort (automation.begin(), automation.end(), [] (const Automation& x, const Automation& y) { return x.atSample < y.atSample; });

        std::mt19937 rng (777);
        std::uniform_int_distribution<int> dist (juce::jmax (1, sc.minBlock), juce::jmax (1, sc.maxBlock));
        std::function<int()> sizes;
        if (sc.maxBlock > 0)
            sizes = [&] { return dist (rng); };

        int pos = 0;
        size_t next = 0;
        while (pos < totalLength)
        {
            int end = totalLength;
            if (next < automation.size())
                end = juce::jmin (end, automation[next].atSample);
            if (end > pos)
                host.processRange (io, pos, end - pos, sizes);
            pos = end;
            while (next < automation.size() && automation[next].atSample <= pos)
            {
                const auto& a = automation[next++];
                if (a.param != nullptr)
                    host.setParam (a.param, a.value);
                else if (a.slot < static_cast<int> (slots.size()))
                    slots[static_cast<size_t> (a.slot)]->setEnabled (a.value > 0.5f);
            }
        }

        juce::AudioBuffer<float> out (sc.numOut, sc.lengthSamples);
        for (int c = 0; c < sc.numOut; ++c)
            out.copyFrom (c, 0, io, c, latency, sc.lengthSamples);
        return out;
    }

    /** One raw float32 file per scenario in `dir` (for per-scenario comparisons). */
    int dumpDir (const std::string& dir)
    {
        juce::File d = juce::File::getCurrentWorkingDirectory().getChildFile (dir);
        d.createDirectory();
        for (const auto& sc : regressionScenarios())
        {
            const auto out = renderScenario (sc);
            std::ofstream f (d.getChildFile (sc.name + ".f32").getFullPathName().toStdString(), std::ios::binary);
            for (int c = 0; c < out.getNumChannels(); ++c)
                f.write (reinterpret_cast<const char*> (out.getReadPointer (c)),
                         static_cast<std::streamsize> (sizeof (float) * static_cast<size_t> (out.getNumSamples())));
        }
        std::cout << "dumped " << regressionScenarios().size() << " scenarios to " << d.getFullPathName() << "\n";
        return 0;
    }

    int dump (const std::string& path)
    {
        std::ofstream f (path, std::ios::binary);
        if (! f)
        {
            std::cerr << "cannot write " << path << "\n";
            return 1;
        }
        for (const auto& sc : regressionScenarios())
        {
            const auto out = renderScenario (sc);
            for (int c = 0; c < out.getNumChannels(); ++c)
                f.write (reinterpret_cast<const char*> (out.getReadPointer (c)),
                         static_cast<std::streamsize> (sizeof (float) * static_cast<size_t> (out.getNumSamples())));
            std::cout << "dumped " << sc.name << " (" << out.getNumChannels() << " ch x " << out.getNumSamples() << ")\n";
        }
        return 0;
    }

    // ------------------------------------------------------------------ benchmark
    struct BenchCase
    {
        std::string name;
        int numIn = 2;
        int prepared = 128;
        int hostBlock = 128;
        float inputDb = 0.0f, outputDb = 0.0f, mixPercent = 100.0f;
        bool automateEveryBlock = false;   // keeps every smoother ramping
        int latentModule = 0;
        int toggleEverySamples = 0;        // keeps the ModuleSlot crossfading
        std::function<void (TestHost&)> setup = {};   // extra parameters (phase 2+)
    };

    double benchOne (const BenchCase& bc, double seconds)
    {
        constexpr double sr = 48000.0;
        TestHost host (bc.numIn, 2, sr, bc.prepared);
        ModuleSlot* slot = nullptr;
        if (bc.latentModule > 0)
            slot = &host.addModule (std::make_unique<LatencyInvertModule> (bc.latentModule));
        host.setParam (id::inputGain, bc.inputDb);
        host.setParam (id::outputGain, bc.outputDb);
        host.setParam (id::mix, bc.mixPercent);
        if (bc.setup)
            bc.setup (host);
        host.prepare (sr, bc.prepared);

        const auto source = makeTestSignal (2, bc.hostBlock, sr, 99);
        juce::AudioBuffer<float> block (2, bc.hostBlock);
        juce::MidiBuffer midi;
        auto* mixParam = host.proc->getState().getParameter (id::mix);
        auto* inParam = host.proc->getState().getParameter (id::inputGain);

        const auto blocks = static_cast<long long> (seconds * sr / bc.hostBlock);
        double best = std::numeric_limits<double>::max();
        for (int rep = 0; rep < 5; ++rep)
        {
            long long samplesSinceToggle = 0;
            bool on = true;
            const auto t0 = std::chrono::steady_clock::now();
            for (long long b = 0; b < blocks; ++b)
            {
                for (int c = 0; c < 2; ++c)
                    std::copy (source.getReadPointer (c), source.getReadPointer (c) + bc.hostBlock, block.getWritePointer (c));
                if (bc.automateEveryBlock)
                {
                    // Notifying write: updates the APVTS raw values the processor reads.
                    mixParam->setValueNotifyingHost ((b & 1) != 0 ? 0.3f : 0.7f);
                    inParam->setValueNotifyingHost ((b & 1) != 0 ? 0.45f : 0.55f);
                }
                if (slot != nullptr && bc.toggleEverySamples > 0)
                {
                    samplesSinceToggle += bc.hostBlock;
                    if (samplesSinceToggle >= bc.toggleEverySamples)
                    {
                        samplesSinceToggle = 0;
                        on = ! on;
                        slot->setEnabled (on);
                    }
                }
                host.proc->processBlock (block, midi);
                host.playHead.advance (bc.hostBlock);
            }
            const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            best = std::min (best, elapsed);
        }
        const double audioSeconds = static_cast<double> (blocks * bc.hostBlock) / sr;
        return best / audioSeconds * 100.0;   // % of one core's real-time budget
    }

    int bench (double seconds)
    {
        std::vector<BenchCase> cases {
            { .name = "passthrough (defaults)" },
            { .name = "static gains + mix 50 %", .inputDb = 3.0f, .outputDb = -3.0f, .mixPercent = 50.0f },
            { .name = "automation every block", .inputDb = 3.0f, .mixPercent = 50.0f, .automateEveryBlock = true },
            { .name = "mono > stereo, mix 50 %", .numIn = 1, .mixPercent = 50.0f },
            { .name = "latent module on, mix 60 %", .mixPercent = 60.0f, .latentModule = 37 },
            { .name = "module crossfading", .mixPercent = 60.0f, .latentModule = 37, .toggleEverySamples = 1440 },
            { .name = "oversized host blocks (2048/128)", .prepared = 128, .hostBlock = 2048, .inputDb = 3.0f, .mixPercent = 50.0f },
            { .name = "block 512, gains + mix", .prepared = 512, .hostBlock = 512, .inputDb = 3.0f, .outputDb = -3.0f, .mixPercent = 50.0f },
        };
#if SUNWAVE_HAS_WAVE
        auto waveCase = [] (const char* name, int curve, int os, bool everything)
        {
            BenchCase bc { .name = name, .mixPercent = everything ? 80.0f : 100.0f };
            bc.setup = [curve, os, everything] (TestHost& h)
            {
                h.setParam (id::waveOn, 1.0f);
                h.setParam (id::waveCurve, static_cast<float> (curve));
                h.setParam (id::waveDrive, 12.0f);
                h.proc->setOversampling (os);
                if (everything)
                {
                    h.setParam (id::waveMorph, 30.0f);
                    h.setParam (id::waveTone, 9000.0f);
                    h.setParam (id::toneOn, 1.0f);
                    h.setParam (id::toneSunlight, 2.0f);
                    h.setParam (id::toneAir, 2.0f);
                    h.setParam (id::widthOn, 1.0f);
                    h.setParam (id::widthAmount, 140.0f);
                }
            };
            return bc;
        };
        cases.push_back (waveCase ("WAVE Warm 4x", 0, 4, false));
        cases.push_back (waveCase ("WAVE Round 4x", 1, 4, false));
        cases.push_back (waveCase ("WAVE Fold 4x", 2, 4, false));
        cases.push_back (waveCase ("WAVE Glass 4x", 3, 4, false));
        cases.push_back (waveCase ("WAVE Warm 2x", 0, 2, false));
        auto moving = [] (TestHost& h, bool breeze, bool tide)
        {
            if (breeze)
            {
                h.setParam (id::breezeOn, 1.0f);
                h.setParam (id::breezeVoices, 2.0f);
                h.setParam (id::breezeWow, 10.0f);
            }
            if (tide)
            {
                h.setParam (id::tideOn, 1.0f);
                h.setParam (id::tideFilter, 50.0f);
                h.setParam (id::tideFilterSlope, 1.0f);
                h.setParam (id::tidePan, 30.0f);
                h.setParam (id::tideWave, 50.0f);
            }
        };
        cases.push_back ({ .name = "BREEZE 4 voices + Sway", .setup = [moving] (TestHost& h) { moving (h, true, false); } });
        cases.push_back ({ .name = "TIDE filter 24 dB + volume + pan", .setup = [moving] (TestHost& h) { moving (h, false, true); } });
        auto space = [] (TestHost& h, bool echo, bool shore)
        {
            h.setParam (id::echoOn, echo ? 1.0f : 0.0f);
            h.setParam (id::echoMode, 2.0f);
            h.setParam (id::echoPingPong, 1.0f);
            h.setParam (id::shoreOn, shore ? 1.0f : 0.0f);
            h.setParam (id::shoreSpace, 1.0f);
        };
        auto island = [] (TestHost& h)
        {
            h.setParam (id::islandOn, 1.0f);
            h.setParam (id::islandExcite, 1.0f);
        };
        cases.push_back ({ .name = "ISLAND sympathetic", .setup = island });
        cases.push_back ({ .name = "ECHO Dub, ping-pong", .setup = [space] (TestHost& h) { space (h, true, false); } });
        auto sea = [] (TestHost& h) { h.setParam (id::seaOn, 1.0f); };
        cases.push_back ({ .name = "SEA", .setup = sea });
        cases.push_back ({ .name = "SHORE Cabana", .setup = [space] (TestHost& h) { space (h, false, true); } });
        auto all = waveCase ("everything on, WAVE 4x", 0, 4, true);
        all.setup = [moving, space, island, sea, wave = all.setup] (TestHost& h) { wave (h); moving (h, true, true); space (h, true, true); island (h); sea (h); };
        for (int scene = 1; scene <= 8; ++scene)
            cases.push_back ({ .name = std::string ("scene: ") + presets::factoryScenes()[static_cast<size_t> (scene - 1)].name, .setup = [scene] (TestHost& h) { h.proc->applyScene (scene); } });
        cases.push_back (all);
#endif
        std::printf ("%-36s %14s\n", "scenario (48 kHz, stereo out)", "% RT (1 core)");
        for (const auto& bc : cases)
            std::printf ("%-36s %13.4f%%\n", bc.name.c_str(), benchOne (bc, seconds));
        return 0;
    }
} // namespace

#if SUNWAVE_HAS_WAVE
// ---------------------------------------------------------------------- auto-gain calibration
namespace
{
    /** Deterministic pink noise (Paul Kellet's filter on seeded white noise), scaled to `rmsDb`. */
    std::vector<float> pinkNoise (int n, double rmsDb, unsigned seed)
    {
        // std::mt19937's output is specified by the standard (unlike the distributions), so the
        // generated table is the same with every standard library.
        std::mt19937 rng (seed);
        auto white = [] (std::mt19937& r) { return static_cast<double> (r()) * (2.0 / 4294967295.0) - 1.0; };
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        std::vector<double> v (static_cast<size_t> (n));
        double sum = 0.0;
        for (auto& x : v)
        {
            const double w = white (rng);
            b0 = 0.99886 * b0 + w * 0.0555179;
            b1 = 0.99332 * b1 + w * 0.0750759;
            b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856;
            b4 = 0.55000 * b4 + w * 0.5329522;
            b5 = -0.7616 * b5 - w * 0.0168980;
            x = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
            b6 = w * 0.115926;
            sum += x * x;
        }
        const double scale = std::pow (10.0, rmsDb / 20.0) / std::sqrt (sum / n);
        std::vector<float> out (static_cast<size_t> (n));
        for (size_t i = 0; i < out.size(); ++i)
            out[i] = static_cast<float> (v[i] * scale);
        return out;
    }

    int genAutoGain (const std::string& path)
    {
        const juce::ScopedNoDenormals noDenormals;   // same FP mode as the audio thread
        constexpr double sr = 48000.0;
        constexpr int n = 72000, skipN = 12000, block = 512;
        const auto noise = pinkNoise (n, -22.0, 2024);
        double inSum = 0.0;
        for (int i = skipN; i < n; ++i)
            inSum += static_cast<double> (noise[static_cast<size_t> (i)]) * noise[static_cast<size_t> (i)];
        const double rmsIn = std::sqrt (inSum / (n - skipN));

        const char* names[] = { "Warm", "Round", "Fold", "Glass" };
        std::string body;
        for (int c = 0; c < 4; ++c)
        {
            body += "    { // " + std::string (names[c]) + "\n";
            for (int si = 0; si < 9; ++si)
            {
                body += "        { ";
                for (int d = 0; d < 25; ++d)
                {
                    wave::WaveEngine e;
                    wave::WaveSettings ws;
                    ws.curve = static_cast<wave::Curve> (c);
                    ws.driveDb = d;
                    ws.symmetry = -1.0 + 0.25 * si;
                    ws.autoGain = false;
                    e.snapToSettings (ws);
                    e.prepare (sr, block, 1, 2);
                    std::vector<float> buf (noise);
                    for (int pos = 0; pos < n; pos += block)
                    {
                        float* ch[] = { buf.data() + pos };
                        e.process ({ ch, 1, std::min (block, n - pos) });
                    }
                    const int lat = static_cast<int> (std::ceil (e.naturalLatency() - 1.0e-9));
                    double outSum = 0.0;
                    for (int i = skipN + lat; i < n; ++i)
                        outSum += static_cast<double> (buf[static_cast<size_t> (i)]) * buf[static_cast<size_t> (i)];
                    const double rmsOut = std::sqrt (outSum / (n - skipN - lat));
                    char num[32];
                    std::snprintf (num, sizeof (num), "%.5ff%s", rmsIn / std::max (rmsOut, 1.0e-12), d < 24 ? ", " : "");
                    body += num;
                }
                body += si < 8 ? " },\n" : " }\n";
            }
            body += c < 3 ? "    },\n" : "    }\n";
            std::cout << "calibrated " << names[c] << "\n";
        }

        std::ofstream f (path);
        f << "#pragma once\n"
             "// GENERATED by `SunwaveBench --gen-autogain <this file>` (tools/bench). Do not edit by hand.\n"
             "// Linear gain that brings each curve's output back to the input RMS for deterministic pink\n"
             "// noise at -22 dBFS RMS (crest factor close to synth material), 4x oversampling, 48 kHz.\n"
             "#include \"modules/wave/WaveShapers.h\"\n\n#include <algorithm>\n\n"
             "namespace sunwave::wave::autogain\n{\n\n"
             "inline constexpr int numDrive = 25;    // 0 .. 24 dB in 1 dB steps\n"
             "inline constexpr int numSymmetry = 9;  // -1 .. +1 in 0.25 steps\n\n"
             "// table[curve][symmetry][drive]\n"
             "inline constexpr float table[numCurves][numSymmetry][numDrive] = {\n"
          << body
          << "};\n\ninline constexpr bool isProvisional() noexcept { return false; }\n\n"
             "/** Bilinear lookup over drive (dB) and symmetry. */\n"
             "inline double lookup (Curve c, double driveDb, double symmetry) noexcept\n{\n"
             "    const double dp = std::clamp (driveDb, 0.0, static_cast<double> (numDrive - 1));\n"
             "    const double sp = std::clamp ((symmetry + 1.0) * 4.0, 0.0, static_cast<double> (numSymmetry - 1));\n"
             "    const int d0 = std::min (static_cast<int> (dp), numDrive - 2);\n"
             "    const int s0 = std::min (static_cast<int> (sp), numSymmetry - 2);\n"
             "    const double fd = dp - d0, fs = sp - s0;\n"
             "    const auto& t = table[static_cast<int> (c)];\n"
             "    const double a = t[s0][d0] + (t[s0][d0 + 1] - t[s0][d0]) * fd;\n"
             "    const double b = t[s0 + 1][d0] + (t[s0 + 1][d0 + 1] - t[s0 + 1][d0]) * fd;\n"
             "    return a + (b - a) * fs;\n}\n\n"
             "} // namespace sunwave::wave::autogain\n";
        std::cout << "wrote " << path << "\n";
        return 0;
    }
} // namespace
#endif

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    for (int i = 1; i < argc; ++i)
        if (std::string (argv[i]) == "--shift-automation")
            shiftAutomationByLatency = true;
    const std::string mode = argc > 1 ? argv[1] : "--bench";
    if (mode == "--dump" && argc > 2)
        return dump (argv[2]);
    if (mode == "--dump-dir" && argc > 2)
        return dumpDir (argv[2]);
#if SUNWAVE_HAS_WAVE
    if (mode == "--gen-autogain" && argc > 2)
        return genAutoGain (argv[2]);
#endif
    if (mode == "--bench")
        return bench (argc > 2 ? std::atof (argv[2]) : 20.0);
    std::cerr << "usage: SunwaveBench --bench [seconds] | --dump <file>\n";
    return 2;
}

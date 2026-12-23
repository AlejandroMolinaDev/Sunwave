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

#include <juce_events/juce_events.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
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
    // ------------------------------------------------------------------ scenarios
    struct Automation
    {
        int atSample;
        const char* param;     // nullptr: toggle the test module instead
        float value;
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

        ModuleSlot* slot = nullptr;
        if (sc.latentModule > 0)
            slot = &host.addModule (std::make_unique<LatencyInvertModule> (sc.latentModule));
        if (sc.ppqModule)
            host.addModule (std::make_unique<PpqTremoloModule>());

        host.setParam (id::inputGain, sc.inputDb);
        host.setParam (id::outputGain, sc.outputDb);
        host.setParam (id::mix, sc.mixPercent);
        host.prepare (sc.sampleRate, sc.preparedBlock);   // snap smoothers to the initial values

        const auto input = makeInput (sc);
        juce::AudioBuffer<float> io (juce::jmax (sc.numIn, sc.numOut), sc.lengthSamples);
        io.clear();
        for (int c = 0; c < sc.numIn; ++c)
            io.copyFrom (c, 0, input, c, 0, sc.lengthSamples);

        std::mt19937 rng (777);
        std::uniform_int_distribution<int> dist (juce::jmax (1, sc.minBlock), juce::jmax (1, sc.maxBlock));
        std::function<int()> sizes;
        if (sc.maxBlock > 0)
            sizes = [&] { return dist (rng); };

        int pos = 0;
        size_t next = 0;
        while (pos < sc.lengthSamples)
        {
            int end = sc.lengthSamples;
            if (next < sc.automation.size())
                end = juce::jmin (end, sc.automation[next].atSample);
            if (end > pos)
                host.processRange (io, pos, end - pos, sizes);
            pos = end;
            while (next < sc.automation.size() && sc.automation[next].atSample <= pos)
            {
                const auto& a = sc.automation[next++];
                if (a.param != nullptr)
                    host.setParam (a.param, a.value);
                else if (slot != nullptr)
                    slot->setEnabled (a.value > 0.5f);
            }
        }

        juce::AudioBuffer<float> out (sc.numOut, sc.lengthSamples);
        for (int c = 0; c < sc.numOut; ++c)
            out.copyFrom (c, 0, io, c, 0, sc.lengthSamples);
        return out;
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
        const std::vector<BenchCase> cases {
            { .name = "passthrough (defaults)" },
            { .name = "static gains + mix 50 %", .inputDb = 3.0f, .outputDb = -3.0f, .mixPercent = 50.0f },
            { .name = "automation every block", .inputDb = 3.0f, .mixPercent = 50.0f, .automateEveryBlock = true },
            { .name = "mono > stereo, mix 50 %", .numIn = 1, .mixPercent = 50.0f },
            { .name = "latent module on, mix 60 %", .mixPercent = 60.0f, .latentModule = 37 },
            { .name = "module crossfading", .mixPercent = 60.0f, .latentModule = 37, .toggleEverySamples = 1440 },
            { .name = "oversized host blocks (2048/128)", .prepared = 128, .hostBlock = 2048, .inputDb = 3.0f, .mixPercent = 50.0f },
            { .name = "block 512, gains + mix", .prepared = 512, .hostBlock = 512, .inputDb = 3.0f, .outputDb = -3.0f, .mixPercent = 50.0f },
        };
        std::printf ("%-36s %14s\n", "scenario (48 kHz, stereo out)", "% RT (1 core)");
        for (const auto& bc : cases)
            std::printf ("%-36s %13.4f%%\n", bc.name.c_str(), benchOne (bc, seconds));
        return 0;
    }
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const std::string mode = argc > 1 ? argv[1] : "--bench";
    if (mode == "--dump" && argc > 2)
        return dump (argv[2]);
    if (mode == "--bench")
        return bench (argc > 2 ? std::atof (argv[2]) : 20.0);
    std::cerr << "usage: SunwaveBench --bench [seconds] | --dump <file>\n";
    return 2;
}

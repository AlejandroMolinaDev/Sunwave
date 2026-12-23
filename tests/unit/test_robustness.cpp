// Real-time safety and robustness: no allocations in processBlock, NaN/Inf
// sanitising, no denormals after long silence, parallel instances.
#include "helpers/AllocGuard.h"
#include "helpers/TestHost.h"
#include "helpers/TestModules.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <limits>
#include <thread>

using namespace sunwave;
using namespace sunwave::test;
namespace id = sunwave::params::id;

TEST_CASE ("Allocation counter detects allocations (sanity check of the guard)", "[robustness][realtime]")
{
    // Results are published through an atomic so the optimiser cannot elide the
    // allocations (clang removes unused new/delete pairs).
    static std::atomic<void*> sink { nullptr };
    ScopedAllocCounter counter;
    auto* p = new int (3);
    sink.store (p);
    std::vector<float> v (100);
    sink.store (v.data());
    sink.store (nullptr);
    delete p;
    CHECK (counter.allocations() >= 2);
    if (AllocStats::mallocIsTracked())
    {
        const long before = counter.allocations();
        void* m = std::malloc (64);
        sink.store (m);   // keep the compiler from eliding the malloc/free pair
        std::free (sink.exchange (nullptr));
        CHECK (counter.allocations() == before + 1);
    }
}

TEST_CASE ("processBlock does not allocate", "[robustness][realtime]")
{
    TestHost host;
    host.setParam (id::mix, 60.0f);
    host.setParam (id::inputGain, 4.0f);

    auto buffer = makeTestSignal (2, 512);
    juce::MidiBuffer midi;
    midi.ensureSize (1024);

    // Warm up once (first block may touch lazily-initialised host structures).
    host.proc->processBlock (buffer, midi);

    // Automation written by the "host" just before the measured blocks: smoothers ramp inside them.
    host.proc->getState().getParameter (id::outputGain)->setValueNotifyingHost (0.3f);

    long allocations = 0;
    {
        ScopedAllocCounter counter;
        for (int i = 0; i < 200; ++i)
        {
            // MidiBuffer::clear() (called by the processor) keeps its storage, so this does not allocate.
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (90)), 3);
            midi.addEvent (juce::MidiMessage::noteOff (1, 60), 300);
            host.proc->processBlock (buffer, midi);
        }
        allocations = counter.allocations();
    }
    INFO ("malloc tracked: " << (AllocStats::mallocIsTracked() ? "yes" : "no (operator new only)"));
    CHECK (allocations == 0);
}

TEST_CASE ("NaN and Inf input never reach the output", "[robustness]")
{
    TestHost host;
    host.setParam (id::mix, 50.0f);
    auto buffer = makeTestSignal (2, 4096);
    buffer.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
    buffer.setSample (1, 20, std::numeric_limits<float>::infinity());
    buffer.setSample (0, 30, -std::numeric_limits<float>::infinity());
    host.process (buffer);

    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            REQUIRE (std::isfinite (buffer.getSample (c, i)));
}

TEST_CASE ("10 minutes of silence: no NaN, Inf or denormals", "[robustness][slow]")
{
    TestHost host;
    host.setParam (id::mix, 50.0f);
    host.setParam (id::inputGain, 12.0f);

    // A short burst first so internal state is non-zero, then silence.
    auto burst = makeTestSignal (2, 4800);
    host.process (burst);

    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    const int blocks = static_cast<int> (48000.0 * 600.0 / 512.0);
    bool bad = false;
    for (int b = 0; b < blocks && ! bad; ++b)
    {
        block.clear();
        host.proc->processBlock (block, midi);
        for (int c = 0; c < 2 && ! bad; ++c)
            for (int i = 0; i < 512; ++i)
            {
                const float x = block.getSample (c, i);
                if (! std::isfinite (x) || (x != 0.0f && std::abs (x) < std::numeric_limits<float>::min()))
                {
                    bad = true;
                    break;
                }
            }
    }
    CHECK_FALSE (bad);
}

TEST_CASE ("Parallel instances are independent (no shared mutable state)", "[robustness][threads]")
{
    const auto input = makeTestSignal (2, 48000);

    auto renderOne = [&input] (float mix, float gainDb)
    {
        TestHost host;
        host.setParam (id::mix, mix);
        host.setParam (id::inputGain, gainDb);
        auto b = input;
        host.process (b);
        return b;
    };

    // Reference renders on the main thread.
    std::vector<juce::AudioBuffer<float>> reference;
    for (int i = 0; i < 8; ++i)
        reference.push_back (renderOne (static_cast<float> (10 * i + 20), static_cast<float> (i) - 4.0f));

    // Same renders, 8 instances processing at the same time.
    std::vector<std::unique_ptr<TestHost>> hosts;
    for (int i = 0; i < 8; ++i)
    {
        hosts.push_back (std::make_unique<TestHost>());
        hosts.back()->setParam (id::mix, static_cast<float> (10 * i + 20));
        hosts.back()->setParam (id::inputGain, static_cast<float> (i) - 4.0f);
    }
    std::vector<juce::AudioBuffer<float>> results (8, input);
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i)
        threads.emplace_back ([&, i] { hosts[static_cast<size_t> (i)]->process (results[static_cast<size_t> (i)]); });
    for (auto& t : threads)
        t.join();

    for (size_t i = 0; i < 8; ++i)
        CHECK (bitIdentical (results[i], reference[i]));
}

TEST_CASE ("No allocations with oversized blocks, mono>stereo and a module switching", "[robustness][realtime]")
{
    for (int numIn : { 1, 2 })
    {
        CAPTURE (numIn);
        TestHost host (numIn, 2, 48000.0, 512);
        auto& slot = host.addModule (std::make_unique<LatencyInvertModule> (37));
        host.setParam (id::mix, 70.0f);

        auto buffer = makeTestSignal (2, 2048);   // 4x the prepared block size -> chunking
        juce::MidiBuffer midi;
        midi.ensureSize (1024);
        host.proc->processBlock (buffer, midi);   // warm-up

        long allocations = 0;
        {
            ScopedAllocCounter counter;
            for (int i = 0; i < 100; ++i)
            {
                slot.setEnabled ((i / 10) % 2 == 0);   // fades in/out inside the measured region
                midi.addEvent (juce::MidiMessage::noteOn (1, 60 + (i % 12), static_cast<juce::uint8> (90)), 700);
                midi.addEvent (juce::MidiMessage::noteOff (1, 60 + (i % 12)), 1900);
                host.proc->processBlock (buffer, midi);
            }
            allocations = counter.allocations();
        }
        CHECK (allocations == 0);
    }
}

// Chain machinery with a real (test) module in place: latency alignment of the dry
// path, MIX null against a non-trivial wet path, constant latency when bypassed,
// block-size invariance with automation, PPQ-driven processing across partitions.
#include "helpers/TestHost.h"
#include "helpers/TestModules.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>

using namespace sunwave;
using namespace sunwave::test;
namespace id = sunwave::params::id;

namespace
{
    constexpr int testLatency = 37;

    /** Latency of the plugin's own chain (WAVE's constant oversampling latency). */
    int baseLatency()
    {
        TestHost h;
        return h.proc->getLatencySamples();
    }

    juce::AudioBuffer<float> delayed (const juce::AudioBuffer<float>& in, int n) { return delayedBy (in, n); }
} // namespace

TEST_CASE ("Chain latency is reported to the host", "[chain][latency]")
{
    TestHost host;
    host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    CHECK (host.proc->getLatencySamples() == baseLatency() + testLatency);
}

TEST_CASE ("MIX 0 % is a bit-exact null against a latent, inverting wet path", "[chain][null]")
{
    TestHost host;
    host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    host.setParam (id::mix, 0.0f);
    host.prepare (48000.0, 512);

    const auto input = makeTestSignal (2, 48000);
    auto buffer = input;
    host.process (buffer);
    // The output is the input delayed by exactly the reported latency.
    CHECK (bitIdentical (buffer, delayed (input, host.proc->getLatencySamples())));
}

TEST_CASE ("Measured latency equals reported latency (MIX 100 %)", "[chain][latency]")
{
    TestHost host;
    host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    juce::AudioBuffer<float> buffer (2, 2048);
    buffer.clear();
    buffer.setSample (0, 100, 0.5f);   // below the limiter knee
    host.process (buffer);

    const float* x = buffer.getReadPointer (0);
    const auto peak = std::min_element (x, x + 2048) - x;   // inverted impulse
    CHECK (x[peak] == -0.5f);
    CHECK (peak - 100 == host.proc->getLatencySamples());
}

TEST_CASE ("MIX 50 % with an inverting wet path cancels exactly (dry aligned)", "[chain][latency]")
{
    TestHost host;
    host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    host.setParam (id::mix, 50.0f);
    host.prepare (48000.0, 512);

    auto buffer = makeTestSignal (2, 48000);
    host.process (buffer);
    // Any misalignment between dry and wet would leave a residual.
    CHECK (buffer.getMagnitude (0, buffer.getNumSamples()) == 0.0f);
}

TEST_CASE ("A switched-off latent module keeps the chain latency (constant latency)", "[chain][latency][slot]")
{
    TestHost host;
    auto& slot = host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    slot.setEnabled (false);
    host.prepare (48000.0, 512);
    REQUIRE (slot.getState() == ModuleSlot::State::off);
    CHECK (host.proc->getLatencySamples() == baseLatency() + testLatency);

    const auto input = makeTestSignal (2, 24000);
    auto buffer = input;
    host.process (buffer);
    CHECK (bitIdentical (buffer, delayed (input, host.proc->getLatencySamples())));
}

TEST_CASE ("Switching a latent module on and off is continuous (no comb, no jump)", "[chain][slot]")
{
    TestHost host;
    auto& slot = host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    slot.setEnabled (false);
    host.prepare (48000.0, 512);

    // Constant input: dry and wet are aligned, so the output only ramps between +v and -v.
    juce::AudioBuffer<float> buffer (2, 48000);
    for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::fill (buffer.getWritePointer (c), 0.25f, 48000);

    host.processRange (buffer, 0, 8192);
    slot.setEnabled (true);
    host.processRange (buffer, 8192, 16384);
    slot.setEnabled (false);
    host.processRange (buffer, 24576, 48000 - 24576);

    float maxStep = 0.0f;
    for (int i = host.proc->getLatencySamples() + 1; i < 48000; ++i)
        maxStep = std::max (maxStep, std::abs (buffer.getSample (0, i) - buffer.getSample (0, i - 1)));
    // A 0.5 change spread over 1440 samples gives steps of ~0.00035. The module is reset
    // when switched on, so its own delay line starts empty: during its first 37 samples the
    // wet path is silent, which adds one small step (~gain after 37 samples x 0.25 = 0.006).
    // Without the 30 ms fade the step would be 0.5.
    CHECK (maxStep < 0.01f);
    CHECK (buffer.getSample (0, 20000) == -0.25f);
    CHECK (buffer.getSample (1, 47999) == 0.25f);
}

TEST_CASE ("Automation renders bit-identically with any block partition", "[chain][blocks]")
{
    auto render = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, 48000.0, 512);
        host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
        auto b = makeTestSignal (2, 96000);
        // Parameter writes land at fixed sample positions (block boundaries in every
        // partition), and the smoothers ramp inside randomly-sized blocks.
        host.processRange (b, 0, 10000, sizes);
        host.setParam (id::inputGain, 6.0f);
        host.setParam (id::mix, 40.0f);
        host.processRange (b, 10000, 30000, sizes);
        host.setParam (id::outputGain, -9.0f);
        host.setParam (id::mix, 85.0f);
        host.processRange (b, 40000, 56000, sizes);
        return b;
    };

    const auto reference = render ({});
    std::mt19937 rng (11);
    std::uniform_int_distribution<int> dist (1, 4096);   // up to 8x the prepared block size
    CHECK (bitIdentical (reference, render ([&] { return dist (rng); })));
    CHECK (bitIdentical (reference, render ([] { return 1; })));
    CHECK (bitIdentical (reference, render ([] { return 4096; })));
}

TEST_CASE ("PPQ-driven processing matches across block partitions (sample-accurate sync)", "[chain][transport]")
{
    auto render = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, 48000.0, 512);
        host.playHead.bpm = 94.0;
        host.playHead.ppq = 3.0;
        host.addModule (std::make_unique<PpqTremoloModule>());
        juce::AudioBuffer<float> b (2, 96000);
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.5f, 96000);
        host.process (b, sizes);
        return b;
    };

    const auto reference = render ({});
    std::mt19937 rng (5);
    std::uniform_int_distribution<int> dist (1, 4096);
    for (const auto& other : { render ([&] { return dist (rng); }), render ([] { return 3000; }) })
    {
        float maxDiff = 0.0f;
        for (int i = 0; i < 96000; ++i)
            maxDiff = std::max (maxDiff, std::abs (other.getSample (0, i) - reference.getSample (0, i)));
        // Host PPQ arrives per block (double rounding only): far below one sample of drift.
        CHECK (maxDiff < 1.0e-6f);
    }

    // And the tremolo really follows the beat: 1 cycle per quarter note at 94 BPM. The module
    // runs after WAVE (constant latency), so its modulation is aligned with the music once the
    // host compensates the plugin latency: the peak shows up `latency` samples later in the raw output.
    const int latency = baseLatency();
    const double samplesPerBeat = 48000.0 * 60.0 / 94.0;
    const int peak = latency + static_cast<int> (std::round (0.25 * samplesPerBeat));   // ppq 3.25: sin = 1
    CHECK_THAT (reference.getSample (0, peak), Catch::Matchers::WithinAbs (0.5, 1.0e-4));
    const int trough = latency + static_cast<int> (std::round (0.75 * samplesPerBeat));
    CHECK_THAT (reference.getSample (0, trough), Catch::Matchers::WithinAbs (0.0, 1.0e-4));
}

TEST_CASE ("MIDI inside oversized blocks is consumed chunk by chunk", "[chain][midi]")
{
    TestHost host (2, 2, 48000.0, 512);
    juce::AudioBuffer<float> b (2, 2048);
    b.clear();
    host.process (b, [] { return 2048; }, [] (juce::MidiBuffer& m, int, int)
    {
        m.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 10);
        m.addEvent (juce::MidiMessage::noteOn (1, 64, static_cast<juce::uint8> (90)), 1500);
        m.addEvent (juce::MidiMessage::noteOff (1, 60), 1800);
    });
    const auto& ui = host.proc->getUiSnapshot();
    CHECK (ui.noteOnCount.load() == 2);
    CHECK (ui.lastNote.load() == 64);
    CHECK (ui.heldNotes.load() == 1);
}

TEST_CASE ("reset() clears delay lines (host stop)", "[chain][state]")
{
    TestHost host;
    host.addModule (std::make_unique<LatencyInvertModule> (testLatency));
    host.setParam (id::mix, 0.0f);
    host.prepare (48000.0, 512);
    auto loud = makeTestSignal (2, 1000);
    host.process (loud);

    host.proc->reset();
    juce::AudioBuffer<float> silence (2, 512);
    silence.clear();
    host.process (silence);
    CHECK (silence.getMagnitude (0, 512) == 0.0f);   // nothing left from before the reset
}

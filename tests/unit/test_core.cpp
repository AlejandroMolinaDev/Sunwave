// Core building blocks: smoother, dry delay / mixer alignment, MIDI state, ModuleSlot.
#include "core/DryDelay.h"
#include "core/ModuleSlot.h"
#include "core/Smoothing.h"
#include "midi/MidiState.h"
#include "modules/io/DryWetMixer.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <vector>

using namespace sunwave;
using Catch::Matchers::WithinAbs;

TEST_CASE ("LinearSmoother settles exactly and is partition independent", "[core][smoothing]")
{
    LinearSmoother a, b;
    a.prepare (48000.0, 0.02);
    b.prepare (48000.0, 0.02);
    a.snapTo (1.0f);
    b.snapTo (1.0f);
    a.setTarget (0.3f);
    b.setTarget (0.3f);

    for (int i = 0; i < 2000; ++i)
    {
        const float va = a.next();
        float vb;
        if (i % 7 == 3)
        {
            b.skip (1);
            vb = b.getCurrent();
        }
        else
            vb = b.next();
        REQUIRE (std::memcmp (&va, &vb, sizeof (float)) == 0);
    }
    CHECK (a.getCurrent() == 0.3f);   // exact, not approximately
    CHECK_FALSE (a.isSmoothing());
}

TEST_CASE ("DryDelay delays by exactly N samples", "[core][latency]")
{
    for (int delay : { 0, 1, 37, 300 })
    {
        CAPTURE (delay);
        DryDelay d;
        d.prepare (2, 512);
        d.setDelay (delay);

        std::vector<float> in (2000, 0.0f), out (2000, 0.0f);
        in[5] = 1.0f;
        // Feed in odd-sized blocks to exercise block boundaries.
        for (int pos = 0; pos < 2000;)
        {
            const int n = std::min (173, 2000 - pos);
            d.process (1, in.data() + pos, out.data() + pos, n);
            pos += n;
        }
        const auto peak = std::max_element (out.begin(), out.end()) - out.begin();
        CHECK (peak == 5 + delay);
    }
}

TEST_CASE ("DryWetMixer aligns the dry path with a 37-sample wet latency", "[core][latency]")
{
    constexpr int latency = 37, n = 256;
    DryWetMixer mixer;
    mixer.prepare (48000.0, 1, n, latency);
    mixer.setLatency (latency);
    mixer.snapMix (0.5f);

    std::vector<float> block (n, 0.0f);
    block[10] = 1.0f;
    float* ch[] = { block.data() };
    const AudioView io { ch, 1, n };

    mixer.pushDry (io);
    // Fake "wet chain" that only delays.
    std::vector<float> delayed (n, 0.0f);
    for (int i = 0; i < n; ++i)
        delayed[static_cast<size_t> (i)] = i >= latency ? block[static_cast<size_t> (i - latency)] : 0.0f;
    std::copy (delayed.begin(), delayed.end(), block.begin());
    mixer.mix (io);

    // Aligned: a single peak of 0.5 + 0.5 = 1.0 at 10 + latency, nothing else.
    CHECK (block[10 + latency] == 1.0f);
    float rest = 0.0f;
    for (int i = 0; i < n; ++i)
        if (i != 10 + latency)
            rest += std::abs (block[static_cast<size_t> (i)]);
    CHECK (rest == 0.0f);
}

TEST_CASE ("MidiState tracks notes, last note and all-notes-off", "[core][midi]")
{
    MidiState m;
    m.reset();
    CHECK (m.lastNote() == -1);

    juce::MidiBuffer buf;
    buf.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (80)), 0);
    buf.addEvent (juce::MidiMessage::noteOn (2, 64, static_cast<juce::uint8> (90)), 5);
    buf.addEvent (juce::MidiMessage::noteOn (3, 60, static_cast<juce::uint8> (70)), 6);   // same note, other channel
    m.process (buf);
    CHECK (m.numHeld() == 2);
    CHECK (m.lastNote() == 60);
    CHECK (m.lastVelocity() == 70);
    CHECK (m.lastChannel() == 3);
    CHECK (m.noteOnCount() == 3);

    buf.clear();
    buf.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    m.process (buf);
    CHECK (m.isHeld (60));   // still held on channel 3
    buf.clear();
    buf.addEvent (juce::MidiMessage::noteOff (3, 60), 0);
    buf.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (0)), 1);   // velocity 0 = note off
    m.process (buf);
    CHECK_FALSE (m.isHeld (60));
    CHECK (m.numHeld() == 1);

    buf.clear();
    buf.addEvent (juce::MidiMessage::allNotesOff (2), 0);
    m.process (buf);
    CHECK (m.numHeld() == 0);
    CHECK (m.lastNote() == 60);   // last note survives all-notes-off (UI readout)
}

// ---------------------------------------------------------------------------
// ModuleSlot
// ---------------------------------------------------------------------------
namespace
{
    /** Polarity inversion: easy to tell apart from the dry signal. */
    struct InvertModule final : Module
    {
        int calls = 0;
        void prepare (const ProcessSpec&) override {}
        void reset() noexcept override {}
        void process (const AudioView& io, const ProcessContext&) noexcept override
        {
            ++calls;
            for (int c = 0; c < io.numChannels; ++c)
                for (int i = 0; i < io.numSamples; ++i)
                    io.channel (c)[i] = -io.channel (c)[i];
        }
    };

    /** Additive echo (out = in + 0.5 * in[n - 2000]): a module with a tail. */
    struct EchoModule final : Module
    {
        static constexpr int delay = 2000;
        std::vector<float> line;
        int pos = 0, calls = 0;
        void prepare (const ProcessSpec&) override { line.assign (delay, 0.0f); }
        void reset() noexcept override { std::fill (line.begin(), line.end(), 0.0f); pos = 0; }
        void process (const AudioView& io, const ProcessContext& ctx) noexcept override
        {
            ++calls;
            float* x = io.channel (0);
            for (int i = 0; i < io.numSamples; ++i)
            {
                const float delayed = line[static_cast<size_t> (pos)];
                line[static_cast<size_t> (pos)] = x[i] * (ctx.feed != nullptr ? ctx.feed[i] : 1.0f);
                pos = (pos + 1) % delay;
                x[i] += 0.5f * delayed * (ctx.level != nullptr ? ctx.level[i] : 1.0f);
            }
        }
        bool hasTail() const noexcept override { return true; }
        double tailSeconds() const noexcept override { return 2.0 * delay / 48000.0; }
    };

    struct SlotRig
    {
        TransportState transport;
        MidiState midi;
        ProcessContext ctx { transport, midi };
        std::vector<float> data = std::vector<float> (64, 0.0f);
        std::array<float*, 1> ptrs { data.data() };

        void run (ModuleSlot& slot, float value, std::vector<float>& out, int blocks)
        {
            for (int b = 0; b < blocks; ++b)
            {
                std::fill (data.begin(), data.end(), value);
                slot.process ({ ptrs.data(), 1, 64 }, ctx);
                out.insert (out.end(), data.begin(), data.end());
            }
        }
    };
} // namespace

TEST_CASE ("ModuleSlot: switched off means not called (real bypass)", "[core][slot]")
{
    auto* mod = new InvertModule();
    ModuleSlot slot { std::unique_ptr<Module> (mod) };
    slot.prepare ({ 48000.0, 64, 1 });
    SlotRig rig;
    std::vector<float> out;
    rig.run (slot, 0.5f, out, 10);
    CHECK (mod->calls == 0);
    CHECK (slot.getState() == ModuleSlot::State::off);
    for (float v : out)
        REQUIRE (v == 0.5f);
}

TEST_CASE ("ModuleSlot: 30 ms crossfade on and off without clicks", "[core][slot]")
{
    auto* mod = new InvertModule();
    ModuleSlot slot { std::unique_ptr<Module> (mod) };
    slot.prepare ({ 48000.0, 64, 1 });
    SlotRig rig;
    std::vector<float> out;

    slot.setEnabled (true);
    rig.run (slot, 0.5f, out, 30);   // 1920 samples > 1440 (30 ms)
    CHECK (slot.getState() == ModuleSlot::State::on);
    CHECK (out.back() == -0.5f);

    // Fade from +0.5 to -0.5 over 1440 samples: steps of 1/1440.
    float maxStep = 0.0f;
    for (size_t i = 1; i < out.size(); ++i)
        maxStep = std::max (maxStep, std::abs (out[i] - out[i - 1]));
    CHECK (maxStep < 1.0f / 1000.0f);
    // Crossfade ends after 1440 samples (no earlier).
    CHECK (out[1300] > -0.5f);
    CHECK (out[1440] == -0.5f);

    out.clear();
    slot.setEnabled (false);
    rig.run (slot, 0.5f, out, 30);
    CHECK (slot.getState() == ModuleSlot::State::off);
    CHECK (out.back() == 0.5f);

    const int callsWhenOff = mod->calls;
    rig.run (slot, 0.5f, out, 10);
    CHECK (mod->calls == callsWhenOff);
}

TEST_CASE ("ModuleSlot: tails keep ringing after switching off", "[core][slot][tail]")
{
    auto* mod = new EchoModule();
    ModuleSlot slot { std::unique_ptr<Module> (mod) };
    slot.setEnabled (true);
    slot.prepare ({ 48000.0, 64, 1 });   // reset() puts it straight in the on state
    REQUIRE (slot.getState() == ModuleSlot::State::on);

    TransportState transport;
    MidiState midi;
    const ProcessContext ctx { transport, midi };
    std::vector<float> block (64, 0.0f);
    std::array<float*, 1> ptrs { block.data() };
    std::vector<float> out;

    // Impulse in the first block, then switch off right away.
    for (int b = 0; b < 100; ++b)
    {
        std::fill (block.begin(), block.end(), 0.0f);
        if (b == 0)
            block[0] = 1.0f;
        if (b == 1)
            slot.setEnabled (false);
        slot.process ({ ptrs.data(), 1, 64 }, ctx);
        out.insert (out.end(), block.begin(), block.end());
    }

    CHECK (out[0] == 1.0f);                         // dry passes
    CHECK_THAT (out[2000], WithinAbs (0.5, 1e-6));  // echo arrives after the 30 ms fade: the tail rang out
    CHECK (std::abs (out[1999]) < 1e-9f);
    CHECK (slot.getState() == ModuleSlot::State::off);   // ...and then the module really stopped
}

TEST_CASE ("ModuleSlot: re-enabling during the fade-out resumes from the current gain", "[core][slot]")
{
    auto* mod = new InvertModule();
    ModuleSlot slot { std::unique_ptr<Module> (mod) };
    slot.setEnabled (true);
    slot.prepare ({ 48000.0, 64, 1 });
    SlotRig rig;
    std::vector<float> out;
    rig.run (slot, 0.5f, out, 2);
    slot.setEnabled (false);
    rig.run (slot, 0.5f, out, 10);          // 640 of 1440 samples into the fade-out
    REQUIRE (slot.getState() == ModuleSlot::State::fadingOut);
    slot.setEnabled (true);
    rig.run (slot, 0.5f, out, 30);
    CHECK (slot.getState() == ModuleSlot::State::on);

    float maxStep = 0.0f;
    for (size_t i = 1; i < out.size(); ++i)
        maxStep = std::max (maxStep, std::abs (out[i] - out[i - 1]));
    CHECK (maxStep < 1.0f / 1000.0f);       // direction change without a jump
    CHECK (out.back() == -0.5f);
}

TEST_CASE ("ModuleSlot: re-enabling during the tail keeps the module running", "[core][slot][tail]")
{
    auto* mod = new EchoModule();
    ModuleSlot slot { std::unique_ptr<Module> (mod) };
    slot.setEnabled (true);
    slot.prepare ({ 48000.0, 64, 1 });
    SlotRig rig;
    std::vector<float> out;
    slot.setEnabled (false);
    rig.run (slot, 0.0f, out, 30);          // fade-out done -> tail
    REQUIRE (slot.getState() == ModuleSlot::State::tail);
    const int calls = mod->calls;
    slot.setEnabled (true);
    rig.run (slot, 0.0f, out, 30);
    CHECK (slot.getState() == ModuleSlot::State::on);
    CHECK (mod->calls == calls + 30);        // never reset or skipped
}

TEST_CASE ("ModuleSlot: stereo bypass keeps a latent module's delay on both channels", "[core][slot][latency]")
{
    struct Latent final : Module
    {
        void prepare (const ProcessSpec&) override {}
        void reset() noexcept override {}
        void process (const AudioView&, const ProcessContext&) noexcept override {}
        int latencySamples() const noexcept override { return 5; }
    };
    ModuleSlot slot { std::make_unique<Latent>() };
    slot.prepare ({ 48000.0, 64, 2 });       // off
    TransportState transport;
    MidiState midi;
    const ProcessContext ctx { transport, midi };
    std::vector<float> l (64, 0.0f), r (64, 0.0f);
    l[0] = 1.0f;
    r[3] = 2.0f;
    std::array<float*, 2> ptrs { l.data(), r.data() };
    slot.process ({ ptrs.data(), 2, 64 }, ctx);
    CHECK (l[5] == 1.0f);
    CHECK (r[8] == 2.0f);
    CHECK (l[0] == 0.0f);
    CHECK (r[3] == 0.0f);
}

TEST_CASE ("ModuleSlot fades do not depend on the block partition (D-026)", "[core][slot][blocks]")
{
    auto run = [] (std::vector<int> sizes)
    {
        auto* mod = new InvertModule();
        ModuleSlot slot { std::unique_ptr<Module> (mod) };
        slot.prepare ({ 48000.0, 4096, 1 });
        TransportState transport;
        MidiState midi;
        const ProcessContext ctx { transport, midi };
        std::vector<float> data (6000);
        for (size_t i = 0; i < data.size(); ++i)
            data[i] = std::sin (0.01f * static_cast<float> (i));
        // Toggles at fixed samples (block boundaries in every partition): on at 0, off at 1000, on at 1700.
        int pos = 0;
        size_t next = 0;
        while (pos < 6000)
        {
            if (pos == 0) slot.setEnabled (true);
            if (pos == 1000) slot.setEnabled (false);
            if (pos == 1700) slot.setEnabled (true);
            int len = sizes[next++ % sizes.size()];
            for (int b : { 1000, 1700 })
                if (pos < b && pos + len > b)
                    len = b - pos;
            len = std::min (len, 6000 - pos);
            float* ptr = data.data() + pos;
            slot.process ({ &ptr, 1, len }, ctx);
            pos += len;
        }
        return data;
    };
    const auto a = run ({ 4096 });
    const auto b = run ({ 1 });
    const auto c = run ({ 7, 300, 64, 1, 999 });
    CHECK (std::memcmp (a.data(), b.data(), sizeof (float) * a.size()) == 0);
    CHECK (std::memcmp (a.data(), c.data(), sizeof (float) * a.size()) == 0);
}

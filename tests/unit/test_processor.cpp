// Processor-level tests: layouts, null/pass-through, gains, latency, block sizes,
// sample-rate changes and state.
#include "helpers/TestHost.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>

using namespace sunwave;
using namespace sunwave::test;
using Catch::Matchers::WithinAbs;

namespace id = sunwave::params::id;

TEST_CASE ("Bus layouts: mono>mono, mono>stereo, stereo>stereo only", "[processor][layout]")
{
    SunwaveAudioProcessor p;
    using Set = juce::AudioChannelSet;
    auto layout = [] (Set in, Set out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return l;
    };

    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::stereo())));

    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::create5point1(), Set::create5point1())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::quadraphonic())));
}

TEST_CASE ("MIDI input is declared (needed for ISLAND MIDI mode)", "[processor][midi]")
{
    SunwaveAudioProcessor p;
    CHECK (p.acceptsMidi());
    CHECK_FALSE (p.producesMidi());
    CHECK_FALSE (p.isMidiEffect());
}

TEST_CASE ("Default parameters are a bit-exact pass-through (delayed by the constant latency)", "[processor][null]")
{
    TestHost host;
    const auto input = makeTestSignal (2, 48000);
    auto buffer = input;
    host.process (buffer);
    CHECK (bitIdentical (buffer, delayedBy (input, host.proc->getLatencySamples())));
}

TEST_CASE ("Latency is constant (D-004) and comes from the WAVE oversampling", "[processor][latency]")
{
    TestHost host;
    const int latency = host.proc->getLatencySamples();
    CHECK (latency > 0);
    CHECK (latency <= 64);   // linear-phase FIR 4x: 59.5 samples padded to 60 (D-021)
    host.proc->setOversampling (2);
    host.prepare (48000.0, 512);
    CHECK (host.proc->getLatencySamples() == latency);
    host.prepare (96000.0, 128);
    CHECK (host.proc->getLatencySamples() == latency);
}

TEST_CASE ("MIX 0 % is a bit-exact null (dry aligned with latency)", "[processor][null]")
{
    for (auto [numIn, numOut] : { std::pair { 2, 2 }, std::pair { 1, 2 }, std::pair { 1, 1 } })
    {
        CAPTURE (numIn, numOut);
        TestHost host (numIn, numOut);
        host.setParam (id::mix, 0.0f);
        host.proc->prepareToPlay (48000.0, 512);   // settle smoothers on the new value

        const auto mono = makeTestSignal (1, 48000);
        juce::AudioBuffer<float> buffer (numOut, 48000);
        buffer.clear();
        buffer.copyFrom (0, 0, mono, 0, 0, 48000);
        if (numIn == 2)
            buffer.copyFrom (1, 0, makeTestSignal (2, 48000), 1, 0, 48000);

        juce::AudioBuffer<float> expected (buffer);
        if (numIn == 1 && numOut == 2)
            expected.copyFrom (1, 0, mono, 0, 0, 48000);   // mono > stereo duplicates the input

        host.process (buffer);
        CHECK (bitIdentical (buffer, delayedBy (expected, host.proc->getLatencySamples())));
    }
}

TEST_CASE ("INPUT and OUTPUT apply the expected gain", "[processor][gain]")
{
    for (auto [paramId, db] : { std::pair { id::inputGain, 6.0f }, std::pair { id::outputGain, -6.0f },
                                std::pair { id::inputGain, 24.0f }, std::pair { id::outputGain, -24.0f } })
    {
        CAPTURE (paramId, db);
        TestHost host;
        host.setParam (paramId, db);
        host.proc->prepareToPlay (48000.0, 512);

        juce::AudioBuffer<float> buffer (2, 4800);
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::fill (buffer.getWritePointer (c), 0.01f, 4800);
        host.process (buffer);

        const float measuredDb = juce::Decibels::gainToDecibels (buffer.getSample (0, 4799) / 0.01f);
        CHECK_THAT (measuredDb, WithinAbs (db, 0.01));
    }
}

TEST_CASE ("Input and output gain stack around the mix", "[processor][gain]")
{
    TestHost host;
    host.setParam (id::inputGain, 6.0f);
    host.setParam (id::outputGain, 6.0f);
    host.setParam (id::mix, 50.0f);
    host.proc->prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buffer (2, 4800);
    for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::fill (buffer.getWritePointer (c), 0.01f, 4800);
    host.process (buffer);
    // Empty chain: wet == dry, so the mix keeps the level; gains add up to +12 dB.
    CHECK_THAT (juce::Decibels::gainToDecibels (buffer.getSample (1, 4799) / 0.01f), WithinAbs (12.0, 0.02));
}

TEST_CASE ("Parameter steps are smoothed (no clicks)", "[processor][smoothing]")
{
    TestHost host;
    host.setParam (id::limiterOn, 0.0f);   // the ramp goes above 0 dBFS on purpose
    host.proc->prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buffer (2, 9600);
    for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::fill (buffer.getWritePointer (c), 0.1f, 9600);

    // Jump from 0 dB to +24 dB while audio is running.
    host.setParam (id::inputGain, 24.0f);
    host.process (buffer);

    // The DC input reaches the output after the constant latency: scan from there on.
    float maxStep = 0.0f;
    for (int i = host.proc->getLatencySamples() + 1; i < buffer.getNumSamples(); ++i)
        maxStep = juce::jmax (maxStep, std::abs (buffer.getSample (0, i) - buffer.getSample (0, i - 1)));

    const float finalValue = 0.1f * juce::Decibels::decibelsToGain (24.0f);
    CHECK_THAT (buffer.getSample (0, 9599), WithinAbs (finalValue, 1.0e-5));
    // A 1.48 jump spread over 20 ms (960 samples) gives steps of ~0.0015.
    CHECK (maxStep < 0.005f);
}

TEST_CASE ("Reported latency equals measured latency", "[processor][latency]")
{
    TestHost host;
    host.setParam (id::mix, 100.0f);
    juce::AudioBuffer<float> buffer (2, 2048);
    buffer.clear();
    buffer.setSample (0, 100, 0.5f);   // below the limiter knee
    buffer.setSample (1, 100, 0.5f);
    host.process (buffer);

    const int measured = juce::findMaximum (buffer.getReadPointer (0), 2048) == 0.5f
                           ? static_cast<int> (std::max_element (buffer.getReadPointer (0), buffer.getReadPointer (0) + 2048)
                                               - buffer.getReadPointer (0)) - 100
                           : -1;
    CHECK (measured == host.proc->getLatencySamples());
}

TEST_CASE ("Output does not depend on block sizes (variable and oversized blocks)", "[processor][blocks]")
{
    auto render = [] (std::function<int()> sizes)
    {
        TestHost host (2, 2, 48000.0, 512);
        host.setParam (id::inputGain, 3.0f);
        host.setParam (id::mix, 70.0f);
        host.setParam (id::outputGain, -2.0f);
        host.proc->prepareToPlay (48000.0, 512);
        auto b = makeTestSignal (2, 96000);
        host.process (b, sizes);
        return b;
    };

    const auto reference = render ({});
    std::mt19937 rng (7);
    std::uniform_int_distribution<int> dist (1, 4096);   // up to 8x the announced block size
    const auto variable = render ([&] { return dist (rng); });
    const auto tiny = render ([] { return 1; });

    CHECK (bitIdentical (reference, variable));
    CHECK (bitIdentical (reference, tiny));
}

TEST_CASE ("Sample-rate changes on the fly (44.1 > 192 > 48 kHz)", "[processor][samplerate]")
{
    TestHost host;
    for (double sr : { 44100.0, 192000.0, 48000.0, 88200.0, 96000.0 })
    {
        CAPTURE (sr);
        host.prepare (sr, 256);
        const auto input = makeTestSignal (2, static_cast<int> (sr / 2), sr);
        auto buffer = input;
        host.process (buffer);
        CHECK (bitIdentical (buffer, delayedBy (input, host.proc->getLatencySamples())));
    }
}

TEST_CASE ("Zero-length blocks are handled", "[processor][blocks]")
{
    TestHost host;
    juce::AudioBuffer<float> empty (2, 0);
    juce::MidiBuffer midi;
    host.proc->processBlock (empty, midi);
    SUCCEED();
}

TEST_CASE ("State round-trip keeps parameters and UI scale", "[processor][state]")
{
    SunwaveAudioProcessor a;
    a.getState().getParameter (id::inputGain)->setValueNotifyingHost (a.getState().getParameter (id::inputGain)->convertTo0to1 (-7.5f));
    a.getState().getParameter (id::mix)->setValueNotifyingHost (a.getState().getParameter (id::mix)->convertTo0to1 (42.0f));
    a.setUiScale (1.5f);

    juce::MemoryBlock data;
    a.getStateInformation (data);

    const auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
    REQUIRE (xml != nullptr);
    CHECK (xml->getIntAttribute ("stateVersion") == SunwaveAudioProcessor::stateVersion);

    SunwaveAudioProcessor b;
    b.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK_THAT (b.getState().getRawParameterValue (id::inputGain)->load(), WithinAbs (-7.5, 0.01));
    CHECK_THAT (b.getState().getRawParameterValue (id::mix)->load(), WithinAbs (42.0, 0.1));
    CHECK_THAT (b.getUiScale(), WithinAbs (1.5, 1.0e-6));

    // Garbage must be ignored without changing anything.
    const char junk[] = "not a sunwave state";
    b.setStateInformation (junk, sizeof (junk));
    CHECK_THAT (b.getState().getRawParameterValue (id::inputGain)->load(), WithinAbs (-7.5, 0.01));
}

TEST_CASE ("Parameter text uses units", "[processor][params]")
{
    SunwaveAudioProcessor p;
    auto* in = p.getState().getParameter (id::inputGain);
    auto* mix = p.getState().getParameter (id::mix);
    CHECK (in->getText (in->convertTo0to1 (6.0f), 32) == "+6.0 dB");
    CHECK (in->getText (in->convertTo0to1 (0.0f), 32) == "0.0 dB");
    CHECK (in->getText (in->convertTo0to1 (-12.5f), 32) == "-12.5 dB");
    CHECK (mix->getText (mix->convertTo0to1 (65.0f), 32) == "65 %");
    CHECK_THAT (in->convertFrom0to1 (in->getValueForText ("+3.5 dB")), WithinAbs (3.5, 0.01));

    // Every parameter's text round-trips (hosts and clap-validator rely on it).
    for (auto* param : p.getParameters())
        for (float v : { 0.0f, 0.37f, 1.0f })
        {
            const auto text = param->getText (v, 64);
            CAPTURE (param->getName (64), v, text);
            CHECK (param->getText (param->getValueForText (text), 64) == text);
        }
}

TEST_CASE ("Host transport and MIDI reach the UI snapshot", "[processor][transport][midi]")
{
    TestHost host;
    host.playHead.bpm = 94.0;
    host.playHead.ppq = 8.0;
    juce::AudioBuffer<float> buffer (2, 1024);
    buffer.clear();
    host.process (buffer, {}, [] (juce::MidiBuffer& m, int start, int)
    {
        if (start == 0)
            m.addEvent (juce::MidiMessage::noteOn (3, 66, static_cast<juce::uint8> (100)), 10);
    });

    const auto& ui = host.proc->getUiSnapshot();
    CHECK_THAT (ui.bpm.load(), WithinAbs (94.0, 1.0e-9));
    CHECK (ui.playing.load());
    CHECK_THAT (ui.ppq.load(), WithinAbs (8.0 + 512.0 * 94.0 / 60.0 / 48000.0, 1.0e-9));
    CHECK (ui.lastNote.load() == 66);
    CHECK (ui.lastVelocity.load() == 100);
    CHECK (ui.lastChannel.load() == 3);
    CHECK (ui.heldNotes.load() == 1);
}

TEST_CASE ("Parameter residues near the neutral values still give a bit-exact pass-through", "[processor][null]")
{
    // Simulates the FMA residue seen on arm64 (0 dB default stored as ~3.6e-7 dB).
    CHECK (GainStage::dbToGain (3.576e-7f) == 1.0f);
    CHECK (GainStage::dbToGain (-5.0e-4f) == 1.0f);
    CHECK (GainStage::dbToGain (0.01f) > 1.0f);   // the smallest real step is not swallowed
}

TEST_CASE ("Phase-1 projects load with the new modules off; oversampling persists", "[processor][state]")
{
    // A phase-1 state (version 1): only the three phase-1 parameters, no oversampling property.
    juce::ValueTree v1 ("SunwaveState");
    v1.setProperty ("stateVersion", 1, nullptr);
    v1.setProperty ("uiScale", 1.25, nullptr);
    for (auto [pid, value] : { std::pair { id::inputGain, -3.0f }, std::pair { id::outputGain, 1.5f }, std::pair { id::mix, 60.0f } })
    {
        juce::ValueTree p ("PARAM");
        p.setProperty ("id", pid, nullptr);
        p.setProperty ("value", value, nullptr);
        v1.appendChild (p, nullptr);
    }
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary (*v1.createXml(), data);

    SunwaveAudioProcessor p;
    p.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK_THAT (p.getState().getRawParameterValue (id::inputGain)->load(), WithinAbs (-3.0, 0.01));
    CHECK_THAT (p.getState().getRawParameterValue (id::mix)->load(), WithinAbs (60.0, 0.1));
    for (const char* off : { id::waveOn, id::toneOn, id::widthOn })
        CHECK (p.getState().getRawParameterValue (off)->load() < 0.5f);
    CHECK (p.getState().getRawParameterValue (id::limiterOn)->load() > 0.5f);
    CHECK (p.getOversampling() == 4);

    // Round trip of the phase-2 state, including the oversampling factor (not a parameter).
    p.setOversampling (2);
    p.getState().getParameter (id::waveCurve)->setValueNotifyingHost (p.getState().getParameter (id::waveCurve)->convertTo0to1 (3.0f));
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    SunwaveAudioProcessor q;
    q.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (q.getOversampling() == 2);
    CHECK_THAT (q.getState().getRawParameterValue (id::waveCurve)->load(), WithinAbs (3.0, 1.0e-6));
    const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (xml->getIntAttribute ("stateVersion") == SunwaveAudioProcessor::stateVersion);
}

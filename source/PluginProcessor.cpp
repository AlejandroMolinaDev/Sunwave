#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "core/Sanitize.h"

namespace sunwave
{

namespace
{
    const juce::Identifier stateType { "SunwaveState" };
    const juce::Identifier stateVersionId { "stateVersion" };
    const juce::Identifier uiScaleId { "uiScale" };

    void storeMax (std::atomic<float>& target, float value) noexcept
    {
        if (value > target.load (std::memory_order_relaxed))
            target.store (value, std::memory_order_relaxed);
    }

    /** Percent -> 0..1, snapping residues within 0.001 % to exactly 0 or 1 (see GainStage::dbToGain). */
    float mixFromPercent (float percent) noexcept
    {
        const float m = juce::jlimit (0.0f, 1.0f, percent * 0.01f);
        if (m < 1.0e-5f)
            return 0.0f;
        if (m > 1.0f - 1.0e-5f)
            return 1.0f;
        return m;
    }
} // namespace

SunwaveAudioProcessor::SunwaveAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, stateType, params::createLayout()),
      paramRefs (state)
{
    // Effect modules are added to `chain` phase by phase (WAVE in phase 2...).
}

bool SunwaveAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out == juce::AudioChannelSet::mono())
        return in == juce::AudioChannelSet::mono();
    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    return false;
}

void SunwaveAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedBlockSize = juce::jmax (1, samplesPerBlock);
    numProcessChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());

    const ProcessSpec spec { sampleRate, preparedBlockSize, numProcessChannels };
    chain.prepare (spec);

    const int latency = chain.latencySamples();
    inputGain.prepare (sampleRate);
    outputGain.prepare (sampleRate);
    mixer.prepare (sampleRate, numProcessChannels, preparedBlockSize, latency);
    mixer.setLatency (latency);
    setLatencySamples (latency);

    transport.prepare (sampleRate);
    midiState.reset();
    snapParameters();

    ui.sampleRate.store (sampleRate);
}

void SunwaveAudioProcessor::reset()
{
    // Called by hosts when playback stops/restarts processing: clear delay lines and tails.
    chain.reset();
    mixer.reset();
    transport.reset();
    midiState.allNotesOff();
    snapParameters();
}

double SunwaveAudioProcessor::getTailLengthSeconds() const
{
    return chain.tailSeconds() * tailMargin;
}

void SunwaveAudioProcessor::snapParameters() noexcept
{
    inputGain.snapToDb (paramRefs.inputGainDb->load());
    outputGain.snapToDb (paramRefs.outputGainDb->load());
    mixer.snapMix (mixFromPercent (paramRefs.mixPercent->load()));
}

void SunwaveAudioProcessor::updateParameterTargets() noexcept
{
    inputGain.setTargetDb (paramRefs.inputGainDb->load());
    outputGain.setTargetDb (paramRefs.outputGainDb->load());
    mixer.setTargetMix (mixFromPercent (paramRefs.mixPercent->load()));
}

void SunwaveAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int chans = juce::jmin (numProcessChannels, numOut, buffer.getNumChannels());

    // Mono -> stereo: the right channel starts as a copy of the mono input.
    if (numIn == 1 && chans == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
    for (int c = juce::jmax (chans, numIn); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    const auto hostInfo = HostTimeInfo::fromPlayHead (getPlayHead());
    const auto& t = transport.update (hostInfo, numSamples);
    publishTransport (t);

    if (numSamples == 0 || chans == 0)
    {
        midiState.process (midi);
        midi.clear();
        return;
    }

    // Input: sanitise (NaN/Inf -> 0) and measure the meter peak in one pass per channel.
    // sanitize() is stateless per sample, so doing it for the whole host block here is
    // identical to doing it per chunk.
    for (int c = 0; c < chans; ++c)
        storeMax (ui.inputPeak[static_cast<size_t> (c)], sanitizeAndPeak (buffer.getWritePointer (c), numSamples));

    updateParameterTargets();

    // Hosts may send blocks larger than announced: process in prepared-size chunks.
    for (int offset = 0; offset < numSamples; offset += preparedBlockSize)
    {
        const int len = juce::jmin (preparedBlockSize, numSamples - offset);
        for (int c = 0; c < chans; ++c)
            chunkPointers[static_cast<size_t> (c)] = buffer.getWritePointer (c, offset);

        const TransportState chunkTime = offset > 0 ? t.atOffset (offset) : t;
        midiState.process (midi, offset, offset + len);   // events of this chunk only

        const AudioView io { chunkPointers.data(), chans, len };
        const ProcessContext ctx { chunkTime, midiState };
        processChunk (io, ctx);
    }

    midi.clear();

    // Output: same single pass (sanitised output + meter peak).
    for (int c = 0; c < chans; ++c)
        storeMax (ui.outputPeak[static_cast<size_t> (c)], sanitizeAndPeak (buffer.getWritePointer (c), numSamples));

    ui.lastBlockSize.store (numSamples, std::memory_order_relaxed);
    ui.lastNote.store (midiState.lastNote(), std::memory_order_relaxed);
    ui.lastVelocity.store (midiState.lastVelocity(), std::memory_order_relaxed);
    ui.lastChannel.store (midiState.lastChannel(), std::memory_order_relaxed);
    ui.heldNotes.store (midiState.numHeld(), std::memory_order_relaxed);
    ui.noteOnCount.store (midiState.noteOnCount(), std::memory_order_relaxed);
}

void SunwaveAudioProcessor::processChunk (const AudioView& io, const ProcessContext& ctx) noexcept
{
    // Input and output sanitising happen once per host block in processBlock().
    inputGain.process (io);
    mixer.pushDry (io);         // dry is taken after INPUT (INPUT trims the whole plugin)
    chain.process (io, ctx);
    mixer.mix (io);
    // TODO(phase 2): soft output limiter (ceiling -0.3 dBFS) goes here, before OUTPUT.
    outputGain.process (io);
}

void SunwaveAudioProcessor::publishTransport (const TransportState& t) noexcept
{
    ui.bpm.store (t.bpm, std::memory_order_relaxed);
    ui.ppq.store (t.ppqStart, std::memory_order_relaxed);
    ui.hostPpq.store (t.hostPpq, std::memory_order_relaxed);
    ui.hostPpqValid.store (t.hostPpqValid, std::memory_order_relaxed);
    ui.barStartPpq.store (t.barStartPpq, std::memory_order_relaxed);
    ui.playing.store (t.isPlaying, std::memory_order_relaxed);
    ui.hostSync.store (t.hostSync, std::memory_order_relaxed);
    ui.looping.store (t.looping, std::memory_order_relaxed);
    ui.timeSigNumerator.store (t.timeSigNumerator, std::memory_order_relaxed);
    ui.timeSigDenominator.store (t.timeSigDenominator, std::memory_order_relaxed);
    if (t.jumped && t.hostSync)   // playback start, loop restart or user jump
        ui.jumpCount.fetch_add (1, std::memory_order_relaxed);
}

juce::String SunwaveAudioProcessor::getFormatName() const
{
    if (is_clap)
        return "CLAP";
    return juce::AudioProcessor::getWrapperTypeDescription (wrapperType);
}

juce::AudioProcessorEditor* SunwaveAudioProcessor::createEditor()
{
    return new SunwaveEditor (*this);
}

void SunwaveAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty (stateVersionId, stateVersion, nullptr);
    tree.setProperty (uiScaleId, static_cast<double> (uiScale.load()), nullptr);
    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void SunwaveAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (stateType))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    // Future versions migrate older states here (tree[stateVersionId] < stateVersion).
    uiScale.store (juce::jlimit (0.75f, 2.0f, static_cast<float> (static_cast<double> (tree.getProperty (uiScaleId, 1.0)))));
    state.replaceState (tree);
}

} // namespace sunwave

// Plugin entry point used by every format wrapper.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new sunwave::SunwaveAudioProcessor();
}

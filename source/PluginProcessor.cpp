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
    const juce::Identifier oversamplingId { "oversampling" };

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

    /**
     * Values within `eps` of an identity point become exactly that point. Hosts and CPUs can
     * deliver residues: on arm64 the compiler fuses JUCE's snap-to-interval (start + step * n)
     * into an FMA, so Sunlight's 0 dB default (range -6..+6, step 0.01) arrives as -1.3e-7 and
     * TONE would never reach its bit-exact bypass. Same idea as mixFromPercent above.
     */
    float snapNear (float value, float identity, float eps) noexcept
    {
        return std::abs (value - identity) <= eps ? identity : value;
    }
    constexpr float identityEps = 1.0e-4f;   // dB or %: far below any audible or visible step
} // namespace

SunwaveAudioProcessor::SunwaveAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, stateType, params::createLayout()),
      paramRefs (state)
{
    // Fixed chain order (SPEC 6). Later phases insert their modules between WAVE and TONE.
    {
        auto m = std::make_unique<wave::WaveModule>();
        wave = m.get();
        waveSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<island::IslandModule>();
        island = m.get();
        islandSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<breeze::BreezeModule>();
        breeze = m.get();
        breezeSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<tide::TideModule>();
        tide = m.get();
        tideSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<echo::EchoModule>();
        echo = m.get();
        echoSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<shore::ShoreModule>();
        shore = m.get();
        shore->setEchoBus (&echo->getBus());
        shoreSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<ToneModule>();
        tone = m.get();
        toneSlot = &chain.add (std::move (m));
    }
    {
        auto m = std::make_unique<WidthModule>();
        width = m.get();
        widthSlot = &chain.add (std::move (m));
    }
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
    applyModuleSettings (true);   // slots start in the requested on/off state (snapParameters() below
    chain.prepare (spec);         // sets the modules' values again after prepare)
    limiter.prepare (sampleRate);
    waveLfo.prepare (sampleRate);
    keyListener.prepare (sampleRate);
    waveDepth.prepare (sampleRate, tide::TideModule::rampSeconds);
    waveDriveMod.assign (static_cast<size_t> (preparedBlockSize), 0.0f);
    corrLR = corrLL = corrRR = 0.0;
    corrCoeff = std::exp (-1.0 / (0.3 * sampleRate));   // ~300 ms correlation window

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
    limiter.reset();
    waveLfo.reset();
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
    applyModuleSettings (true);
}

void SunwaveAudioProcessor::updateParameterTargets() noexcept
{
    inputGain.setTargetDb (paramRefs.inputGainDb->load());
    outputGain.setTargetDb (paramRefs.outputGainDb->load());
    mixer.setTargetMix (mixFromPercent (paramRefs.mixPercent->load()));
    applyModuleSettings (false);
}

void SunwaveAudioProcessor::applyModuleSettings (bool snap) noexcept
{
    const auto& p = paramRefs;
    auto on = [] (std::atomic<float>* a) { return a->load (std::memory_order_relaxed) > 0.5f; };

    wave::WaveSettings ws;
    ws.curve = static_cast<wave::Curve> (juce::jlimit (0, wave::numCurves - 1, juce::roundToInt (p.waveCurve->load())));
    ws.driveDb = p.waveDriveDb->load();
    ws.symmetry = p.waveSymmetry->load();
    ws.toneHz = p.waveToneHz->load();
    ws.morph = snapNear (p.waveMorphPercent->load(), 0.0f, identityEps) * 0.01;
    ws.mix = mixFromPercent (p.waveMixPercent->load());
    ws.autoGain = on (p.waveAutoGain);
    wave->setOversamplingFactorLog2 (oversampling.load (std::memory_order_relaxed) <= 2 ? 1 : 2);

    waveSlot->setEnabled (on (p.waveOn));
    toneSlot->setEnabled (on (p.toneOn));
    widthSlot->setEnabled (on (p.widthOn));

    applyIslandSettings (snap);
    applyBreezeSettings (snap);
    applyTideSettings (snap);
    applyEchoSettings (snap);
    applyShoreSettings (snap);

    const float sunlightDb = snapNear (p.toneSunlightDb->load(), 0.0f, identityEps);
    const float airDb = snapNear (p.toneAirDb->load(), 0.0f, identityEps);
    const float widthPercent = snapNear (p.widthPercent->load(), 100.0f, identityEps);

    if (snap)
    {
        wave->snapToSettings (ws);
        tone->snapGains (sunlightDb, airDb);
        width->snapSettings (widthPercent, on (p.widthMonoBass));
        limiter.snapEnabled (on (p.limiterOn));
    }
    else
    {
        wave->setSettings (ws);
        tone->setGains (sunlightDb, airDb);
        width->setSettings (widthPercent, on (p.widthMonoBass));
        limiter.setEnabled (on (p.limiterOn));
    }
}

void SunwaveAudioProcessor::applyIslandSettings (bool snap) noexcept
{
    const auto& p = paramRefs;
    auto choice = [] (std::atomic<float>* a, int last) { return juce::jlimit (0, last, juce::roundToInt (a->load())); };
    island::IslandSettings s;
    s.model = static_cast<island::Model> (choice (p.islandModel, island::numModels - 1));
    s.tuning = static_cast<island::Tuning> (choice (p.islandTuning, 2));
    s.key = choice (p.islandKey, 11);
    s.scale = choice (p.islandScale, island::numScales - 1);
    s.hold = p.islandHold->load() > 0.5f;
    s.sympathetic = p.islandExcite->load() > 0.5f;
    s.sensitivity = p.islandSensitivity->load() * 0.01f;
    s.decaySeconds = p.islandDecay->load();
    s.brightness = p.islandBrightness->load() * 0.01;
    s.octave = choice (p.islandOctave, 2) - 1;
    s.spread = p.islandSpread->load() * 0.01f;
    s.mix = mixFromPercent (p.islandMix->load());
    islandSlot->setEnabled (p.islandOn->load() > 0.5f);
    snap ? island->snapSettings (s) : island->setSettings (s);
}

void SunwaveAudioProcessor::applyDetectedKey (const island::DetectedKey& key)
{
    if (key.root < 0)
        return;
    for (const auto& [pid, value] : { std::pair { params::id::islandKey, key.root }, std::pair { params::id::islandScale, key.minor ? 1 : 0 } })
        if (auto* param = state.getParameter (pid))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (value)));
            param->endChangeGesture();
        }
}

void SunwaveAudioProcessor::applyBreezeSettings (bool snap) noexcept
{
    const auto& p = paramRefs;
    breeze::BreezeSettings s;
    s.voices = 2 + juce::roundToInt (p.breezeVoices->load());
    s.rateHz = p.breezeRate->load();
    s.depth = p.breezeDepth->load() * 0.01f;
    s.spread = p.breezeSpread->load() * 0.01f;
    s.mix = mixFromPercent (p.breezeMix->load());
    s.wowCents = snapNear (p.breezeWow->load(), 0.0f, identityEps);
    s.wowRateHz = p.breezeWowRate->load();
    s.flutter = snapNear (p.breezeFlutter->load(), 0.0f, identityEps) * 0.01f;
    breezeSlot->setEnabled (p.breezeOn->load() > 0.5f);
    snap ? breeze->snapSettings (s) : breeze->setSettings (s);
}

void SunwaveAudioProcessor::applyTideSettings (bool snap) noexcept
{
    const auto& p = paramRefs;
    const float master = snapNear (p.tideDepth->load(), 0.0f, identityEps) * 0.01f;
    auto depth = [master] (std::atomic<float>* a) { return master * snapNear (a->load(), 0.0f, identityEps) * 0.01f; };
    const bool on = p.tideOn->load() > 0.5f;

    tide::TideSettings s;
    s.lfo.shape = static_cast<tide::Shape> (juce::jlimit (0, tide::numShapes - 1, juce::roundToInt (p.tideShape->load())));
    s.lfo.sync = p.tideSync->load() > 0.5f;
    s.lfo.division = juce::roundToInt (p.tideRate->load());
    s.lfo.rateHz = p.tideRateHz->load();
    s.lfo.swing = snapNear (p.tideSwing->load(), 0.0f, identityEps) * 0.01;
    s.volumeDepth = depth (p.tideVolume);
    s.panDepth = depth (p.tidePan);
    s.filterDepth = depth (p.tideFilter);
    s.filterType = static_cast<tide::FilterType> (juce::jlimit (0, 2, juce::roundToInt (p.tideFilterType->load())));
    s.steepFilter = p.tideFilterSlope->load() > 0.5f;
    s.cutoffHz = p.tideCutoff->load();
    s.resonance = p.tideResonance->load() * 0.01f;
    tideSlot->setEnabled (on);
    snap ? tide->snapSettings (s) : tide->setSettings (s);

    waveLfo.setSettings (s.lfo);
    const float waveDb = on ? depth (p.tideWave) * params::range::tideWaveMaxDb : 0.0f;
    snap ? waveDepth.snapTo (waveDb) : waveDepth.setTarget (waveDb);
}

void SunwaveAudioProcessor::applyEchoSettings (bool snap) noexcept
{
    const auto& p = paramRefs;
    echo::EchoSettings s;
    s.sync = p.echoSync->load() > 0.5f;
    s.division = juce::roundToInt (p.echoTime->load());
    s.timeMs = p.echoTimeMs->load();
    s.character = echo::characterFor (static_cast<echo::Mode> (juce::jlimit (0, 2, juce::roundToInt (p.echoMode->load()))));
    s.feedback = p.echoFeedback->load() * 0.01f;
    s.pingPong = p.echoPingPong->load() > 0.5f;
    s.toneHz = p.echoTone->load();
    s.duckDb = snapNear (p.echoDuck->load(), 0.0f, identityEps);
    s.sendToShore = mixFromPercent (p.echoSend->load());
    s.mix = mixFromPercent (p.echoMix->load());
    echoSlot->setEnabled (p.echoOn->load() > 0.5f);
    snap ? echo->snapSettings (s) : echo->setSettings (s);
}

void SunwaveAudioProcessor::applyShoreSettings (bool snap) noexcept
{
    const auto& p = paramRefs;
    shore::ShoreSettings s;
    s.space = static_cast<shore::Space> (juce::jlimit (0, shore::numSpaces - 1, juce::roundToInt (p.shoreSpace->load())));
    s.decaySeconds = p.shoreDecay->load();
    s.size = p.shoreSize->load() * 0.01;
    s.preDelaySync = juce::roundToInt (p.shorePreDelaySync->load());
    s.preDelayMs = p.shorePreDelay->load();
    s.damping = p.shoreDamping->load() * 0.01;
    s.duckDb = snapNear (p.shoreDuck->load(), 0.0f, identityEps);
    s.mix = mixFromPercent (p.shoreMix->load());
    shoreSlot->setEnabled (p.shoreOn->load() > 0.5f);
    snap ? shore->snapSettings (s) : shore->setSettings (s);
}

void SunwaveAudioProcessor::modulateWaveDrive (const ProcessContext& ctx, int numSamples) noexcept
{
    const bool moving = waveDepth.isSmoothing() || ! exactlyEqual (waveDepth.getCurrent(), 0.0f);
    if (! moving && ! tideSlot->isProcessing() && paramRefs.tideOn->load() <= 0.5f)
    {
        waveLfo.reset();
        wave->setDriveModulation (nullptr);
        return;
    }
    // The twin runs whenever TIDE does, so its free-running (Hz) phase never drifts from TIDE's.
    // The shaper sits half-way through WAVE's (linear-phase) latency.
    const auto atShaper = ctx.transport.atOffset (-waveSlot->latencySamples() / 2);
    waveLfo.process (atShaper, 0, numSamples, waveDriveMod.data());
    for (int i = 0; i < numSamples; ++i)
        waveDriveMod[static_cast<size_t> (i)] *= waveDepth.next();
    wave->setDriveModulation (moving ? waveDriveMod.data() : nullptr);
}

void SunwaveAudioProcessor::updateCorrelation (const juce::AudioBuffer<float>& buffer, int chans, int numSamples) noexcept
{
    if (chans < 2 || numSamples <= 0)
    {
        ui.correlation.store (1.0f, std::memory_order_relaxed);
        return;
    }
    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getReadPointer (1);
    double lr = 0.0, ll = 0.0, rr = 0.0;
    for (int i = 0; i < numSamples; ++i)
    {
        lr += static_cast<double> (l[i]) * r[i];
        ll += static_cast<double> (l[i]) * l[i];
        rr += static_cast<double> (r[i]) * r[i];
    }
    // One-pole smoothing per block, ~300 ms whatever the block size.
    const double a = std::pow (corrCoeff, static_cast<double> (numSamples));
    corrLR = a * corrLR + lr;
    corrLL = a * corrLL + ll;
    corrRR = a * corrRR + rr;
    const double den = std::sqrt (corrLL * corrRR);
    ui.correlation.store (den > 1.0e-12 ? static_cast<float> (corrLR / den) : 1.0f, std::memory_order_relaxed);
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

    // Input: sanitise (NaN/Inf -> 0) and measure the meter peak in one fused pass per channel.
    // sanitize() is stateless per sample, so it runs once over the whole host block.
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
        const ProcessContext ctx { chunkTime, midiState, 0 };
        processChunk (io, ctx);
    }

    midi.clear();

    // Output: same single pass (sanitised output + meter peak).
    for (int c = 0; c < chans; ++c)
        storeMax (ui.outputPeak[static_cast<size_t> (c)], sanitizeAndPeak (buffer.getWritePointer (c), numSamples));

    updateCorrelation (buffer, chans, numSamples);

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
    keyListener.push (io);      // only while Listen is recording
    mixer.pushDry (io);         // dry is taken after INPUT (INPUT trims the whole plugin)
    modulateWaveDrive (ctx, io.numSamples);
    echo->clearBus();           // refilled by ECHO if it runs, read by SHORE
    chain.process (io, ctx);
    mixer.mix (io);
    limiter.process (io);       // safety ceiling -0.3 dBFS, transparent below -1 dBFS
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
    tree.setProperty (oversamplingId, oversampling.load(), nullptr);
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
    setOversampling (static_cast<int> (tree.getProperty (oversamplingId, 4)));
    state.replaceState (tree);
}

} // namespace sunwave

// Plugin entry point used by every format wrapper.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new sunwave::SunwaveAudioProcessor();
}

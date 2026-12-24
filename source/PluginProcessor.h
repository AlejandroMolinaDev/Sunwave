#pragma once

#include "core/SignalChain.h"
#include "core/Transport.h"
#include "midi/MidiState.h"
#include "modules/breeze/BreezeModule.h"
#include "modules/echo/EchoModule.h"
#include "modules/io/DryWetMixer.h"
#include "modules/io/GainStage.h"
#include "modules/island/IslandModule.h"
#include "modules/island/KeyListener.h"
#include "modules/limiter/SoftLimiter.h"
#include "modules/shore/ShoreModule.h"
#include "modules/tide/TideModule.h"
#include "modules/tone/ToneModule.h"
#include "modules/wave/WaveModule.h"
#include "modules/width/WidthModule.h"
#include "params/ParameterLayout.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <clap-juce-extensions/clap-juce-extensions.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace sunwave
{

/** Lock-free data published by the audio thread for the editor (read at 30 fps). */
struct UiSnapshot
{
    std::atomic<double> bpm { 120.0 };
    std::atomic<double> ppq { 0.0 };            // DSP position (free-running when stopped)
    std::atomic<double> hostPpq { 0.0 };        // position reported by the host (cursor when stopped)
    std::atomic<bool> hostPpqValid { false };
    std::atomic<double> barStartPpq { 0.0 };
    std::atomic<bool> playing { false };
    std::atomic<bool> hostSync { false };
    std::atomic<bool> looping { false };
    std::atomic<int> timeSigNumerator { 4 };
    std::atomic<int> timeSigDenominator { 4 };
    std::atomic<std::uint32_t> jumpCount { 0 };

    std::atomic<int> lastNote { -1 };
    std::atomic<int> lastVelocity { 0 };
    std::atomic<int> lastChannel { 0 };
    std::atomic<int> heldNotes { 0 };
    std::atomic<std::uint32_t> noteOnCount { 0 };

    std::atomic<double> sampleRate { 0.0 };
    std::atomic<int> lastBlockSize { 0 };

    std::array<std::atomic<float>, 2> inputPeak {};
    std::array<std::atomic<float>, 2> outputPeak {};

    std::atomic<float> correlation { 1.0f };      // output L/R correlation (-1..+1), ~300 ms

    static_assert (std::atomic<double>::is_always_lock_free, "UI snapshot must be lock-free");
};

class SunwaveAudioProcessor final : public juce::AudioProcessor,
                                    public clap_juce_extensions::clap_properties
{
public:
    SunwaveAudioProcessor();
    ~SunwaveAudioProcessor() override = default;

    // --- juce::AudioProcessor ------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Sunwave ---------------------------------------------------------
    static constexpr int stateVersion = 5;   // 2: phase-2 parameters + oversampling; 3: BREEZE, TIDE; 4: ECHO, SHORE; 5: ISLAND
    static constexpr double tailMargin = 1.5;   // SPEC 12: real tail x 1.5

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** The effect chain. Tests may append modules here before prepareToPlay(). */
    SignalChain& getChain() noexcept { return chain; }
    UiSnapshot& getUiSnapshot() noexcept { return ui; }

    /** Plugin format actually loaded by the host ("VST3", "AU", "CLAP", "Standalone"). */
    juce::String getFormatName() const;

    /** WAVE oversampling factor, 2 or 4 (not a host parameter, saved in the project state). */
    int getOversampling() const noexcept { return oversampling.load(); }
    void setOversampling (int factor) noexcept { oversampling.store (factor <= 2 ? 2 : 4); }

    /** WAVE input frames for the visor (UI thread reads, audio thread writes). */
    ScopeTap& getWaveScope() noexcept { return wave->scope(); }

    /** ISLAND's Listen button (message thread): records the input and detects its key. */
    island::KeyListener& getKeyListener() noexcept { return keyListener; }
    /** Writes the detected key into the KEY and SCALE parameters. Message thread. */
    void applyDetectedKey (const island::DetectedKey& key);

    /** TIDE's LFO right now (-1 .. +1), for the UI light. */
    float getTideValue() const noexcept { return tide->currentValue(); }

    /** Editor scale (not a host parameter, saved in the project state). */
    float getUiScale() const noexcept { return uiScale.load(); }
    void setUiScale (float s) noexcept { uiScale.store (s); }

private:
    void processChunk (const AudioView& io, const ProcessContext& ctx) noexcept;
    void publishTransport (const TransportState& t) noexcept;
    void updateParameterTargets() noexcept;
    void snapParameters() noexcept;
    void applyModuleSettings (bool snap) noexcept;
    void applyBreezeSettings (bool snap) noexcept;
    void applyTideSettings (bool snap) noexcept;
    void applyIslandSettings (bool snap) noexcept;
    void applyEchoSettings (bool snap) noexcept;
    void applyShoreSettings (bool snap) noexcept;
    void modulateWaveDrive (const ProcessContext& ctx, int numSamples) noexcept;
    void updateCorrelation (const juce::AudioBuffer<float>& buffer, int chans, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState state;
    params::ParamRefs paramRefs;

    TransportTracker transport;
    MidiState midiState;
    SignalChain chain;
    GainStage inputGain, outputGain;
    DryWetMixer mixer;
    SoftLimiter limiter;

    // Chain modules (owned by `chain`, in SPEC order: WAVE, ISLAND, BREEZE, TIDE, ECHO, SHORE, TONE, WIDTH).
    wave::WaveModule* wave = nullptr;
    island::IslandModule* island = nullptr;
    breeze::BreezeModule* breeze = nullptr;
    tide::TideModule* tide = nullptr;
    echo::EchoModule* echo = nullptr;
    shore::ShoreModule* shore = nullptr;
    ToneModule* tone = nullptr;
    WidthModule* width = nullptr;
    ModuleSlot* waveSlot = nullptr;
    ModuleSlot* islandSlot = nullptr;
    ModuleSlot* breezeSlot = nullptr;
    ModuleSlot* tideSlot = nullptr;
    ModuleSlot* echoSlot = nullptr;
    ModuleSlot* shoreSlot = nullptr;
    ModuleSlot* toneSlot = nullptr;
    ModuleSlot* widthSlot = nullptr;

    island::KeyListener keyListener;

    // TIDE's fourth destination: WAVE comes before TIDE in the chain, so its Drive is moved by a
    // twin of TIDE's LFO, evaluated at the musical time of the audio inside WAVE.
    tide::TideLfo waveLfo;
    LinearSmoother waveDepth;            // dB
    std::vector<float> waveDriveMod;

    double corrLR = 0.0, corrLL = 0.0, corrRR = 0.0, corrCoeff = 0.99;

    int preparedBlockSize = 0;
    int numProcessChannels = 2;
    std::array<float*, 2> chunkPointers {};

    UiSnapshot ui;
    std::atomic<float> uiScale { 1.0f };
    std::atomic<int> oversampling { 4 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SunwaveAudioProcessor)
};

} // namespace sunwave

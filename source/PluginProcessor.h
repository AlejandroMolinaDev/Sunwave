#pragma once

#include "core/SignalChain.h"
#include "core/Transport.h"
#include "midi/MidiState.h"
#include "modules/io/DryWetMixer.h"
#include "modules/io/GainStage.h"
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
    static constexpr int stateVersion = 1;
    static constexpr double tailMargin = 1.5;   // SPEC 12: real tail x 1.5

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** The effect chain. Tests may append modules here before prepareToPlay(). */
    SignalChain& getChain() noexcept { return chain; }
    UiSnapshot& getUiSnapshot() noexcept { return ui; }

    /** Plugin format actually loaded by the host ("VST3", "AU", "CLAP", "Standalone"). */
    juce::String getFormatName() const;

    /** Editor scale (not a host parameter, saved in the project state). */
    float getUiScale() const noexcept { return uiScale.load(); }
    void setUiScale (float s) noexcept { uiScale.store (s); }

private:
    void processChunk (const AudioView& io, const ProcessContext& ctx) noexcept;
    void publishTransport (const TransportState& t) noexcept;
    void updateParameterTargets() noexcept;
    void snapParameters() noexcept;

    juce::AudioProcessorValueTreeState state;
    params::ParamRefs paramRefs;

    TransportTracker transport;
    MidiState midiState;
    SignalChain chain;
    GainStage inputGain, outputGain;
    DryWetMixer mixer;

    int preparedBlockSize = 0;
    int numProcessChannels = 2;
    std::array<float*, 2> chunkPointers {};

    UiSnapshot ui;
    std::atomic<float> uiScale { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SunwaveAudioProcessor)
};

} // namespace sunwave

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::params
{

/** Builds the full host parameter layout. */
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** Text formatting shared by the host and the UI ("+6.0 dB", "65 %"). */
juce::String formatDecibels (float db);
juce::String formatPercent (float percent);

/**
 * Cached, lock-free pointers to the raw parameter values (read on the audio
 * thread). Built once in the processor constructor.
 */
struct ParamRefs
{
    explicit ParamRefs (juce::AudioProcessorValueTreeState& state);

    std::atomic<float>* inputGainDb = nullptr;
    std::atomic<float>* outputGainDb = nullptr;
    std::atomic<float>* mixPercent = nullptr;
};

} // namespace sunwave::params

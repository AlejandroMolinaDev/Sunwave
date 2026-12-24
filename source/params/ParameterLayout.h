#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::params
{

/** Builds the full host parameter layout. */
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** Text formatting shared by the host and the UI ("+6.0 dB", "65 %"). */
juce::String formatDecibels (float db);
juce::String formatPercent (float percent);
juce::String formatHertz (float hz);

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

    std::atomic<float>* waveOn = nullptr;
    std::atomic<float>* waveCurve = nullptr;
    std::atomic<float>* waveDriveDb = nullptr;
    std::atomic<float>* waveSymmetry = nullptr;
    std::atomic<float>* waveToneHz = nullptr;
    std::atomic<float>* waveMorphPercent = nullptr;
    std::atomic<float>* waveMixPercent = nullptr;
    std::atomic<float>* waveAutoGain = nullptr;

    std::atomic<float>* toneOn = nullptr;
    std::atomic<float>* toneSunlightDb = nullptr;
    std::atomic<float>* toneAirDb = nullptr;

    std::atomic<float>* widthOn = nullptr;
    std::atomic<float>* widthPercent = nullptr;
    std::atomic<float>* widthMonoBass = nullptr;

    std::atomic<float>* limiterOn = nullptr;
};

} // namespace sunwave::params

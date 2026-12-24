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
juce::String formatSlowHertz (float hz);   // "0.50 Hz"
juce::String formatMilliseconds (float ms);
juce::String formatSeconds (float seconds);
juce::String formatBipolarPercent (float percent);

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

    std::atomic<float>* breezeOn = nullptr;
    std::atomic<float>* breezeVoices = nullptr;
    std::atomic<float>* breezeRate = nullptr;
    std::atomic<float>* breezeDepth = nullptr;
    std::atomic<float>* breezeSpread = nullptr;
    std::atomic<float>* breezeMix = nullptr;
    std::atomic<float>* breezeWow = nullptr;
    std::atomic<float>* breezeWowRate = nullptr;
    std::atomic<float>* breezeFlutter = nullptr;
    std::atomic<float>* tideOn = nullptr;
    std::atomic<float>* tideDepth = nullptr;
    std::atomic<float>* tideShape = nullptr;
    std::atomic<float>* tideSync = nullptr;
    std::atomic<float>* tideRate = nullptr;
    std::atomic<float>* tideRateHz = nullptr;
    std::atomic<float>* tideSwing = nullptr;
    std::atomic<float>* tideVolume = nullptr;
    std::atomic<float>* tidePan = nullptr;
    std::atomic<float>* tideWave = nullptr;
    std::atomic<float>* tideFilter = nullptr;
    std::atomic<float>* tideFilterType = nullptr;
    std::atomic<float>* tideFilterSlope = nullptr;
    std::atomic<float>* tideCutoff = nullptr;
    std::atomic<float>* tideResonance = nullptr;

    std::atomic<float>* echoOn = nullptr;
    std::atomic<float>* echoMode = nullptr;
    std::atomic<float>* echoSync = nullptr;
    std::atomic<float>* echoTime = nullptr;
    std::atomic<float>* echoTimeMs = nullptr;
    std::atomic<float>* echoFeedback = nullptr;
    std::atomic<float>* echoPingPong = nullptr;
    std::atomic<float>* echoTone = nullptr;
    std::atomic<float>* echoDuck = nullptr;
    std::atomic<float>* echoSend = nullptr;
    std::atomic<float>* echoMix = nullptr;
    std::atomic<float>* shoreOn = nullptr;
    std::atomic<float>* shoreSpace = nullptr;
    std::atomic<float>* shoreDecay = nullptr;
    std::atomic<float>* shoreSize = nullptr;
    std::atomic<float>* shorePreDelaySync = nullptr;
    std::atomic<float>* shorePreDelay = nullptr;
    std::atomic<float>* shoreDamping = nullptr;
    std::atomic<float>* shoreDuck = nullptr;
    std::atomic<float>* shoreMix = nullptr;

    std::atomic<float>* islandOn = nullptr;
    std::atomic<float>* islandModel = nullptr;
    std::atomic<float>* islandTuning = nullptr;
    std::atomic<float>* islandKey = nullptr;
    std::atomic<float>* islandScale = nullptr;
    std::atomic<float>* islandHold = nullptr;
    std::atomic<float>* islandExcite = nullptr;
    std::atomic<float>* islandSensitivity = nullptr;
    std::atomic<float>* islandDecay = nullptr;
    std::atomic<float>* islandBrightness = nullptr;
    std::atomic<float>* islandOctave = nullptr;
    std::atomic<float>* islandSpread = nullptr;
    std::atomic<float>* islandMix = nullptr;

    std::atomic<float>* source = nullptr;
    std::atomic<float>* scene = nullptr;
    std::atomic<float>* summer = nullptr;
    std::atomic<float>* sunset = nullptr;
    std::atomic<float>* seaOn = nullptr;
    std::atomic<float>* seaLevel = nullptr;
    std::atomic<float>* seaBalance = nullptr;
    std::atomic<float>* seaSync = nullptr;
    std::atomic<float>* seaTime = nullptr;
    std::atomic<float>* seaBars = nullptr;
    std::atomic<float>* seaDistance = nullptr;
    std::atomic<float>* seaWidth = nullptr;
    std::atomic<float>* seaDuck = nullptr;
};

} // namespace sunwave::params

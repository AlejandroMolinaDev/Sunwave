#include "params/ParameterLayout.h"

#include "params/ParamIDs.h"

#include <cmath>
#include <memory>

namespace sunwave::params
{

juce::String formatDecibels (float db)
{
    if (std::abs (db) < 0.05f)
        return "0.0 dB";
    return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
}

juce::String formatPercent (float percent)
{
    return juce::String (juce::roundToInt (percent)) + " %";
}

namespace
{
    float parseNumber (const juce::String& text)
    {
        return text.retainCharacters ("+-.,0123456789").replaceCharacter (',', '.').getFloatValue();
    }

    std::unique_ptr<juce::AudioParameterFloat> makeGain (const char* id, const char* name)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, versionPhase1 }, name,
            juce::NormalisableRange<float> { range::gainMinDb, range::gainMaxDb, 0.01f }, 0.0f,
            juce::AudioParameterFloatAttributes()
                .withLabel ("dB")
                .withStringFromValueFunction ([] (float v, int) { return formatDecibels (v); })
                .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); }));
    }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (makeGain (id::inputGain, "Input"));
    layout.add (makeGain (id::outputGain, "Output"));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id::mix, versionPhase1 }, "Mix",
        juce::NormalisableRange<float> { 0.0f, 100.0f, 0.1f }, 100.0f,
        juce::AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return formatPercent (v); })
            .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); })));

    return layout;
}

ParamRefs::ParamRefs (juce::AudioProcessorValueTreeState& state)
    : inputGainDb (state.getRawParameterValue (id::inputGain)),
      outputGainDb (state.getRawParameterValue (id::outputGain)),
      mixPercent (state.getRawParameterValue (id::mix))
{
    jassert (inputGainDb != nullptr && outputGainDb != nullptr && mixPercent != nullptr);
}

} // namespace sunwave::params

#include "params/ParameterLayout.h"

#include "params/ParamIDs.h"

#include <cmath>
#include <functional>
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

juce::String formatHertz (float hz)
{
    if (hz >= 999.5f)
        return juce::String (hz / 1000.0f, hz < 9995.0f ? 2 : 1) + " kHz";
    return juce::String (juce::roundToInt (hz)) + " Hz";
}

namespace
{
    float parseNumber (const juce::String& text)
    {
        return text.retainCharacters ("+-.,0123456789").replaceCharacter (',', '.').getFloatValue();
    }

    /** "20.0 kHz" -> 20000, "850 Hz" -> 850, "9.2k" -> 9200 (round-trips formatHertz). */
    float parseHertz (const juce::String& text)
    {
        const float v = parseNumber (text);
        return text.containsIgnoreCase ("k") ? v * 1000.0f : v;
    }

    std::unique_ptr<juce::AudioParameterFloat> makeFloat (const char* id, const char* name, int version,
                                                          juce::NormalisableRange<float> range, float def,
                                                          const char* label,
                                                          std::function<juce::String (float)> toText,
                                                          std::function<float (const juce::String&)> fromText = parseNumber)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, version }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withLabel (label)
                .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
                .withValueFromStringFunction ([fromText] (const juce::String& t) { return fromText (t); }));
    }

    std::unique_ptr<juce::AudioParameterBool> makeBool (const char* id, const char* name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, versionPhase2 }, name, def);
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

    // --- Phase 2 ------------------------------------------------------------
    // New modules default to off (D-023): a freshly loaded plugin stays transparent.
    layout.add (makeBool (id::waveOn, "Wave On", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { id::waveCurve, versionPhase2 }, "Wave Curve",
        juce::StringArray { "Warm", "Round", "Fold", "Glass" }, 0));
    layout.add (makeFloat (id::waveDrive, "Wave Drive", versionPhase2,
                           { 0.0f, range::driveMaxDb, 0.01f }, 6.0f, "dB", [] (float v) { return formatDecibels (v); }));
    layout.add (makeFloat (id::waveSymmetry, "Wave Symmetry", versionPhase2,
                           { -1.0f, 1.0f, 0.001f }, 0.0f, "", [] (float v) { return juce::String (v, 2); }));
    {
        juce::NormalisableRange<float> toneRange { range::toneMinHz, range::toneMaxHz, 1.0f };
        toneRange.setSkewForCentre (4472.0f);   // geometric centre of 1-20 kHz
        layout.add (makeFloat (id::waveTone, "Wave Tone", versionPhase2, toneRange, range::toneMaxHz, "Hz",
                               [] (float v) { return formatHertz (v); }, parseHertz));
    }
    layout.add (makeFloat (id::waveMorph, "Wave Morph", versionPhase2,
                           { 0.0f, 100.0f, 0.1f }, 0.0f, "%", [] (float v) { return formatPercent (v); }));
    layout.add (makeFloat (id::waveMix, "Wave Mix", versionPhase2,
                           { 0.0f, 100.0f, 0.1f }, 100.0f, "%", [] (float v) { return formatPercent (v); }));
    layout.add (makeBool (id::waveAutoGain, "Wave Auto-gain", true));

    layout.add (makeBool (id::toneOn, "Tone On", false));
    layout.add (makeFloat (id::toneSunlight, "Sunlight", versionPhase2,
                           { -range::sunlightMaxDb, range::sunlightMaxDb, 0.01f }, 0.0f, "dB",
                           [] (float v) { return formatDecibels (v); }));
    layout.add (makeFloat (id::toneAir, "Air", versionPhase2,
                           { 0.0f, range::airMaxDb, 0.01f }, 0.0f, "dB", [] (float v) { return formatDecibels (v); }));

    layout.add (makeBool (id::widthOn, "Width On", false));
    layout.add (makeFloat (id::widthAmount, "Width", versionPhase2,
                           { 0.0f, range::widthMaxPercent, 0.1f }, 100.0f, "%", [] (float v) { return formatPercent (v); }));
    layout.add (makeBool (id::widthMonoBass, "Mono Bass", true));

    layout.add (makeBool (id::limiterOn, "Limiter On", true));

    return layout;
}

ParamRefs::ParamRefs (juce::AudioProcessorValueTreeState& state)
    : inputGainDb (state.getRawParameterValue (id::inputGain)),
      outputGainDb (state.getRawParameterValue (id::outputGain)),
      mixPercent (state.getRawParameterValue (id::mix)),
      waveOn (state.getRawParameterValue (id::waveOn)),
      waveCurve (state.getRawParameterValue (id::waveCurve)),
      waveDriveDb (state.getRawParameterValue (id::waveDrive)),
      waveSymmetry (state.getRawParameterValue (id::waveSymmetry)),
      waveToneHz (state.getRawParameterValue (id::waveTone)),
      waveMorphPercent (state.getRawParameterValue (id::waveMorph)),
      waveMixPercent (state.getRawParameterValue (id::waveMix)),
      waveAutoGain (state.getRawParameterValue (id::waveAutoGain)),
      toneOn (state.getRawParameterValue (id::toneOn)),
      toneSunlightDb (state.getRawParameterValue (id::toneSunlight)),
      toneAirDb (state.getRawParameterValue (id::toneAir)),
      widthOn (state.getRawParameterValue (id::widthOn)),
      widthPercent (state.getRawParameterValue (id::widthAmount)),
      widthMonoBass (state.getRawParameterValue (id::widthMonoBass)),
      limiterOn (state.getRawParameterValue (id::limiterOn))
{
    for (auto* p : { inputGainDb, outputGainDb, mixPercent, waveOn, waveCurve, waveDriveDb, waveSymmetry, waveToneHz,
                     waveMorphPercent, waveMixPercent, waveAutoGain, toneOn, toneSunlightDb, toneAirDb, widthOn,
                     widthPercent, widthMonoBass, limiterOn })
    {
        jassert (p != nullptr);
        juce::ignoreUnused (p);
    }
}

} // namespace sunwave::params

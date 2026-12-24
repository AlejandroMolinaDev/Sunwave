#include "params/ParameterLayout.h"

#include "modules/tide/TideLfo.h"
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

juce::String formatSlowHertz (float hz)
{
    return juce::String (hz, 2) + " Hz";
}

juce::String formatBipolarPercent (float percent)
{
    const int v = juce::roundToInt (percent);
    return (v > 0 ? "+" : "") + juce::String (v) + " %";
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

    std::unique_ptr<juce::AudioParameterBool> makeBool (const char* id, const char* name, bool def, int version = versionPhase2)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, version }, name, def);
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

    // --- Phase 3 ------------------------------------------------------------
    auto skewed = [] (float lo, float hi, float step, float centre)
    {
        juce::NormalisableRange<float> r { lo, hi, step };
        r.setSkewForCentre (centre);
        return r;
    };
    auto add3 = [&layout] (const char* pid, const char* name, juce::NormalisableRange<float> r, float def,
                           const char* label, juce::String (*text) (float))
    {
        layout.add (makeFloat (pid, name, versionPhase3, r, def, label, text));
    };
    auto choice3 = [&layout] (const char* pid, const char* name, juce::StringArray items, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid, versionPhase3 }, name, items, def));
    };
    const juce::NormalisableRange<float> percent { 0.0f, 100.0f, 0.1f }, bipolar { -100.0f, 100.0f, 0.1f };

    layout.add (makeBool (id::breezeOn, "Breeze On", false, versionPhase3));
    choice3 (id::breezeVoices, "Breeze Voices", { "2", "3", "4" }, 1);
    add3 (id::breezeRate, "Breeze Rate", skewed (0.05f, 3.0f, 0.001f, 0.5f), 0.5f, "Hz", formatSlowHertz);
    add3 (id::breezeDepth, "Breeze Depth", percent, 35.0f, "%", formatPercent);
    add3 (id::breezeSpread, "Breeze Spread", percent, 50.0f, "%", formatPercent);
    add3 (id::breezeMix, "Breeze Mix", percent, 50.0f, "%", formatPercent);
    add3 (id::breezeWow, "Breeze Wow", { 0.0f, range::wowMaxCents, 0.1f }, 0.0f, "ct",
          [] (float v) { return juce::String (v, 1) + " ct"; });
    add3 (id::breezeWowRate, "Breeze Wow Rate", skewed (0.2f, 3.0f, 0.001f, 0.8f), 0.6f, "Hz", formatSlowHertz);
    add3 (id::breezeFlutter, "Breeze Flutter", percent, 0.0f, "%", formatPercent);

    juce::StringArray divisionNames;
    for (const auto& d : tide::divisions)
        divisionNames.add (d.name);
    layout.add (makeBool (id::tideOn, "Tide On", false, versionPhase3));
    add3 (id::tideDepth, "Tide Depth", percent, 100.0f, "%", formatPercent);
    choice3 (id::tideShape, "Tide Shape", { "Sine", "Triangle", "Swell", "Dembow", "Random" }, 0);
    layout.add (makeBool (id::tideSync, "Tide Sync", true, versionPhase3));
    choice3 (id::tideRate, "Tide Rate", divisionNames, 7);   // 1/2: Dembow steps are sixteenths
    add3 (id::tideRateHz, "Tide Rate Hz", skewed (0.05f, 20.0f, 0.001f, 1.0f), 1.0f, "Hz", formatSlowHertz);
    add3 (id::tideSwing, "Tide Swing", { 0.0f, 50.0f, 0.1f }, 0.0f, "%", formatPercent);
    add3 (id::tideVolume, "Tide Volume", bipolar, 40.0f, "%", formatBipolarPercent);
    add3 (id::tidePan, "Tide Pan", bipolar, 0.0f, "%", formatBipolarPercent);
    add3 (id::tideWave, "Tide Wave", bipolar, 0.0f, "%", formatBipolarPercent);
    add3 (id::tideFilter, "Tide Filter", bipolar, 0.0f, "%", formatBipolarPercent);
    choice3 (id::tideFilterType, "Tide Filter Type", { "Low Pass", "Band Pass", "High Pass" }, 0);
    choice3 (id::tideFilterSlope, "Tide Filter Slope", { "12 dB", "24 dB" }, 0);
    layout.add (makeFloat (id::tideCutoff, "Tide Cutoff", versionPhase3, skewed (40.0f, 18000.0f, 1.0f, 850.0f),
                           2000.0f, "Hz", formatHertz, parseHertz));
    add3 (id::tideResonance, "Tide Resonance", percent, 20.0f, "%", formatPercent);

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
      limiterOn (state.getRawParameterValue (id::limiterOn)),
      breezeOn (state.getRawParameterValue (id::breezeOn)),
      breezeVoices (state.getRawParameterValue (id::breezeVoices)),
      breezeRate (state.getRawParameterValue (id::breezeRate)),
      breezeDepth (state.getRawParameterValue (id::breezeDepth)),
      breezeSpread (state.getRawParameterValue (id::breezeSpread)),
      breezeMix (state.getRawParameterValue (id::breezeMix)),
      breezeWow (state.getRawParameterValue (id::breezeWow)),
      breezeWowRate (state.getRawParameterValue (id::breezeWowRate)),
      breezeFlutter (state.getRawParameterValue (id::breezeFlutter)),
      tideOn (state.getRawParameterValue (id::tideOn)),
      tideDepth (state.getRawParameterValue (id::tideDepth)),
      tideShape (state.getRawParameterValue (id::tideShape)),
      tideSync (state.getRawParameterValue (id::tideSync)),
      tideRate (state.getRawParameterValue (id::tideRate)),
      tideRateHz (state.getRawParameterValue (id::tideRateHz)),
      tideSwing (state.getRawParameterValue (id::tideSwing)),
      tideVolume (state.getRawParameterValue (id::tideVolume)),
      tidePan (state.getRawParameterValue (id::tidePan)),
      tideWave (state.getRawParameterValue (id::tideWave)),
      tideFilter (state.getRawParameterValue (id::tideFilter)),
      tideFilterType (state.getRawParameterValue (id::tideFilterType)),
      tideFilterSlope (state.getRawParameterValue (id::tideFilterSlope)),
      tideCutoff (state.getRawParameterValue (id::tideCutoff)),
      tideResonance (state.getRawParameterValue (id::tideResonance))
{
    for (auto* p : { inputGainDb, outputGainDb, mixPercent, waveOn, waveCurve, waveDriveDb, waveSymmetry, waveToneHz,
                     waveMorphPercent, waveMixPercent, waveAutoGain, toneOn, toneSunlightDb, toneAirDb, widthOn,
                     widthPercent, widthMonoBass, limiterOn,
                     breezeOn, breezeVoices, breezeRate, breezeDepth, breezeSpread, breezeMix, breezeWow, breezeWowRate, breezeFlutter,
                     tideOn, tideDepth, tideShape, tideSync, tideRate, tideRateHz, tideSwing, tideVolume,
                     tidePan, tideWave, tideFilter, tideFilterType, tideFilterSlope, tideCutoff, tideResonance })
    {
        jassert (p != nullptr);
        juce::ignoreUnused (p);
    }
}

} // namespace sunwave::params

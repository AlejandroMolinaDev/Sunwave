#include "params/ParameterLayout.h"

#include "modules/echo/EchoModule.h"
#include "modules/shore/ShoreModule.h"
#include "modules/tide/TideLfo.h"
#include "params/ParamIDs.h"
#include "presets/FactoryPresets.h"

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

juce::String formatMilliseconds (float ms)
{
    return ms < 99.95f ? juce::String (ms, 1) + " ms" : juce::String (juce::roundToInt (ms)) + " ms";
}

juce::String formatSeconds (float seconds)
{
    return juce::String (seconds, 2) + " s";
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

    /** "20.0 kHz" -> 20000, "850 Hz" -> 850, "9.2k" -> 9200 (round-trips formatHertz). A bare
     *  number too low for the control is read as kHz: "9.2" in a 1-20 kHz control is 9.2 kHz. */
    std::function<float (const juce::String&)> parseHertz (float lowest, float highest)
    {
        return [lowest, highest] (const juce::String& text)
        {
            const float v = parseNumber (text);
            const bool kilo = text.containsIgnoreCase ("k") || (! text.containsIgnoreCase ("h") && v < lowest && v * 1000.0f >= lowest && v * 1000.0f <= highest);
            return kilo ? v * 1000.0f : v;
        };
    }

    /** Times accept both units, whatever the control's own: "850 ms", "0.85 s", or just the number. */
    float parseSeconds (const juce::String& text)
    {
        return text.containsIgnoreCase ("ms") ? 0.001f * parseNumber (text) : parseNumber (text);
    }
    float parseMilliseconds (const juce::String& text)
    {
        return text.containsIgnoreCase ("s") && ! text.containsIgnoreCase ("ms") ? 1000.0f * parseNumber (text) : parseNumber (text);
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
                               [] (float v) { return formatHertz (v); }, parseHertz (range::toneMinHz, range::toneMaxHz)));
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
    int version = versionPhase3;
    auto addFloat = [&layout, &version] (const char* pid, const char* name, juce::NormalisableRange<float> r, float def,
                                         const char* label, juce::String (*text) (float))
    {
        const juce::String unit (label);
        layout.add (makeFloat (pid, name, version, r, def, label, text, unit == "s" ? parseSeconds : unit == "ms" ? parseMilliseconds : parseNumber));
    };
    auto addHertz = [&layout, &version] (const char* pid, const char* name, juce::NormalisableRange<float> r, float def)
    {
        layout.add (makeFloat (pid, name, version, r, def, "Hz", formatHertz, parseHertz (r.start, r.end)));
    };
    auto addChoice = [&layout, &version] (const char* pid, const char* name, juce::StringArray items, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid, version }, name, items, def));
    };
    auto addSwitch = [&layout, &version] (const char* pid, const char* name, bool def)
    {
        layout.add (makeBool (pid, name, def, version));
    };
    const juce::NormalisableRange<float> percent { 0.0f, 100.0f, 0.1f }, bipolar { -100.0f, 100.0f, 0.1f };

    addSwitch (id::breezeOn, "Breeze On", false);
    addChoice (id::breezeVoices, "Breeze Voices", { "2", "3", "4" }, 1);
    addFloat (id::breezeRate, "Breeze Rate", skewed (0.05f, 3.0f, 0.001f, 0.5f), 0.5f, "Hz", formatSlowHertz);
    addFloat (id::breezeDepth, "Breeze Depth", percent, 35.0f, "%", formatPercent);
    addFloat (id::breezeSpread, "Breeze Spread", percent, 50.0f, "%", formatPercent);
    addFloat (id::breezeMix, "Breeze Mix", percent, 50.0f, "%", formatPercent);
    addFloat (id::breezeWow, "Breeze Wow", { 0.0f, range::wowMaxCents, 0.1f }, 0.0f, "ct",
          [] (float v) { return juce::String (v, 1) + " ct"; });
    addFloat (id::breezeWowRate, "Breeze Wow Rate", skewed (0.2f, 3.0f, 0.001f, 0.8f), 0.6f, "Hz", formatSlowHertz);
    addFloat (id::breezeFlutter, "Breeze Flutter", percent, 0.0f, "%", formatPercent);

    juce::StringArray divisionNames;
    for (const auto& d : tide::divisions)
        divisionNames.add (d.name);
    addSwitch (id::tideOn, "Tide On", false);
    addFloat (id::tideDepth, "Tide Depth", percent, 100.0f, "%", formatPercent);
    addChoice (id::tideShape, "Tide Shape", { "Sine", "Triangle", "Swell", "Dembow", "Random" }, 0);
    addSwitch (id::tideSync, "Tide Sync", true);
    addChoice (id::tideRate, "Tide Rate", divisionNames, 7);   // 1/2: Dembow steps are sixteenths
    addFloat (id::tideRateHz, "Tide Rate Hz", skewed (0.05f, 20.0f, 0.001f, 1.0f), 1.0f, "Hz", formatSlowHertz);
    addFloat (id::tideSwing, "Tide Swing", { 0.0f, 50.0f, 0.1f }, 0.0f, "%", formatPercent);
    addFloat (id::tideVolume, "Tide Volume", bipolar, 40.0f, "%", formatBipolarPercent);
    addFloat (id::tidePan, "Tide Pan", bipolar, 0.0f, "%", formatBipolarPercent);
    addFloat (id::tideWave, "Tide Wave", bipolar, 0.0f, "%", formatBipolarPercent);
    addFloat (id::tideFilter, "Tide Filter", bipolar, 0.0f, "%", formatBipolarPercent);
    addChoice (id::tideFilterType, "Tide Filter Type", { "Low Pass", "Band Pass", "High Pass" }, 0);
    addChoice (id::tideFilterSlope, "Tide Filter Slope", { "12 dB", "24 dB" }, 0);
    addHertz (id::tideCutoff, "Tide Cutoff", skewed (40.0f, 18000.0f, 1.0f, 850.0f), 2000.0f);
    addFloat (id::tideResonance, "Tide Resonance", percent, 20.0f, "%", formatPercent);

    // --- Phase 4 ------------------------------------------------------------
    version = versionPhase4;
    auto plainDecibels = [] (float v) { return juce::String (v, 1) + " dB"; };
    juce::StringArray echoTimes, preDelayTimes;
    for (const auto& d : echo::divisions)
        echoTimes.add (d.name);
    for (const auto& d : shore::preDelays)
        preDelayTimes.add (d.name);

    addSwitch (id::echoOn, "Echo On", false);
    addChoice (id::echoMode, "Echo Mode", { "Clean", "Tape", "Dub" }, 0);
    addSwitch (id::echoSync, "Echo Sync", true);
    addChoice (id::echoTime, "Echo Time", echoTimes, 5);
    addFloat (id::echoTimeMs, "Echo Time ms", skewed (10.0f, 2000.0f, 0.1f, 350.0f), 350.0f, "ms", formatMilliseconds);
    addFloat (id::echoFeedback, "Echo Feedback", { 0.0f, 95.0f, 0.1f }, 35.0f, "%", formatPercent);
    addSwitch (id::echoPingPong, "Echo Ping-Pong", false);
    addHertz (id::echoTone, "Echo Tone", skewed (500.0f, 20000.0f, 1.0f, 4000.0f), 8000.0f);
    addFloat (id::echoDuck, "Echo Duck", { 0.0f, 18.0f, 0.1f }, 0.0f, "dB", plainDecibels);
    addFloat (id::echoSend, "Echo Send to Shore", percent, 100.0f, "%", formatPercent);
    addFloat (id::echoMix, "Echo Mix", percent, 30.0f, "%", formatPercent);

    addSwitch (id::shoreOn, "Shore On", false);
    addChoice (id::shoreSpace, "Shore Space", { "Open Air", "Cabana", "Cove", "Plate" }, 0);
    addFloat (id::shoreDecay, "Shore Decay", skewed (0.2f, 10.0f, 0.01f, 2.0f), 2.0f, "s", formatSeconds);
    addFloat (id::shoreSize, "Shore Size", percent, 50.0f, "%", formatPercent);
    addChoice (id::shorePreDelaySync, "Shore Pre-delay Sync", preDelayTimes, 0);
    addFloat (id::shorePreDelay, "Shore Pre-delay", { 0.0f, 200.0f, 0.1f }, 20.0f, "ms", formatMilliseconds);
    addFloat (id::shoreDamping, "Shore Damping", percent, 50.0f, "%", formatPercent);
    addFloat (id::shoreDuck, "Shore Duck", { 0.0f, 12.0f, 0.1f }, 0.0f, "dB", plainDecibels);
    addFloat (id::shoreMix, "Shore Mix", percent, 25.0f, "%", formatPercent);

    // --- Phase 5 ------------------------------------------------------------
    version = versionPhase5;
    addSwitch (id::islandOn, "Island On", false);
    addChoice (id::islandModel, "Island Model", { "Steel", "Marimba", "Kalimba", "Bamboo" }, 0);
    addChoice (id::islandTuning, "Island Tuning", { "Follow", "Key", "MIDI" }, 1);
    addChoice (id::islandKey, "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 9);
    addChoice (id::islandScale, "Scale", { "Major", "Minor", "Dorian", "Mixolydian", "Major Pentatonic", "Minor Pentatonic" }, 1);
    addSwitch (id::islandHold, "Island Hold", false);
    addChoice (id::islandExcite, "Island Excite", { "Strike", "Sympathetic" }, 0);
    addFloat (id::islandSensitivity, "Island Sensitivity", percent, 50.0f, "%", formatPercent);
    addFloat (id::islandDecay, "Island Decay", skewed (0.05f, 4.0f, 0.001f, 0.8f), 1.0f, "s", formatSeconds);
    addFloat (id::islandBrightness, "Island Brightness", percent, 50.0f, "%", formatPercent);
    addChoice (id::islandOctave, "Island Octave", { "-1", "0", "+1" }, 1);
    addFloat (id::islandSpread, "Island Spread", percent, 50.0f, "%", formatPercent);
    addFloat (id::islandMix, "Island Mix", percent, 35.0f, "%", formatPercent);

    // --- Phase 6 ------------------------------------------------------------
    version = versionPhase6;
    juce::StringArray sceneNames { "None" };
    for (const auto& s : presets::factoryScenes())
        sceneNames.add (s.name);
    addChoice (id::source, "Source", { "Pluck", "Keys", "Pad", "Lead", "Guitar", "Vocal" }, 0);
    addChoice (id::scene, "Scene", sceneNames, 0);
    addFloat (id::summer, "Summer", percent, 100.0f, "%", formatPercent);
    addFloat (id::sunset, "Sunset", percent, 0.0f, "%", formatPercent);

    addSwitch (id::seaOn, "Sea On", false);
    addFloat (id::seaLevel, "Sea Level", { -60.0f, -12.0f, 0.1f }, -30.0f, "dB", plainDecibels);
    addFloat (id::seaBalance, "Sea Waves/Wind", percent, 30.0f, "%", formatPercent);
    addSwitch (id::seaSync, "Sea Sync", false);
    addFloat (id::seaTime, "Sea Wave Time", { 4.0f, 20.0f, 0.01f }, 8.0f, "s", formatSeconds);
    addChoice (id::seaBars, "Sea Wave Bars", { "1 bar", "2 bars", "4 bars" }, 1);
    addFloat (id::seaDistance, "Sea Distance", percent, 40.0f, "%", formatPercent);
    addFloat (id::seaWidth, "Sea Width", percent, 70.0f, "%", formatPercent);
    addFloat (id::seaDuck, "Sea Duck", { 0.0f, 18.0f, 0.1f }, 6.0f, "dB", plainDecibels);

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
      tideResonance (state.getRawParameterValue (id::tideResonance)),
      echoOn (state.getRawParameterValue (id::echoOn)),
      echoMode (state.getRawParameterValue (id::echoMode)),
      echoSync (state.getRawParameterValue (id::echoSync)),
      echoTime (state.getRawParameterValue (id::echoTime)),
      echoTimeMs (state.getRawParameterValue (id::echoTimeMs)),
      echoFeedback (state.getRawParameterValue (id::echoFeedback)),
      echoPingPong (state.getRawParameterValue (id::echoPingPong)),
      echoTone (state.getRawParameterValue (id::echoTone)),
      echoDuck (state.getRawParameterValue (id::echoDuck)),
      echoSend (state.getRawParameterValue (id::echoSend)),
      echoMix (state.getRawParameterValue (id::echoMix)),
      shoreOn (state.getRawParameterValue (id::shoreOn)),
      shoreSpace (state.getRawParameterValue (id::shoreSpace)),
      shoreDecay (state.getRawParameterValue (id::shoreDecay)),
      shoreSize (state.getRawParameterValue (id::shoreSize)),
      shorePreDelaySync (state.getRawParameterValue (id::shorePreDelaySync)),
      shorePreDelay (state.getRawParameterValue (id::shorePreDelay)),
      shoreDamping (state.getRawParameterValue (id::shoreDamping)),
      shoreDuck (state.getRawParameterValue (id::shoreDuck)),
      shoreMix (state.getRawParameterValue (id::shoreMix)),
      islandOn (state.getRawParameterValue (id::islandOn)),
      islandModel (state.getRawParameterValue (id::islandModel)),
      islandTuning (state.getRawParameterValue (id::islandTuning)),
      islandKey (state.getRawParameterValue (id::islandKey)),
      islandScale (state.getRawParameterValue (id::islandScale)),
      islandHold (state.getRawParameterValue (id::islandHold)),
      islandExcite (state.getRawParameterValue (id::islandExcite)),
      islandSensitivity (state.getRawParameterValue (id::islandSensitivity)),
      islandDecay (state.getRawParameterValue (id::islandDecay)),
      islandBrightness (state.getRawParameterValue (id::islandBrightness)),
      islandOctave (state.getRawParameterValue (id::islandOctave)),
      islandSpread (state.getRawParameterValue (id::islandSpread)),
      islandMix (state.getRawParameterValue (id::islandMix)),
      source (state.getRawParameterValue (id::source)),
      scene (state.getRawParameterValue (id::scene)),
      summer (state.getRawParameterValue (id::summer)),
      sunset (state.getRawParameterValue (id::sunset)),
      seaOn (state.getRawParameterValue (id::seaOn)),
      seaLevel (state.getRawParameterValue (id::seaLevel)),
      seaBalance (state.getRawParameterValue (id::seaBalance)),
      seaSync (state.getRawParameterValue (id::seaSync)),
      seaTime (state.getRawParameterValue (id::seaTime)),
      seaBars (state.getRawParameterValue (id::seaBars)),
      seaDistance (state.getRawParameterValue (id::seaDistance)),
      seaWidth (state.getRawParameterValue (id::seaWidth)),
      seaDuck (state.getRawParameterValue (id::seaDuck))
{
    for (auto* p : { inputGainDb, outputGainDb, mixPercent, waveOn, waveCurve, waveDriveDb, waveSymmetry, waveToneHz,
                     waveMorphPercent, waveMixPercent, waveAutoGain, toneOn, toneSunlightDb, toneAirDb, widthOn,
                     widthPercent, widthMonoBass, limiterOn,
                     breezeOn, breezeVoices, breezeRate, breezeDepth, breezeSpread, breezeMix, breezeWow, breezeWowRate, breezeFlutter,
                     tideOn, tideDepth, tideShape, tideSync, tideRate, tideRateHz, tideSwing, tideVolume,
                     tidePan, tideWave, tideFilter, tideFilterType, tideFilterSlope, tideCutoff, tideResonance,
                     echoOn, echoMode, echoSync, echoTime, echoTimeMs, echoFeedback, echoPingPong, echoTone, echoDuck, echoSend, echoMix, shoreOn, shoreSpace, shoreDecay, shoreSize, shorePreDelaySync, shorePreDelay, shoreDamping, shoreDuck, shoreMix,
                     islandOn, islandModel, islandTuning, islandKey, islandScale, islandHold, islandExcite, islandSensitivity, islandDecay, islandBrightness, islandOctave, islandSpread, islandMix,
                     source, scene, summer, sunset, seaOn, seaLevel, seaBalance, seaSync, seaTime, seaBars, seaDistance, seaWidth, seaDuck })
    {
        jassert (p != nullptr);
        juce::ignoreUnused (p);
    }
}

} // namespace sunwave::params

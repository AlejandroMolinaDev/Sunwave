#pragma once

#include "presets/FactoryPresets.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <set>

namespace sunwave::presets
{

/** Parameters that belong to the song or the mix, not to a sound: scenes and factory presets
 *  leave them alone (gains, the song's key, the limiter and the scene selector itself). */
bool belongsToSong (const juce::String& parameterId);

/**
 * Applies a complete sound: values of the preset, defaults for everything else, nothing for the
 * parameters that belong to the song or that the user locked. Message thread.
 */
void apply (juce::AudioProcessorValueTreeState& state, const Preset& preset, const std::set<juce::String>& locked);

} // namespace sunwave::presets

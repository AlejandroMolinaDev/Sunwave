#pragma once

#include "presets/FactoryPresets.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <mutex>
#include <set>

namespace sunwave::presets
{

/** Parameters that belong to the song or the mix, not to a sound: scenes and factory presets
 *  leave them alone (gains, the song's key, the limiter and the scene selector itself). */
bool belongsToSong (const juce::String& parameterId);

/** Parameters the user locked: scenes and presets skip them. Used from the message thread and,
 *  when a host saves or loads the project, from whatever thread it does that on. */
class ParameterLocks
{
public:
    [[nodiscard]] bool contains (const juce::String& pid) const
    {
        const std::lock_guard lock (mutex);
        return ids.count (pid) > 0;
    }
    void set (const juce::String& pid, bool locked)
    {
        const std::lock_guard lock (mutex);
        if (locked)
            ids.insert (pid);
        else
            ids.erase (pid);
        ++changes;
    }
    /** Changes whenever the set may have: the window repaints its padlocks then. */
    [[nodiscard]] int version() const noexcept { return changes.load(); }
    [[nodiscard]] juce::String toString() const
    {
        const std::lock_guard lock (mutex);
        juce::StringArray list;
        for (const auto& pid : ids)
            list.add (pid);
        return list.joinIntoString (" ");
    }
    void fromString (const juce::String& text)
    {
        const std::lock_guard lock (mutex);
        ids.clear();
        for (const auto& pid : juce::StringArray::fromTokens (text, " ", ""))
            if (pid.isNotEmpty())
                ids.insert (pid);
        ++changes;
    }

private:
    mutable std::mutex mutex;
    std::set<juce::String> ids;
    std::atomic<int> changes { 0 };
};

/**
 * Applies a complete sound: values of the preset, defaults for everything else, nothing for the
 * parameters that belong to the song or that the user locked. Message thread.
 */
void apply (juce::AudioProcessorValueTreeState& state, const Preset& preset, const ParameterLocks& locked);

} // namespace sunwave::presets

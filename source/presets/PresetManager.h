#pragma once

#include "presets/PresetApplier.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <vector>

namespace sunwave::presets
{

/** Preferences shared by every instance and project: theme and favourite presets (D-002). */
class GlobalSettings
{
public:
    /** `folder` is only given by tests; otherwise the user's application data folder. */
    explicit GlobalSettings (const juce::File& folder = {});

    [[nodiscard]] juce::String theme() const { return file->getValue ("theme", "Sand"); }
    void setTheme (const juce::String& name);
    [[nodiscard]] bool isFavourite (const juce::String& preset) const;
    void setFavourite (const juce::String& preset, bool on);

private:
    [[nodiscard]] juce::StringArray favourites() const;
    std::unique_ptr<juce::PropertiesFile> file;
};

/** One entry of the browser: a factory preset or a file of the user. */
struct Entry
{
    juce::String name, category, description;
    const Preset* factory = nullptr;
    juce::File file;
};

/**
 * Everything around presets, on the message thread: the list (48 factory presets plus the files
 * in Documents/Sunwave/Presets), previous / next, favourites, A/B, saving, importing, exporting.
 * User presets are versioned XML. Presets never touch what belongs to the song (see
 * belongsToSong()) nor the parameters the user locked.
 */
class PresetManager
{
public:
    static constexpr int fileVersion = 1;
    static constexpr const char* userCategory = "User";
    static constexpr const char* extension = ".sunwave";

    /** `folders` are only given by tests. */
    PresetManager (juce::AudioProcessorValueTreeState& state, const ParameterLocks& locked,
                   const juce::File& userFolder = {}, const juce::File& settingsFolder = {});

    void rescan();
    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return list; }
    /** Entries of a category ("All", "Favourites" or a real one) whose text contains `search`. */
    [[nodiscard]] std::vector<int> find (const juce::String& category, const juce::String& search) const;
    [[nodiscard]] static juce::StringArray categories();

    bool load (int index);
    void step (int direction);                       // previous / next in the whole list
    [[nodiscard]] int current() const noexcept { return currentIndex; }
    [[nodiscard]] juce::String currentName() const { return name; }
    [[nodiscard]] juce::String currentDescription() const;
    /** After a project was loaded: shows its preset name without applying anything. */
    void restoreName (const juce::String& savedName);

    /** Saves the current sound; an existing file with that name is replaced. */
    juce::Result save (const juce::String& presetName);
    juce::Result importFile (const juce::File& source);
    juce::Result exportTo (const juce::File& target) const;
    juce::Result remove (int index);                 // user presets only: moves the file to the trash
    [[nodiscard]] juce::File folder() const { return userFolder; }

    // A/B: two complete sounds; the one not heard waits in memory.
    [[nodiscard]] bool isB() const noexcept { return onB; }
    void toggleAB();
    void copyToOther();

    GlobalSettings& settings() noexcept { return global; }

private:
    [[nodiscard]] std::unique_ptr<juce::XmlElement> capture (const juce::String& presetName) const;
    juce::Result applyXml (const juce::XmlElement& xml, bool everything);

    juce::AudioProcessorValueTreeState& state;
    const ParameterLocks& locked;
    GlobalSettings global;
    juce::File userFolder;
    std::vector<Entry> list;
    juce::String name { "Init" };
    int currentIndex = -1;
    std::unique_ptr<juce::XmlElement> other;         // the waiting side of A/B
    juce::String otherName;
    bool onB = false;
};

} // namespace sunwave::presets

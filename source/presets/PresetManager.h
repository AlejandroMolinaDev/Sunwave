#pragma once

#include "presets/PresetApplier.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <mutex>
#include <vector>

namespace sunwave::presets
{

/** Preferences shared by every instance and project: theme and favourite presets (D-002). */
class GlobalSettings
{
public:
    /** `folder` is only given by tests; otherwise the user's application data folder. */
    explicit GlobalSettings (const juce::File& folder = {});

    /** Reads again what other open instances may have written. */
    void reload() { file->reload(); }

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

/** What the preset bar shows. A user preset may share its name with a factory one or a scene. */
struct Selection
{
    enum class Kind { factoryOrNone, user, scene };
    juce::String name { "Init" };
    Kind kind = Kind::factoryOrNone;
    juce::File file;                                 // user presets, when known

    [[nodiscard]] juce::String toString() const;     // for the project
    static Selection fromString (const juce::String& text);
};

/**
 * Everything around presets, on the message thread: the list (48 factory presets plus the files
 * in Documents/Sunwave/Presets), previous / next, favourites, A/B, saving, importing, exporting.
 * User presets are versioned XML. Presets never touch what belongs to the song (see
 * belongsToSong()) nor the parameters the user locked.
 *
 * Only savedSelection() and restoreFromProject() may be called from other threads (hosts save and
 * load projects from wherever they like): they meet the rest through a small locked mailbox.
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

    /** Reads the user's folder. Not done on construction: plugin scans must not touch Documents. */
    void rescan();
    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return list; }
    /** Entries of a category ("All", "Favourites" or a real one) whose text contains `search`. */
    [[nodiscard]] std::vector<int> find (const juce::String& category, const juce::String& search) const;
    [[nodiscard]] static juce::StringArray categories();

    bool load (int index);
    void step (int direction);                       // previous / next, skipping unreadable files
    [[nodiscard]] int current();
    [[nodiscard]] juce::String currentName();
    [[nodiscard]] juce::String currentDescription();
    void showScene (const juce::String& sceneName);  // a scene was applied

    /** Any thread: what the project stores, and what it brings back (nothing is applied; the
     *  waiting side of A/B belonged to the previous project and is dropped). */
    [[nodiscard]] juce::String savedSelection() const;
    void restoreFromProject (const juce::String& saved);

    /** Called when A/B brings back a sound with its scene: it is current, not to be applied. */
    std::function<void (int)> onSceneRestored;

    /** Is there already a user preset with that name? (The window asks before replacing it.) */
    [[nodiscard]] bool exists (const juce::String& presetName) const;
    /** Saves the current sound; an existing file with that name is replaced. */
    juce::Result save (const juce::String& presetName);
    juce::Result importFile (const juce::File& source);
    juce::Result exportTo (const juce::File& target) const;
    juce::Result remove (int index);                 // user presets only: moves the file to the trash
    [[nodiscard]] juce::File folder() const { return userFolder; }

    // A/B: two complete sounds; the one not heard waits in memory (projects store the one heard).
    [[nodiscard]] bool isB();
    void toggleAB();

    GlobalSettings& settings() noexcept { return global; }

private:
    [[nodiscard]] std::unique_ptr<juce::XmlElement> capture (const juce::String& presetName) const;
    [[nodiscard]] static juce::Result check (const juce::XmlElement& xml);
    juce::Result applyXml (const juce::XmlElement& xml, bool everything);
    [[nodiscard]] bool isFactoryName (const juce::String& presetName) const;
    void select (Selection s);
    void locate();                                   // finds the selection in the list
    void takeFromProject();                          // empties the mailbox
    void leaveScene();

    juce::AudioProcessorValueTreeState& state;
    const ParameterLocks& locked;
    GlobalSettings global;
    juce::File userFolder;
    std::vector<Entry> list;
    Selection selection;
    int currentIndex = -1;
    std::unique_ptr<juce::XmlElement> other;         // the waiting side of A/B
    Selection otherSelection;
    bool onB = false;

    mutable std::mutex mailbox;
    juce::String saved { "Init" };                   // selection.toString(), or what a project brought
    bool projectLoaded = false;
};

} // namespace sunwave::presets

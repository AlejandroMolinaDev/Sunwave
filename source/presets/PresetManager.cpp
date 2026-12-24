#include "presets/PresetManager.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sunwave::presets
{

namespace
{
    constexpr const char* rootTag = "SunwavePreset";

    juce::RangedAudioParameter* ranged (juce::AudioProcessorParameter* p) { return dynamic_cast<juce::RangedAudioParameter*> (p); }

    juce::String fileNameFor (const juce::String& presetName)
    {
        return juce::File::createLegalFileName (presetName.trim()).substring (0, 80);
    }
} // namespace

// ------------------------------------------------------------------ GlobalSettings
GlobalSettings::GlobalSettings (const juce::File& folder)
{
    juce::PropertiesFile::Options options;
    options.applicationName = "Sunwave";
    options.filenameSuffix = ".settings";
    options.folderName = "Sunwave";
    options.osxLibrarySubFolder = "Application Support";
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    const auto target = folder == juce::File() ? options.getDefaultFile() : folder.getChildFile ("Sunwave.settings");
    file = std::make_unique<juce::PropertiesFile> (target, options);
}

void GlobalSettings::setTheme (const juce::String& name)
{
    file->reload();   // other instances may have written meanwhile
    file->setValue ("theme", name);
    file->saveIfNeeded();
}

juce::StringArray GlobalSettings::favourites() const
{
    return juce::StringArray::fromLines (file->getValue ("favourites"));
}

bool GlobalSettings::isFavourite (const juce::String& preset) const
{
    return favourites().contains (preset);
}

void GlobalSettings::setFavourite (const juce::String& preset, bool on)
{
    file->reload();
    auto names = favourites();
    names.removeEmptyStrings();
    names.removeString (preset);
    if (on)
        names.add (preset);
    file->setValue ("favourites", names.joinIntoString ("\n"));
    file->saveIfNeeded();
}

// ------------------------------------------------------------------ PresetManager
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s, const ParameterLocks& l,
                              const juce::File& userFolderToUse, const juce::File& settingsFolder)
    : state (s), locked (l), global (settingsFolder),
      userFolder (userFolderToUse == juce::File()
                      ? juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Sunwave/Presets")
                      : userFolderToUse)
{
    for (const auto& c : factoryPresets())
        for (const auto& p : c.presets)
            list.push_back ({ p.name, c.name, juce::String (juce::CharPointer_UTF8 (p.description)), &p, {} });
}

// ------------------------------------------------------------------ what is selected
juce::String Selection::toString() const
{
    return (kind == Kind::user ? "user:" : kind == Kind::scene ? "scene:" : "") + name;
}

Selection Selection::fromString (const juce::String& text)
{
    Selection s;
    s.kind = text.startsWith ("user:") ? Kind::user : text.startsWith ("scene:") ? Kind::scene : Kind::factoryOrNone;
    s.name = s.kind == Kind::factoryOrNone ? text : text.fromFirstOccurrenceOf (":", false, false);
    if (s.name.isEmpty())
        s.name = "Init";
    return s;
}

void PresetManager::select (Selection s)
{
    selection = std::move (s);
    locate();
    const std::lock_guard lock (mailbox);
    if (! projectLoaded)
        saved = selection.toString();
}

void PresetManager::locate()
{
    currentIndex = -1;
    if (selection.kind == Selection::Kind::scene)
        return;
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto& e = list[i];
        const bool user = e.factory == nullptr;
        if (user != (selection.kind == Selection::Kind::user) || e.name != selection.name)
            continue;
        if (selection.file == juce::File() || selection.file == e.file)
        {
            currentIndex = static_cast<int> (i);
            return;
        }
    }
}

void PresetManager::takeFromProject()
{
    juce::String text;
    {
        const std::lock_guard lock (mailbox);
        if (! std::exchange (projectLoaded, false))
            return;
        text = saved;
    }
    other.reset();
    onB = false;
    select (Selection::fromString (text));
}

juce::String PresetManager::savedSelection() const
{
    const std::lock_guard lock (mailbox);
    return saved;
}

void PresetManager::restoreFromProject (const juce::String& text)
{
    const std::lock_guard lock (mailbox);
    saved = text;
    projectLoaded = true;
}

int PresetManager::current()
{
    takeFromProject();
    return currentIndex;
}

juce::String PresetManager::currentName()
{
    takeFromProject();
    return selection.name;
}

juce::String PresetManager::currentDescription()
{
    const int index = current();
    return index >= 0 ? list[static_cast<size_t> (index)].description : juce::String();
}

bool PresetManager::isB()
{
    takeFromProject();
    return onB;
}

void PresetManager::showScene (const juce::String& sceneName)
{
    takeFromProject();
    select ({ sceneName, Selection::Kind::scene, {} });
}

/** The window shows either a scene or a preset, never one with the sound of the other. */
void PresetManager::leaveScene()
{
    if (auto* scene = state.getParameter ("scene"); scene != nullptr && scene->getValue() > 0.0f)
        scene->setValueNotifyingHost (0.0f);
}

juce::StringArray PresetManager::categories()
{
    juce::StringArray names { "All", "Favourites" };
    for (const auto& c : factoryPresets())
        names.add (c.name);
    names.add (userCategory);
    return names;
}

void PresetManager::rescan()
{
    takeFromProject();
    list.erase (std::remove_if (list.begin(), list.end(), [] (const Entry& e) { return e.factory == nullptr; }), list.end());

    auto files = userFolder.findChildFiles (juce::File::findFiles, true, juce::String ("*") + extension);
    files.sort();
    for (const auto& f : files)
        if (const auto xml = juce::parseXML (f); xml != nullptr && xml->hasTagName (rootTag))
            list.push_back ({ f.getFileNameWithoutExtension(), userCategory, xml->getStringAttribute ("description"), nullptr, f });
    locate();
}

std::vector<int> PresetManager::find (const juce::String& category, const juce::String& search) const
{
    std::vector<int> found;
    const auto words = juce::StringArray::fromTokens (search, true);
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto& e = list[i];
        const bool inCategory = category == "All" || e.category == category || (category == "Favourites" && global.isFavourite (e.name));
        const auto text = e.name + " " + e.category + " " + e.description;
        bool matches = inCategory;
        for (const auto& w : words)
            matches = matches && (w.isEmpty() || text.containsIgnoreCase (w));
        if (matches)
            found.push_back (static_cast<int> (i));
    }
    return found;
}

bool PresetManager::load (int index)
{
    takeFromProject();
    if (index < 0 || index >= static_cast<int> (list.size()))
        return false;
    const auto e = list[static_cast<size_t> (index)];
    if (e.factory != nullptr)
    {
        apply (state, *e.factory, locked);
    }
    else
    {
        const auto xml = juce::parseXML (e.file);
        if (xml == nullptr || applyXml (*xml, false).failed())
            return false;
    }
    leaveScene();
    select ({ e.name, e.factory != nullptr ? Selection::Kind::factoryOrNone : Selection::Kind::user, e.file });
    return true;
}

void PresetManager::step (int direction)
{
    const int n = static_cast<int> (list.size()), from = current();
    int index = from < 0 ? (direction > 0 ? 0 : n - 1) : (from + direction + n) % n;
    for (int tries = 0; tries < n && ! load (index); ++tries)
        index = (index + direction + n) % n;   // a file that cannot be read
}

std::unique_ptr<juce::XmlElement> PresetManager::capture (const juce::String& presetName) const
{
    auto xml = std::make_unique<juce::XmlElement> (rootTag);
    xml->setAttribute ("version", fileVersion);
    xml->setAttribute ("name", presetName);
    for (auto* p : state.processor.getParameters())
        if (auto* param = ranged (p))
        {
            auto* e = xml->createNewChildElement ("PARAM");
            e->setAttribute ("id", param->paramID);
            e->setAttribute ("value", static_cast<double> (param->convertFrom0to1 (param->getValue())));
        }
    return xml;
}

juce::Result PresetManager::check (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (rootTag))
        return juce::Result::fail (juce::String::fromUTF8 ("El archivo no es un preset de Sunwave."));
    if (xml.getIntAttribute ("version", 0) > fileVersion)
        return juce::Result::fail (juce::String::fromUTF8 ("El preset es de una versi\xc3\xb3n m\xc3\xa1s nueva de Sunwave."));
    return juce::Result::ok();
}

/** `everything`: also what belongs to the song and what is locked (A/B compares whole states). */
juce::Result PresetManager::applyXml (const juce::XmlElement& xml, bool everything)
{
    if (const auto result = check (xml); result.failed())
        return result;
    for (auto* p : state.processor.getParameters())
    {
        auto* param = ranged (p);
        if (param == nullptr || (! everything && (belongsToSong (param->paramID) || locked.contains (param->paramID))))
            continue;
        // Parameters newer than the file go to their default: old presets keep sounding the same.
        float value = param->getDefaultValue();
        if (const auto* e = xml.getChildByAttribute ("id", param->paramID))
        {
            const double real = e->getDoubleAttribute ("value", param->convertFrom0to1 (value));
            if (std::isfinite (real))
                value = juce::jlimit (0.0f, 1.0f, param->convertTo0to1 (param->getNormalisableRange().snapToLegalValue (static_cast<float> (real))));
        }
        if (! juce::approximatelyEqual (param->getValue(), value))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (value);
            param->endChangeGesture();
        }
    }
    return juce::Result::ok();
}

bool PresetManager::isFactoryName (const juce::String& presetName) const
{
    return std::any_of (list.begin(), list.end(), [&] (const Entry& e) { return e.factory != nullptr && e.name.equalsIgnoreCase (presetName); });
}

bool PresetManager::exists (const juce::String& presetName) const
{
    const auto fileName = fileNameFor (presetName);
    return fileName.isNotEmpty() && userFolder.getChildFile (fileName + extension).existsAsFile();
}

juce::Result PresetManager::save (const juce::String& presetName)
{
    const auto fileName = fileNameFor (presetName);
    if (fileName.isEmpty())
        return juce::Result::fail (juce::String::fromUTF8 ("Escribe un nombre para el preset."));
    if (isFactoryName (fileName))
        return juce::Result::fail (juce::String::fromUTF8 ("Ese nombre es de un preset de f\xc3\xa1" "brica: elige otro."));
    if (const auto made = userFolder.createDirectory(); made.failed())
        return made;
    const auto target = userFolder.getChildFile (fileName + extension);
    if (! capture (fileName)->writeTo (target))
        return juce::Result::fail (juce::String::fromUTF8 ("No se pudo escribir en ") + target.getFullPathName());
    leaveScene();
    rescan();
    select ({ fileName, Selection::Kind::user, target });
    return juce::Result::ok();
}

juce::Result PresetManager::importFile (const juce::File& source)
{
    const auto xml = juce::parseXML (source);
    if (xml == nullptr)
        return juce::Result::fail (juce::String::fromUTF8 ("El archivo no es un preset de Sunwave."));
    if (const auto result = check (*xml); result.failed())
        return result;
    if (const auto made = userFolder.createDirectory(); made.failed())
        return made;
    auto target = userFolder.getChildFile (source.getFileNameWithoutExtension() + extension);
    if (source != target)
    {
        // Never replaces one of the user's presets nor takes the name of a factory one.
        const auto name = source.getFileNameWithoutExtension();
        for (int number = 2; target.exists() || isFactoryName (target.getFileNameWithoutExtension()); ++number)
            target = userFolder.getChildFile (name + " (" + juce::String (number) + ")" + extension);
        if (! source.copyFileTo (target))
            return juce::Result::fail (juce::String::fromUTF8 ("No se pudo copiar a ") + target.getFullPathName());
    }
    if (const auto result = applyXml (*xml, false); result.failed())
        return result;
    leaveScene();
    rescan();
    select ({ target.getFileNameWithoutExtension(), Selection::Kind::user, target });
    return juce::Result::ok();
}

juce::Result PresetManager::exportTo (const juce::File& chosen) const
{
    // Appended, not replaced: "Verano 1.2" keeps its name. The file dialog only asked about the
    // name as it was typed, so an existing file is not overwritten behind the user's back.
    auto target = chosen;
    if (! chosen.hasFileExtension (extension))
    {
        target = chosen.getSiblingFile (chosen.getFileName() + extension);
        if (target.exists())
            return juce::Result::fail (juce::String::fromUTF8 ("Ya existe: ") + target.getFileName());
    }
    return capture (target.getFileNameWithoutExtension())->writeTo (target)
               ? juce::Result::ok()
               : juce::Result::fail (juce::String::fromUTF8 ("No se pudo escribir en ") + target.getFullPathName());
}

juce::Result PresetManager::remove (int index)
{
    if (index < 0 || index >= static_cast<int> (list.size()) || list[static_cast<size_t> (index)].factory != nullptr)
        return juce::Result::fail (juce::String::fromUTF8 ("Los presets de f\xc3\xa1" "brica no se pueden borrar."));
    const auto file = list[static_cast<size_t> (index)].file;
    if (! file.moveToTrash())
        return juce::Result::fail (juce::String::fromUTF8 ("No se pudo mover a la papelera: ") + file.getFullPathName());
    rescan();
    return juce::Result::ok();
}

void PresetManager::toggleAB()
{
    takeFromProject();
    auto now = capture (selection.name);
    const auto nowSelected = selection;
    if (other != nullptr)   // the first time, B starts as a copy of A
    {
        applyXml (*other, true);
        if (auto* scene = state.getParameter ("scene"); scene != nullptr && onSceneRestored)
            onSceneRestored (juce::roundToInt (scene->convertFrom0to1 (scene->getValue())));
        select (otherSelection);
    }
    other = std::move (now);
    otherSelection = nowSelected;
    onB = ! onB;
}

} // namespace sunwave::presets

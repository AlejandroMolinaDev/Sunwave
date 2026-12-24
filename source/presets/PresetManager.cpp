#include "presets/PresetManager.h"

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
    rescan();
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
    list.clear();
    for (const auto& c : factoryPresets())
        for (const auto& p : c.presets)
            list.push_back ({ p.name, c.name, juce::String (juce::CharPointer_UTF8 (p.description)), &p, {} });

    auto files = userFolder.findChildFiles (juce::File::findFiles, true, juce::String ("*") + extension);
    files.sort();
    for (const auto& f : files)
        if (const auto xml = juce::parseXML (f); xml != nullptr && xml->hasTagName (rootTag))
            list.push_back ({ f.getFileNameWithoutExtension(), userCategory, xml->getStringAttribute ("description"), nullptr, f });
    restoreName (name);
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

void PresetManager::restoreName (const juce::String& savedName)
{
    name = savedName;
    currentIndex = -1;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name == name)
            currentIndex = static_cast<int> (i);
}

juce::String PresetManager::currentDescription() const
{
    return currentIndex >= 0 ? list[static_cast<size_t> (currentIndex)].description : juce::String();
}

bool PresetManager::load (int index)
{
    if (index < 0 || index >= static_cast<int> (list.size()))
        return false;
    const auto& e = list[static_cast<size_t> (index)];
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
    // The window shows either a scene or a preset, never one with the sound of the other.
    if (auto* scene = state.getParameter ("scene"); scene != nullptr && scene->getValue() > 0.0f)
        scene->setValueNotifyingHost (0.0f);
    name = e.name;
    currentIndex = index;
    return true;
}

void PresetManager::step (int direction)
{
    const int n = static_cast<int> (list.size());
    if (n > 0)
        load (currentIndex < 0 ? (direction > 0 ? 0 : n - 1) : (currentIndex + direction + n) % n);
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

/** `everything`: also what belongs to the song and what is locked (A/B compares whole states). */
juce::Result PresetManager::applyXml (const juce::XmlElement& xml, bool everything)
{
    if (! xml.hasTagName (rootTag))
        return juce::Result::fail (juce::String::fromUTF8 ("El archivo no es un preset de Sunwave."));
    if (xml.getIntAttribute ("version", 0) > fileVersion)
        return juce::Result::fail (juce::String::fromUTF8 ("El preset es de una versi\xc3\xb3n m\xc3\xa1s nueva de Sunwave."));

    for (auto* p : state.processor.getParameters())
    {
        auto* param = ranged (p);
        if (param == nullptr || param->paramID == "scene" || (! everything && (belongsToSong (param->paramID) || locked.contains (param->paramID))))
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

juce::Result PresetManager::save (const juce::String& presetName)
{
    const auto fileName = fileNameFor (presetName);
    if (fileName.isEmpty())
        return juce::Result::fail (juce::String::fromUTF8 ("Escribe un nombre para el preset."));
    for (const auto& e : list)
        if (e.factory != nullptr && e.name.equalsIgnoreCase (fileName))
            return juce::Result::fail (juce::String::fromUTF8 ("Ese nombre es de un preset de f\xc3\xa1" "brica: elige otro."));
    if (const auto made = userFolder.createDirectory(); made.failed())
        return made;
    const auto target = userFolder.getChildFile (fileName + extension);
    if (! capture (fileName)->writeTo (target))
        return juce::Result::fail (juce::String::fromUTF8 ("No se pudo escribir en ") + target.getFullPathName());
    name = fileName;
    rescan();
    return juce::Result::ok();
}

juce::Result PresetManager::importFile (const juce::File& source)
{
    const auto xml = juce::parseXML (source);
    if (xml == nullptr)
        return juce::Result::fail (juce::String::fromUTF8 ("El archivo no es un preset de Sunwave."));
    const auto before = capture ({});
    if (const auto result = applyXml (*xml, false); result.failed())
        return result;
    if (const auto made = userFolder.createDirectory(); made.failed())
        return made;
    auto target = userFolder.getChildFile (source.getFileNameWithoutExtension() + extension);
    if (source != target)
    {
        target = target.getNonexistentSibling();   // never replaces one of the user's presets
        if (! source.copyFileTo (target))
            return juce::Result::fail (juce::String::fromUTF8 ("No se pudo copiar a ") + target.getFullPathName());
    }
    name = target.getFileNameWithoutExtension();
    rescan();
    return juce::Result::ok();
}

juce::Result PresetManager::exportTo (const juce::File& target) const
{
    return capture (target.getFileNameWithoutExtension())->writeTo (target.withFileExtension (extension))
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
    auto now = capture (name);
    const auto nowName = name;
    if (other != nullptr)   // the first time, B starts as a copy of A
    {
        applyXml (*other, true);
        restoreName (otherName);
    }
    other = std::move (now);
    otherName = nowName;
    onB = ! onB;
}

void PresetManager::copyToOther()
{
    other = capture (name);
    otherName = name;
}

} // namespace sunwave::presets

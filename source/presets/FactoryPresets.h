#pragma once

#include <utility>
#include <vector>

namespace sunwave::presets
{

/** A complete sound: every parameter it does not mention goes to its default. */
struct Preset
{
    const char* name;
    const char* description;                            // one line, Spanish, UTF-8
    std::vector<std::pair<const char*, float>> values;  // parameter id -> real value
};

/** The eight scenes, in the order of the `scene` choice parameter (never reorder; 0 = None). */
const std::vector<Preset>& factoryScenes();

/** The 48 factory presets: six categories of eight, in browser order. */
struct Category
{
    const char* name;
    std::vector<Preset> presets;
};
const std::vector<Category>& factoryPresets();

} // namespace sunwave::presets

#pragma once

#include <juce_graphics/juce_graphics.h>

namespace sunwave::ui
{

/**
 * Flat 4-colour palette (+ red only for clipping). SPEC section 11.
 * Every colour used by the UI must come from here.
 */
struct Theme
{
    const char* name;
    juce::Colour background;   // window
    juce::Colour surface;      // panels, slider tracks
    juce::Colour accent;       // the single accent colour
    juce::Colour text;         // primary text
    juce::Colour secondary;    // labels, inactive elements
    juce::Colour clip;         // clipping indicator only
};

namespace themes
{
    inline Theme sand()
    {
        return { "Sand",
                 juce::Colour (0xffF2E8D5), juce::Colour (0xffE6D8BF), juce::Colour (0xffF0643C),
                 juce::Colour (0xff123A40), juce::Colour (0xff6C7E7A), juce::Colour (0xffD62828) };
    }

    inline Theme nightSwim()
    {
        return { "Night Swim",
                 juce::Colour (0xff0E1E24), juce::Colour (0xff17313A), juce::Colour (0xff4FD1C5),
                 juce::Colour (0xffE8F1F2), juce::Colour (0xff7C9AA0), juce::Colour (0xffFF4D4D) };
    }

    inline Theme highContrast()
    {
        return { "High Contrast",
                 juce::Colour (0xff000000), juce::Colour (0xff1A1A1A), juce::Colour (0xffFFD400),
                 juce::Colour (0xffFFFFFF), juce::Colour (0xffBDBDBD), juce::Colour (0xffFF3030) };
    }
} // namespace themes

/** Layout constants: everything snaps to an 8 px grid at 100 % scale. */
namespace layout
{
    inline constexpr int grid = 8;
    inline constexpr int baseWidth = 864;    // 1.8 : 1
    inline constexpr int baseHeight = 480;
    inline constexpr double aspect = static_cast<double> (baseWidth) / baseHeight;
    inline constexpr float minScale = 0.75f;
    inline constexpr float maxScale = 2.0f;
} // namespace layout

/** Two weights, three sizes. The embedded OFL rounded font arrives in phase 7. */
namespace type
{
    inline constexpr float small = 11.0f;
    inline constexpr float medium = 14.0f;
    inline constexpr float large = 22.0f;

    inline juce::Font regular (float size) { return juce::Font (juce::FontOptions (size)); }
    inline juce::Font bold (float size) { return juce::Font (juce::FontOptions (size, juce::Font::bold)); }
} // namespace type

} // namespace sunwave::ui

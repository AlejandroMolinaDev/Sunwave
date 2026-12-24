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
    inline Theme byName (const juce::String& name)
    {
        for (const auto& t : { sand(), nightSwim(), highContrast() })
            if (name == t.name)
                return t;
        return sand();
    }
} // namespace themes

/** Layout constants: everything snaps to an 8 px grid at 100 % scale. */
namespace layout
{
    inline constexpr int grid = 8;
    inline constexpr int baseWidth = 1008;   // 1.8 : 1
    inline constexpr int baseHeight = 560;
    inline constexpr double aspect = static_cast<double> (baseWidth) / baseHeight;
    inline constexpr float minScale = 0.75f;
    inline constexpr float maxScale = 2.0f;
} // namespace layout

/** Two weights, three sizes. The typeface (Nunito, SIL OFL) is embedded: see SunwaveLookAndFeel. */
namespace type
{
    inline constexpr float small = 12.0f;
    inline constexpr float medium = 16.0f;
    inline constexpr float large = 26.0f;
} // namespace type

} // namespace sunwave::ui

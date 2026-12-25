#pragma once

#include <juce_graphics/juce_graphics.h>

namespace sunwave::ui
{

/**
 * Design tokens (D-037). Three neutral depths (window, card, control), one accent family and dark
 * "sea" surfaces for knobs and visors. Every colour used by the UI must come from here.
 */
struct Theme
{
    const char* name;
    juce::Colour background;   // window, behind the cards
    juce::Colour panel;        // cards
    juce::Colour surface;      // controls at rest: buttons, menus, slider tracks
    juce::Colour hover;        // the same under the mouse
    juce::Colour line;         // dividers, scales, the signal path
    juce::Colour accent;       // the accent: values and whatever is on
    juce::Colour accentEnd;    // far end of the macro sliders; hot zone of the meters
    juce::Colour accentSoft;   // background of a selected option
    juce::Colour accentInk;    // accent for small text (enough contrast on cards)
    juce::Colour onAccent;     // text and marks on the accent
    juce::Colour text;         // primary text
    juce::Colour secondary;    // labels, inactive elements
    juce::Colour knob;         // knob face
    juce::Colour knobTop;      // its raised centre; the whole face under the mouse
    juce::Colour knobMark;     // its pointer
    juce::Colour screen;       // visors
    juce::Colour screenLine;   // their grid
    juce::Colour screenText;   // their captions and the input trace
    juce::Colour trace;        // the main trace on a visor
    juce::Colour meter;        // level meters
    juce::Colour clip;         // clipping indicator only
};

namespace themes
{
    inline Theme sand()
    {
        const auto c = [] (juce::uint32 rgb) { return juce::Colour (0xff000000 | rgb); };
        return { "Sand",
                 c (0xE7DAC2), c (0xFAF4E8), c (0xEDE2CE), c (0xE3D4B9), c (0xDCCDB2),
                 c (0xD9481F), c (0xF9B04B), c (0xFBDDCB), c (0xAD3512), c (0xFFFFFF),
                 c (0x123A40), c (0x52645F),
                 c (0x17464D), c (0x1E545C), c (0xFFF3DF),
                 c (0x113439), c (0x24505A), c (0x9DB9B8), c (0xFF7D55),
                 c (0x2C8A8A), c (0xD62828) };
    }

    inline Theme nightSwim()
    {
        const auto c = [] (juce::uint32 rgb) { return juce::Colour (0xff000000 | rgb); };
        return { "Night Swim",
                 c (0x091519), c (0x10232A), c (0x1A343D), c (0x23434E), c (0x26444E),
                 c (0x4FD1C5), c (0xB7F0A8), c (0x1B4A4C), c (0x6FE0D5), c (0x06201F),
                 c (0xE8F1F2), c (0x8DA9AF),
                 c (0x2A4E59), c (0x36626F), c (0xF1FBFA),
                 c (0x0A181D), c (0x1D363F), c (0x8DA9AF), c (0x4FD1C5),
                 c (0x3FA9B8), c (0xFF4D4D) };
    }

    inline Theme highContrast()
    {
        const auto c = [] (juce::uint32 rgb) { return juce::Colour (0xff000000 | rgb); };
        return { "High Contrast",
                 c (0x000000), c (0x0C0C0C), c (0x262626), c (0x3D3D3D), c (0x6A6A6A),
                 c (0xFFD400), c (0xFFFFFF), c (0x4A3E00), c (0xFFD400), c (0x000000),
                 c (0xFFFFFF), c (0xC8C8C8),
                 c (0xFFFFFF), c (0xE2E2E2), c (0x000000),
                 c (0x000000), c (0x4A4A4A), c (0xD0D0D0), c (0xFFD400),
                 c (0xC8C8C8), c (0xFF3030) };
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

/** Shapes: corner radii at 100 % scale. */
namespace shape
{
    inline constexpr float card = 12.0f;
    inline constexpr float control = 7.0f;
    inline constexpr float small = 4.0f;
} // namespace shape

/** Two weights, three sizes. The typeface (Nunito, SIL OFL) is embedded: see SunwaveLookAndFeel. */
namespace type
{
    inline constexpr float small = 12.0f;
    inline constexpr float medium = 15.0f;
    inline constexpr float large = 23.0f;
} // namespace type

} // namespace sunwave::ui

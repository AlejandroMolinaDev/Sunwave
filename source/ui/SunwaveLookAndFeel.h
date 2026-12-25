#pragma once

#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <deque>

namespace sunwave::ui
{

/**
 * Narrows the clip to one shape. In a component with many opaque children the clip is a long list of
 * rectangles, and filling a path through it is slow: scope each shape drawn there with this.
 */
struct ScopedClip
{
    ScopedClip (juce::Graphics& g, juce::Rectangle<int> area) : state (g), visible (g.reduceClipRegion (area)) {}
    explicit operator bool() const noexcept { return visible; }

private:
    juce::Graphics::ScopedSaveState state;
    const bool visible;
};

/** What a two-state button means, which decides how loud it is. */
enum class ButtonRole { power, option, segment };

/**
 * The look of every control: solid shapes in the theme colours, crisp at any scale, no bitmaps,
 * blur or shadows. Shapes are built once per size and kept, so painting only fills them.
 * Message thread only, like everything that paints.
 */
class SunwaveLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    /** The fonts used by the UI (embedded typeface), built once per instance. */
    struct Fonts
    {
        Fonts();
        juce::Font smallBold, mediumRegular, mediumBold, largeBold;
    };

    explicit SunwaveLookAndFeel (const Theme& initialTheme = themes::sand());

    void setTheme (const Theme& newTheme);
    const Theme& getTheme() const noexcept { return theme; }
    const Fonts& getFonts() const noexcept { return fonts; }

    /** Fills a rounded rectangle (the shape is cached per size). */
    void fillRounded (juce::Graphics&, juce::Rectangle<int>, juce::Colour, float radius = shape::control) const;
    /** A one pixel line just inside a rounded rectangle (cached too). */
    void outlineRounded (juce::Graphics&, juce::Rectangle<int>, juce::Colour, float radius = shape::control) const;

    /** A card: large, so it is made of rectangles (cheap to clip) plus its four corners. */
    void fillCard (juce::Graphics&, juce::Rectangle<int>) const;

    void drawSwitch (juce::Graphics&, const juce::Button&, ButtonRole, bool highlighted, bool down) const;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return fonts.mediumBold; }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                        int thumbStart, int thumbSize, bool mouseOver, bool mouseDown) override;

    juce::Font getPopupMenuFont() override { return fonts.mediumRegular; }
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColour) override;

    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;

private:
    struct Shape
    {
        int width, height;
        float radius;
        bool outline;
        juce::Path path;
    };
    const juce::Path& shapeFor (int width, int height, float radius, bool outline) const;

    Theme theme;
    const Fonts fonts;
    mutable std::deque<Shape> shapes;   // one per size in use, a few dozen at most
};

} // namespace sunwave::ui

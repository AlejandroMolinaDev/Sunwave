#pragma once

#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sunwave::ui
{

/** Flat look: only rectangles, circles and lines in the theme colours. */
class SunwaveLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    /** The fonts used by the UI, built once per instance instead of on every paint. */
    struct Fonts
    {
        juce::Font smallBold = type::bold (type::small);
        juce::Font mediumRegular = type::regular (type::medium);
        juce::Font mediumBold = type::bold (type::medium);
        juce::Font largeBold = type::bold (type::large);
    };

    explicit SunwaveLookAndFeel (const Theme& initialTheme = themes::sand());

    void setTheme (const Theme& newTheme);
    const Theme& getTheme() const noexcept { return theme; }
    const Fonts& getFonts() const noexcept { return fonts; }

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;

private:
    Theme theme;
    const Fonts fonts;
};

} // namespace sunwave::ui

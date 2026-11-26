#pragma once

#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sunwave::ui
{

/** Flat look: only rectangles, circles and lines in the theme colours. */
class SunwaveLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit SunwaveLookAndFeel (const Theme& initialTheme = themes::sand());

    void setTheme (const Theme& newTheme);
    const Theme& getTheme() const noexcept { return theme; }

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;

private:
    Theme theme;
};

} // namespace sunwave::ui

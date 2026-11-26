#include "ui/SunwaveLookAndFeel.h"

namespace sunwave::ui
{

SunwaveLookAndFeel::SunwaveLookAndFeel (const Theme& initialTheme)
    : theme (initialTheme)
{
    setTheme (initialTheme);
}

void SunwaveLookAndFeel::setTheme (const Theme& newTheme)
{
    theme = newTheme;
    setColour (juce::ResizableWindow::backgroundColourId, theme.background);
    setColour (juce::Slider::trackColourId, theme.accent);
    setColour (juce::Slider::backgroundColourId, theme.surface);
    setColour (juce::Label::textColourId, theme.text);
    setColour (juce::TooltipWindow::backgroundColourId, theme.text);
    setColour (juce::TooltipWindow::textColourId, theme.background);
}

void SunwaveLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float minSliderPos, float maxSliderPos,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearBarVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    // Filled vertical slider: surface track, accent fill from the bottom.
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                                static_cast<float> (width), static_cast<float> (height));
    g.setColour (theme.surface);
    g.fillRect (bounds);

    const float top = juce::jlimit (bounds.getY(), bounds.getBottom(), sliderPos);
    g.setColour (slider.isEnabled() ? theme.accent : theme.secondary);
    g.fillRect (bounds.withTop (top));

    // Thin line marking the default value.
    if (slider.isDoubleClickReturnEnabled())
    {
        const double def = slider.getDoubleClickReturnValue();
        const float defY = static_cast<float> (slider.getPositionOfValue (def));
        g.setColour (theme.text.withAlpha (0.35f));
        g.fillRect (bounds.getX(), defY, bounds.getWidth(), 1.0f);
    }
}

void SunwaveLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    g.fillAll (theme.text);
    g.setColour (theme.background);
    g.setFont (type::regular (type::medium));
    g.drawFittedText (text, juce::Rectangle<int> (width, height).reduced (layout::grid), juce::Justification::centredLeft, 4);
}

juce::Rectangle<int> SunwaveLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                           juce::Rectangle<int> parentArea)
{
    constexpr int maxWidth = 320;
    juce::AttributedString s;
    s.append (tipText, type::regular (type::medium));
    juce::TextLayout tl;
    tl.createLayout (s, static_cast<float> (maxWidth));
    const int w = static_cast<int> (std::ceil (tl.getWidth())) + 2 * layout::grid;
    const int h = static_cast<int> (std::ceil (tl.getHeight())) + 2 * layout::grid;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
        .constrainedWithin (parentArea);
}

} // namespace sunwave::ui

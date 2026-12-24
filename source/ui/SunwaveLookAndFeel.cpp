#include "ui/SunwaveLookAndFeel.h"

#include "SunwaveFonts.h"

#include <cmath>

namespace sunwave::ui
{

SunwaveLookAndFeel::Fonts::Fonts()
    : smallBold (juce::FontOptions()), mediumRegular (smallBold), mediumBold (smallBold), largeBold (smallBold)
{
    const auto regular = juce::Typeface::createSystemTypefaceFor (SunwaveFonts::NunitoRegular_ttf, SunwaveFonts::NunitoRegular_ttfSize);
    const auto bold = juce::Typeface::createSystemTypefaceFor (SunwaveFonts::NunitoBold_ttf, SunwaveFonts::NunitoBold_ttfSize);
    smallBold = juce::Font (juce::FontOptions (bold).withHeight (type::small));
    mediumRegular = juce::Font (juce::FontOptions (regular).withHeight (type::medium));
    mediumBold = juce::Font (juce::FontOptions (bold).withHeight (type::medium));
    largeBold = juce::Font (juce::FontOptions (bold).withHeight (type::large));
}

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
    setColour (juce::ComboBox::textColourId, theme.text);
    setColour (juce::PopupMenu::backgroundColourId, theme.surface);
    setColour (juce::PopupMenu::textColourId, theme.text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, theme.background);
    setColour (juce::TextEditor::backgroundColourId, theme.surface);
    setColour (juce::TextEditor::textColourId, theme.text);
    setColour (juce::TextEditor::highlightColourId, theme.accent);
    setColour (juce::TextEditor::highlightedTextColourId, theme.background);
    setColour (juce::CaretComponent::caretColourId, theme.accent);
    setColour (juce::ListBox::backgroundColourId, theme.background);
    setColour (juce::ScrollBar::thumbColourId, theme.secondary);
}

void SunwaveLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float radius = 0.5f * juce::jmin (bounds.getWidth(), bounds.getHeight()) - 1.0f;
    const auto centre = bounds.getCentre();
    const float span = rotaryEndAngle - rotaryStartAngle;
    const float angle = rotaryStartAngle + sliderPos * span;
    // Bipolar controls fill the arc from zero, the others from the start.
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float origin = rotaryStartAngle
                         + (bipolar ? static_cast<float> (slider.valueToProportionOfLength (0.0)) * span : 0.0f);

    const juce::PathStrokeType thin (2.0f);
    const auto arc = [&] (float from, float to, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, from, to, true);
        g.setColour (colour);
        g.strokePath (p, thin);
    };
    arc (rotaryStartAngle, rotaryEndAngle, theme.surface);
    arc (juce::jmin (origin, angle), juce::jmax (origin, angle), theme.accent);

    const float disc = radius - 4.0f;
    g.setColour (theme.text);
    g.fillEllipse (centre.x - disc, centre.y - disc, 2.0f * disc, 2.0f * disc);
    g.setColour (theme.background);
    g.drawLine (juce::Line<float> (centre.getPointOnCircumference (disc * 0.35f, angle),
                                   centre.getPointOnCircumference (disc - 2.0f, angle)), 2.0f);
}

void SunwaveLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    const auto r = button.getLocalBounds();
    const bool on = button.getToggleState();
    g.setColour (on ? theme.accent : theme.surface);
    g.fillRect (r);
    if (highlighted)
    {
        g.setColour (theme.text);
        g.drawRect (r, 1);
    }
    g.setColour (on ? theme.background : theme.secondary);
    g.setFont (fonts.mediumBold);
    g.drawText (button.getButtonText(), r, juce::Justification::centred, false);
}

void SunwaveLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    g.fillAll (down || button.getToggleState() ? theme.accent : theme.surface);
    if (highlighted && ! down)
    {
        g.setColour (theme.text);
        g.drawRect (button.getLocalBounds(), 1);
    }
}

void SunwaveLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool down)
{
    g.setColour (down || button.getToggleState() ? theme.background : (button.isEnabled() ? theme.text : theme.secondary));
    g.setFont (fonts.mediumBold);
    g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, true);
}

void SunwaveLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (editor.hasKeyboardFocus (true))
    {
        g.setColour (theme.accent);
        g.drawRect (0, 0, width, height, 1);
    }
}

void SunwaveLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                                        int thumbStart, int thumbSize, bool, bool)
{
    g.setColour (theme.surface);
    g.fillRect (x, y, width, height);
    g.setColour (theme.secondary);
    g.fillRect (vertical ? juce::Rectangle<int> (x, thumbStart, width, thumbSize) : juce::Rectangle<int> (thumbStart, y, thumbSize, height));
}

void SunwaveLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int,
                                       juce::ComboBox& box)
{
    g.setColour (theme.surface);
    g.fillRect (0, 0, width, height);
    if (box.isMouseOver (true))
    {
        g.setColour (theme.text);
        g.drawRect (0, 0, width, height, 1);
    }
    // Small "v" made of two lines.
    const float cx = static_cast<float> (width - layout::grid * 2);
    const float cy = 0.5f * static_cast<float> (height);
    g.setColour (theme.accent);
    g.drawLine (cx - 4.0f, cy - 2.0f, cx, cy + 2.0f, 1.5f);
    g.drawLine (cx, cy + 2.0f, cx + 4.0f, cy - 2.0f, 1.5f);
}

void SunwaveLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (0, 0, box.getWidth() - layout::grid * 3, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void SunwaveLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int, int)
{
    g.fillAll (theme.surface);
}

void SunwaveLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                            bool isActive, bool isHighlighted, bool isTicked, bool,
                                            const juce::String& text, const juce::String&, const juce::Drawable*,
                                            const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (theme.secondary);
        g.fillRect (area.withSizeKeepingCentre (area.getWidth(), 1));
        return;
    }
    const bool lit = isHighlighted && isActive;
    if (lit)
    {
        g.setColour (theme.accent);
        g.fillRect (area);
    }
    auto r = area.reduced (layout::grid, 0);
    const auto tick = r.removeFromLeft (layout::grid * 2).withSizeKeepingCentre (6, 6).toFloat();
    g.setColour (lit ? theme.background : theme.accent);
    if (isTicked)
        g.fillEllipse (tick);
    g.setColour (lit ? theme.background : (isActive ? theme.text : theme.secondary));
    g.setFont (fonts.mediumRegular);
    g.drawText (text, r, juce::Justification::centredLeft, true);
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
    g.setFont (fonts.mediumRegular);
    g.drawFittedText (text, juce::Rectangle<int> (width, height).reduced (layout::grid), juce::Justification::centredLeft, 8);
}

juce::Rectangle<int> SunwaveLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                           juce::Rectangle<int> parentArea)
{
    constexpr int maxWidth = 360;
    juce::AttributedString s;
    s.append (tipText, fonts.mediumRegular);
    juce::TextLayout tl;
    tl.createLayout (s, static_cast<float> (maxWidth));
    const int w = static_cast<int> (std::ceil (tl.getWidth())) + 2 * layout::grid;
    const int h = static_cast<int> (std::ceil (tl.getHeight())) + 2 * layout::grid;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
        .constrainedWithin (parentArea);
}

} // namespace sunwave::ui

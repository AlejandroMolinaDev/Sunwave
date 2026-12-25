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
    smallBold = juce::Font (juce::FontOptions (bold).withHeight (type::small).withKerningFactor (0.03f));
    mediumRegular = juce::Font (juce::FontOptions (regular).withHeight (type::medium));
    mediumBold = juce::Font (juce::FontOptions (bold).withHeight (type::medium));
    largeBold = juce::Font (juce::FontOptions (bold).withHeight (type::large).withKerningFactor (0.09f));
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
    setColour (juce::Label::textColourId, theme.text);
    setColour (juce::TooltipWindow::backgroundColourId, theme.text);
    setColour (juce::TooltipWindow::textColourId, theme.background);
    setColour (juce::ComboBox::textColourId, theme.text);
    setColour (juce::PopupMenu::backgroundColourId, theme.panel);
    setColour (juce::PopupMenu::textColourId, theme.text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, theme.onAccent);
    setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);   // drawn rounded, see fillTextEditorBackground
    setColour (juce::TextEditor::textColourId, theme.text);
    setColour (juce::TextEditor::highlightColourId, theme.accent);
    setColour (juce::TextEditor::highlightedTextColourId, theme.onAccent);
    setColour (juce::CaretComponent::caretColourId, theme.accent);
    setColour (juce::ListBox::backgroundColourId, theme.panel);
    setColour (juce::ScrollBar::thumbColourId, theme.secondary);
}

const juce::Path& SunwaveLookAndFeel::shapeFor (int width, int height, float radius, bool outline) const
{
    for (const auto& s : shapes)
        if (s.width == width && s.height == height && s.outline == outline && juce::exactlyEqual (s.radius, radius))
            return s.path;

    auto& s = shapes.emplace_back (Shape { width, height, radius, outline, {} });
    const auto r = juce::Rectangle<int> (width, height).toFloat();
    if (outline)
    {
        juce::Path p;
        p.addRoundedRectangle (r.reduced (0.5f), radius - 0.5f);
        juce::PathStrokeType (1.0f).createStrokedPath (s.path, p);
    }
    else
        s.path.addRoundedRectangle (r, radius);
    return s.path;
}

void SunwaveLookAndFeel::fillRounded (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour colour, float radius) const
{
    g.setColour (colour);
    g.fillPath (shapeFor (r.getWidth(), r.getHeight(), radius, false), juce::AffineTransform::translation (r.getPosition().toFloat()));
}

void SunwaveLookAndFeel::outlineRounded (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour colour, float radius) const
{
    g.setColour (colour);
    g.fillPath (shapeFor (r.getWidth(), r.getHeight(), radius, true), juce::AffineTransform::translation (r.getPosition().toFloat()));
}

void SunwaveLookAndFeel::fillCard (juce::Graphics& g, juce::Rectangle<int> r) const
{
    constexpr int radius = static_cast<int> (shape::card), size = 2 * radius;
    g.setColour (theme.panel);
    g.fillRect (r.reduced (0, radius));
    // The strips overlap the middle: edges that only touch leave a faint seam at fractional zooms.
    g.fillRect (r.withHeight (radius + 2).reduced (radius, 0));
    g.fillRect (r.withTop (r.getBottom() - radius - 2).reduced (radius, 0));
    for (const auto corner : { r.withSize (size, size), r.withLeft (r.getRight() - size).withHeight (size),
                               r.withTop (r.getBottom() - size).withWidth (size), r.withTop (r.getBottom() - size).withLeft (r.getRight() - size) })
        if (g.clipRegionIntersects (corner))
        {
            const ScopedClip clip (g, corner);
            g.fillEllipse (corner.toFloat());
        }
}

/**
 * power:   solid accent when on, with a light: the one thing to look for on a page.
 * option:  a soft tint when on, so several of them do not shout.
 * segment: one of a group sharing a track (2x / 4x).
 */
void SunwaveLookAndFeel::drawSwitch (juce::Graphics& g, const juce::Button& button, ButtonRole role, bool highlighted, bool down) const
{
    const bool on = button.getToggleState();
    auto r = button.getLocalBounds();
    auto ink = theme.secondary;

    if (role == ButtonRole::segment)
    {
        r = r.reduced (3);
        if (on)
            fillRounded (g, r, theme.accentSoft, shape::small);
        ink = on ? theme.accentInk : (highlighted ? theme.text : theme.secondary);
    }
    else if (role == ButtonRole::option)
    {
        fillRounded (g, r, on ? theme.accentSoft : (highlighted || down ? theme.hover : theme.surface));
        if (on && highlighted)
            outlineRounded (g, r, theme.accent);
        ink = on ? theme.accentInk : (highlighted ? theme.text : theme.secondary);
    }
    else
    {
        fillRounded (g, r, on ? theme.accent : (highlighted || down ? theme.hover : theme.surface));
        if (on && highlighted)
            outlineRounded (g, r, theme.accentInk);
        ink = on ? theme.onAccent : (highlighted ? theme.text : theme.secondary);
        const auto light = r.removeFromLeft (layout::grid * 4).withSizeKeepingCentre (8, 8).toFloat();
        g.setColour (ink);
        if (on)
            g.fillEllipse (light);
        else
            g.drawEllipse (light.reduced (0.75f), 1.5f);
        r.removeFromRight (layout::grid);
    }
    g.setColour (ink);
    g.setFont (fonts.mediumBold);
    g.drawText (button.getButtonText(), r, role == ButtonRole::power ? juce::Justification::centredLeft : juce::Justification::centred, false);
}

void SunwaveLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool down)
{
    drawSwitch (g, button, ButtonRole::option, highlighted, down);
}

void SunwaveLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    fillRounded (g, button.getLocalBounds(), down || button.getToggleState() ? theme.accent : (highlighted ? theme.hover : theme.surface));
}

void SunwaveLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool down)
{
    g.setColour (down || button.getToggleState() ? theme.onAccent : (button.isEnabled() ? theme.text : theme.secondary));
    g.setFont (fonts.mediumBold);
    g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, true);
}

void SunwaveLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor&)
{
    fillRounded (g, { width, height }, theme.surface);
}

void SunwaveLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (editor.hasKeyboardFocus (true))
        outlineRounded (g, { width, height }, theme.accent);
}

void SunwaveLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                                        int thumbStart, int thumbSize, bool mouseOver, bool mouseDown)
{
    auto thumb = vertical ? juce::Rectangle<int> (x, thumbStart, width, thumbSize).reduced (1, 0) : juce::Rectangle<int> (thumbStart, y, thumbSize, height).reduced (0, 1);
    juce::ignoreUnused (y, height);
    g.setColour (mouseOver || mouseDown ? theme.secondary : theme.line);
    g.fillRoundedRectangle (thumb.toFloat(), 3.0f);   // its size changes: not worth keeping
}

void SunwaveLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int,
                                       juce::ComboBox& box)
{
    const bool lit = box.isMouseOver (true) || box.isPopupActive();
    fillRounded (g, { width, height }, lit ? theme.hover : theme.surface);
    // Small "v" made of two lines.
    const float cx = static_cast<float> (width - layout::grid * 2);
    const float cy = 0.5f * static_cast<float> (height);
    g.setColour (lit ? theme.accent : theme.secondary);
    g.drawLine (cx - 4.0f, cy - 2.0f, cx, cy + 2.0f, 1.75f);
    g.drawLine (cx, cy + 2.0f, cx + 4.0f, cy - 2.0f, 1.75f);
}

void SunwaveLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (layout::grid / 2, 0, box.getWidth() - layout::grid * 3 - layout::grid / 2, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void SunwaveLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (theme.panel);
    g.setColour (theme.line);
    g.drawRect (0, 0, width, height, 1);
}

void SunwaveLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                            bool isActive, bool isHighlighted, bool isTicked, bool,
                                            const juce::String& text, const juce::String&, const juce::Drawable*,
                                            const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (theme.line);
        g.fillRect (area.withSizeKeepingCentre (area.getWidth() - 2 * layout::grid, 1));
        return;
    }
    const bool lit = isHighlighted && isActive;
    if (lit)
        fillRounded (g, area.reduced (3, 1), theme.accent, shape::small);
    auto r = area.reduced (layout::grid, 0);
    const auto tick = r.removeFromLeft (layout::grid * 2).withSizeKeepingCentre (6, 6).toFloat();
    g.setColour (lit ? theme.onAccent : theme.accent);
    if (isTicked)
        g.fillEllipse (tick);
    g.setColour (lit ? theme.onAccent : (isActive ? theme.text : theme.secondary));
    g.setFont (fonts.mediumRegular);
    g.drawText (text, r, juce::Justification::centredLeft, true);
}

void SunwaveLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    g.fillAll (theme.text);
    g.setColour (theme.panel);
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

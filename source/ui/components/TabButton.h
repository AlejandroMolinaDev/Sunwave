#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sunwave::ui
{

/**
 * One stop of the signal path. The tabs stand side by side in processing order, joined by a line;
 * the light on it shows whether the module is on, and the open one is filled.
 */
class TabButton final : public juce::Button
{
public:
    enum class Place { first, middle, last };

    TabButton (const juce::String& title, Place placeInPath, const juce::String& tooltipEs)
        : juce::Button (title), place (placeInPath)
    {
        setButtonText (title);
        setTooltip (tooltipEs);
        setOpaque (true);   // paintButton() fills the whole bounds
    }

    void setPowered (bool on)
    {
        if (on != powered)
        {
            powered = on;
            repaint();
        }
    }

    bool isPowered() const noexcept { return powered; }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        const bool active = getToggleState();

        g.fillAll (theme.panel);
        auto label = getLocalBounds();
        const auto path = label.removeFromTop (layout::grid * 2 + 4);
        const auto light = path.withSizeKeepingCentre (10, 10);
        g.setColour (theme.line);
        // From -1: the edge shared with the previous tab stays solid at fractional zooms.
        const int from = place == Place::first ? light.getRight() : -1, to = place == Place::last ? light.getX() : getWidth();
        for (const auto piece : { juce::Range<int> (from, light.getX() - 3), juce::Range<int> (juce::jmax (from, light.getRight() + 3), to) })
            if (! piece.isEmpty())
                g.fillRect (piece.getStart(), path.getCentreY() - 1, piece.getLength(), 2);
        g.setColour (powered ? theme.accent : theme.secondary);
        if (powered)
            g.fillEllipse (light.toFloat());
        else
            g.drawEllipse (light.toFloat().reduced (1.75f), 1.5f);

        label.reduce (2, 0);
        if (active || highlighted)
            laf.fillRounded (g, label, active ? theme.accent : theme.surface);
        g.setColour (active ? theme.onAccent : (powered || highlighted ? theme.text : theme.secondary));
        g.setFont (laf.getFonts().smallBold);
        g.drawText (getButtonText(), label, juce::Justification::centred, false);
    }

private:
    const Place place;
    bool powered = false;
};

} // namespace sunwave::ui

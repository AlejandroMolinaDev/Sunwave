#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sunwave::ui
{

/** Flat tab: accent fill when active, optional power dot showing whether the module is on. */
class TabButton final : public juce::Button
{
public:
    TabButton (const juce::String& title, bool hasPowerDot, const juce::String& tooltipEs)
        : juce::Button (title), showDot (hasPowerDot)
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

        g.fillAll (active ? theme.accent : theme.surface);
        if (highlighted && ! active)
        {
            g.setColour (theme.accent);
            g.fillRect (getLocalBounds().removeFromBottom (2));
        }

        auto area = getLocalBounds();
        if (showDot)
        {
            const auto dot = area.removeFromRight (layout::grid * 3)
                                 .withSizeKeepingCentre (layout::grid, layout::grid).toFloat();
            // On the active (accent) tab the dot inverts so it stays visible.
            g.setColour (powered ? (active ? theme.background : theme.accent) : (active ? theme.text : theme.secondary));
            if (powered)
                g.fillEllipse (dot);
            else
                g.drawEllipse (dot.reduced (0.5f), 1.0f);
        }
        g.setColour (active ? theme.background : theme.text);
        g.setFont (laf.getFonts().mediumBold);
        g.drawText (getButtonText(), area.withTrimmedLeft (showDot ? layout::grid * 3 : 0),
                    juce::Justification::centred, false);
    }

private:
    const bool showDot;
    bool powered = false;
};

} // namespace sunwave::ui

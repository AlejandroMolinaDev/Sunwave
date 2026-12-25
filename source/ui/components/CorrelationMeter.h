#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>

namespace sunwave::ui
{

/** Output correlation bar (-1..+1) with a marker and the number below. */
class CorrelationMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    CorrelationMeter() { setOpaque (true); }

    /** Repaints only when the value moved by more than 0.01. */
    void setValue (float newValue)
    {
        newValue = juce::jlimit (-1.0f, 1.0f, newValue);
        if (std::abs (newValue - value) <= 0.01f)
            return;
        value = newValue;
        text = juce::String (value, 2);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.fillAll (theme.panel);

        auto r = getLocalBounds();
        g.setColour (theme.secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText (caption, r.removeFromTop (layout::grid * 2), juce::Justification::centred, false);
        g.setColour (theme.text);
        g.setFont (laf.getFonts().mediumBold);
        g.drawText (text, r.removeFromBottom (layout::grid * 2 + 4), juce::Justification::centred, false);

        auto row = r.withSizeKeepingCentre (r.getWidth(), layout::grid * 2);
        g.setColour (theme.secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText ("-1", row.removeFromLeft (layout::grid * 3), juce::Justification::centredLeft, false);
        g.drawText ("+1", row.removeFromRight (layout::grid * 3), juce::Justification::centredRight, false);

        const auto bar = row.withSizeKeepingCentre (row.getWidth(), layout::grid).toFloat();
        laf.fillRounded (g, bar.toNearestInt(), theme.surface, shape::small);
        g.setColour (theme.line);
        g.fillRect (bar.getCentreX() - 0.5f, bar.getY(), 1.0f, bar.getHeight());
        const float x = bar.getX() + (bar.getWidth() - 4.0f) * 0.5f * (value + 1.0f);
        g.setColour (value < 0.0f ? theme.accent : theme.text);
        g.fillRect (x, bar.getY() - 4.0f, 4.0f, bar.getHeight() + 8.0f);
    }

private:
    const juce::String caption { "CORRELATION" };
    juce::String text { "1.00" };
    float value = 1.0f;
};

} // namespace sunwave::ui

#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace sunwave::ui
{

/** Flat label/value table (phase 1: host sync, MIDI and audio readouts). */
class HostInfoPanel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Row
    {
        juce::String label, value;
        bool highlight = false;   // drawn with the accent dot (e.g. transport playing)
    };

    void setRows (std::vector<Row> newRows)
    {
        if (newRows.size() == rows.size())
        {
            bool same = true;
            for (size_t i = 0; i < rows.size() && same; ++i)
                same = rows[i].label == newRows[i].label && rows[i].value == newRows[i].value
                       && rows[i].highlight == newRows[i].highlight;
            if (same)
                return;   // repaint only when something changed
        }
        rows = std::move (newRows);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getTheme();
        g.setColour (theme.surface);
        g.fillRect (getLocalBounds());

        auto r = getLocalBounds().reduced (layout::grid * 2, layout::grid);
        const int rowH = layout::grid * 4;
        const int labelW = layout::grid * 13;
        for (const auto& row : rows)
        {
            auto line = r.removeFromTop (rowH);
            g.setColour (theme.secondary);
            g.setFont (type::bold (type::small));
            g.drawText (row.label.toUpperCase(), line.removeFromLeft (labelW), juce::Justification::centredLeft, false);

            if (row.highlight)
            {
                g.setColour (theme.accent);
                g.fillEllipse (line.removeFromLeft (layout::grid * 2).withSizeKeepingCentre (8, 8).toFloat());
            }
            g.setColour (theme.text);
            g.setFont (type::regular (type::medium));
            g.drawText (row.value, line, juce::Justification::centredLeft, true);
        }
    }

private:
    std::vector<Row> rows;
};

} // namespace sunwave::ui

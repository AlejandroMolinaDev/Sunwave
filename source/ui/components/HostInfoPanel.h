#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace sunwave::ui
{

/** Label/value table (phase 1: host sync, MIDI and audio readouts). */
class HostInfoPanel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    /** Rows, top to bottom. */
    enum class Field { sync, transport, position, ppq, loop, lastNote, notes, audio, latency };

    HostInfoPanel()
    {
        // Same order as Field. Written already in upper case: String::toUpperCase() depends
        // on the C locale and leaves accented letters (o-acute) in lower case on some systems.
        constexpr std::array<const char*, numRows> labels {
            "SYNC", "TRANSPORTE", "POSICI\xc3\x93N", "PPQ", "LOOP / SALTOS",
            "\xc3\x9aLTIMA NOTA", "NOTAS", "AUDIO", "LATENCIA"
        };
        for (size_t i = 0; i < numRows; ++i)
            rows[i].label = juce::String (juce::CharPointer_UTF8 (labels[i]));

        setOpaque (true);   // paint() fills the whole bounds
    }

    /** Updates one row and repaints only that row, and only if it changed. */
    void setRow (Field field, const juce::String& value, bool highlight = false)
    {
        const auto index = static_cast<size_t> (field);
        auto& row = rows[index];
        if (row.value == value && row.highlight == highlight)
            return;
        row.value = value;
        row.highlight = highlight;
        repaint (rowBounds (index));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        const auto& fonts = laf.getFonts();
        g.fillAll (theme.panel);
        laf.fillRounded (g, getLocalBounds(), theme.surface);

        const int labelW = layout::grid * 13;
        for (size_t i = 0; i < numRows; ++i)
        {
            auto line = rowBounds (i);
            if (! g.clipRegionIntersects (line))
                continue;

            const auto& row = rows[i];
            g.setColour (theme.secondary);
            g.setFont (fonts.smallBold);
            g.drawText (row.label, line.removeFromLeft (labelW), juce::Justification::centredLeft, false);

            if (row.highlight)   // accent dot (e.g. transport playing)
            {
                g.setColour (theme.accent);
                g.fillEllipse (line.removeFromLeft (layout::grid * 2).withSizeKeepingCentre (8, 8).toFloat());
            }
            g.setColour (theme.text);
            g.setFont (fonts.mediumRegular);
            g.drawText (row.value, line, juce::Justification::centredLeft, true);
        }
    }

private:
    struct Row
    {
        juce::String label, value;
        bool highlight = false;
    };

    static constexpr size_t numRows = static_cast<size_t> (Field::latency) + 1;

    juce::Rectangle<int> rowBounds (size_t index) const
    {
        const int rowH = layout::grid * 4;
        return getLocalBounds().reduced (layout::grid * 2, layout::grid * 2)
            .withTrimmedTop (static_cast<int> (index) * rowH)
            .withHeight (rowH);
    }

    std::array<Row, numRows> rows;
};

} // namespace sunwave::ui

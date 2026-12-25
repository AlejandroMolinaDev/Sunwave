#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>

namespace sunwave::ui
{

/** Horizontal stereo peak meter (-60..+6 dBFS) fed from lock-free peaks at 30 fps. Repaints only
 *  the stretch that moved. */
class MeterBar final : public juce::Component, public juce::SettableTooltipClient
{
public:
    MeterBar (const juce::String& label, std::array<std::atomic<float>, 2>& peaksToRead) : caption (label), peaks (peaksToRead)
    {
        setOpaque (true);
    }

    void setNumChannels (int n)
    {
        if (n = juce::jlimit (1, 2, n); n != numChannels)
        {
            numChannels = n;
            repaint();
        }
    }

    /** Editor timer: reads and clears the peaks, applies the decay. */
    void tick()
    {
        for (size_t c = 0; c < 2; ++c)
        {
            const float peak = peaks[c].exchange (0.0f, std::memory_order_relaxed);
            shown[c] = juce::jmax (juce::Decibels::gainToDecibels (peak, minDb), shown[c] - 1.0f, minDb);
            const bool wasClipped = clip[c] > 0;
            clip[c] = peak >= 1.0f ? 45 : juce::jmax (0, clip[c] - 1);
            if (static_cast<int> (c) >= numChannels)
                continue;
            const auto bar = barOf (static_cast<int> (c));
            const int x = positionOf (bar, shown[c]);
            if (x != drawn[c])
                repaint (bar.withX (juce::jmin (x, drawn[c])).withWidth (std::abs (x - drawn[c])));
            drawn[c] = x;
            if (wasClipped != (clip[c] > 0))
                repaint (clipOf (static_cast<int> (c)));
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.fillAll (theme.panel);
        if (const auto label = getLocalBounds().removeFromLeft (labelWidth); g.clipRegionIntersects (label))
        {
            g.setColour (theme.secondary);
            g.setFont (laf.getFonts().smallBold);
            g.drawText (caption, label, juce::Justification::centredLeft, false);
        }
        for (int c = 0; c < numChannels; ++c)
        {
            const auto k = static_cast<size_t> (c);
            const auto bar = barOf (c);
            const int level = positionOf (bar, shown[k]), hot = positionOf (bar, -6.0f);
            g.setColour (theme.surface);
            g.fillRect (bar);
            g.setColour (theme.meter);
            g.fillRect (bar.withRight (juce::jmin (level, hot)));
            if (level > hot)
            {
                g.setColour (theme.accentEnd);
                g.fillRect (bar.withLeft (hot).withRight (level));
            }
            g.setColour (theme.panel);   // scale: -48, -36, -24, -12 and 0 dB
            for (int db = -48; db <= 0; db += 12)
                g.fillRect (positionOf (bar, static_cast<float> (db)), bar.getY(), 1, bar.getHeight());
            g.setColour (clip[k] > 0 ? theme.clip : theme.surface);
            g.fillRect (clipOf (c));
        }
    }

private:
    static constexpr float minDb = -60.0f, maxDb = 6.0f;
    static constexpr int labelWidth = layout::grid * 4, clipWidth = layout::grid / 2, gap = 2;

    juce::Rectangle<int> laneOf (int channel) const
    {
        const int height = (getHeight() - gap * (numChannels - 1)) / numChannels;
        return { labelWidth, channel * (height + gap), getWidth() - labelWidth, height };
    }
    juce::Rectangle<int> barOf (int channel) const { return laneOf (channel).withTrimmedRight (clipWidth + gap); }
    juce::Rectangle<int> clipOf (int channel) const { return laneOf (channel).removeFromRight (clipWidth); }
    static int positionOf (juce::Rectangle<int> bar, float db)
    {
        return bar.getX() + juce::roundToInt (static_cast<float> (bar.getWidth()) * (juce::jlimit (minDb, maxDb, db) - minDb) / (maxDb - minDb));
    }

    juce::String caption;
    std::array<std::atomic<float>, 2>& peaks;
    std::array<float, 2> shown { minDb, minDb };
    std::array<int, 2> drawn {}, clip {};   // position on screen; ticks left of the clip light
    int numChannels = 2;
};

} // namespace sunwave::ui

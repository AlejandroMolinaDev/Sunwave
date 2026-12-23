#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>

namespace sunwave::ui
{

/** Flat stereo peak meter (-60..+6 dBFS) fed from lock-free peak atomics at 30 fps. */
class LevelMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LevelMeter (const juce::String& label, std::array<std::atomic<float>, 2>& peaksToRead)
        : caption (label), peaks (peaksToRead)
    {
        setOpaque (true);   // paint() fills the whole bounds
    }

    void setNumChannels (int n) noexcept { numChannels = juce::jlimit (1, 2, n); }

    /** Called by the editor timer (30 fps): reads and clears the peaks, applies decay. */
    void tick()
    {
        bool changed = false;
        for (size_t c = 0; c < 2; ++c)
        {
            const float peak = peaks[c].exchange (0.0f, std::memory_order_relaxed);
            const float db = juce::Decibels::gainToDecibels (peak, minDb);
            const float decayed = display[c] - decayPerTick;
            const float next = juce::jmax (db, decayed, minDb);
            if (std::abs (next - display[c]) > 0.05f)
            {
                display[c] = next;
                changed = true;
            }
            if (peak >= 1.0f)
                clipHold[c] = clipHoldTicks;
            else if (clipHold[c] > 0 && --clipHold[c] == 0)
                changed = true;
        }
        if (changed)
            repaint (barArea());   // the caption never changes
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.fillAll (theme.background);

        const auto captionArea = getLocalBounds().removeFromTop (captionHeight);
        if (g.clipRegionIntersects (captionArea))
        {
            g.setColour (theme.secondary);
            g.setFont (laf.getFonts().smallBold);
            g.drawText (caption, captionArea, juce::Justification::centred, false);
        }

        const auto r = barArea();

        const int barW = (r.getWidth() - layout::grid / 2) / 2;
        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<int> (r.getX() + c * (barW + layout::grid / 2), r.getY(), barW, r.getHeight()).toFloat();
            g.setColour (theme.surface);
            g.fillRect (bar);
            const int src = c < numChannels ? c : 0;
            const float norm = juce::jmap (display[static_cast<size_t> (src)], minDb, maxDb, 0.0f, 1.0f);
            g.setColour (theme.text);
            g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * juce::jlimit (0.0f, 1.0f, norm)));
            if (clipHold[static_cast<size_t> (src)] > 0)
            {
                g.setColour (theme.clip);
                g.fillRect (bar.withHeight (4.0f));
            }
        }
    }

private:
    static constexpr int captionHeight = layout::grid * 3;

    juce::Rectangle<int> barArea() const
    {
        return getLocalBounds().withTrimmedTop (captionHeight).withTrimmedBottom (layout::grid * 3);
    }

    static constexpr float minDb = -60.0f, maxDb = 6.0f, decayPerTick = 1.2f;
    static constexpr int clipHoldTicks = 45;

    juce::String caption;
    std::array<std::atomic<float>, 2>& peaks;
    std::array<float, 2> display { minDb, minDb };
    std::array<int, 2> clipHold { 0, 0 };
    int numChannels = 2;
};

} // namespace sunwave::ui

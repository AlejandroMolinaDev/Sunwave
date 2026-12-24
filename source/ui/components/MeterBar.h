#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>

namespace sunwave::ui
{

/** Flat horizontal stereo peak meter (-60..+6 dBFS) fed from lock-free peaks at 30 fps. */
class MeterBar final : public juce::Component, public juce::SettableTooltipClient
{
public:
    MeterBar (const juce::String& label, std::array<std::atomic<float>, 2>& peaksToRead) : caption (label), peaks (peaksToRead)
    {
        setOpaque (true);
    }

    void setNumChannels (int n) noexcept { numChannels = juce::jlimit (1, 2, n); }

    /** Editor timer: reads and clears the peaks, applies the decay. */
    void tick()
    {
        bool changed = false;
        for (size_t c = 0; c < 2; ++c)
        {
            const float peak = peaks[c].exchange (0.0f, std::memory_order_relaxed);
            const float next = juce::jmax (juce::Decibels::gainToDecibels (peak, minDb), shown[c] - 1.0f, minDb);
            changed = changed || std::abs (next - shown[c]) > 0.05f;
            shown[c] = next;
            if (peak >= 1.0f)
            {
                changed = changed || clip[c] == 0;
                clip[c] = 45;
            }
            else if (clip[c] > 0 && --clip[c] == 0)
                changed = true;
        }
        if (changed)
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.fillAll (theme.background);
        auto r = getLocalBounds();
        g.setColour (theme.secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText (caption, r.removeFromLeft (layout::grid * 4), juce::Justification::centredLeft, false);
        const int gap = 2, barH = (r.getHeight() - gap * (numChannels - 1)) / numChannels;
        for (int c = 0; c < numChannels; ++c)
        {
            auto bar = r.removeFromTop (barH);
            r.removeFromTop (gap);
            const auto k = static_cast<size_t> (c);
            const auto clipBox = bar.removeFromRight (layout::grid / 2);
            g.setColour (theme.surface);
            g.fillRect (bar);
            g.setColour (clip[k] > 0 ? theme.clip : theme.surface);
            g.fillRect (clipBox);
            g.setColour (theme.accent);
            g.fillRect (bar.withWidth (juce::roundToInt (static_cast<float> (bar.getWidth()) * (shown[k] - minDb) / (maxDb - minDb))));
        }
    }

private:
    static constexpr float minDb = -60.0f, maxDb = 6.0f;
    juce::String caption;
    std::array<std::atomic<float>, 2>& peaks;
    std::array<float, 2> shown { minDb, minDb };
    std::array<int, 2> clip {};
    int numChannels = 2;
};

} // namespace sunwave::ui

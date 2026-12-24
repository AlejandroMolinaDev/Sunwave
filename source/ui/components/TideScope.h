#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sunwave::ui
{

/** TIDE visor: one cycle of the chosen shape and the point where it is right now. */
class TideScope final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TideScope (SunwaveAudioProcessor& p)
        : processor (p), shape (p.getState().getRawParameterValue (params::id::tideShape)),
          on (p.getState().getRawParameterValue (params::id::tideOn))
    {
        setOpaque (true);
    }

    /** Editor timer, only while visible. */
    void refresh()
    {
        const int s = juce::roundToInt (shape->load());
        const double cycles = processor.getTideCycles();
        const bool running = on->load() > 0.5f;
        const auto cycle = static_cast<juce::int64> (std::floor (cycles));
        if (s != shownShape || (s == static_cast<int> (tide::Shape::random) && cycle != shownCycle) || running != shownOn || std::abs (cycles - shownCycles) > 1.0e-4)
        {
            shownShape = s;
            shownCycle = cycle;
            shownCycles = cycles;
            shownOn = running;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getTheme();
        g.fillAll (theme.surface);
        const auto r = getLocalBounds().toFloat().reduced (static_cast<float> (layout::grid));
        const auto kind = static_cast<tide::Shape> (juce::jlimit (0, tide::numShapes - 1, shownShape));
        auto at = [&] (double phase)
        {
            const double v = tide::shapeValue (kind, static_cast<double> (shownCycle) + phase, 0.01);
            return juce::Point<float> (r.getX() + static_cast<float> (phase) * r.getWidth(), r.getCentreY() - static_cast<float> (v) * 0.5f * r.getHeight());
        };
        juce::Path line;
        line.startNewSubPath (at (0.0));
        for (int i = 1; i <= 240; ++i)
            line.lineTo (at (juce::jmin (0.9999, i / 240.0)));
        g.setColour (shownOn ? theme.accent : theme.secondary);
        g.strokePath (line, juce::PathStrokeType (2.0f));
        if (shownOn)
        {
            const auto p = at (shownCycles - std::floor (shownCycles));
            g.setColour (theme.text);
            g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (p));
        }
    }

private:
    SunwaveAudioProcessor& processor;
    std::atomic<float>* shape;
    std::atomic<float>* on;
    int shownShape = 0;
    juce::int64 shownCycle = 0;
    double shownCycles = 0.0;
    bool shownOn = false;
};

} // namespace sunwave::ui

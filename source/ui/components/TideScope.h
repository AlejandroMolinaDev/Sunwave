#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <utility>

namespace sunwave::ui
{

/**
 * TIDE visor: one cycle of the chosen shape and the point where it is right now. The outline is
 * built only when the shape changes; while it runs, only the surroundings of the point repaint.
 */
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
        const bool newLine = s != shownShape || (s == static_cast<int> (tide::Shape::random) && cycle != shownCycle);
        const bool moved = std::abs (cycles - shownCycles) > 1.0e-4;
        if (! newLine && ! moved && running == shownOn)
            return;
        const bool newColour = running != shownOn;
        shownShape = s;
        shownCycle = cycle;
        shownCycles = cycles;
        shownOn = running;
        if (newLine)
            buildLine();
        const auto before = std::exchange (dot, dotNow());
        if (newLine || newColour)
            repaint();
        else if (running)
        {
            repaint (before.getSmallestIntegerContainer());
            repaint (dot.getSmallestIntegerContainer());
        }
    }

    void resized() override
    {
        buildLine();
        dot = dotNow();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.fillAll (theme.panel);
        laf.fillRounded (g, getLocalBounds(), theme.screen);
        const auto r = plot();
        g.setColour (theme.screenLine);
        g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
        for (int i = 1; i < 4; ++i)
            g.fillRect (r.getX() + 0.25f * static_cast<float> (i) * r.getWidth(), r.getY(), 1.0f, r.getHeight());
        g.setColour (shownOn ? theme.trace : theme.screenText);
        g.fillPath (line);
        if (shownOn)
        {
            g.setColour (theme.accentEnd);
            g.fillEllipse (dot.reduced (1.0f));
        }
    }

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (static_cast<float> (layout::grid + 4), static_cast<float> (layout::grid)); }

    juce::Point<float> at (double phase) const
    {
        const auto r = plot();
        const auto kind = static_cast<tide::Shape> (juce::jlimit (0, tide::numShapes - 1, shownShape));
        const double v = tide::shapeValue (kind, static_cast<double> (shownCycle) + phase, 0.01);
        return { r.getX() + static_cast<float> (phase) * r.getWidth(), r.getCentreY() - static_cast<float> (v) * 0.5f * r.getHeight() };
    }
    juce::Rectangle<float> dotNow() const { return juce::Rectangle<float> (12.0f, 12.0f).withCentre (at (shownCycles - std::floor (shownCycles))); }

    void buildLine()
    {
        line.clear();
        if (getWidth() == 0)
            return;
        juce::Path centreLine;
        centreLine.startNewSubPath (at (0.0));
        for (int i = 1; i <= 240; ++i)
            centreLine.lineTo (at (juce::jmin (0.9999, i / 240.0)));
        juce::Path outline;
        juce::PathStrokeType (2.0f).createStrokedPath (outline, centreLine, {}, 2.0f);
        line = outline;   // a copy takes only the memory it needs
    }

    SunwaveAudioProcessor& processor;
    std::atomic<float>* shape;
    std::atomic<float>* on;
    int shownShape = 0;
    juce::int64 shownCycle = 0;
    double shownCycles = 0.0;
    bool shownOn = false;
    juce::Path line;              // already stroked
    juce::Rectangle<float> dot;
};

} // namespace sunwave::ui

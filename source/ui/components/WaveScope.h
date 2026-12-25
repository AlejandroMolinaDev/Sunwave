#pragma once

#include "PluginProcessor.h"
#include "modules/wave/WaveShapers.h"
#include "params/ParamIDs.h"
#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>

namespace sunwave::ui
{

/**
 * WAVE visor. Left: the static transfer curve. Right: one cycle of the real WAVE
 * input (drawn peak-normalised, shaped at its real level) and what the curve does to it. Curves are blended with
 * Round by Morph, like the DSP. Paths are rebuilt (in preallocated storage) only when a new frame
 * arrives or a displayed parameter changes, and a new frame repaints only the right-hand box.
 */
class WaveScope final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WaveScope (SunwaveAudioProcessor& p)
        : processor (p),
          curveParam (p.getState().getRawParameterValue (params::id::waveCurve)),
          driveParam (p.getState().getRawParameterValue (params::id::waveDrive)),
          symmetryParam (p.getState().getRawParameterValue (params::id::waveSymmetry)),
          morphParam (p.getState().getRawParameterValue (params::id::waveMorph))
    {
        setOpaque (true);
        for (auto* path : { &transferPath, &inputPath, &outputPath })
            path->preallocateSpace (3 * numPoints + 8);

        for (size_t i = 0; i < numPoints; ++i)   // shown until the first frame arrives
            cycle[i] = static_cast<float> (std::sin (2.0 * wave::pi * static_cast<double> (i) / (numPoints - 1)));
    }

    /** Message thread (30 fps). Returns true if the picture changed. */
    bool update()
    {
        bool changed = false;
        if (const auto* frame = processor.getWaveScope().pull())
            changed = ingest (*frame);

        const Settings now { juce::roundToInt (curveParam->load()), driveParam->load(),
                             symmetryParam->load(), morphParam->load() };
        if (! (now == settings))
        {
            settings = now;
            changed = true;
            rebuildCurve();
            repaint (curveBox);
        }
        if (changed)
        {
            rebuildCycle();
            repaint (waveBox);
        }
        return changed;
    }

    void resized() override
    {
        auto r = getLocalBounds();
        curveBox = r.removeFromLeft (layout::grid * 16);
        r.removeFromLeft (layout::grid);
        waveBox = r;
        rebuildCurve();
        rebuildCycle();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.fillAll (theme.panel);
        const juce::PathStrokeType stroke (1.75f);
        g.setFont (laf.getFonts().smallBold);

        if (g.clipRegionIntersects (curveBox))
        {
            laf.fillRounded (g, curveBox, theme.screen);
            const auto plot = plotArea (curveBox);
            g.setColour (theme.screenLine);
            g.fillRect (plot.getX(), plot.getCentreY(), plot.getWidth(), 1.0f);
            g.fillRect (plot.getCentreX(), plot.getY(), 1.0f, plot.getHeight());
            g.setColour (theme.screenText);
            g.drawText ("CURVE", titleArea (curveBox), juce::Justification::centredLeft, false);
            g.setColour (theme.trace);
            g.strokePath (transferPath, stroke);
        }
        if (g.clipRegionIntersects (waveBox))
        {
            laf.fillRounded (g, waveBox, theme.screen);
            const auto plot = plotArea (waveBox);
            g.setColour (theme.screenLine);
            g.fillRect (plot.getX(), plot.getCentreY(), plot.getWidth(), 1.0f);
            for (int i = 1; i < 4; ++i)
                g.fillRect (plot.getX() + 0.25f * static_cast<float> (i) * plot.getWidth(), plot.getY(), 1.0f, plot.getHeight());
            auto title = titleArea (waveBox);
            g.setColour (theme.screenText);
            g.drawText ("IN", title.removeFromLeft (layout::grid * 3), juce::Justification::centredLeft, false);
            g.strokePath (inputPath, juce::PathStrokeType (1.25f));
            g.setColour (theme.trace);
            g.drawText ("OUT", title.removeFromLeft (layout::grid * 4), juce::Justification::centredLeft, false);
            g.strokePath (outputPath, stroke);
        }
    }

private:
    static constexpr size_t numPoints = 256;

    struct Settings
    {
        int curve = -1;
        float drive = 0.0f, symmetry = 0.0f, morph = 0.0f;
        bool operator== (const Settings& o) const noexcept
        {
            return curve == o.curve && juce::exactlyEqual (drive, o.drive)
                   && juce::exactlyEqual (symmetry, o.symmetry) && juce::exactlyEqual (morph, o.morph);
        }
    };

    static juce::Rectangle<float> plotArea (juce::Rectangle<int> box)
    {
        return box.reduced (layout::grid + 4, layout::grid).withTrimmedTop (layout::grid * 2).toFloat();
    }
    static juce::Rectangle<int> titleArea (juce::Rectangle<int> box)
    {
        return box.reduced (layout::grid + 4, layout::grid / 2).removeFromTop (layout::grid * 2);
    }

    /** Extracts one period from the frame into `cycle`; silent frames are ignored. */
    bool ingest (const ScopeTap::Frame& frame)
    {
        const int length = juce::jmin (frame.length, ScopeTap::frameSize);
        const auto& s = frame.samples;
        float peak = 0.0f;
        for (int i = 0; i < length; ++i)
            peak = juce::jmax (peak, std::abs (s[static_cast<size_t> (i)]));
        if (length < 16 || ! (peak > 1.0e-4f))
            return false;

        int period = juce::jmin (512, length - 1);
        for (int i = 8; i < length; ++i)
            if (s[static_cast<size_t> (i - 1)] <= 0.0f && s[static_cast<size_t> (i)] > 0.0f)
            {
                period = i;
                break;
            }

        cyclePeak = peak;
        const float gain = 1.0f / peak;
        for (size_t k = 0; k < numPoints; ++k)
        {
            const float pos = static_cast<float> (k) * static_cast<float> (period) / static_cast<float> (numPoints - 1);
            const int i = juce::jmin (static_cast<int> (pos), length - 2);
            const float frac = pos - static_cast<float> (i);
            const float a = s[static_cast<size_t> (i)], b = s[static_cast<size_t> (i + 1)];
            cycle[k] = gain * (a + frac * (b - a));
        }
        return true;
    }

    float shape (double x) const noexcept
    {
        const auto curve = static_cast<wave::Curve> (juce::jlimit (0, wave::numCurves - 1, settings.curve));
        double y = wave::transfer (curve, x, settings.drive, settings.symmetry);
        const double m = 0.01 * settings.morph;
        if (m > 0.0 && curve != wave::Curve::round)
            y += m * (wave::transfer (wave::Curve::round, x, settings.drive, settings.symmetry) - y);
        return static_cast<float> (y);
    }

    /** Transfer curve, x in [-1.2, 1.2]; the vertical axis grows if the curve needs it. */
    void rebuildCurve()
    {
        transferPath.clear();
        if (curveBox.isEmpty() || settings.curve < 0)
            return;

        std::array<float, numPoints> ys;
        float range = 1.2f;
        for (size_t i = 0; i < numPoints; ++i)
        {
            ys[i] = shape (-1.2 + 2.4 * static_cast<double> (i) / (numPoints - 1));
            range = juce::jmax (range, std::abs (ys[i]));
        }
        addLine (transferPath, ys, plotArea (curveBox), range);
    }

    void rebuildCycle()
    {
        inputPath.clear();
        outputPath.clear();
        if (waveBox.isEmpty() || settings.curve < 0)
            return;

        // The cycle is drawn normalised to its peak, but shaped at its real level (the curves
        // depend on it: -20 dBFS at 6 dB drive barely saturates). Glass is level-independent in
        // the DSP (envelope-normalised), so it is shaped at the normalised level.
        const auto curve = static_cast<wave::Curve> (juce::jlimit (0, wave::numCurves - 1, settings.curve));
        const double level = curve == wave::Curve::glass ? 1.0 : static_cast<double> (cyclePeak);
        std::array<float, numPoints> ys;
        float outRange = 1.0f;
        for (size_t i = 0; i < numPoints; ++i)
        {
            ys[i] = static_cast<float> (shape (level * cycle[i]) / level);
            outRange = juce::jmax (outRange, std::abs (ys[i]));
        }
        // Input and output share one vertical scale, so their sizes compare honestly.
        addLine (inputPath, cycle, plotArea (waveBox), outRange);
        addLine (outputPath, ys, plotArea (waveBox), outRange);
    }

    static void addLine (juce::Path& path, const std::array<float, numPoints>& ys,
                         juce::Rectangle<float> area, float range)
    {
        const float dx = area.getWidth() / static_cast<float> (numPoints - 1);
        const float dy = 0.5f * area.getHeight() / range;
        for (size_t i = 0; i < numPoints; ++i)
        {
            const float x = area.getX() + dx * static_cast<float> (i);
            const float y = area.getCentreY() - dy * ys[i];
            if (i == 0)
                path.startNewSubPath (x, y);
            else
                path.lineTo (x, y);
        }
    }

    SunwaveAudioProcessor& processor;
    std::atomic<float>* const curveParam;
    std::atomic<float>* const driveParam;
    std::atomic<float>* const symmetryParam;
    std::atomic<float>* const morphParam;

    Settings settings;
    std::array<float, numPoints> cycle {};
    float cyclePeak = 0.5f;   // real peak of the captured cycle (the drawing is normalised)
    juce::Path transferPath, inputPath, outputPath;
    juce::Rectangle<int> curveBox, waveBox;
};

} // namespace sunwave::ui

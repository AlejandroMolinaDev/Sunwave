#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <deque>
#include <functional>
#include <optional>

namespace sunwave::ui
{

/**
 * Knob or vertical slider with the mouse behaviour of the SPEC (11.4): relative drag, Shift or Cmd
 * for fine adjustment (it can be pressed half-way), wheel, double-click for the default,
 * right-click menu.
 *
 * paint() only fills outlines: the fixed ones are built once per knob size and shared by all the
 * knobs, the one that follows the value is rebuilt when the value changes.
 */
class ParamSlider final : public juce::Slider
{
public:
    std::function<void()> onMenu;
    bool macro = false;   // vertical sliders: wider, filled with the accent gradient

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onMenu)
                onMenu();
            return;
        }
        last = e.getPosition();
        proportion = valueToProportionOfLength (getValue());
        gesture.emplace (*this);
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! gesture.has_value())
            return;
        const auto now = e.getPosition();
        const int moved = (last.y - now.y) + (isRotary() ? now.x - last.x : 0);
        last = now;
        const double travel = isRotary() ? 200.0 : juce::jmax (80, getHeight());
        const bool fine = e.mods.isShiftDown() || e.mods.isCommandDown();
        proportion = juce::jlimit (0.0, 1.0, proportion + moved / travel * (fine ? 0.1 : 1.0));
        setValue (proportionOfLengthToValue (proportion), juce::sendNotificationSync);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (gesture.has_value())
            repaint();
        gesture.reset();
    }
    void mouseEnter (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseEnter (e);
        repaint();
    }
    void mouseExit (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseExit (e);
        repaint();
    }

    bool isDragging() const noexcept { return gesture.has_value(); }

    void resized() override
    {
        juce::Slider::resized();
        if (isRotary())
            buildDial();
        else
            buildTrack();
        followValue();
    }
    void valueChanged() override { followValue(); }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const bool lit = isDragging() || isMouseOver();
        if (isRotary())
            paintKnob (g, laf.getTheme(), lit);
        else
            paintFader (g, laf, lit);
    }

private:
    /** The fixed outlines of a knob, around (0, 0). A window uses a handful of sizes. */
    struct Dial
    {
        float size;
        juce::Path arc, pointer;
    };
    struct Dials
    {
        std::deque<Dial> list;   // references stay valid when it grows; message thread only
    };

    // --- knob: arc, two-step face, pointer
    void buildDial()
    {
        const auto area = getLocalBounds().toFloat();
        const float size = juce::jmin (area.getWidth(), area.getHeight());
        thickness = juce::jlimit (2.5f, 4.0f, size * 0.05f);
        radius = 0.5f * (size - thickness) - 0.5f;
        centre = area.getCentre();
        face = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre).reduced (thickness + size * 0.045f);
        const auto angles = getRotaryParameters();
        startAngle = angles.startAngleRadians;
        endAngle = angles.endAngleRadians;
        dial = nullptr;
        for (const auto& d : dials->list)
            if (juce::exactlyEqual (d.size, size))
                dial = &d;
        if (dial == nullptr)
        {
            auto& d = dials->list.emplace_back (Dial { size, {}, {} });
            addArc (d.arc, {}, startAngle, endAngle);
            const float r = 0.5f * face.getWidth(), w = juce::jmax (2.0f, 0.09f * r);
            d.pointer.addRoundedRectangle (-0.5f * w, -0.86f * r, w, 0.42f * r, 0.5f * w);
            dial = &d;
        }
        bipolar = getMinimum() < 0.0 && getMaximum() > 0.0;
        if (bipolar)
            zero = juce::Rectangle<float> (thickness, thickness).withCentre (centre.getPointOnCircumference (radius, startAngle + static_cast<float> (valueToProportionOfLength (0.0)) * (endAngle - startAngle)));
    }

    /** The outline of a thick arc with round ends, made of a few curves: small and sharp at any zoom. */
    void addArc (juce::Path& target, juce::Point<float> middle, float from, float to) const
    {
        const auto curve = [&target] (juce::Point<float> c, float r, float a, float b)
        {
            const int pieces = juce::jmax (1, static_cast<int> (std::ceil (std::abs (b - a) / 0.9f)));
            const float step = (b - a) / static_cast<float> (pieces), k = 4.0f / 3.0f * std::tan (0.25f * step) * r;
            for (int i = 0; i < pieces; ++i)
            {
                const float p = a + static_cast<float> (i) * step, q = p + step;
                const juce::Point<float> start (c.x + r * std::sin (p), c.y - r * std::cos (p)), end (c.x + r * std::sin (q), c.y - r * std::cos (q));
                target.cubicTo (start.x + k * std::cos (p), start.y + k * std::sin (p), end.x - k * std::cos (q), end.y - k * std::sin (q), end.x, end.y);
            }
        };
        constexpr float pi = juce::MathConstants<float>::pi;
        const float half = 0.5f * thickness;
        target.startNewSubPath (middle.getPointOnCircumference (radius + half, from));
        curve (middle, radius + half, from, to);
        curve (middle.getPointOnCircumference (radius, to), half, to, to + pi);
        curve (middle, radius - half, to, from);
        curve (middle.getPointOnCircumference (radius, from), half, from + pi, from + 2.0f * pi);
        target.closeSubPath();
    }

    void paintKnob (juce::Graphics& g, const Theme& theme, bool lit) const
    {
        if (dial == nullptr)
            return;
        const auto place = juce::AffineTransform::translation (centre);
        g.setColour (lit ? theme.hover : theme.surface);
        g.fillPath (dial->arc, place);
        g.setColour (theme.accent);
        g.fillPath (moving);
        if (bipolar)   // where zero is
        {
            g.setColour (theme.secondary);
            g.fillEllipse (zero);
        }

        g.setColour (lit ? theme.knobTop : theme.knob);
        g.fillEllipse (face);
        if (! lit)
        {
            g.setColour (theme.knobTop);
            g.fillEllipse (face.reduced (0.14f * face.getWidth()));
        }
        g.setColour (theme.knobMark);
        g.fillPath (dial->pointer, juce::AffineTransform::rotation (angle).followedBy (place));
    }

    // --- vertical slider: scale, track, fill and cap
    void buildTrack()
    {
        track = getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), macro ? 36 : 28), getHeight());
        slot = track.reduced (3);
    }

    void paintFader (juce::Graphics& g, const SunwaveLookAndFeel& laf, bool lit)
    {
        const auto& theme = laf.getTheme();
        g.setColour (theme.line);
        for (int i = 0; i <= 4; ++i)   // scale: every 25 % of the travel
            g.fillRect (track.getX() - 9, slot.getY() + slot.getHeight() * i / 4, 5, 1);
        if (isDoubleClickReturnEnabled())   // and the default value, darker
        {
            g.setColour (theme.secondary);
            g.fillRect (track.getX() - 9, positionOf (getDoubleClickReturnValue()) - 1, 5, 2);
        }
        laf.fillRounded (g, track, lit ? theme.hover : theme.surface);
        if (! moving.isEmpty())
        {
            if (macro)
                g.setGradientFill (juce::ColourGradient::vertical (theme.accentEnd, static_cast<float> (slot.getY()), theme.accent, static_cast<float> (slot.getBottom())));
            else
                g.setColour (theme.accent);
            g.fillPath (moving);
        }
        laf.fillRounded (g, cap, theme.text, 3.0f);
    }

    int positionOf (double v) { return slot.getBottom() - juce::roundToInt (valueToProportionOfLength (v) * slot.getHeight()); }

    /** Places what moves with the value. The path keeps its memory. */
    void followValue()
    {
        moving.clear();
        if (getWidth() == 0)
            return;
        if (isRotary())
        {
            const float span = endAngle - startAngle;
            angle = startAngle + static_cast<float> (valueToProportionOfLength (getValue())) * span;
            // Bipolar controls fill the arc from zero, the others from the start.
            const float origin = startAngle + (bipolar ? static_cast<float> (valueToProportionOfLength (0.0)) * span : 0.0f);
            if (std::abs (angle - origin) > 0.01f)
                addArc (moving, centre, juce::jmin (origin, angle), juce::jmax (origin, angle));
            return;
        }
        const int y = positionOf (getValue());
        if (const auto fill = slot.withTop (y); fill.getHeight() > 1)
            moving.addRoundedRectangle (fill.toFloat(), juce::jmin (shape::control - 3.0f, 0.5f * static_cast<float> (fill.getHeight())));
        cap = track.expanded (2, 0).withY (juce::jlimit (track.getY(), track.getBottom() - 6, y - 3)).withHeight (6);
    }

    juce::Point<int> last;
    double proportion = 0.0;   // unrounded, so slow drags are not lost to the parameter's step
    std::optional<ScopedDragNotification> gesture;

    juce::SharedResourcePointer<Dials> dials;
    const Dial* dial = nullptr;
    juce::Path moving;   // follows the value
    juce::Point<float> centre;
    juce::Rectangle<float> face, zero;
    bool bipolar = false;
    float radius = 0.0f, thickness = 3.0f, startAngle = 0.0f, endAngle = 0.0f, angle = 0.0f;
    juce::Rectangle<int> track, slot, cap;
};

} // namespace sunwave::ui

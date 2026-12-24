#pragma once

#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ControlMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <optional>

namespace sunwave::ui
{

/**
 * Slider with the mouse behaviour of the SPEC (11.4): relative drag, Shift or Cmd for fine
 * adjustment (it can be pressed half-way), wheel, double-click for the default, right-click menu.
 */
class ParamSlider final : public juce::Slider
{
public:
    std::function<void()> onMenu;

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
    void mouseUp (const juce::MouseEvent&) override { gesture.reset(); }

private:
    juce::Point<int> last;
    double proportion = 0.0;   // unrounded, so slow drags are not lost to the parameter's step
    std::optional<ScopedDragNotification> gesture;
};

/**
 * One parameter: label on top (small capitals, with a mark when locked), the control, and the
 * value with units below, which turns into a text field for "Escribir valor".
 */
class ValueControl : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    ValueControl (juce::AudioProcessorValueTreeState& treeState, const juce::String& parameterId, const juce::String& label,
                  const juce::String& tooltipEs, juce::Slider::SliderStyle style)
        : state (treeState), paramId (parameterId), caption (label.toUpperCase())
    {
        auto* param = state.getParameter (paramId);
        jassert (param != nullptr);
        setTooltip (tooltipEs);   // also covers the label and the value
        slider.setSliderStyle (style);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setTooltip (tooltipEs);
        slider.setTitle (label);
        slider.onMenu = [this] { showMenu(); };
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        slider.onValueChange = [this] { repaint (valueArea); };
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        auto& processor = processorOf (state);
        const bool learning = processor.isLearning (paramId);

        g.setFont (laf.getFonts().smallBold);
        g.setColour (learning ? theme.accent : theme.secondary);
        g.drawText (learning ? juce::String ("MIDI...") : caption, labelArea, juce::Justification::centred, false);
        if (processor.getLocks().contains (paramId))   // a small padlock beside the label
        {
            const float w = juce::GlyphArrangement::getStringWidth (laf.getFonts().smallBold, caption);
            const auto body = juce::Rectangle<float> (7.0f, 5.0f).withCentre ({ static_cast<float> (labelArea.getCentreX()) - 0.5f * w - 8.0f, static_cast<float> (labelArea.getCentreY()) + 1.5f });
            g.setColour (theme.accent);
            g.fillRect (body);
            g.drawEllipse (body.withSizeKeepingCentre (4.0f, 6.0f).translated (0.0f, -3.0f), 1.0f);
        }
        g.setColour (theme.text);
        g.setFont (laf.getFonts().mediumBold);
        if (editor == nullptr)
            g.drawText (slider.getTextFromValue (slider.getValue()), valueArea, juce::Justification::centred, false);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showMenu();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (valueArea.contains (e.getPosition()))
            typeValue();
    }

    /** Opens a text field over the value; Return accepts anything the parameter can read. */
    void typeValue()
    {
        editor = std::make_unique<juce::TextEditor>();
        editor->setFont (static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getFonts().mediumBold);
        editor->setJustification (juce::Justification::centred);
        editor->setText (slider.getTextFromValue (slider.getValue()), false);
        editor->setBounds (valueArea);
        addAndMakeVisible (*editor);
        editor->selectAll();
        editor->grabKeyboardFocus();
        editor->onReturnKey = [this] { finishTyping (true); };
        editor->onEscapeKey = [this] { finishTyping (false); };
        editor->onFocusLost = [this] { finishTyping (true); };
        repaint (valueArea);
    }

protected:
    juce::AudioProcessorValueTreeState& state;
    const juce::String paramId;
    ParamSlider slider;
    juce::Rectangle<int> labelArea, valueArea;

private:
    void showMenu()
    {
        showControlMenu (state, paramId, *this, [this] { typeValue(); }, [this] { repaint(); startTimerHz (10); });
    }

    void finishTyping (bool accept)
    {
        if (editor == nullptr)
            return;
        const auto text = editor->getText().trim();
        juce::MessageManager::callAsync ([old = std::shared_ptr<juce::TextEditor> (editor.release())] {});   // not inside its own callback
        if (auto* p = state.getParameter (paramId); accept && text.containsAnyOf ("0123456789"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValueForText (text)));
            p->endChangeGesture();
        }
        for (auto* c : getChildren())
            if (c != &slider)
                c->setVisible (false);
        repaint();
    }

    /** Only while waiting for a MIDI controller. */
    void timerCallback() override
    {
        if (! processorOf (state).isLearning (paramId))
            stopTimer();
        repaint (labelArea);
    }

    juce::String caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    std::unique_ptr<juce::TextEditor> editor;
};

} // namespace sunwave::ui

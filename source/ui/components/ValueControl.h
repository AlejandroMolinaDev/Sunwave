#pragma once

#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ControlMenu.h"
#include "ui/components/ParamSlider.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace sunwave::ui
{

/**
 * One parameter: label on top (small capitals, with a mark when locked), the control, and the
 * value with units below, which turns into a text field for "Escribir valor".
 */
class ValueControl : public juce::Component, public juce::SettableTooltipClient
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
        slider.onValueChange = [this] { showValue(); };
        slider.onDragStart = slider.onDragEnd = [this] { repaint (valueArea); };
        showValue();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        auto& processor = processorOf (state);
        const bool learning = processor.isLearning (paramId);

        if (g.clipRegionIntersects (labelArea))
        {
            g.setFont (laf.getFonts().smallBold);
            g.setColour (learning ? theme.accentInk : theme.secondary);
            g.drawText (learning ? juce::String ("MIDI...") : caption, labelArea, juce::Justification::centred, false);
            if (! learning && processor.getLocks().contains (paramId))   // a small padlock beside the label
            {
                const float w = juce::GlyphArrangement::getStringWidth (laf.getFonts().smallBold, caption);
                drawControlMark (g, state, paramId, { static_cast<float> (labelArea.getCentreX()) - 0.5f * w - 12.0f, static_cast<float> (labelArea.getCentreY()) - 6.0f }, laf, theme.accentInk);
            }
        }
        if (editor == nullptr && g.clipRegionIntersects (valueArea))
        {
            g.setColour (slider.isDragging() ? theme.accentInk : theme.text);
            g.setFont (laf.getFonts().mediumBold);
            g.drawText (valueText, valueArea, juce::Justification::centred, false);
        }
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
        editor->setBounds (valueArea);
        addAndMakeVisible (*editor);   // before the text, which takes the colours of its window
        editor->setText (slider.getTextFromValue (slider.getValue()), false);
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
    /** Writes the number again only when it reads differently. */
    void showValue()
    {
        const auto text = slider.getTextFromValue (slider.getValue());
        if (text == valueText)
            return;
        valueText = text;
        repaint (valueArea);
    }

    void showMenu()
    {
        showControlMenu (state, paramId, *this, [this] { typeValue(); }, [this] { repaint(); });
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

    juce::String caption, valueText;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    std::unique_ptr<juce::TextEditor> editor;
};

} // namespace sunwave::ui

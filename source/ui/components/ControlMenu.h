#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/Text.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sunwave::ui
{

/** The processor behind a parameter tree (every control gets the tree). */
inline SunwaveAudioProcessor& processorOf (juce::AudioProcessorValueTreeState& state)
{
    return static_cast<SunwaveAudioProcessor&> (state.processor);
}

/** Marks a control: a padlock when locked, "MIDI" while it waits for a controller. `spot` is the
 *  top left corner of the mark. */
inline void drawControlMark (juce::Graphics& g, juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                             juce::Point<float> spot, const SunwaveLookAndFeel& laf, juce::Colour colour)
{
    auto& processor = processorOf (state);
    g.setColour (colour);
    if (processor.isLearning (paramId))
    {
        g.setFont (laf.getFonts().smallBold);
        g.drawText ("MIDI", juce::Rectangle<float> (30.0f, 12.0f).withPosition (spot), juce::Justification::centredLeft, false);
    }
    else if (processor.getLocks().contains (paramId))
    {
        const auto body = juce::Rectangle<float> (7.0f, 5.0f).withPosition (spot.translated (0.0f, 5.0f));
        g.fillRect (body);
        g.drawEllipse (body.withSizeKeepingCentre (4.0f, 6.0f).translated (0.0f, -3.0f), 1.0f);
    }
}

/** Right-click menu of every control: type a value, default, lock, MIDI Learn. */
inline void showControlMenu (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, juce::Component& target,
                             std::function<void()> typeValue, std::function<void()> changed)
{
    auto& processor = processorOf (state);
    const bool locked = processor.getLocks().contains (paramId);
    const int controller = processor.controllerFor (paramId);

    juce::PopupMenu menu;
    menu.setLookAndFeel (&target.getLookAndFeel());
    if (typeValue)
        menu.addItem (1, utf8 ("Escribir valor\xe2\x80\xa6"));
    menu.addItem (2, utf8 ("Valor por defecto"));
    menu.addItem (3, utf8 ("Bloquear (escenas y presets no lo cambian)"), true, locked);
    menu.addSeparator();
    if (processor.isLearning (paramId))
        menu.addItem (4, utf8 ("Cancelar: esperando un control MIDI"));
    else
        menu.addItem (5, utf8 ("Asignar a MIDI (Learn)"));
    if (controller >= 0)
        menu.addItem (6, utf8 ("Quitar MIDI: CC ") + juce::String (controller));

    const juce::Component::SafePointer<juce::Component> safe (&target);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withMousePosition(),
                        [&state, &processor, paramId, safe, locked, typeValue = std::move (typeValue), changed = std::move (changed)] (int choice)
    {
        if (safe == nullptr)
            return;
        if (choice == 1)
            typeValue();
        else if (choice == 2)
        {
            if (auto* p = state.getParameter (paramId))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getDefaultValue());
                p->endChangeGesture();
            }
        }
        else if (choice == 3)
            processor.getLocks().set (paramId, ! locked);
        else if (choice == 4)
            processor.cancelMidiLearn();
        else if (choice == 5)
            processor.startMidiLearn (paramId);
        else if (choice == 6)
            processor.clearMidiLearn (paramId);
        if (changed)
            changed();
    });
}

} // namespace sunwave::ui

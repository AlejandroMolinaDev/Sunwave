#pragma once

#include "ui/components/ControlMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/** A toggle button bound to a bool parameter (drawn by SunwaveLookAndFeel). */
class FlatToggle final : public juce::ToggleButton
{
public:
    FlatToggle (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tooltipEs)
        : juce::ToggleButton (title), state (s), paramId (id), attachment (s, id, *this)
    {
        setTooltip (tooltipEs);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showControlMenu (state, paramId, *this, {}, {});
        else
            juce::ToggleButton::mouseDown (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::ToggleButton::mouseUp (e);
    }

private:
    juce::AudioProcessorValueTreeState& state;
    const juce::String paramId;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

} // namespace sunwave::ui

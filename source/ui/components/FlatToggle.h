#pragma once

#include "ui/components/ControlMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/** A toggle button bound to a bool parameter: the power switch of a module, or an option. */
class FlatToggle final : public juce::ToggleButton
{
public:
    FlatToggle (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tooltipEs, ButtonRole buttonRole = ButtonRole::option)
        : juce::ToggleButton (title), state (s), paramId (id), role (buttonRole), attachment (s, id, *this)
    {
        setTooltip (tooltipEs);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showControlMenu (state, paramId, *this, {}, [this] { repaint(); });
        else
            juce::ToggleButton::mouseDown (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::ToggleButton::mouseUp (e);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        laf.drawSwitch (g, *this, role, highlighted, down);
        drawControlMark (g, state, paramId, { 5.0f, 2.0f }, laf, getToggleState() && role == ButtonRole::power ? laf.getTheme().onAccent : laf.getTheme().accentInk);
    }

private:
    juce::AudioProcessorValueTreeState& state;
    const juce::String paramId;
    const ButtonRole role;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

} // namespace sunwave::ui

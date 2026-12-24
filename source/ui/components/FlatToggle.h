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
        juce::ToggleButton::paintButton (g, highlighted, down);
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        drawControlMark (g, state, paramId, { 4.0f, 3.0f }, laf, getToggleState() ? laf.getTheme().background : laf.getTheme().accent);
    }

private:
    juce::AudioProcessorValueTreeState& state;
    const juce::String paramId;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

} // namespace sunwave::ui

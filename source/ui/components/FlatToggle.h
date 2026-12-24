#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace sunwave::ui
{

/** A toggle button bound to a bool parameter (drawn by SunwaveLookAndFeel). */
class FlatToggle final : public juce::ToggleButton
{
public:
    FlatToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                const juce::String& title, const juce::String& tooltipEs)
        : juce::ToggleButton (title), attachment (state, paramId, *this)
    {
        setTooltip (tooltipEs);
    }

private:
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

} // namespace sunwave::ui

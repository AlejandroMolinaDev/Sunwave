#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace sunwave::ui
{

/** Flat drop-down for a choice parameter, with its label on top like the knobs. */
class ChoiceBox final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceBox (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
               const juce::String& label, const juce::String& tooltipEs)
        : caption (label.toUpperCase())
    {
        if (auto* param = state.getParameter (paramId))
            box.addItemList (param->getAllValueStrings(), 1);
        setTooltip (tooltipEs);
        box.setTooltip (tooltipEs);
        addAndMakeVisible (box);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, box);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        g.setColour (laf.getTheme().secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText (caption, getLocalBounds().removeFromTop (layout::grid * 2), juce::Justification::centred, false);
    }

    void resized() override
    {
        box.setBounds (getLocalBounds().withTrimmedTop (layout::grid * 2).removeFromTop (layout::grid * 4).reduced (layout::grid / 2, 0));
    }

private:
    juce::String caption;
    juce::ComboBox box;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

} // namespace sunwave::ui

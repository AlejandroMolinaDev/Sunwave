#pragma once

#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ControlMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace sunwave::ui
{

/** Flat drop-down for a choice parameter, with its label on top like the knobs. */
class ChoiceBox final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label, const juce::String& tooltipEs)
        : box (s, id), caption (label.toUpperCase())
    {
        if (auto* param = s.getParameter (id))
            box.addItemList (param->getAllValueStrings(), 1);
        setTooltip (tooltipEs);
        box.setTooltip (tooltipEs);
        box.setTitle (label);
        addAndMakeVisible (box);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, id, box);
    }

    juce::ComboBox& getBox() noexcept { return box; }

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
    struct Box final : juce::ComboBox
    {
        Box (juce::AudioProcessorValueTreeState& s, const juce::String& id) : state (s), paramId (id) {}
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                showControlMenu (state, paramId, *this, {}, {});
            else
                juce::ComboBox::mouseDown (e);
        }
        juce::AudioProcessorValueTreeState& state;
        const juce::String paramId;
    };

    Box box;
    juce::String caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

} // namespace sunwave::ui

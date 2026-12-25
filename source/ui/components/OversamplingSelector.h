#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/Text.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sunwave::ui
{

/** 2x / 4x switch for the WAVE oversampling (project state, not a host parameter). */
class OversamplingSelector final : public juce::Component
{
public:
    explicit OversamplingSelector (SunwaveAudioProcessor& p) : processor (p)
    {
        setUp (twice, 2, utf8 ("OVERSAMPLING 2x: menos CPU. \xc3\x9asalo al componer con muchas pistas o en equipos modestos; para exportar el dembow o el drop final conviene 4x."));
        setUp (fourTimes, 4, utf8 ("OVERSAMPLING 4x: menos aliasing en los agudos. \xc3\x9asalo al exportar, o con mucho DRIVE en plucks y leads brillantes. Usa m\xc3\xa1s CPU que 2x."));
        refresh();
    }

    /** Reflects the processor value (it can change when a project is loaded). */
    void refresh()
    {
        const bool two = processor.getOversampling() == 2;
        twice.setToggleState (two, juce::dontSendNotification);
        fourTimes.setToggleState (! two, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        laf.fillRounded (g, getLocalBounds(), laf.getTheme().surface);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        twice.setBounds (r.removeFromLeft (r.getWidth() / 2));
        fourTimes.setBounds (r);
    }

private:
    struct Segment final : public juce::ToggleButton
    {
        using juce::ToggleButton::ToggleButton;
        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).drawSwitch (g, *this, ButtonRole::segment, highlighted, down);
        }
    };

    void setUp (Segment& button, int factor, const juce::String& tooltipEs)
    {
        button.setTooltip (tooltipEs);
        button.setRadioGroupId (1);
        button.setClickingTogglesState (true);
        button.onClick = [this, &button, factor]
        {
            // The radio group also "clicks" the button it switches off.
            if (! button.getToggleState() || processor.getOversampling() == factor)
                return;
            processor.setOversampling (factor);
            processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
        };
        addAndMakeVisible (button);
    }

    SunwaveAudioProcessor& processor;
    Segment twice { "2x" }, fourTimes { "4x" };
};

} // namespace sunwave::ui

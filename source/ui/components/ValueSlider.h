#pragma once

#include "ui/components/ValueControl.h"

namespace sunwave::ui
{

/** Main control: filled vertical slider. */
class ValueSlider final : public ValueControl
{
public:
    ValueSlider (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label, const juce::String& tooltipEs)
        : ValueControl (s, id, label, tooltipEs, juce::Slider::LinearBarVertical)
    {
    }

    void resized() override
    {
        auto r = getLocalBounds();
        labelArea = r.removeFromTop (layout::grid * 3);
        valueArea = r.removeFromBottom (layout::grid * 3);
        slider.setBounds (r.reduced (layout::grid, 0));
    }
};

} // namespace sunwave::ui

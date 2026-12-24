#pragma once

#include "ui/components/ValueControl.h"

namespace sunwave::ui
{

/** Detail control: flat disc, notch and thin arc. */
class ValueKnob final : public ValueControl
{
public:
    ValueKnob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label, const juce::String& tooltipEs)
        : ValueControl (s, id, label, tooltipEs, juce::Slider::RotaryHorizontalVerticalDrag)
    {
    }

    void resized() override
    {
        auto r = getLocalBounds();
        labelArea = r.removeFromTop (layout::grid * 2);
        valueArea = r.removeFromBottom (layout::grid * 2 + 4);
        slider.setBounds (r.withSizeKeepingCentre (r.getHeight(), r.getHeight()));
    }
};

} // namespace sunwave::ui

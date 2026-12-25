#pragma once

#include "ui/components/ValueControl.h"

namespace sunwave::ui
{

/** Main control: vertical slider. The two macros are wider and carry the gradient. */
class ValueSlider final : public ValueControl
{
public:
    ValueSlider (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label, const juce::String& tooltipEs, bool isMacro = false)
        : ValueControl (s, id, label, tooltipEs, juce::Slider::LinearBarVertical)
    {
        slider.macro = isMacro;
    }

    void resized() override
    {
        auto r = getLocalBounds();
        labelArea = r.removeFromTop (layout::grid * 2 + 4).withHeight (layout::grid * 2);
        valueArea = r.removeFromBottom (layout::grid * 3);
        slider.setBounds (r.reduced (4, 0));   // room for the scale; what surrounds it never repaints
    }
};

} // namespace sunwave::ui

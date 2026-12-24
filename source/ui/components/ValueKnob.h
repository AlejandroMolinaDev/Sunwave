#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace sunwave::ui
{

/**
 * Detail control, the rotary twin of ValueSlider: label on top (small caps), flat
 * knob, value with units below. Double-click resets to default.
 */
class ValueKnob final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ValueKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
               const juce::String& label, const juce::String& tooltipEs)
        : caption (label.toUpperCase())
    {
        auto* param = state.getParameter (paramId);
        jassert (param != nullptr);

        setTooltip (tooltipEs);   // also covers the label and the value
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setTooltip (tooltipEs);
        slider.setMouseDragSensitivity (240);
        addAndMakeVisible (slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        slider.onValueChange = [this] { repaint (valueArea); };
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        g.setColour (theme.secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText (caption, labelArea, juce::Justification::centred, false);

        g.setColour (theme.text);
        g.setFont (laf.getFonts().mediumBold);
        g.drawText (slider.getTextFromValue (slider.getValue()), valueArea, juce::Justification::centred, false);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        labelArea = r.removeFromTop (layout::grid * 2);
        valueArea = r.removeFromBottom (layout::grid * 2);
        slider.setBounds (r.withSizeKeepingCentre (r.getHeight(), r.getHeight()));
    }

private:
    juce::String caption;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    juce::Rectangle<int> labelArea, valueArea;
};

} // namespace sunwave::ui

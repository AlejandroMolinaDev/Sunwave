#pragma once

#include "ui/SunwaveLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/**
 * Main control: label on top (small caps), filled vertical slider, value with
 * units below ("+6.0 dB", "65 %"). Double-click resets to default.
 */
class ValueSlider final : public juce::Component
{
public:
    ValueSlider (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                 const juce::String& label, const juce::String& tooltipEs)
        : caption (label.toUpperCase())
    {
        auto* param = state.getParameter (paramId);
        jassert (param != nullptr);

        slider.setSliderStyle (juce::Slider::LinearBarVertical);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setTooltip (tooltipEs);
        slider.setMouseDragSensitivity (240);
        addAndMakeVisible (slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        slider.onValueChange = [this] { repaint (valueArea); };
        setTooltip (tooltipEs);
    }

    void setTooltip (const juce::String& t) { tooltip = t; slider.setTooltip (t); }
    const juce::String& getTooltipText() const noexcept { return tooltip; }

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
        labelArea = r.removeFromTop (layout::grid * 3);
        valueArea = r.removeFromBottom (layout::grid * 3);
        slider.setBounds (r.reduced (layout::grid, layout::grid / 2));
    }

private:
    juce::String caption, tooltip;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    juce::Rectangle<int> labelArea, valueArea;
};

} // namespace sunwave::ui

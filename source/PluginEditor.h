#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/HostInfoPanel.h"
#include "ui/components/LevelMeter.h"
#include "ui/components/ValueSlider.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave
{

/**
 * Phase 1 editor: INPUT / MIX / OUTPUT, meters, host sync (BPM, PPQ, bar),
 * last MIDI note and audio info. Everything is laid out at the base size
 * (864 x 480) inside `content`, which is scaled with an affine transform so
 * the whole UI stays vector-sharp from 75 % to 200 %.
 */
class SunwaveEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SunwaveEditor (SunwaveAudioProcessor&);
    ~SunwaveEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Content final : public juce::Component
    {
    public:
        explicit Content (SunwaveEditor& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        SunwaveEditor& owner;
    };

    void timerCallback() override;
    void updateHostInfo();
    void updateFooter();
    juce::String describeLayout() const;

    SunwaveAudioProcessor& processor;
    ui::SunwaveLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 600 };

    Content content { *this };
    ui::ValueSlider inputSlider, mixSlider, outputSlider;
    ui::LevelMeter inputMeter, outputMeter;
    ui::HostInfoPanel hostInfo;

    juce::String footerText, idleFooterText;
    juce::Rectangle<int> footerArea, headerArea;
    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SunwaveEditor)
};

} // namespace sunwave

#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/BreezePanel.h"
#include "ui/components/HostInfoPanel.h"
#include "ui/components/LevelMeter.h"
#include "ui/components/TabButton.h"
#include "ui/components/TidePanel.h"
#include "ui/components/ToneWidthPanel.h"
#include "ui/components/ValueSlider.h"
#include "ui/components/WavePanel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <optional>
#include <tuple>

namespace sunwave
{

/**
 * Provisional editor (final design in phase 7): INPUT / MIX / OUTPUT and meters on the left; tabs
 * on the right (HOST readouts, WAVE, BREEZE, TIDE, TONE + WIDTH + limiter). Everything is laid out at the base size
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

    enum Tab { hostTab = 0, waveTab, breezeTab, tideTab, toneWidthTab, numTabs };

    /** Shows one right-column page (also used by the tests). */
    void showTab (int index);

    /** The WAVE visor (tests drive it without a message loop). */
    ui::WaveScope& getWaveScopeView() noexcept { return wavePanel.getScope(); }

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

    /** Raw values behind each host-info row: a row is re-formatted only when they change. */
    struct HostInfoCache
    {
        std::optional<std::tuple<double, int, int>> sync;            // bpm, numerator, denominator
        std::optional<std::tuple<bool, bool>> transport;             // playing, host PPQ valid
        std::optional<std::tuple<long long, double>> position;       // bar, beat in bar
        std::optional<double> ppq;
        std::optional<std::tuple<bool, std::uint32_t>> loop;         // looping, jump count
        std::optional<std::tuple<int, int, int, bool>> lastNote;     // note, velocity, channel, held
        std::optional<std::tuple<int, std::uint32_t>> notes;         // held, total
        std::optional<std::tuple<double, int, int, int>> audio;      // sample rate, block, ins, outs
        std::optional<int> latency;
    };

    void timerCallback() override;
    void updateHostInfo();
    void updateFooter();
    void updatePowerDots();
    void refreshVisibleTab();
    juce::String describeLayout() const;

    SunwaveAudioProcessor& processor;
    ui::SunwaveLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 600 };

    Content content { *this };
    ui::ValueSlider inputSlider, mixSlider, outputSlider;
    ui::LevelMeter inputMeter, outputMeter;
    ui::HostInfoPanel hostInfo;
    HostInfoCache hostInfoCache;

    ui::TabButton hostButton, waveButton, breezeButton, tideButton, toneWidthButton;
    ui::WavePanel wavePanel;
    ui::BreezePanel breezePanel;
    ui::TidePanel tidePanel;
    ui::ToneWidthPanel toneWidthPanel;
    std::atomic<float>* waveOnParam = nullptr;
    std::atomic<float>* breezeOnParam = nullptr;
    std::atomic<float>* tideOnParam = nullptr;
    std::atomic<float>* toneOnParam = nullptr;
    std::atomic<float>* widthOnParam = nullptr;
    int currentTab = waveTab;

    juce::String footerText, idleFooterText;
    juce::Rectangle<int> footerArea, headerArea;
    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SunwaveEditor)
};

} // namespace sunwave

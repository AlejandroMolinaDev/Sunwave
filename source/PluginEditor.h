#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/BreezePanel.h"
#include "ui/components/EchoPanel.h"
#include "ui/components/HostInfoPanel.h"
#include "ui/components/IslandPanel.h"
#include "ui/components/ListenButton.h"
#include "ui/components/MeterBar.h"
#include "ui/components/PresetBar.h"
#include "ui/components/PresetBrowser.h"
#include "ui/components/SeaPanel.h"
#include "ui/components/ShorePanel.h"
#include "ui/components/TabButton.h"
#include "ui/components/TidePanel.h"
#include "ui/components/ToneWidthPanel.h"
#include "ui/components/ValueSlider.h"
#include "ui/components/WavePanel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <tuple>

namespace sunwave
{

/**
 * The editor (SPEC 11, D-037). Header: name, preset bar and theme. Left card: the two macros and
 * the main sliders, SOURCE, SCENE, KEY with Listen, levels and the SYNC readout. Right card: the
 * eight modules in signal order and the page of the chosen one. Foot: contextual description. Everything is laid out at the base size inside
 * `content`, which is scaled with a transform, so it stays sharp from 75 to 200 %.
 */
class SunwaveEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SunwaveEditor (SunwaveAudioProcessor&);
    ~SunwaveEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    enum Tab { waveTab = 0, islandTab, breezeTab, tideTab, echoTab, shoreTab, seaTab, toneTab, numModuleTabs,
               hostTab = numModuleTabs, presetsTab, numTabs };

    /** Shows one right-column page (also used by the tests). */
    void showTab (int index);
    void setTheme (const juce::String& name);

    /** The WAVE visor (tests drive it without a message loop). */
    ui::WaveScope& getWaveScopeView() noexcept { return wavePanel.getScope(); }
    ui::PresetBrowser& getPresetBrowser() noexcept { return browser; }
    ui::ChoiceBox& getSceneBox() noexcept { return scene; }

private:
    class Content final : public juce::Component
    {
    public:
        explicit Content (SunwaveEditor& o);
        void paint (juce::Graphics&) override;
        void resized() override;
        std::array<juce::Rectangle<int>, 2> cards() const { return { leftCard, rightCard }; }

    private:
        SunwaveEditor& owner;
        juce::Path sun, waves;             // the mark beside the name
        juce::Rectangle<int> leftCard, rightCard;
        std::array<juce::Rectangle<int>, 4> filledByChildren;   // opaque children: tabs, page, meters
        std::array<juce::Rectangle<int>, 4> dividers;
        const juce::String version;
    };

    /** SYNC: tempo, transport and TIDE's light; opens the HOST page. */
    class SyncReadout final : public juce::Button
    {
    public:
        explicit SyncReadout (SunwaveAudioProcessor&);
        void refresh();
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        SunwaveAudioProcessor& processor;
        std::atomic<float>* tideOn;
        double bpm = 0.0;
        bool playing = false;
        int light = -1;
        juce::String tempo { "0.0 BPM" };

        juce::Rectangle<int> dotArea() const { return getLocalBounds().removeFromRight (ui::layout::grid * 4).withSizeKeepingCentre (10, 10); }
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
    void showMessage (const juce::String& text);
    juce::String idleText() const;
    juce::String describeLayout() const;
    juce::Component& page (int index);

    SunwaveAudioProcessor& processor;
    ui::SunwaveLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 900 };

    Content content { *this };

    // Left column
    ui::ValueSlider summer, sunset, waveDrive, islandMix, tideDepth, mix;
    ui::ChoiceBox source, scene, key, scale, tuning;
    ui::ListenButton listen;
    ui::ValueKnob inputGain, outputGain;
    ui::MeterBar inputMeter, outputMeter;
    SyncReadout sync;
    juce::ComboBox themeBox;

    // Right column
    std::array<std::unique_ptr<ui::TabButton>, numModuleTabs> tabs;
    std::array<std::vector<std::atomic<float>*>, numModuleTabs> powers;
    ui::WavePanel wavePanel;
    ui::IslandPanel islandPanel;
    ui::BreezePanel breezePanel;
    ui::TidePanel tidePanel;
    ui::EchoPanel echoPanel;
    ui::ShorePanel shorePanel;
    ui::SeaPanel seaPanel;
    ui::ToneWidthPanel tonePanel;
    ui::HostInfoPanel hostInfo;
    ui::PresetBrowser browser;
    ui::PresetBar presetBar;
    HostInfoCache hostInfoCache;
    int currentTab = waveTab, tabBefore = waveTab;

    juce::String footerText, message;
    int messageTicks = 0, shownMarks = 0;
    juce::Rectangle<int> footerArea, headerArea;
    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SunwaveEditor)
};

} // namespace sunwave

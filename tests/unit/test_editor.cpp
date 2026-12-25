// Editor smoke test: builds, lays out at every scale, visits every tab and feeds the visor without a host.
#include "PluginEditor.h"
#include "helpers/TestHost.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <typeinfo>
#include <vector>

using namespace sunwave;

namespace
{
    void paintOffscreen (juce::AudioProcessorEditor& editor)
    {
        // Render offscreen once to exercise every paint routine.
        juce::Image img (juce::Image::ARGB, editor.getWidth(), editor.getHeight(), true);
        juce::Graphics g (img);
        editor.paintEntireComponent (g, true);
    }

    void pushSine (SunwaveAudioProcessor& proc)
    {
        std::vector<float> sine (3 * ScopeTap::frameSize);
        for (size_t i = 0; i < sine.size(); ++i)
            sine[i] = 0.5f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi
                                                           * (static_cast<double> (i) - 10.0) / 200.0));
        proc.getWaveScope().reset();
        proc.getWaveScope().push (sine.data(), static_cast<int> (sine.size()), 0);
    }
    /** Counts the pixels that a component asks to repaint, instead of painting them. */
    struct RepaintCounter final : juce::CachedComponentImage
    {
        RepaintCounter (juce::Component& c, int& total) : owner (c), pixels (total) {}
        void paint (juce::Graphics&) override {}
        bool invalidateAll() override { return invalidate (owner.getLocalBounds()); }
        bool invalidate (const juce::Rectangle<int>& r) override
        {
            pixels += r.getWidth() * r.getHeight();
            return false;
        }
        void releaseResources() override {}

        juce::Component& owner;
        int& pixels;
    };
} // namespace

// No window on screen here (the test servers have no window manager), so the editor's timer runs the
// meters and the attachments, not the SYNC readout, the tab lights or the footer.
TEST_CASE ("Meters and knobs repaint only what moves, and nothing at rest", "[ui]")
{
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    auto& timer = *(juce::Timer*) &sunwaveEditor;   // a private base: only this cast reaches it
    int pixels = 0;
    const auto ticks = [&] (int count, const std::function<void (int)>& change)
    {
        pixels = 0;
        for (int i = 0; i < count; ++i)
        {
            change (i);
            timer.timerCallback();
        }
        return pixels / count;
    };
    host.setParam (params::id::tideOn, 1.0f);
    editor->setVisible (true);
    editor->setCachedComponentImage (new RepaintCounter (*editor, pixels));

    for (int tab : { SunwaveEditor::waveTab, SunwaveEditor::echoTab })
    {
        sunwaveEditor.showTab (tab);
        ticks (10, [] (int) {});
        CHECK (ticks (10, [] (int) {}) == 0);
    }

    // Levels: only the stretch of the bar that moved.
    const int meters = ticks (60, [&host] (int i)
    {
        for (auto& peak : host.proc->getUiSnapshot().outputPeak)
            peak.store (0.4f + 0.2f * static_cast<float> (std::sin (0.3 * i)));
    });
    CHECK (meters > 0);
    CHECK (meters < 1000);

    // Far over the scale, the bar stops at its end and comes back without asking for more.
    const auto peakTo = [&host] (float level) { return [&host, level] (int) { for (auto& peak : host.proc->getUiSnapshot().outputPeak) peak.store (level); }; };
    ticks (1, peakTo (2.0f));
    CHECK (ticks (1, peakTo (30.0f)) <= 100);

    // One knob: its own area.
    const int knob = ticks (60, [&host] (int i) { host.setParam (params::id::echoFeedback, 40.0f + static_cast<float> (i % 20)); });
    CHECK (knob > 0);
    CHECK (knob < ui::layout::baseWidth * ui::layout::baseHeight / 40);

    editor->setCachedComponentImage (nullptr);
    host.proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Editor opens, scales 75-200 % with fixed aspect and closes", "[ui]")
{
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == ui::layout::baseWidth);
    CHECK (editor->getHeight() == ui::layout::baseHeight);
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);

    for (float scale : { 0.75f, 1.0f, 1.5f, 2.0f })
    {
        editor->setSize (juce::roundToInt (ui::layout::baseWidth * scale), juce::roundToInt (ui::layout::baseHeight * scale));
        CHECK (std::abs (host.proc->getUiScale() - scale) < 0.01f);
        for (int tab = 0; tab < SunwaveEditor::numTabs; ++tab)
        {
            sunwaveEditor.showTab (tab);
            paintOffscreen (*editor);
        }
    }

    host.proc->editorBeingDeleted (editor.get());   // what every plugin wrapper does before deleting
    editor.reset();
    SUCCEED();
}

TEST_CASE ("WAVE visor updates only on new frames or parameter changes", "[ui]")
{
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    sunwaveEditor.showTab (SunwaveEditor::waveTab);
    auto& scope = sunwaveEditor.getWaveScopeView();

    CHECK_FALSE (scope.update());
    pushSine (*host.proc);
    CHECK (scope.update());
    CHECK_FALSE (scope.update());

    for (const float curve : { 0.0f, 1.0f, 2.0f, 3.0f })
    {
        host.setParam (params::id::waveCurve, curve);
        host.setParam (params::id::waveMorph, 25.0f + curve);
        CHECK (scope.update());
        paintOffscreen (*editor);
    }

    host.proc->editorBeingDeleted (editor.get());
    editor.reset();
}

namespace
{
    /** Every visible control: has a tooltip, sits inside its parent and does not overlap a sibling. */
    void checkLayout (juce::Component& parent, const juce::String& path)
    {
        const auto& children = parent.getChildren();
        for (int i = 0; i < children.size(); ++i)
        {
            auto* c = children[i];
            if (! c->isVisible() || dynamic_cast<juce::ResizableCornerComponent*> (c) != nullptr || dynamic_cast<juce::TooltipWindow*> (c) != nullptr)
                continue;
            const auto where = path + "/" + juce::String (typeid (*c).name()) + "[" + juce::String (i) + "]";
            CAPTURE (where.toStdString(), c->getBounds().toString().toStdString(), parent.getLocalBounds().toString().toStdString());
            CHECK (parent.getLocalBounds().contains (c->getBounds()));
            CHECK_FALSE (c->getBounds().isEmpty());
            for (int k = i + 1; k < children.size(); ++k)
                if (auto* other = children[k]; other->isVisible() && dynamic_cast<juce::ResizableCornerComponent*> (other) == nullptr)
                {
                    CAPTURE (typeid (*other).name(), other->getBounds().toString().toStdString());
                    CHECK_FALSE (c->getBounds().intersects (other->getBounds()));
                }
            const bool control = dynamic_cast<juce::Slider*> (c) != nullptr || dynamic_cast<juce::Button*> (c) != nullptr || dynamic_cast<juce::ComboBox*> (c) != nullptr;
            if (control)
            {
                auto* client = dynamic_cast<juce::TooltipClient*> (c);
                CHECK ((client != nullptr && client->getTooltip().length() > 20));
            }
            else if (dynamic_cast<juce::ListBox*> (c) == nullptr && dynamic_cast<juce::TextEditor*> (c) == nullptr)
            {
                checkLayout (*c, where);
            }
        }
    }
} // namespace

TEST_CASE ("Every page: controls inside, not overlapping, with tooltips, in the three themes (optional screenshots)", "[ui]")
{
    test::TestHost host;
    host.proc->applyScene (1);
    host.setParam (params::id::tideOn, 1.0f);
    juce::AudioBuffer<float> b (2, 4096);
    b.clear();
    host.process (b);
    pushSine (*host.proc);
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    const auto themeBefore = host.proc->getPresets().settings().theme();
    const char* dir = std::getenv ("SUNWAVE_SCREENSHOTS");   // developer aid: writes PNGs there
    for (const char* theme : { "Sand", "Night Swim", "High Contrast" })
    {
        sunwaveEditor.setTheme (theme);
        for (const float free : { 0.0f, 1.0f })   // synced and free variants of the timing controls
        {
            for (const char* pid : { params::id::tideSync, params::id::echoSync, params::id::seaSync })
                host.setParam (pid, 1.0f - free);
            for (int tab = 0; tab < SunwaveEditor::numTabs; ++tab)
            {
                CAPTURE (theme, free, tab);
                sunwaveEditor.showTab (tab);
                checkLayout (*editor, {});
                const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
                REQUIRE (image.isValid());
                if (dir != nullptr && (free < 0.5f || std::string (theme) == "Sand"))
                {
                    juce::File f (juce::String (dir) + "/" + juce::String (theme).replaceCharacter (' ', '_') + "_" + juce::String (tab) + (free > 0.5f ? "_free" : "") + ".png");
                    f.deleteFile();
                    juce::FileOutputStream out (f);
                    juce::PNGImageFormat().writeImageToStream (image, out);
                }
            }
        }
    }
    sunwaveEditor.setTheme (themeBefore);
    host.proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Every host parameter has a control in the window", "[ui]")
{
    // A parameter without a control could only be reached by automation. The scan reads the UI
    // sources' effect: each control type keeps its parameter in sync, so moving the parameter
    // must change some pixel of some page.
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    auto shot = [&]
    {
        std::vector<juce::Image> pages;
        for (int tab = 0; tab < SunwaveEditor::numModuleTabs; ++tab)
        {
            sunwaveEditor.showTab (tab);
            pages.push_back (editor->createComponentSnapshot (editor->getLocalBounds(), true, 0.75f));
        }
        return pages;
    };
    auto differs = [] (const std::vector<juce::Image>& a, const std::vector<juce::Image>& b)
    {
        for (size_t i = 0; i < a.size(); ++i)
        {
            const juce::Image::BitmapData x (a[i], juce::Image::BitmapData::readOnly), y (b[i], juce::Image::BitmapData::readOnly);
            for (int row = 0; row < x.height; ++row)
                if (std::memcmp (x.getLinePointer (row), y.getLinePointer (row), static_cast<size_t> (x.width * x.pixelStride)) != 0)
                    return true;
        }
        return false;
    };
    for (const char* pid : { params::id::tideSync, params::id::echoSync, params::id::seaSync })
        host.setParam (pid, 0.0f);
    const std::set<juce::String> hiddenNow { params::id::tideRate, params::id::echoTime, params::id::seaBars };   // shown when synced
    for (auto* p : host.proc->getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (param == nullptr || param->paramID == juce::String (params::id::scene))
            continue;
        CAPTURE (param->paramID.toStdString());
        const bool needsSync = hiddenNow.count (param->paramID) > 0;
        if (needsSync)
            for (const char* pid : { params::id::tideSync, params::id::echoSync, params::id::seaSync })
                host.setParam (pid, 1.0f);
        const auto before = shot();
        const float old = param->getValue();
        param->setValueNotifyingHost (old > 0.5f ? 0.0f : 1.0f);
        CHECK (differs (before, shot()));
        param->setValueNotifyingHost (old);
        if (needsSync)
            for (const char* pid : { params::id::tideSync, params::id::echoSync, params::id::seaSync })
                host.setParam (pid, 0.0f);
    }
    host.proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Preset browser in the window: search, click, footer", "[ui][presets]")
{
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    sunwaveEditor.showTab (SunwaveEditor::presetsTab);
    auto& browser = sunwaveEditor.getPresetBrowser();
    auto* model = browser.getList().getListBoxModel();
    REQUIRE (model != nullptr);
    CHECK (browser.getList().getListBoxModel()->getNumRows() >= 48);
    browser.getSearch().setText ("dub cove", false);
    browser.getSearch().onTextChange();   // (the text box notifies through the message loop)
    REQUIRE (model->getNumRows() == 1);
    model->returnKeyPressed (0);
    CHECK (host.proc->getPresets().currentName() == "Dub Cove Echo");
    CHECK (juce::exactlyEqual (host.proc->getState().getRawParameterValue (params::id::echoMode)->load(), 2.0f));
    host.proc->editorBeingDeleted (editor.get());
}

TEST_CASE ("Loading a project with the window open keeps the edits made on a scene", "[ui][scenes][state]")
{
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    auto feedback = [&host] { return host.proc->getState().getRawParameterValue (params::id::echoFeedback)->load(); };
    host.proc->applyScene (1);
    const float factory = feedback();
    host.setParam (params::id::echoFeedback, 77.0f);
    juce::MemoryBlock state;
    host.proc->getStateInformation (state);
    host.proc->applyScene (3);
    host.proc->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    host.proc->applyPendingChanges();
    CHECK (std::abs (feedback() - 77.0f) < 0.05f);

    // Picking the scene that is already shown brings its original sound back.
    CHECK (sunwaveEditor.getSceneBox().getBox().getSelectedItemIndex() == 1);
    sunwaveEditor.getSceneBox().getBox().pick (2);
    CHECK (std::abs (feedback() - factory) < 0.05f);
    host.proc->editorBeingDeleted (editor.get());
}

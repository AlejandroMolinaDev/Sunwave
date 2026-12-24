// Editor smoke test: builds, lays out at every scale, visits every tab and feeds the visor without a host.
#include "PluginEditor.h"
#include "helpers/TestHost.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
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
} // namespace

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

TEST_CASE ("BREEZE and TIDE tabs paint with the modules running (optional screenshots)", "[ui]")
{
    test::TestHost host;
    host.setParam (params::id::breezeOn, 1.0f);
    host.setParam (params::id::tideOn, 1.0f);
    juce::AudioBuffer<float> b (2, 4096);
    b.clear();
    host.process (b);
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    auto& sunwaveEditor = dynamic_cast<SunwaveEditor&> (*editor);
    const char* dir = std::getenv ("SUNWAVE_SCREENSHOTS");   // developer aid: writes PNGs there
    for (const float sync : { 1.0f, 0.0f })
    {
        host.setParam (params::id::tideSync, sync);
        for (int tab = 0; tab < SunwaveEditor::numTabs; ++tab)
        {
            sunwaveEditor.showTab (tab);
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
            REQUIRE (image.isValid());
            if (dir != nullptr && (sync > 0.5f || tab == SunwaveEditor::tideTab))
            {
                juce::File f (juce::String (dir) + "/tab" + juce::String (tab) + (sync > 0.5f ? "" : "_free") + ".png");
                f.deleteFile();
                juce::FileOutputStream out (f);
                juce::PNGImageFormat().writeImageToStream (image, out);
            }
        }
    }
    host.proc->editorBeingDeleted (editor.get());
}

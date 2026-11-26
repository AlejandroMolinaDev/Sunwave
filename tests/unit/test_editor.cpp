// Editor smoke test: builds, lays out at every scale and refreshes without the host.
#include "PluginEditor.h"
#include "helpers/TestHost.h"

#include <catch2/catch_test_macros.hpp>

using namespace sunwave;

TEST_CASE ("Editor opens, scales 75-200 % with fixed aspect and closes", "[ui]")
{
    test::TestHost host;
    std::unique_ptr<juce::AudioProcessorEditor> editor (host.proc->createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == ui::layout::baseWidth);
    CHECK (editor->getHeight() == ui::layout::baseHeight);

    for (float scale : { 0.75f, 1.0f, 1.5f, 2.0f })
    {
        editor->setSize (juce::roundToInt (ui::layout::baseWidth * scale), juce::roundToInt (ui::layout::baseHeight * scale));
        CHECK (std::abs (host.proc->getUiScale() - scale) < 0.01f);
        // Render offscreen once to exercise every paint routine.
        juce::Image img (juce::Image::ARGB, editor->getWidth(), editor->getHeight(), true);
        juce::Graphics g (img);
        editor->paintEntireComponent (g, true);
    }

    host.proc->editorBeingDeleted (editor.get());   // what every plugin wrapper does before deleting
    editor.reset();
    SUCCEED();
}

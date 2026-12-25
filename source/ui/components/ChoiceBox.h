#pragma once

#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ControlMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

namespace sunwave::ui
{

/** The drop-down of a choice parameter, with the right-click menu of every control. */
class ParamComboBox final : public juce::ComboBox
{
public:
    /** Called with the item index when the user picks one in the menu, even the one already shown
     *  (a plain ComboBox says nothing then), and never for changes made by the host. */
    std::function<void (int)> onPicked;

    ParamComboBox (juce::AudioProcessorValueTreeState& s, const juce::String& id) : state (s), paramId (id)
    {
        if (auto* param = s.getParameter (id))
            addItemList (param->getAllValueStrings(), 1);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, id, *this);
    }

    void pick (int itemId)
    {
        setSelectedId (itemId);
        if (onPicked)
            onPicked (itemId - 1);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showControlMenu (state, paramId, *this, {}, [this] { repaintAll(); });
        else
            juce::ComboBox::mouseDown (e);
    }

    void showPopup() override
    {
        auto menu = *getRootMenu();
        for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
            it.getItem().isTicked = it.getItem().itemID == getSelectedId();
        menu.setLookAndFeel (&getLookAndFeel());
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (getSelectedId())
                                .withInitiallySelectedItem (getSelectedId()).withMinimumWidth (getWidth()).withMaximumNumColumns (1).withStandardItemHeight (getHeight()),
                            [safe = juce::Component::SafePointer<ParamComboBox> (this)] (int result)
        {
            if (safe == nullptr)
                return;
            safe->hidePopup();
            if (result != 0)
                safe->pick (result);
        });
    }

    void paint (juce::Graphics& g) override
    {
        juce::ComboBox::paint (g);
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        drawControlMark (g, state, paramId, { static_cast<float> (getWidth()) - (processorOf (state).isLearning (paramId) ? 34.0f : 11.0f), 2.0f }, laf, laf.getTheme().accentInk);
    }

private:
    void repaintAll()
    {
        repaint();
        if (auto* parent = getParentComponent())
            parent->repaint();
    }

    juce::AudioProcessorValueTreeState& state;
    const juce::String paramId;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

/** Drop-down for a choice parameter, with its label on top like the knobs. */
class ChoiceBox final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label, const juce::String& tooltipEs)
        : box (s, id), caption (label.toUpperCase())
    {
        setTooltip (tooltipEs);
        box.setTooltip (tooltipEs);
        box.setTitle (label);
        addAndMakeVisible (box);
    }

    ParamComboBox& getBox() noexcept { return box; }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        g.setColour (laf.getTheme().secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText (caption, labelArea, juce::Justification::centred, false);
    }

    void resized() override
    {
        // Alone, the menu hangs from its label; in a row of knobs it lines up with their centres,
        // and in a tall row the label comes down with it.
        auto r = getLocalBounds();
        labelArea = r.removeFromTop (layout::grid * 2);
        r.reduce (layout::grid / 2, 0);
        if (r.getHeight() > layout::grid * 6)
            r.removeFromBottom (layout::grid * 2 + 4);
        box.setBounds (r.withSizeKeepingCentre (r.getWidth(), layout::grid * 4));
        if (box.getY() > layout::grid * 4)
            labelArea.setY (box.getY() - layout::grid * 2 - 4);
    }

private:
    ParamComboBox box;
    juce::String caption;
    juce::Rectangle<int> labelArea;
};

} // namespace sunwave::ui

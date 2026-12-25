#pragma once

#include "ui/Theme.h"
#include "ui/components/ChoiceBox.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <initializer_list>

/** The common grid of the module pages: a header (power on the left, modes on the right) and rows. */
namespace sunwave::ui::panel
{

inline constexpr int headerHeight = layout::grid * 6;    // room for a labelled menu
inline constexpr int powerWidth = layout::grid * 13;
inline constexpr int bigRow = layout::grid * 17;

/** Header buttons share the line of the menus, below their labels. */
inline juce::Rectangle<int> buttonIn (juce::Rectangle<int> cell) { return cell.withTrimmedTop (layout::grid * 2); }

/** Spreads the controls in equal columns; menus keep a small margin. */
inline void placeRow (juce::Rectangle<int> row, std::initializer_list<juce::Component*> controls)
{
    const int count = static_cast<int> (controls.size()), width = row.getWidth();
    int i = 0;
    for (auto* c : controls)
    {
        const auto cell = row.withX (row.getX() + width * i / count).withRight (row.getX() + width * (i + 1) / count);
        const bool menu = dynamic_cast<ChoiceBox*> (c) != nullptr;
        c->setBounds (menu ? cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), layout::grid * 17), cell.getHeight()) : cell);
        ++i;
    }
}

} // namespace sunwave::ui::panel

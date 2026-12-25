#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/Text.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sunwave::ui
{

/** Button showing one drawn symbol. */
class IconButton final : public juce::Button
{
public:
    enum class Icon { star, previous, next };
    IconButton (Icon i, const juce::String& title, const juce::String& tooltipEs) : juce::Button (title), icon (i) { setTooltip (tooltipEs); }

    static juce::Path star (juce::Rectangle<float> r)
    {
        juce::Path p;
        p.addStar (r.getCentre(), 5, 0.2f * r.getWidth(), 0.5f * r.getWidth(), 0.0f);
        return p;
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        laf.fillRounded (g, getLocalBounds(), isEnabled() && (highlighted || down) ? theme.panel : theme.surface);
        g.setColour (! isEnabled() ? theme.secondary : (down || highlighted || getToggleState() ? theme.accent : theme.text));
        g.fillPath (icon == Icon::star && ! getToggleState() ? hollow : solid);
    }

    void resized() override
    {
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (18.0f, 18.0f);
        solid.clear();
        hollow.clear();
        if (icon == Icon::star)
        {
            solid = star (r);
            juce::PathStrokeType (1.5f).createStrokedPath (hollow, solid);
            return;
        }
        const float s = icon == Icon::next ? 1.0f : -1.0f;
        juce::Path arrow;
        arrow.startNewSubPath (r.getCentreX() - 2.5f * s, r.getCentreY() - 5.0f);
        arrow.lineTo (r.getCentreX() + 2.5f * s, r.getCentreY());
        arrow.lineTo (r.getCentreX() - 2.5f * s, r.getCentreY() + 5.0f);
        juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (solid, arrow);
    }

private:
    const Icon icon;
    juce::Path solid, hollow;
};

/** Centre of the header: favourite, previous / next around the preset name (opens the browser), A/B. */
class PresetBar final : public juce::Component
{
public:
    std::function<void()> onBrowse, onChange;

    explicit PresetBar (SunwaveAudioProcessor& p) : presets (p.getPresets())
    {
        star.onClick = [this]
        {
            if (presets.current() < 0)
                return;   // scenes and unsaved sounds are not in the browser
            presets.settings().setFavourite (presets.currentName(), ! presets.settings().isFavourite (presets.currentName()));
            refresh();
        };
        name.onClick = [this] { if (onBrowse) onBrowse(); };
        previous.onClick = [this] { presets.step (-1); refresh(); };
        next.onClick = [this] { presets.step (1); refresh(); };
        ab.onClick = [this] { presets.toggleAB(); refresh(); };
        name.setTooltip (utf8 ("PRESET: abre el navegador con los 48 sonidos de f\xc3\xa1" "brica y los tuyos."));
        ab.setTooltip (utf8 ("A/B: compara dos versiones de tu sonido. La primera vez, B empieza como una copia de A: cambia algo y alterna para decidir. El proyecto guarda la que suena."));
        for (auto* c : std::initializer_list<juce::Component*> { &star, &name, &previous, &next, &ab })
            addAndMakeVisible (c);
        refresh();
    }

    /** Editor timer: updates only when the name changed elsewhere. */
    void follow()
    {
        if (presets.currentName() != name.getButtonText() || star.isEnabled() != (presets.current() >= 0) || ab.getButtonText() != (presets.isB() ? "B" : "A"))
            refresh();
    }

    void refresh()
    {
        const auto text = presets.currentName();
        name.setButtonText (text);
        star.setEnabled (presets.current() >= 0);
        star.setToggleState (star.isEnabled() && presets.settings().isFavourite (text), juce::dontSendNotification);
        ab.setButtonText (presets.isB() ? "B" : "A");
        if (onChange)
            onChange();
    }

    void resized() override
    {
        constexpr int gap = layout::grid / 2;
        auto r = getLocalBounds();
        star.setBounds (r.removeFromLeft (r.getHeight()));
        r.removeFromLeft (gap);
        ab.setBounds (r.removeFromRight (r.getHeight()));
        r.removeFromRight (gap);
        previous.setBounds (r.removeFromLeft (r.getHeight()));
        r.removeFromLeft (gap);
        next.setBounds (r.removeFromRight (r.getHeight()));
        r.removeFromRight (gap);
        name.setBounds (r);
    }

private:
    presets::PresetManager& presets;
    IconButton star { IconButton::Icon::star, "Favourite", utf8 ("FAVORITO: marca este sonido para encontrarlo r\xc3\xa1pido en el navegador (Favourites).") };
    juce::TextButton name;
    IconButton previous { IconButton::Icon::previous, "Previous", utf8 ("ANTERIOR: carga el preset anterior de la lista.") };
    IconButton next { IconButton::Icon::next, "Next", utf8 ("SIGUIENTE: carga el preset siguiente. D\xc3\xa9jalo sonar en loop y ve pasando sonidos.") };
    juce::TextButton ab;
};

} // namespace sunwave::ui

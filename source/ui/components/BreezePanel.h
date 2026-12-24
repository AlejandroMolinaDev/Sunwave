#pragma once

#include "PluginProcessor.h"
#include "params/ParamIDs.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ChoiceBox.h"
#include "ui/components/FlatToggle.h"
#include "ui/components/Text.h"
#include "ui/components/ValueKnob.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/** BREEZE tab: ensemble on top, Sway (tape wow and flutter) below. */
class BreezePanel final : public juce::Component
{
public:
    explicit BreezePanel (SunwaveAudioProcessor& p)
        : power (p.getState(), params::id::breezeOn, "BREEZE",
                 utf8 ("BREEZE: enciende o apaga el ensemble y la cinta. Act\xc3\xadvalo para que un pad, un piano el\xc3\xa9" "ctrico o un pluck tropical suene ancho y vivo; apagado no gasta CPU.")),
          voices (p.getState(), params::id::breezeVoices, "Voices",
                  utf8 ("VOICES: cu\xc3\xa1ntas copias suenan (2, 3 o 4). 2 es sutil para plucks de dembow; 4 llena los pads del coro.")),
          rate (p.getState(), params::id::breezeRate, "Rate",
                utf8 ("RATE: velocidad del movimiento. Lento (0.2 a 0.6 Hz) para pads de playa; m\xc3\xa1s r\xc3\xa1pido para un chorus marcado en guitarras y keys.")),
          depth (p.getState(), params::id::breezeDepth, "Depth",
                 utf8 ("DEPTH: cu\xc3\xa1nto se mueve la afinaci\xc3\xb3n de las copias. Poco en leads para no desafinar la melod\xc3\xad" "a; m\xc3\xa1s en pads y acordes tropicales.")),
          spread (p.getState(), params::id::breezeSpread, "Spread",
                  utf8 ("SPREAD: abre las copias en est\xc3\xa9reo y las separa en afinaci\xc3\xb3n, como un supersaw. S\xc3\xba" "belo en el drop; b\xc3\xa1jalo si el tema debe sonar bien en mono.")),
          mix (p.getState(), params::id::breezeMix, "Mix",
               utf8 ("BREEZE MIX: mezcla entre tu sonido y el ensemble. Al 50 % es un chorus cl\xc3\xa1sico; al 0 % solo queda Sway si est\xc3\xa1 activo.")),
          wow (p.getState(), params::id::breezeWow, "Wow",
               utf8 ("WOW: sube y baja la afinaci\xc3\xb3n de todo el sonido como una cinta vieja. De 5 a 10 ct da nostalgia a un intro de reggaet\xc3\xb3n; con 20 o m\xc3\xa1s se nota mareado.")),
          wowRate (p.getState(), params::id::breezeWowRate, "Wow Rate",
                   utf8 ("WOW RATE: velocidad del vaiv\xc3\xa9n de la cinta. Cerca de 0.5 Hz suena a casete al sol; m\xc3\xa1s r\xc3\xa1pido parece vibrato.")),
          flutter (p.getState(), params::id::breezeFlutter, "Flutter",
                   utf8 ("FLUTTER: temblor r\xc3\xa1pido y muy leve de cinta. Un poco junto a Wow hace m\xc3\xa1s cre\xc3\xad" "ble un piano o una guitarra lo-fi."))
    {
        for (auto* c : std::initializer_list<juce::Component*> { &power, &voices, &rate, &depth, &spread, &mix, &wow, &wowRate, &flutter })
            addAndMakeVisible (c);
        setOpaque (true);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        g.fillAll (laf.getTheme().background);
        g.setColour (laf.getTheme().surface);
        g.fillRect (swayTitle.withHeight (1));
        g.setColour (laf.getTheme().text);
        g.setFont (laf.getFonts().mediumBold);
        g.drawText ("SWAY", swayTitle, juce::Justification::bottomLeft, false);
    }

    void resized() override
    {
        constexpr int grid = layout::grid;
        auto r = getLocalBounds();
        const int columnW = r.getWidth() / 4;
        auto placeRow = [&r, columnW] (std::initializer_list<juce::Component*> row, int height)
        {
            auto area = r.removeFromTop (height);
            for (auto* c : row)
                c->setBounds (area.removeFromLeft (columnW));
            r.removeFromTop (grid);
        };
        auto top = r.removeFromTop (grid * 6);
        power.setBounds (top.removeFromLeft (grid * 11).withTrimmedTop (grid * 2));
        voices.setBounds (top.removeFromRight (columnW));
        r.removeFromTop (grid * 2);
        placeRow ({ &rate, &depth, &spread, &mix }, grid * 12);
        swayTitle = r.removeFromTop (grid * 4);
        r.removeFromTop (grid);
        placeRow ({ &wow, &wowRate, &flutter }, grid * 12);
    }

private:
    FlatToggle power;
    ChoiceBox voices;
    ValueKnob rate, depth, spread, mix, wow, wowRate, flutter;
    juce::Rectangle<int> swayTitle;
};

} // namespace sunwave::ui

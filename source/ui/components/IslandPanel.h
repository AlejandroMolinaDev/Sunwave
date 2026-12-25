#pragma once

#include "PluginProcessor.h"
#include "params/ParamIDs.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ChoiceBox.h"
#include "ui/components/FlatToggle.h"
#include "ui/components/PanelLayout.h"
#include "ui/components/Text.h"
#include "ui/components/ValueKnob.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/** ISLAND tab: resonators. The tuning (KEY, SCALE, source of the notes) lives in the left column. */
class IslandPanel final : public juce::Component
{
public:
    explicit IslandPanel (SunwaveAudioProcessor& p)
        : processor (p),
          power (p.getState(), params::id::islandOn, "ISLAND",
                 utf8 ("ISLAND: enciende o apaga los resonadores tropicales. Act\xc3\xadvalo para que un pluck suene a steel pan, marimba, kalimba o bamb\xc3\xba; apagado no gasta CPU."), ButtonRole::power),
          model (p.getState(), params::id::islandModel, "Model",
                 utf8 ("MODEL: Steel es brillante y met\xc3\xa1lico; Marimba es madera redonda; Kalimba es dulce y delicada; Bamboo es hueco y percusivo.")),
          excite (p.getState(), params::id::islandExcite, "Excite",
                  utf8 ("EXCITE: Strike golpea los resonadores con cada ataque, ideal para plucks; Sympathetic los hace vibrar con todo el sonido, ideal para pads.")),
          hold (p.getState(), params::id::islandHold, "HOLD",
                utf8 ("HOLD: con la afinaci\xc3\xb3n por MIDI, mantiene las notas hasta que toques otras. \xc3\x9asalo para dejar un acorde sonando mientras tocas la melod\xc3\xad" "a.")),
          sensitivity (p.getState(), params::id::islandSensitivity, "Sensitivity",
                       utf8 ("SENSITIVITY: cu\xc3\xa1nto cuesta golpear los resonadores. S\xc3\xba" "bela si algunas notas suaves no suenan; b\xc3\xa1jala si se disparan golpes de m\xc3\xa1s.")),
          decay (p.getState(), params::id::islandDecay, "Decay",
                 utf8 ("DECAY: cu\xc3\xa1nto duran las resonancias. Corto (0.3 s) para melod\xc3\xad" "as r\xc3\xa1pidas de dembow; largo (2 s o m\xc3\xa1s) para pads e intros.")),
          brightness (p.getState(), params::id::islandBrightness, "Brightness",
                      utf8 ("BRIGHTNESS: reparte la energ\xc3\xad" "a entre graves y agudos del instrumento sin cambiar su volumen. B\xc3\xa1jalo si compite con el hi-hat.")),
          spread (p.getState(), params::id::islandSpread, "Spread",
                  utf8 ("SPREAD: abre los parciales en est\xc3\xa9reo. M\xc3\xa1s ancho en el drop; m\xc3\xa1s centrado si el tema se oir\xc3\xa1 en un tel\xc3\xa9" "fono.")),
          octave (p.getState(), params::id::islandOctave, "Octave",
                  utf8 ("OCTAVE: sube o baja los resonadores una octava. +1 da destellos sobre un lead; \xe2\x88\x92" "1 da cuerpo a un pluck fino.")),
          mix (p.getState(), params::id::islandMix, "Mix",
               utf8 ("ISLAND MIX: nivel de los resonadores. Tu sonido original no cambia: entre 20 y 40 % acompa\xc3\xb1" "a; m\xc3\xa1s de 60 % manda."))
    {
        for (auto* c : std::initializer_list<juce::Component*> { &power, &model, &excite, &hold, &sensitivity, &decay, &brightness, &spread, &octave, &mix })
            addAndMakeVisible (c);
        setOpaque (true);
        refresh();
    }

    /** Editor timer, only while this tab is visible. */
    void refresh()
    {
        juce::StringArray sounding;
        for (int v = 0; v < island::IslandModule::numVoices; ++v)
            if (const int note = processor.getIsland().voiceNote (v); note >= 0)
                sounding.addIfNotAlreadyThere (juce::MidiMessage::getMidiNoteName (note, true, true, 4));
        const auto text = sounding.joinIntoString ("  ");
        if (text != notes)
        {
            notes = text;
            repaint (notesArea);
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        g.fillAll (laf.getTheme().panel);
        const ScopedClip clip (g, notesArea);
        if (! clip)
            return;
        laf.fillRounded (g, notesArea, laf.getTheme().screen);   // what is sounding, like a display
        auto line = notesArea.reduced (layout::grid * 2, 0);
        g.setColour (laf.getTheme().screenText);
        g.setFont (laf.getFonts().smallBold);
        g.drawText ("NOTES", line.removeFromLeft (layout::grid * 8), juce::Justification::centredLeft, false);
        g.setColour (laf.getTheme().trace);
        g.setFont (laf.getFonts().mediumBold);
        g.drawText (notes.isEmpty() ? juce::String ("-") : notes, line, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        constexpr int grid = layout::grid;
        auto r = getLocalBounds();
        auto top = r.removeFromTop (panel::headerHeight);
        power.setBounds (panel::buttonIn (top.removeFromLeft (panel::powerWidth)));
        hold.setBounds (panel::buttonIn (top.removeFromRight (grid * 9)));
        top.removeFromRight (grid / 2);
        excite.setBounds (top.removeFromRight (grid * 17));
        model.setBounds (top.removeFromRight (grid * 14));
        notesArea = r.removeFromBottom (grid * 5);
        r.removeFromTop (grid * 2);
        panel::placeRow (r.removeFromTop (panel::bigRow), { &sensitivity, &decay, &brightness });
        r.removeFromTop (grid);
        panel::placeRow (r.removeFromTop (panel::bigRow), { &spread, &octave, &mix });
    }

private:
    SunwaveAudioProcessor& processor;
    FlatToggle power;
    ChoiceBox model, excite;
    FlatToggle hold;
    ValueKnob sensitivity, decay, brightness, spread;
    ChoiceBox octave;
    ValueKnob mix;
    juce::Rectangle<int> notesArea;
    juce::String notes;
};

} // namespace sunwave::ui

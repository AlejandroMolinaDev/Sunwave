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

/** SEA tab: generated waves and wind. */
class SeaPanel final : public juce::Component
{
public:
    explicit SeaPanel (SunwaveAudioProcessor& p)
        : processor (p),
          power (p.getState(), params::id::seaOn, "SEA",
                 utf8 ("SEA: enciende o apaga el mar y el viento generados. Act\xc3\xadvalo en intros, puentes y finales para situar el tema en la playa.")),
          sync (p.getState(), params::id::seaSync, "SYNC",
                utf8 ("SYNC: las olas rompen justo en el comp\xc3\xa1s. Act\xc3\xadvalo si las olas forman parte del ritmo; ap\xc3\xa1galo para un mar natural.")),
          bars (p.getState(), params::id::seaBars, "Waves",
                utf8 ("WAVES: cada cu\xc3\xa1ntos compases rompe una ola. 2 compases es natural a 95 BPM; 4 da calma a un intro.")),
          time (p.getState(), params::id::seaTime, "Wave Time",
                utf8 ("WAVE TIME: segundos entre olas. De 6 a 10 s es una playa tranquila; 4 s es un mar movido.")),
          level (p.getState(), params::id::seaLevel, "Level",
                 utf8 ("LEVEL: volumen del mar. Entre \xe2\x88\x92" "36 y \xe2\x88\x92" "28 dB se siente sin distraer; m\xc3\xa1s alto para una transici\xc3\xb3n o el final del tema.")),
          balance (p.getState(), params::id::seaBalance, "Waves / Wind",
                   utf8 ("WAVES / WIND: 0 % solo olas, 100 % solo viento. Un poco de viento quita el vac\xc3\xado entre ola y ola.")),
          distance (p.getState(), params::id::seaDistance, "Distance",
                    utf8 ("DISTANCE: aleja el mar y le quita brillo. S\xc3\xba" "belo para un ambiente nocturno; b\xc3\xa1jalo para sentir la espuma cerca.")),
          width (p.getState(), params::id::seaWidth, "Width",
                 utf8 ("WIDTH: anchura del mar en est\xc3\xa9reo. Ancho envuelve al oyente; estrecho deja sitio a pads grandes.")),
          duck (p.getState(), params::id::seaDuck, "Duck",
                utf8 ("DUCK: el mar se agacha cuando suena tu synth y llena los huecos. De 6 a 12 dB para que nunca ensucie la melod\xc3\xad" "a."))
    {
        for (auto* c : std::initializer_list<juce::Component*> { &power, &sync, &bars, &time, &level, &balance, &distance, &width, &duck })
            addAndMakeVisible (c);
        setOpaque (true);
        refresh();
    }

    /** Editor timer, only while this tab is visible. */
    void refresh()
    {
        const bool synced = processor.getState().getRawParameterValue (params::id::seaSync)->load() > 0.5f;
        bars.setVisible (synced);
        time.setVisible (! synced);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        g.fillAll (laf.getTheme().background);
    }

    void resized() override
    {
        constexpr int grid = layout::grid;
        auto r = getLocalBounds();
        const int columnW = r.getWidth() / 4;
        auto top = r.removeFromTop (grid * 6);
        power.setBounds (top.removeFromLeft (grid * 11).withTrimmedTop (grid * 2));
        r.removeFromTop (grid * 2);
        sync.setBounds (top.removeFromRight (grid * 9).withTrimmedTop (grid * 2));
        time.setBounds (r.withSize (columnW, grid * 12));
        bars.setBounds (time.getBounds().withSizeKeepingCentre (columnW - grid, grid * 6));
        {
            auto row = r.removeFromTop (grid * 12);
            row.removeFromLeft (columnW);
            level.setBounds (row.removeFromLeft (columnW));
            balance.setBounds (row.removeFromLeft (columnW));
            distance.setBounds (row.removeFromLeft (columnW));
        }
        r.removeFromTop (grid * 2);
        {
            auto row = r.removeFromTop (grid * 12);
            width.setBounds (row.removeFromLeft (columnW));
            duck.setBounds (row.removeFromLeft (columnW));
        }
        r.removeFromTop (grid * 2);
    }

private:
    SunwaveAudioProcessor& processor;
    FlatToggle power, sync;
    ChoiceBox bars;
    ValueKnob time, level, balance, distance, width, duck;
};

} // namespace sunwave::ui

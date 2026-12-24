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

/** SHORE tab. */
class ShorePanel final : public juce::Component
{
public:
    explicit ShorePanel (SunwaveAudioProcessor& p)
        : processor (p),
          power (p.getState(), params::id::shoreOn, "SHORE",
                 utf8 ("SHORE: enciende o apaga la reverb. Al apagarla, la cola que suena termina sola. Act\xc3\xadvala para poner tu synth en un lugar.")),
          space (p.getState(), params::id::shoreSpace, "Space",
                 utf8 ("SPACE: Open Air es una playa abierta, difusa y sin eco de cuarto; Cabana es madera c\xc3\xa1lida y corta; Cove es una cueva larga y oscura; Plate es brillante y suave.")),
          decay (p.getState(), params::id::shoreDecay, "Decay",
                 utf8 ("DECAY: cu\xc3\xa1nto dura la cola. Menos de 1 s para dembow r\xc3\xa1pido; de 2 a 4 s para tropical house; m\xc3\xa1s para intros y pads.")),
          size (p.getState(), params::id::shoreSize, "Size",
                utf8 ("SIZE: tama\xc3\xb1o del lugar. Peque\xc3\xb1o suena \xc3\xadntimo y denso; grande suena abierto. Mu\xc3\xa9velo antes que Decay para encontrar el car\xc3\xa1" "cter.")),
          damping (p.getState(), params::id::shoreDamping, "Damping",
                   utf8 ("DAMPING: apaga antes los agudos de la cola. S\xc3\xba" "belo si la reverb pincha con el hi-hat; b\xc3\xa1jalo para un brillo de placa.")),
          duck (p.getState(), params::id::shoreDuck, "Duck",
                utf8 ("DUCK: baja la reverb mientras tocas. De 3 a 6 dB deja clara la melod\xc3\xad" "a y la cola aparece en los silencios.")),
          preSync (p.getState(), params::id::shorePreDelaySync, "Pre-delay",
                   utf8 ("PRE-DELAY: separa tu sonido de la reverb al tempo. 1/64 o 1/32 conserva el golpe de un pluck; Free lo pone en milisegundos.")),
          preMs (p.getState(), params::id::shorePreDelay, "Pre-delay ms",
                 utf8 ("PRE-DELAY (ms): separaci\xc3\xb3n libre, con PRE-DELAY en Free. De 15 a 30 ms despega la voz de la reverb.")),
          mix (p.getState(), params::id::shoreMix, "Mix",
               utf8 ("SHORE MIX: nivel de la reverb. Tu sonido original no cambia. De 15 a 30 % para melod\xc3\xad" "as; m\xc3\xa1s del 40 % para texturas."))
    {
        for (auto* c : std::initializer_list<juce::Component*> { &power, &space, &decay, &size, &damping, &duck, &preSync, &preMs, &mix })
            addAndMakeVisible (c);
        setOpaque (true);
        refresh();
    }

    /** Editor timer, only while this tab is visible. */
    void refresh()
    {
        preMs.setVisible (processor.getState().getRawParameterValue (params::id::shorePreDelaySync)->load() < 0.5f);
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
        space.setBounds (top.removeFromRight (grid * 20));
        {
            auto row = r.removeFromTop (grid * 12);
            decay.setBounds (row.removeFromLeft (columnW));
            size.setBounds (row.removeFromLeft (columnW));
            damping.setBounds (row.removeFromLeft (columnW));
            duck.setBounds (row.removeFromLeft (columnW));
        }
        r.removeFromTop (grid * 2);
        auto row = r.removeFromTop (grid * 12);
        preSync.setBounds (row.removeFromLeft (columnW).withSizeKeepingCentre (columnW - grid, grid * 6));
        preMs.setBounds (row.removeFromLeft (columnW));
        mix.setBounds (row.removeFromRight (columnW));
    }

private:
    SunwaveAudioProcessor& processor;
    FlatToggle power;
    ChoiceBox space;
    ValueKnob decay, size, damping, duck;
    ChoiceBox preSync;
    ValueKnob preMs, mix;
};

} // namespace sunwave::ui

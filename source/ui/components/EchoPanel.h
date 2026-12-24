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

/** ECHO tab. */
class EchoPanel final : public juce::Component
{
public:
    explicit EchoPanel (SunwaveAudioProcessor& p)
        : processor (p),
          power (p.getState(), params::id::echoOn, "ECHO",
                 utf8 ("ECHO: enciende o apaga el eco. Al apagarlo, las repeticiones que ya suenan terminan solas. Act\xc3\xadvalo para llenar los huecos de un pluck o un lead.")),
          mode (p.getState(), params::id::echoMode, "Mode",
                utf8 ("MODE: Clean repite limpio; Tape oscurece y se mece como una cinta; Dub filtra, satura y a\xc3\xb1" "ade un toque de resorte, para ecos que se quedan flotando.")),
          sync (p.getState(), params::id::echoSync, "SYNC",
                utf8 ("SYNC: ata el eco al tempo del proyecto. D\xc3\xa9jalo activo casi siempre; ap\xc3\xa1galo para un eco corto tipo cuarto en ms.")),
          pingPong (p.getState(), params::id::echoPingPong, "PING-PONG",
                    utf8 ("PING-PONG: las repeticiones saltan de un lado al otro. \xc3\x81" "brelo en plucks de tropical house; ev\xc3\xadtalo en voces principales.")),
          time (p.getState(), params::id::echoTime, "Time",
                utf8 ("TIME: separaci\xc3\xb3n entre repeticiones. 1/8D (con puntillo) es el cl\xc3\xa1sico del tropical house; 1/4 da espacio en un reggaet\xc3\xb3n lento.")),
          timeMs (p.getState(), params::id::echoTimeMs, "Time",
                  utf8 ("TIME (ms): separaci\xc3\xb3n libre. De 80 a 120 ms engorda una voz; m\xc3\xa1s de 300 ms se oye como eco claro.")),
          feedback (p.getState(), params::id::echoFeedback, "Feedback",
                    utf8 ("FEEDBACK: cu\xc3\xa1ntas repeticiones hay. De 25 a 45 % para melod\xc3\xad" "as; m\xc3\xa1s de 75 % en modo Dub para transiciones (nunca se descontrola).")),
          tone (p.getState(), params::id::echoTone, "Tone",
                utf8 ("TONE: quita agudos en cada repetici\xc3\xb3n. B\xc3\xa1jalo para que el eco quede detr\xc3\xa1s de la voz o del lead.")),
          duck (p.getState(), params::id::echoDuck, "Duck",
                utf8 ("DUCK: baja el eco mientras tocas y lo suelta en los silencios. De 6 a 12 dB mantiene clara una melod\xc3\xad" "a de reggaet\xc3\xb3n.")),
          send (p.getState(), params::id::echoSend, "To Shore",
                utf8 ("TO SHORE: cu\xc3\xa1nto del eco entra en la reverb SHORE. Al 0 % el eco queda seco delante de la reverb; al 100 % se funde con el espacio.")),
          mix (p.getState(), params::id::echoMix, "Mix",
               utf8 ("ECHO MIX: nivel de las repeticiones. Tu sonido original no cambia. De 15 a 30 % se siente sin notarse."))
    {
        for (auto* c : std::initializer_list<juce::Component*> { &power, &mode, &sync, &pingPong, &time, &timeMs, &feedback, &tone, &duck, &send, &mix })
            addAndMakeVisible (c);
        setOpaque (true);
        refresh();
    }

    /** Editor timer, only while this tab is visible. */
    void refresh()
    {
        const bool synced = processor.getState().getRawParameterValue (params::id::echoSync)->load() > 0.5f;
        time.setVisible (synced);
        timeMs.setVisible (! synced);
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
        pingPong.setBounds (top.removeFromRight (grid * 13).withTrimmedTop (grid * 2));
        top.removeFromRight (grid);
        sync.setBounds (top.removeFromRight (grid * 8).withTrimmedTop (grid * 2));
        top.removeFromRight (grid);
        mode.setBounds (top.removeFromRight (grid * 13));
        timeMs.setBounds (r.withSize (columnW, grid * 12));
        time.setBounds (timeMs.getBounds().withSizeKeepingCentre (columnW - grid, grid * 6));
        {
            auto row = r.removeFromTop (grid * 12);
            row.removeFromLeft (columnW);
            feedback.setBounds (row.removeFromLeft (columnW));
            tone.setBounds (row.removeFromLeft (columnW));
            duck.setBounds (row.removeFromLeft (columnW));
        }
        r.removeFromTop (grid * 2);
        {
            auto row = r.removeFromTop (grid * 12);
            send.setBounds (row.removeFromLeft (columnW));
            mix.setBounds (row.removeFromLeft (columnW));
        }
        r.removeFromTop (grid * 2);
    }

private:
    SunwaveAudioProcessor& processor;
    FlatToggle power;
    ChoiceBox mode;
    FlatToggle sync, pingPong;
    ChoiceBox time;
    ValueKnob timeMs, feedback, tone, duck, send, mix;
};

} // namespace sunwave::ui

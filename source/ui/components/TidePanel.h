#pragma once

#include "PluginProcessor.h"
#include "params/ParamIDs.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/ChoiceBox.h"
#include "ui/components/FlatToggle.h"
#include "ui/components/Text.h"
#include "ui/components/TideScope.h"
#include "ui/components/ValueKnob.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/** TIDE tab: shape and timing, depths per destination, filter. The light pulses with the LFO. */
class TidePanel final : public juce::Component
{
public:
    explicit TidePanel (SunwaveAudioProcessor& p)
        : processor (p),
          power (p.getState(), params::id::tideOn, "TIDE",
                 utf8 ("TIDE: enciende o apaga el movimiento al tempo. Act\xc3\xadvalo para que un pad respire con el dembow o un pluck se abra en cada comp\xc3\xa1s.")),
          shape (p.getState(), params::id::tideShape, "Shape",
                 utf8 ("SHAPE: forma del movimiento. Sine y Triangle son suaves; Swell sube lento y rompe como una ola; Dembow marca el 3-3-2; Random nunca se repite igual en la canci\xc3\xb3n.")),
          sync (p.getState(), params::id::tideSync, "SYNC",
                utf8 ("SYNC: sigue el tempo del proyecto. D\xc3\xa9jalo activo para que caiga justo en el golpe; ap\xc3\xa1galo para un vaiv\xc3\xa9n libre en Hz.")),
          rate (p.getState(), params::id::tideRate, "Rate",
                utf8 ("RATE: duraci\xc3\xb3n de un ciclo. 1/2 con la forma Dembow da el patr\xc3\xb3n cl\xc3\xa1sico en semicorcheas; 1 o 2 compases van bien para filtros en pads.")),
          rateHz (p.getState(), params::id::tideRateHz, "Rate",
                  utf8 ("RATE (Hz): velocidad libre, sin seguir el tempo. Lento (0.1 a 0.3 Hz) para atm\xc3\xb3sferas de playa en un intro.")),
          swing (p.getState(), params::id::tideSwing, "Swing",
                 utf8 ("SWING: retrasa los tiempos d\xc3\xa9" "biles. Entre 10 y 30 % quita rigidez y se acerca al balanceo del dembow; 33 % es tresillo.")),
          volume (p.getState(), params::id::tideVolume, "Volume",
                  utf8 ("VOLUME: profundidad del tr\xc3\xa9molo. Positivo: fuerte en el golpe. Negativo: baja en el golpe y deja sitio al bombo, como un sidechain.")),
          pan (p.getState(), params::id::tidePan, "Pan",
               utf8 ("PAN: mueve el sonido entre izquierda y derecha sin cambiar su volumen. Un 20 a 40 % anima plucks y percusi\xc3\xb3n tropical.")),
          filter (p.getState(), params::id::tideFilter, "Filter",
                  utf8 ("FILTER: cu\xc3\xa1nto mueve el filtro (100 % = 4 octavas). Positivo abre en el golpe, negativo cierra. En 0 % el filtro no act\xc3\xba" "a.")),
          cutoff (p.getState(), params::id::tideCutoff, "Cutoff",
                  utf8 ("CUTOFF: punto central del filtro. Entre 500 Hz y 2 kHz para pads que se abren hacia el coro. Act\xc3\xba" "a con FILTER distinto de 0.")),
          reso (p.getState(), params::id::tideResonance, "Resonance",
                utf8 ("RESONANCE: realza el punto de corte. Un poco da car\xc3\xa1" "cter de synth cl\xc3\xa1sico; mucho silba, \xc3\xbatil en transiciones de reggaet\xc3\xb3n.")),
          wave (p.getState(), params::id::tideWave, "Wave",
                utf8 ("WAVE: mueve el DRIVE de WAVE hasta 12 dB (enciende tambi\xc3\xa9n WAVE). Hace que un lead o un bajo muerda en el golpe del dembow.")),
          depth (p.getState(), params::id::tideDepth, "Depth",
                 utf8 ("DEPTH: cu\xc3\xa1nto act\xc3\xba" "a TIDE en total, sobre todos sus destinos a la vez. Automat\xc3\xadzalo para que el movimiento crezca hacia el drop.")),
          type (p.getState(), params::id::tideFilterType, "Type",
                utf8 ("TYPE: Low Pass apaga los agudos, Band Pass deja solo el centro (efecto radio), High Pass quita los graves, ideal antes del drop.")),
          slope (p.getState(), params::id::tideFilterSlope, "Slope",
                 utf8 ("SLOPE: pendiente del filtro. 12 dB es natural en pads y plucks; 24 dB corta m\xc3\xa1s y suena a synth anal\xc3\xb3gico.")),
          syncParam (p.getState().getRawParameterValue (params::id::tideSync)),
          onParam (p.getState().getRawParameterValue (params::id::tideOn)),
          scope (p)
    {
        addAndMakeVisible (scope);
        scope.setTooltip (utf8 ("VISOR: la forma del movimiento en un ciclo; el punto marca d\xc3\xb3nde va ahora. La cresta (a la izquierda) cae justo en el golpe."));
        for (auto* c : std::initializer_list<juce::Component*> { &power, &shape, &sync, &rate, &rateHz, &swing, &volume, &pan, &filter, &cutoff, &reso, &wave, &depth, &type, &slope })
            addAndMakeVisible (c);
        setOpaque (true);
        refresh();
    }

    /** Editor timer, only while this tab is visible. */
    void refresh()
    {
        const bool synced = syncParam->load (std::memory_order_relaxed) > 0.5f;
        rate.setVisible (synced);
        rateHz.setVisible (! synced);
        scope.refresh();
        const bool on = onParam->load (std::memory_order_relaxed) > 0.5f;
        const int now = on ? juce::roundToInt (16.0f + 16.0f * juce::jlimit (-1.0f, 1.0f, processor.getTideValue())) : 0;
        if (now != level)
        {
            level = now;
            repaint (light);
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getTheme();
        g.fillAll (theme.background);
        g.setColour (theme.surface.interpolatedWith (theme.accent, static_cast<float> (level) / 32.0f));
        g.fillEllipse (light.toFloat());
    }

    void resized() override
    {
        constexpr int grid = layout::grid;
        auto r = getLocalBounds();
        const int columnW = r.getWidth() / 4;
        auto top = r.removeFromTop (grid * 6);
        power.setBounds (top.removeFromLeft (grid * 9).withTrimmedTop (grid * 2));
        light = top.removeFromLeft (grid * 4).withTrimmedTop (grid * 2).withSizeKeepingCentre (grid * 2, grid * 2);
        sync.setBounds (top.removeFromRight (grid * 9).withTrimmedTop (grid * 2));
        top.removeFromRight (grid);
        shape.setBounds (top.removeFromRight (grid * 16));
        r.removeFromTop (grid / 2);
        scope.setBounds (r.removeFromTop (grid * 7));
        r.removeFromTop (grid);

        constexpr int rowH = grid * 10;
        auto placeRow = [&r, columnW] (std::initializer_list<juce::Component*> row)
        {
            auto area = r.removeFromTop (rowH);
            for (auto* c : row)
                c->setBounds (area.removeFromLeft (columnW));
        };
        rateHz.setBounds (r.withSize (columnW, rowH));
        placeRow ({ &rate, &swing, &volume, &pan });
        rate.setBounds (rate.getBounds().withSizeKeepingCentre (columnW - grid, grid * 6));
        placeRow ({ &filter, &cutoff, &reso, &wave });
        auto bottom = r.removeFromTop (rowH);
        depth.setBounds (bottom.removeFromRight (columnW));
        bottom = bottom.withSizeKeepingCentre (bottom.getWidth(), grid * 6);
        type.setBounds (bottom.removeFromLeft (columnW + grid * 2));
        slope.setBounds (bottom.removeFromLeft (columnW));
    }

private:
    SunwaveAudioProcessor& processor;
    FlatToggle power;
    ChoiceBox shape;
    FlatToggle sync;
    ChoiceBox rate;
    ValueKnob rateHz, swing, volume, pan, filter, cutoff, reso, wave, depth;
    ChoiceBox type, slope;
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* onParam = nullptr;
    TideScope scope;
    juce::Rectangle<int> light;
    int level = 0;   // light brightness, 0 .. 32
};

} // namespace sunwave::ui

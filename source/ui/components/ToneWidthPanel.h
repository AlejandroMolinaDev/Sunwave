#pragma once

#include "PluginProcessor.h"
#include "params/ParamIDs.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/CorrelationMeter.h"
#include "ui/components/FlatToggle.h"
#include "ui/components/PanelLayout.h"
#include "ui/components/Text.h"
#include "ui/components/ValueKnob.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sunwave::ui
{

/** TONE · WIDTH tab, plus the output safety limiter switch. */
class ToneWidthPanel final : public juce::Component
{
public:
    explicit ToneWidthPanel (SunwaveAudioProcessor& p)
        : processor (p),
          toneOn (p.getState(), params::id::toneOn, "TONE",
                  utf8 ("TONE: enciende o apaga el ecualizador de color. Act\xc3\xadvalo al final del sonido para acercar el pluck o las voces a un ambiente de playa o bajarlos para la noche."), ButtonRole::power),
          sunlight (p.getState(), params::id::toneSunlight, "Sunlight",
                    utf8 ("SUNLIGHT: inclina el tono hacia c\xc3\xa1lido (negativo) o brillante (positivo). Sube en el coro de tropical house; baja en el verso de reggaet\xc3\xb3n para dejar sitio a la voz.")),
          air (p.getState(), params::id::toneAir, "Air",
               utf8 ("AIR: brillo en lo m\xc3\xa1s agudo. Un poco abre plucks, shakers y voces tropicales; no abuses si el hi-hat del dembow ya pincha.")),
          widthOn (p.getState(), params::id::widthOn, "WIDTH",
                   utf8 ("WIDTH: enciende o apaga el ensanchado est\xc3\xa9reo. Act\xc3\xadvalo en pads, plucks y coros; d\xc3\xa9jalo apagado en el bombo y el 808 del reggaet\xc3\xb3n."), ButtonRole::power),
          width (p.getState(), params::id::widthAmount, "Width",
                 utf8 ("WIDTH: anchura est\xc3\xa9reo (100 % = original, 0 % = mono, 200 % = m\xc3\xa1ximo). Abre plucks y pads en el drop tropical y revisa la correlaci\xc3\xb3n.")),
          monoBass (p.getState(), params::id::widthMonoBass, "MONO BASS",
                    utf8 ("MONO BASS: mantiene los graves en el centro. D\xc3\xa9jalo activo en reggaet\xc3\xb3n y dembow para que el bajo y el 808 peguen igual en el club y en un tel\xc3\xa9" "fono.")),
          limiter (p.getState(), params::id::limiterOn, "LIMITER",
                   utf8 ("LIMITER: protecci\xc3\xb3n de salida con techo de -0.3 dBFS. D\xc3\xa9jalo activo para evitar clips con drive o width altos; ap\xc3\xa1galo solo si ya limita en el master."), ButtonRole::power)
    {
        correlation.setTooltip (utf8 ("CORRELATION: parecido entre L y R. Cerca de +1 es seguro en mono; por debajo de 0 baja WIDTH, porque en el club o en un parlante de playa se perder\xc3\xad" "an elementos."));
        for (auto* c : std::initializer_list<juce::Component*> { &toneOn, &sunlight, &air, &widthOn, &width,
                                                                 &monoBass, &correlation, &limiter })
            addAndMakeVisible (c);
        setOpaque (true);
    }

    /** Editor timer, only while this tab is visible. */
    void refresh() { correlation.setValue (processor.getUiSnapshot().correlation.load (std::memory_order_relaxed)); }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getTheme();
        g.fillAll (theme.panel);
        g.setColour (theme.line);
        for (const int y : { firstLineY, secondLineY })
            g.fillRect (0, y, getWidth(), 1);
    }

    void resized() override
    {
        // Three bands: the switch of each on the left, what it does on the right.
        constexpr int grid = layout::grid, bandH = grid * 17, gap = grid * 3;
        auto r = getLocalBounds().withTrimmedTop (grid * 2);   // in line with the other pages
        const int side = panel::powerWidth;

        auto band = r.removeFromTop (bandH);
        toneOn.setBounds (band.removeFromLeft (side).removeFromTop (grid * 4));
        band.removeFromLeft (grid * 2);
        const int knobW = grid * 15;
        sunlight.setBounds (band.removeFromLeft (knobW));
        air.setBounds (band.removeFromLeft (knobW));
        firstLineY = r.removeFromTop (gap).getCentreY();

        band = r.removeFromTop (bandH);
        auto switches = band.removeFromLeft (side);
        widthOn.setBounds (switches.removeFromTop (grid * 4));
        switches.removeFromTop (grid);
        monoBass.setBounds (switches.removeFromTop (grid * 4));
        band.removeFromLeft (grid * 2);
        width.setBounds (band.removeFromLeft (knobW));
        correlation.setBounds (band.withTrimmedLeft (grid * 2).withSizeKeepingCentre (band.getWidth() - grid * 2, grid * 9));
        secondLineY = r.removeFromTop (gap).getCentreY();

        limiter.setBounds (r.removeFromTop (grid * 4).removeFromLeft (side));
    }

private:
    SunwaveAudioProcessor& processor;
    FlatToggle toneOn;
    ValueKnob sunlight, air;
    FlatToggle widthOn;
    ValueKnob width;
    FlatToggle monoBass, limiter;
    CorrelationMeter correlation;
    int firstLineY = 0, secondLineY = 0;
};

} // namespace sunwave::ui

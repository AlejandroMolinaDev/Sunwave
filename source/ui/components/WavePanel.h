#pragma once

#include "PluginProcessor.h"
#include "params/ParamIDs.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/FlatToggle.h"
#include "ui/components/OversamplingSelector.h"
#include "ui/components/Text.h"
#include "ui/components/ValueKnob.h"
#include "ui/components/WaveScope.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace sunwave::ui
{

/** WAVE tab: power, curve, oversampling, auto-gain, visor and knobs. */
class WavePanel final : public juce::Component
{
public:
    explicit WavePanel (SunwaveAudioProcessor& p)
        : power (p.getState(), params::id::waveOn, "WAVE",
                 utf8 ("WAVE: enciende o apaga el saturador (apagado no gasta CPU). Act\xc3\xadvalo para dar cuerpo y brillo a plucks, leads y bajos de reggaet\xc3\xb3n o tropical house.")),
          autoGain (p.getState(), params::id::waveAutoGain, "AUTO-GAIN",
                    utf8 ("AUTO-GAIN: compensa el volumen que a\xc3\xb1" "ade el saturador. D\xc3\xa9jalo activo para comparar el sonido sin enga\xc3\xb1" "arte; ap\xc3\xa1galo si quieres que el drive tambi\xc3\xa9n empuje el nivel en el drop.")),
          oversampling (p),
          scope (p),
          drive (p.getState(), params::id::waveDrive, "Drive",
                 utf8 ("DRIVE: cu\xc3\xa1nta saturaci\xc3\xb3n. Poco (3 a 6 dB) calienta un pluck tropical; mucho (12 dB o m\xc3\xa1s) hace que un lead o un 808 corte la mezcla de un dembow.")),
          symmetry (p.getState(), params::id::waveSymmetry, "Symmetry",
                    utf8 ("SYMMETRY: reparte arm\xc3\xb3nicos pares e impares. Mu\xc3\xa9velo del centro para un car\xc3\xa1" "cter m\xc3\xa1s org\xc3\xa1nico en marimbas y steel drums; al centro suena m\xc3\xa1s limpio.")),
          tone (p.getState(), params::id::waveTone, "Tone",
                utf8 ("TONE: filtro paso bajo tras la saturaci\xc3\xb3n (20 kHz = abierto). B\xc3\xa1jalo cuando el drive saque aspereza en plucks agudos o para un intro de reggaet\xc3\xb3n m\xc3\xa1s apagado.")),
          morph (p.getState(), params::id::waveMorph, "Morph",
                 utf8 ("MORPH: funde la curva elegida con Round. S\xc3\xba" "belo para suavizar Fold o Glass sin perder su color; \xc3\xbatil para automatizar la subida hacia el coro tropical.")),
          mix (p.getState(), params::id::waveMix, "Mix",
               utf8 ("WAVE MIX: mezcla entre la se\xc3\xb1" "al limpia y la saturada. B\xc3\xa1jalo para saturaci\xc3\xb3n en paralelo: conserva el golpe del pluck o del 808 y suma color debajo."))
    {
        const auto curveTip = utf8 ("CURVE: Warm (c\xc3\xa1lida, para plucks y voces), Round (suave, para bajos), Fold (agresiva, para leads de perreo), Glass (arm\xc3\xb3nicos de campana para el brillo tropical).");
        if (auto* choice = p.getState().getParameter (params::id::waveCurve))
            curve.addItemList (choice->getAllValueStrings(), 1);
        curve.setTooltip (curveTip);
        curveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            p.getState(), params::id::waveCurve, curve);
        scope.setTooltip (utf8 ("VISOR: a la izquierda la curva; a la derecha un ciclo de tu se\xc3\xb1" "al antes (IN) y despu\xc3\xa9s (OUT). \xc3\x9asalo para ver cu\xc3\xa1nto deforma el DRIVE tu pluck o bajo antes de decidir."));

        for (auto* c : std::initializer_list<juce::Component*> { &power, &curve, &oversampling, &autoGain, &scope,
                                                                 &drive, &symmetry, &tone, &morph, &mix })
            addAndMakeVisible (c);
        setOpaque (true);
    }

    WaveScope& getScope() noexcept { return scope; }

    /** Editor timer, only while this tab is visible. */
    void refresh()
    {
        oversampling.refresh();
        scope.update();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getTheme().background);
    }

    void resized() override
    {
        constexpr int grid = layout::grid;
        auto r = getLocalBounds();
        auto top = r.removeFromTop (grid * 4);
        power.setBounds (top.removeFromLeft (grid * 10));
        top.removeFromLeft (grid);
        curve.setBounds (top.removeFromLeft (grid * 15));
        top.removeFromLeft (grid);
        autoGain.setBounds (top.removeFromRight (grid * 13));
        top.removeFromRight (grid);
        oversampling.setBounds (top.removeFromRight (grid * 10));

        r.removeFromTop (grid);
        scope.setBounds (r.removeFromTop (grid * 16));
        r.removeFromTop (grid);

        const int columnW = r.getWidth() / 4;
        auto row = r.removeFromTop (grid * 10);
        for (auto* knob : { &drive, &symmetry, &tone, &morph })
            knob->setBounds (row.removeFromLeft (columnW));
        r.removeFromTop (grid);
        mix.setBounds (r.removeFromTop (grid * 10).removeFromLeft (columnW));
    }

private:
    FlatToggle power, autoGain;
    juce::ComboBox curve;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> curveAttachment;
    OversamplingSelector oversampling;
    WaveScope scope;
    ValueKnob drive, symmetry, tone, morph, mix;
};

} // namespace sunwave::ui

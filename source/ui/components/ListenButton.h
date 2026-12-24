#pragma once

#include "PluginProcessor.h"
#include "ui/components/Text.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sunwave::ui
{

/** LISTEN: records what is playing (up to 8 s) and writes its key into KEY and SCALE. */
class ListenButton final : public juce::TextButton
{
public:
    std::function<void (const juce::String&)> onMessage;

    explicit ListenButton (SunwaveAudioProcessor& p) : juce::TextButton ("LISTEN"), processor (p)
    {
        setTooltip (utf8 ("LISTEN: detecta la tonalidad. Reproduce tu progresi\xc3\xb3n, pulsa y espera unos segundos (o pulsa otra vez para terminar antes). Si no acierta, elige KEY y SCALE a mano."));
        onClick = [this]
        {
            auto& listener = processor.getKeyListener();
            if (listener.getState() == island::KeyListener::State::idle)
                listener.start();
            else
                finish();
            refresh();
        };
    }

    /** Editor timer. */
    void refresh()
    {
        auto& listener = processor.getKeyListener();
        if (listener.getState() == island::KeyListener::State::full)
            finish();
        const bool recording = listener.getState() == island::KeyListener::State::recording;
        setToggleState (recording, juce::dontSendNotification);
        setButtonText (recording ? juce::String (juce::roundToInt (100.0f * listener.progress())) + " %" : juce::String ("LISTEN"));
    }

private:
    void finish()
    {
        const auto key = processor.getKeyListener().finish();
        processor.applyDetectedKey (key);
        if (! onMessage)
            return;
        static constexpr const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        onMessage (key.root < 0 ? utf8 ("No se distingue una tonalidad: prueba con m\xc3\xa1s acordes o elige KEY a mano.")
                                : juce::String ("Tonalidad detectada: ") + names[key.root] + (key.minor ? " menor" : " mayor"));
    }

    SunwaveAudioProcessor& processor;
};

} // namespace sunwave::ui

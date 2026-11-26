#include "PluginEditor.h"

#include "params/ParamIDs.h"

namespace sunwave
{

namespace
{
    constexpr int timerHz = 30;

    const char* const idleFooter =
        "Sunwave \xc2\xb7 Fase 1 (fundaciones). Pasa el mouse sobre un control para ver qu\xc3\xa9 hace.";

    juce::String fromUtf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    /** Finds the first tooltip under the mouse, only inside `root` (other instances are ignored). */
    juce::String tooltipUnderMouse (const juce::Component& root)
    {
        auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
        if (c == nullptr || ! (c == &root || root.isParentOf (c)))
            return {};
        for (; c != nullptr && c != root.getParentComponent(); c = c->getParentComponent())
            if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
                if (const auto tip = client->getTooltip(); tip.isNotEmpty())
                    return tip;
        return {};
    }
} // namespace

SunwaveEditor::SunwaveEditor (SunwaveAudioProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      inputSlider (p.getState(), params::id::inputGain, "Input",
                   fromUtf8 ("INPUT: ganancia de entrada (\xe2\x88\x92" "24 a +24 dB). Ajusta el nivel que entra a Sunwave; "
                             "\xc3\xbasalo si tu synth llega muy bajo o muy fuerte antes de saturar con WAVE.")),
      mixSlider (p.getState(), params::id::mix, "Mix",
                 fromUtf8 ("MIX: mezcla global seca/procesada. 100 % = todo el efecto; 0 % = se\xc3\xb1" "al original exacta "
                           "(alineada con la latencia). B\xc3\xa1jalo para usar Sunwave en paralelo.")),
      outputSlider (p.getState(), params::id::outputGain, "Output",
                    fromUtf8 ("OUTPUT: ganancia de salida (\xe2\x88\x92" "24 a +24 dB). Iguala el volumen con el plugin "
                              "apagado para comparar de forma justa.")),
      inputMeter ("IN", p.getUiSnapshot().inputPeak),
      outputMeter ("OUT", p.getUiSnapshot().outputPeak)
{
    // Read the saved scale first: setResizeLimits() below triggers resized().
    const float savedScale = juce::jlimit (ui::layout::minScale, ui::layout::maxScale, processor.getUiScale());

    setLookAndFeel (&lookAndFeel);
    tooltipWindow.setLookAndFeel (&lookAndFeel);

    inputMeter.setTooltip (fromUtf8 ("Medidor de entrada (pico, dBFS). La marca roja indica clip."));
    outputMeter.setTooltip (fromUtf8 ("Medidor de salida (pico, dBFS). La marca roja indica clip."));
    hostInfo.setTooltip (fromUtf8 ("Lo que Sunwave recibe del DAW: tempo, posici\xc3\xb3n, MIDI y audio. "
                                   "Sirve para verificar la sincron\xc3\xad" "a en FL Studio."));

    for (auto* c : std::initializer_list<juce::Component*> { &inputSlider, &mixSlider, &outputSlider,
                                                             &inputMeter, &outputMeter, &hostInfo })
        content.addAndMakeVisible (c);
    addAndMakeVisible (content);

    idleFooterText = fromUtf8 (idleFooter);
    footerText = idleFooterText;

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (ui::layout::baseWidth * ui::layout::minScale),
                     juce::roundToInt (ui::layout::baseHeight * ui::layout::minScale),
                     juce::roundToInt (ui::layout::baseWidth * ui::layout::maxScale),
                     juce::roundToInt (ui::layout::baseHeight * ui::layout::maxScale));
    if (auto* sizeConstrainer = getConstrainer())
        sizeConstrainer->setFixedAspectRatio (ui::layout::aspect);

    setSize (juce::roundToInt (ui::layout::baseWidth * savedScale), juce::roundToInt (ui::layout::baseHeight * savedScale));
    constructed = true;

    updateHostInfo();
    startTimerHz (timerHz);
}

SunwaveEditor::~SunwaveEditor()
{
    stopTimer();
    tooltipWindow.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void SunwaveEditor::paint (juce::Graphics& g)
{
    g.fillAll (lookAndFeel.getTheme().background);
}

void SunwaveEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / static_cast<float> (ui::layout::baseWidth);
    content.setBounds (0, 0, ui::layout::baseWidth, ui::layout::baseHeight);
    content.setTransform (juce::AffineTransform::scale (scale));
    if (constructed)
        processor.setUiScale (scale);
}

void SunwaveEditor::Content::resized()
{
    using namespace ui::layout;
    auto r = getLocalBounds();
    owner.headerArea = r.removeFromTop (grid * 6);
    owner.footerArea = r.removeFromBottom (grid * 4);
    r.reduce (grid * 2, grid);

    auto left = r.removeFromLeft (r.getWidth() / 2 - grid);
    r.removeFromLeft (grid * 2);
    auto right = r;

    const int sliderW = grid * 10;
    const int meterW = grid * 6;
    owner.inputMeter.setBounds (left.removeFromLeft (meterW));
    left.removeFromLeft (grid);
    owner.inputSlider.setBounds (left.removeFromLeft (sliderW));
    left.removeFromLeft (grid);
    owner.mixSlider.setBounds (left.removeFromLeft (sliderW));
    left.removeFromLeft (grid);
    owner.outputSlider.setBounds (left.removeFromLeft (sliderW));
    left.removeFromLeft (grid);
    owner.outputMeter.setBounds (left.removeFromLeft (meterW));

    owner.hostInfo.setBounds (right);
}

void SunwaveEditor::Content::paint (juce::Graphics& g)
{
    const auto& theme = owner.lookAndFeel.getTheme();
    using namespace ui::layout;

    // Header: product name left, version / format / theme right.
    auto header = owner.headerArea.reduced (grid * 2, 0);
    g.setColour (theme.text);
    g.setFont (ui::type::bold (ui::type::large));
    g.drawText ("SUNWAVE", header, juce::Justification::centredLeft, false);
    g.setColour (theme.secondary);
    g.setFont (ui::type::regular (ui::type::medium));
    g.drawText (juce::String ("v") + SUNWAVE_VERSION_STRING + "   " + owner.processor.getFormatName()
                    + "   Theme: " + theme.name,
                header, juce::Justification::centredRight, false);
    g.setColour (theme.surface);
    g.fillRect (owner.headerArea.withTop (owner.headerArea.getBottom() - 1));

    // Footer: contextual description.
    g.fillRect (owner.footerArea.withHeight (1));
    g.setColour (theme.text);
    g.setFont (ui::type::regular (ui::type::medium));
    g.drawFittedText (owner.footerText, owner.footerArea.reduced (grid * 2, 0), juce::Justification::centredLeft, 1);
}

void SunwaveEditor::timerCallback()
{
    const int channels = processor.getTotalNumOutputChannels();
    inputMeter.setNumChannels (channels);
    outputMeter.setNumChannels (channels);
    inputMeter.tick();
    outputMeter.tick();
    updateHostInfo();
    updateFooter();
}

void SunwaveEditor::updateFooter()
{
    auto text = tooltipUnderMouse (*this);
    if (text.isEmpty())
        text = idleFooterText;
    if (text != footerText)
    {
        footerText = text;
        content.repaint (footerArea);
    }
}

juce::String SunwaveEditor::describeLayout() const
{
    const auto in = processor.getTotalNumInputChannels();
    const auto out = processor.getTotalNumOutputChannels();
    auto name = [] (int n) { return n == 1 ? juce::String ("Mono") : juce::String (fromUtf8 ("Est\xc3\xa9reo")); };
    return name (in) + fromUtf8 (" \xe2\x86\x92 ") + name (out);
}

void SunwaveEditor::updateHostInfo()
{
    const auto& s = processor.getUiSnapshot();
    const double bpm = s.bpm.load();
    const bool playing = s.playing.load();
    const bool hostPpqValid = s.hostPpqValid.load();
    // While stopped show where the host cursor is (the DSP keeps a free-running clock).
    const double ppq = playing || ! hostPpqValid ? s.ppq.load() : s.hostPpq.load();
    const int num = s.timeSigNumerator.load();
    const int den = s.timeSigDenominator.load();
    const double beatsPerBar = num * 4.0 / juce::jmax (1, den);
    const double barStart = playing ? s.barStartPpq.load() : std::floor (ppq / beatsPerBar + 1.0e-9) * beatsPerBar;

    const auto bar = static_cast<long long> (std::floor (barStart / beatsPerBar + 1.0e-6)) + 1;
    const double beatInBar = (ppq - barStart) * den / 4.0 + 1.0;

    std::vector<ui::HostInfoPanel::Row> rows;
    rows.push_back ({ "Sync", juce::String (bpm, 2) + " BPM   " + juce::String (num) + "/" + juce::String (den) });
    rows.push_back ({ "Transporte",
                      playing ? fromUtf8 ("Reproduciendo (PPQ del host)")
                              : fromUtf8 (hostPpqValid ? "Detenido (posici\xc3\xb3n del cursor)" : "Detenido (sin posici\xc3\xb3n del host)"),
                      playing });
    rows.push_back ({ fromUtf8 ("Posici\xc3\xb3n"),
                      fromUtf8 ("comp\xc3\xa1s ") + juce::String (bar) + "   tiempo " + juce::String (beatInBar, 2) });
    rows.push_back ({ "PPQ", juce::String (ppq, 3) });
    rows.push_back ({ "Loop / saltos",
                      fromUtf8 (s.looping.load() ? "loop activo" : "sin loop") + "   saltos: "
                          + juce::String (static_cast<juce::int64> (s.jumpCount.load())) });

    const int note = s.lastNote.load();
    if (note >= 0)
        rows.push_back ({ fromUtf8 ("\xc3\x9altima nota"),
                          juce::MidiMessage::getMidiNoteName (note, true, true, 5) + " (" + juce::String (note)
                              + ")   vel " + juce::String (s.lastVelocity.load()) + "   canal "
                              + juce::String (s.lastChannel.load()),
                          s.heldNotes.load() > 0 });
    else
        rows.push_back ({ fromUtf8 ("\xc3\x9altima nota"), fromUtf8 ("sin MIDI todav\xc3\xad" "a") });
    rows.push_back ({ "Notas", juce::String (s.heldNotes.load()) + " sostenidas   total "
                                   + juce::String (static_cast<juce::int64> (s.noteOnCount.load())) });
    rows.push_back ({ "Audio", juce::String (juce::roundToInt (s.sampleRate.load())) + " Hz   bloque "
                                   + juce::String (s.lastBlockSize.load()) + "   " + describeLayout() });
    rows.push_back ({ "Latencia", juce::String (processor.getLatencySamples()) + " muestras" });

    hostInfo.setRows (std::move (rows));
}

} // namespace sunwave

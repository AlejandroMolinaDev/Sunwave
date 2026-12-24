#include "PluginEditor.h"

#include "params/ParamIDs.h"
#include "ui/components/Text.h"

#include <cmath>

namespace sunwave
{

namespace
{
    constexpr int timerHz = 30;

    const char* const idleFooter =
        "Sunwave \xc2\xb7 Fase 3 (WAVE, BREEZE, TIDE, TONE, WIDTH). Pasa el mouse sobre un control para ver qu\xc3\xa9 hace.";

    juce::String fromUtf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    /** Stores `value` in the cache; returns true if it differs from what was there. */
    template <typename T>
    bool updateCache (std::optional<T>& cache, const T& value)
    {
        if (cache == value)
            return false;
        cache = value;
        return true;
    }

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
      outputMeter ("OUT", p.getUiSnapshot().outputPeak),
      hostButton ("HOST", false,
                  ui::utf8 ("HOST: tempo, posici\xc3\xb3n, MIDI y audio que llegan del DAW. \xc3\x81" "brelo cuando algo no vaya a tempo con tu dembow o para comprobar la latencia.")),
      waveButton ("WAVE", true,
                  ui::utf8 ("WAVE: saturador con visor. \xc3\x81" "brelo para dar cuerpo y brillo a plucks, leads y bajos tropicales o urbanos. El punto indica si est\xc3\xa1 encendido.")),
      breezeButton ("BREEZE", true,
                    ui::utf8 ("BREEZE: ensemble y cinta. \xc3\x81" "brelo para dar anchura y movimiento a pads, keys y plucks tropicales. El punto indica si est\xc3\xa1 encendido.")),
      tideButton ("TIDE", true,
                  ui::utf8 ("TIDE: movimiento al tempo del filtro, el volumen, el pan y el drive. \xc3\x81" "brelo para que tu synth respire con el dembow. El punto indica si est\xc3\xa1 encendido.")),
      toneWidthButton (ui::utf8 ("TONE \xc2\xb7 WIDTH"), true,
                       ui::utf8 ("TONE \xc2\xb7 WIDTH: color, brillo, anchura est\xc3\xa9reo y limitador. \xc3\x81" "brelo para los retoques finales del sonido. El punto indica si alguno est\xc3\xa1 encendido.")),
      wavePanel (p),
      breezePanel (p),
      tidePanel (p),
      toneWidthPanel (p),
      waveOnParam (p.getState().getRawParameterValue (params::id::waveOn)),
      breezeOnParam (p.getState().getRawParameterValue (params::id::breezeOn)),
      tideOnParam (p.getState().getRawParameterValue (params::id::tideOn)),
      toneOnParam (p.getState().getRawParameterValue (params::id::toneOn)),
      widthOnParam (p.getState().getRawParameterValue (params::id::widthOn))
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
                                                             &inputMeter, &outputMeter, &hostButton,
                                                             &waveButton, &breezeButton, &tideButton, &toneWidthButton })
        content.addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &hostInfo, &wavePanel, &breezePanel, &tidePanel, &toneWidthPanel })
        content.addChildComponent (c);

    hostButton.onClick = [this] { showTab (hostTab); };
    waveButton.onClick = [this] { showTab (waveTab); };
    breezeButton.onClick = [this] { showTab (breezeTab); };
    tideButton.onClick = [this] { showTab (tideTab); };
    toneWidthButton.onClick = [this] { showTab (toneWidthTab); };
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
    updatePowerDots();
    showTab (currentTab);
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

    auto left = r.removeFromLeft (grid * 46);   // meters + three sliders; the tabs take the rest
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

    auto tabs = right.removeFromTop (grid * 4);
    owner.hostButton.setBounds (tabs.removeFromLeft (grid * 7));
    tabs.removeFromLeft (grid);
    owner.waveButton.setBounds (tabs.removeFromLeft (grid * 10));
    tabs.removeFromLeft (grid);
    owner.breezeButton.setBounds (tabs.removeFromLeft (grid * 11));
    tabs.removeFromLeft (grid);
    owner.tideButton.setBounds (tabs.removeFromLeft (grid * 9));
    tabs.removeFromLeft (grid);
    owner.toneWidthButton.setBounds (tabs);
    right.removeFromTop (grid);

    owner.hostInfo.setBounds (right);
    owner.wavePanel.setBounds (right);
    owner.breezePanel.setBounds (right);
    owner.tidePanel.setBounds (right);
    owner.toneWidthPanel.setBounds (right);
}

void SunwaveEditor::Content::paint (juce::Graphics& g)
{
    const auto& theme = owner.lookAndFeel.getTheme();
    const auto& fonts = owner.lookAndFeel.getFonts();
    using namespace ui::layout;

    // Header: product name left, version / format / theme right.
    if (g.clipRegionIntersects (owner.headerArea))
    {
        auto header = owner.headerArea.reduced (grid * 2, 0);
        g.setColour (theme.text);
        g.setFont (fonts.largeBold);
        g.drawText ("SUNWAVE", header, juce::Justification::centredLeft, false);
        g.setColour (theme.secondary);
        g.setFont (fonts.mediumRegular);
        g.drawText (juce::String ("v") + SUNWAVE_VERSION_STRING + "   " + owner.processor.getFormatName()
                        + "   Theme: " + theme.name,
                    header, juce::Justification::centredRight, false);
        g.setColour (theme.surface);
        g.fillRect (owner.headerArea.withTop (owner.headerArea.getBottom() - 1));
    }

    // Footer: contextual description.
    if (g.clipRegionIntersects (owner.footerArea))
    {
        g.setColour (theme.surface);
        g.fillRect (owner.footerArea.withHeight (1));
        g.setColour (theme.text);
        g.setFont (fonts.mediumRegular);
        g.drawFittedText (owner.footerText, owner.footerArea.reduced (grid * 2, 0), juce::Justification::centredLeft, 2);
    }
}

void SunwaveEditor::timerCallback()
{
    // Meters tick even while hidden (a few atomics, cheap): it keeps draining the
    // peaks, so a re-shown window never displays a stale level or clip mark.
    const int channels = processor.getTotalNumOutputChannels();
    inputMeter.setNumChannels (channels);
    outputMeter.setNumChannels (channels);
    inputMeter.tick();
    outputMeter.tick();

    if (! isShowing())
        return;   // nobody can see the readouts or the footer

    updatePowerDots();
    refreshVisibleTab();
    updateFooter();
}

void SunwaveEditor::showTab (int index)
{
    currentTab = juce::jlimit (0, numTabs - 1, index);
    hostInfo.setVisible (currentTab == hostTab);
    wavePanel.setVisible (currentTab == waveTab);
    breezePanel.setVisible (currentTab == breezeTab);
    tidePanel.setVisible (currentTab == tideTab);
    toneWidthPanel.setVisible (currentTab == toneWidthTab);
    hostButton.setToggleState (currentTab == hostTab, juce::dontSendNotification);
    waveButton.setToggleState (currentTab == waveTab, juce::dontSendNotification);
    breezeButton.setToggleState (currentTab == breezeTab, juce::dontSendNotification);
    tideButton.setToggleState (currentTab == tideTab, juce::dontSendNotification);
    toneWidthButton.setToggleState (currentTab == toneWidthTab, juce::dontSendNotification);
    refreshVisibleTab();
}

void SunwaveEditor::refreshVisibleTab()
{
    if (currentTab == hostTab)
        updateHostInfo();
    else if (currentTab == waveTab)
        wavePanel.refresh();
    else if (currentTab == tideTab)
        tidePanel.refresh();
    else if (currentTab == toneWidthTab)
        toneWidthPanel.refresh();
}

void SunwaveEditor::updatePowerDots()
{
    const auto on = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed) > 0.5f; };
    waveButton.setPowered (on (waveOnParam));
    breezeButton.setPowered (on (breezeOnParam));
    tideButton.setPowered (on (tideOnParam));
    toneWidthButton.setPowered (on (toneOnParam) || on (widthOnParam));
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
    using Field = ui::HostInfoPanel::Field;

    const auto& s = processor.getUiSnapshot();
    auto& cache = hostInfoCache;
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

    if (updateCache (cache.sync, { bpm, num, den }))
        hostInfo.setRow (Field::sync, juce::String (bpm, 2) + " BPM   " + juce::String (num) + "/" + juce::String (den));

    if (updateCache (cache.transport, { playing, hostPpqValid }))
        hostInfo.setRow (Field::transport,
                         playing ? fromUtf8 ("Reproduciendo (PPQ del host)")
                                 : fromUtf8 (hostPpqValid ? "Detenido (posici\xc3\xb3n del cursor)" : "Detenido (sin posici\xc3\xb3n del host)"),
                         playing);

    if (updateCache (cache.position, { bar, beatInBar }))
        hostInfo.setRow (Field::position,
                         fromUtf8 ("comp\xc3\xa1s ") + juce::String (bar) + "   tiempo " + juce::String (beatInBar, 2));

    if (updateCache (cache.ppq, ppq))
        hostInfo.setRow (Field::ppq, juce::String (ppq, 3));

    const bool looping = s.looping.load();
    const std::uint32_t jumps = s.jumpCount.load();
    if (updateCache (cache.loop, { looping, jumps }))
        hostInfo.setRow (Field::loop,
                         fromUtf8 (looping ? "loop activo" : "sin loop") + "   saltos: "
                             + juce::String (static_cast<juce::int64> (jumps)));

    const int note = s.lastNote.load();
    const int velocity = s.lastVelocity.load();
    const int channel = s.lastChannel.load();
    const int held = s.heldNotes.load();
    if (updateCache (cache.lastNote, { note, velocity, channel, held > 0 }))
    {
        if (note >= 0)
            hostInfo.setRow (Field::lastNote,
                             juce::MidiMessage::getMidiNoteName (note, true, true, 5) + " (" + juce::String (note)
                                 + ")   vel " + juce::String (velocity) + "   canal " + juce::String (channel),
                             held > 0);
        else
            hostInfo.setRow (Field::lastNote, fromUtf8 ("sin MIDI todav\xc3\xad" "a"));
    }

    const std::uint32_t noteOns = s.noteOnCount.load();
    if (updateCache (cache.notes, { held, noteOns }))
        hostInfo.setRow (Field::notes, juce::String (held) + " sostenidas   total "
                                           + juce::String (static_cast<juce::int64> (noteOns)));

    const double sampleRate = s.sampleRate.load();
    const int blockSize = s.lastBlockSize.load();
    if (updateCache (cache.audio, { sampleRate, blockSize, processor.getTotalNumInputChannels(),
                                    processor.getTotalNumOutputChannels() }))
        hostInfo.setRow (Field::audio, juce::String (juce::roundToInt (sampleRate)) + " Hz   bloque "
                                           + juce::String (blockSize) + "   " + describeLayout());

    const int latency = processor.getLatencySamples();
    if (updateCache (cache.latency, latency))
        hostInfo.setRow (Field::latency, juce::String (latency) + " muestras");
}

} // namespace sunwave

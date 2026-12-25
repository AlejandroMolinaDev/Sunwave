#include "PluginEditor.h"

#include "params/ParamIDs.h"
#include "ui/components/Text.h"

#include <cmath>
#include <utility>

namespace sunwave
{

using ui::utf8;

namespace
{
    constexpr int timerHz = 30;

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

// ------------------------------------------------------------------ SyncReadout
SunwaveEditor::SyncReadout::SyncReadout (SunwaveAudioProcessor& p)
    : juce::Button ("Sync"), processor (p), tideOn (p.getState().getRawParameterValue (params::id::tideOn))
{
    setTooltip (utf8 ("SYNC: tempo que llega de tu DAW; la luz pulsa con TIDE. Pulsa para ver posici\xc3\xb3n, MIDI, audio y latencia si algo no va a tempo."));
}

void SunwaveEditor::SyncReadout::refresh()
{
    const auto& s = processor.getUiSnapshot();
    const double newBpm = s.bpm.load();
    const bool nowPlaying = s.playing.load();
    const int newLight = tideOn->load() > 0.5f ? juce::roundToInt (16.0f + 16.0f * juce::jlimit (-1.0f, 1.0f, processor.getTideValue())) : 0;
    if (! juce::exactlyEqual (newBpm, bpm) || nowPlaying != playing)
    {
        bpm = newBpm;
        playing = nowPlaying;
        tempo = juce::String (bpm, 1) + " BPM";
        repaint();
    }
    if (std::exchange (light, newLight) != newLight)
        repaint (dotArea());
}

void SunwaveEditor::SyncReadout::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto& laf = static_cast<ui::SunwaveLookAndFeel&> (getLookAndFeel());
    const auto& theme = laf.getTheme();
    const bool open = getToggleState();
    laf.fillRounded (g, getLocalBounds(), open ? theme.accent : (highlighted ? theme.hover : theme.surface));
    const auto rest = open ? theme.onAccent : theme.secondary;
    g.setColour (rest.interpolatedWith (open ? theme.onAccent : theme.accent, static_cast<float> (juce::jmax (0, light)) / 32.0f));
    g.fillEllipse (dotArea().toFloat());
    auto r = getLocalBounds().withTrimmedLeft (ui::layout::grid + 4);
    if (! g.clipRegionIntersects (r.withTrimmedRight (ui::layout::grid * 4)))
        return;   // only the light changed
    g.setColour (rest);
    g.setFont (laf.getFonts().smallBold);
    g.drawText ("SYNC", r.removeFromLeft (ui::layout::grid * 5), juce::Justification::centredLeft, false);
    g.setColour (open ? theme.onAccent : (playing ? theme.text : theme.secondary));
    g.setFont (laf.getFonts().mediumBold);
    g.drawText (tempo, r, juce::Justification::centredLeft, false);
}

// ------------------------------------------------------------------ SunwaveEditor
SunwaveEditor::SunwaveEditor (SunwaveAudioProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      summer (p.getState(), params::id::summer, "Summer",
               utf8 ("SUMMER: cu\xc3\xa1nto verano hay en total. Mueve a la vez ISLAND, BREEZE, TIDE, ECHO, SHORE y SEA sin cambiar el volumen. Automat\xc3\xadzalo hacia el drop; al 0 % los efectos desaparecen."), true),
      sunset (p.getState(), params::id::sunset, "Sunset",
               utf8 ("SUNSET: de mediod\xc3\xad" "a a atardecer. Al subir, todo se vuelve m\xc3\xa1s c\xc3\xa1lido, oscuro y lento. S\xc3\xba" "belo en versos y puentes; b\xc3\xa1jalo en el coro."), true),
      waveDrive (p.getState(), params::id::waveDrive, "Wave",
               utf8 ("WAVE (Drive): cu\xc3\xa1nta saturaci\xc3\xb3n. Necesita WAVE encendido en su pesta\xc3\xb1" "a.")),
      islandMix (p.getState(), params::id::islandMix, "Island",
               utf8 ("ISLAND (Mix): nivel de los resonadores tropicales. Necesita ISLAND encendido en su pesta\xc3\xb1" "a.")),
      tideDepth (p.getState(), params::id::tideDepth, "Tide",
               utf8 ("TIDE (Depth): cu\xc3\xa1nto movimiento al tempo, sobre todos sus destinos. Necesita TIDE encendido en su pesta\xc3\xb1" "a.")),
      mix (p.getState(), params::id::mix, "Mix",
               utf8 ("MIX: mezcla global. 100 % = todo el efecto; 0 % = tu sonido original exacto, alineado con la latencia. B\xc3\xa1jalo para usar Sunwave en paralelo.")),
      source (p.getState(), params::id::source, "Source",
               utf8 ("SOURCE: dile a Sunwave qu\xc3\xa9 le env\xc3\xad" "as (pluck, teclas, pad, lead, guitarra o voz) y ajusta por dentro cada efecto. No mueve tus perillas.")),
      scene (p.getState(), params::id::scene, "Scene",
               utf8 ("SCENE: un punto de partida completo, con m\xc3\xb3" "dulos y valores. Respeta tu tonalidad, tus ganancias y lo que hayas bloqueado con clic derecho.")),
      key (p.getState(), params::id::islandKey, "Key",
               utf8 ("KEY: tonalidad de tu canci\xc3\xb3n. ISLAND afina con ella sus resonadores. Usa LISTEN si no la sabes.")),
      scale (p.getState(), params::id::islandScale, "Scale",
               utf8 ("SCALE: escala de tu canci\xc3\xb3n. En reggaet\xc3\xb3n casi siempre es Minor; las pentat\xc3\xb3nicas nunca chocan con la voz.")),
      tuning (p.getState(), params::id::islandTuning, "Notes from",
               utf8 ("NOTES FROM: Follow sigue la melod\xc3\xad" "a de tu synth; Key usa tu tonalidad; MIDI toma las notas que env\xc3\xad" "es al plugin.")),
      listen (p),
      inputGain (p.getState(), params::id::inputGain, "Input",
               utf8 ("INPUT: ganancia de entrada. Ajusta el nivel antes de los efectos si tu synth llega muy bajo o muy fuerte.")),
      outputGain (p.getState(), params::id::outputGain, "Output",
               utf8 ("OUTPUT: ganancia de salida. Iguala el volumen con el plugin apagado para comparar de forma justa.")),
      inputMeter ("IN", p.getUiSnapshot().inputPeak),
      outputMeter ("OUT", p.getUiSnapshot().outputPeak),
      sync (p),
      wavePanel (p), islandPanel (p), breezePanel (p), tidePanel (p), echoPanel (p), shorePanel (p), seaPanel (p), tonePanel (p),
      browser (p),
      presetBar (p)
{
    setOpaque (true);   // paint() fills the whole window

    // Read the saved scale first: setResizeLimits() below triggers resized().
    const float savedScale = juce::jlimit (ui::layout::minScale, ui::layout::maxScale, processor.getUiScale());

    p.getPresets().settings().reload();
    p.getPresets().rescan();
    presetBar.refresh();
    lookAndFeel.setTheme (ui::themes::byName (p.getPresets().settings().theme()));
    setLookAndFeel (&lookAndFeel);
    tooltipWindow.setLookAndFeel (&lookAndFeel);

    struct TabInfo { const char* title; const char* power; juce::String tooltip; };
    const TabInfo info[numModuleTabs] {
        { "WAVE", params::id::waveOn, utf8 ("WAVE: saturador con visor. \xc3\x81" "brelo para dar cuerpo y brillo a plucks, leads y bajos. El punto indica si est\xc3\xa1 encendido.") },
        { "ISLAND", params::id::islandOn, utf8 ("ISLAND: resonadores que suenan a steel pan, marimba, kalimba o bamb\xc3\xba. \xc3\x81" "brelo para convertir cualquier pluck en un instrumento tropical. El punto indica si est\xc3\xa1 encendido.") },
        { "BREEZE", params::id::breezeOn, utf8 ("BREEZE: ensemble y cinta. \xc3\x81" "brelo para dar anchura y movimiento a pads, keys y plucks. El punto indica si est\xc3\xa1 encendido.") },
        { "TIDE", params::id::tideOn, utf8 ("TIDE: movimiento al tempo del filtro, el volumen, el paneo y el drive. \xc3\x81" "brelo para que tu synth respire con el dembow. El punto indica si est\xc3\xa1 encendido.") },
        { "ECHO", params::id::echoOn, utf8 ("ECHO: eco limpio, de cinta o dub. \xc3\x81" "brelo para llenar los huecos de una melod\xc3\xad" "a. El punto indica si est\xc3\xa1 encendido.") },
        { "SHORE", params::id::shoreOn, utf8 ("SHORE: reverb con cuatro lugares, de la playa abierta a la cueva. \xc3\x81" "brelo para situar tu sonido. El punto indica si est\xc3\xa1 encendido.") },
        { "SEA", params::id::seaOn, utf8 ("SEA: olas y viento generados. \xc3\x81" "brelo para intros, puentes y finales. El punto indica si est\xc3\xa1 encendido.") },
        { "TONE", params::id::toneOn, utf8 ("TONE: color, brillo, anchura est\xc3\xa9reo y limitador. \xc3\x81" "brelo para los retoques finales. El punto indica si est\xc3\xa1 encendido.") },
    };
    for (int i = 0; i < numModuleTabs; ++i)
    {
        const auto k = static_cast<size_t> (i);
        tabs[k] = std::make_unique<ui::TabButton> (info[i].title, i == 0 ? ui::TabButton::Place::first : (i == numModuleTabs - 1 ? ui::TabButton::Place::last : ui::TabButton::Place::middle), info[i].tooltip);
        tabs[k]->onClick = [this, i] { showTab (i); };
        powers[k].push_back (p.getState().getRawParameterValue (info[i].power));
        content.addAndMakeVisible (*tabs[k]);
    }
    powers[toneTab].push_back (p.getState().getRawParameterValue (params::id::widthOn));

    inputMeter.setTooltip (utf8 ("IN: nivel de entrada (pico). El cuadro del final se pone rojo si hay clip."));
    outputMeter.setTooltip (utf8 ("OUT: nivel de salida (pico). El cuadro del final se pone rojo si hay clip."));
    hostInfo.setTooltip (utf8 ("Lo que Sunwave recibe del DAW: tempo, posici\xc3\xb3n, MIDI y audio. Sirve para verificar la sincron\xc3\xad" "a."));
    sync.onClick = [this] { showTab (currentTab == hostTab ? tabBefore : hostTab); };

    // Picking the scene that is already selected applies it again. (Changes by the host or a project
    // are not picks: the processor decides whether those are to be applied.)
    scene.getBox().onPicked = [this] (int index) { processor.applyScene (index); };

    for (const auto& t : { ui::themes::sand(), ui::themes::nightSwim(), ui::themes::highContrast() })
        themeBox.addItem (t.name, themeBox.getNumItems() + 1);
    themeBox.setText (lookAndFeel.getTheme().name, juce::dontSendNotification);
    themeBox.setTooltip (utf8 ("THEME: colores de la ventana. Sand es claro, Night Swim es oscuro y High Contrast es para verlo desde lejos. Vale para todos tus proyectos."));
    themeBox.onChange = [this] { setTheme (themeBox.getText()); };

    presetBar.onBrowse = [this] { showTab (currentTab == presetsTab ? tabBefore : presetsTab); };
    presetBar.onChange = [this] { if (currentTab == presetsTab) browser.open(); };
    browser.onChange = [this] { const auto keep = std::exchange (presetBar.onChange, nullptr); presetBar.refresh(); presetBar.onChange = keep; };
    browser.onMessage = [this] (const juce::String& text) { showMessage (text); };
    listen.onMessage = [this] (const juce::String& text) { showMessage (text); };

    for (auto* c : std::initializer_list<juce::Component*> { &summer, &sunset, &waveDrive, &islandMix, &tideDepth, &mix, &source, &scene, &key, &scale,
                                                             &tuning, &listen, &inputGain, &outputGain, &inputMeter, &outputMeter, &sync, &themeBox, &presetBar })
        content.addAndMakeVisible (c);
    for (int i = 0; i < numTabs; ++i)
        content.addChildComponent (page (i));
    addAndMakeVisible (content);

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (ui::layout::baseWidth * ui::layout::minScale),
                     juce::roundToInt (ui::layout::baseHeight * ui::layout::minScale),
                     juce::roundToInt (ui::layout::baseWidth * ui::layout::maxScale),
                     juce::roundToInt (ui::layout::baseHeight * ui::layout::maxScale));
    if (auto* sizeConstrainer = getConstrainer())
        sizeConstrainer->setFixedAspectRatio (ui::layout::aspect);

    setSize (juce::roundToInt (ui::layout::baseWidth * savedScale), juce::roundToInt (ui::layout::baseHeight * savedScale));
    constructed = true;

    footerText = idleText();
    updateHostInfo();
    updatePowerDots();
    showTab (currentTab);
    sync.refresh();
    startTimerHz (timerHz);
}

SunwaveEditor::~SunwaveEditor()
{
    stopTimer();
    processor.getKeyListener().cancel();
    processor.cancelMidiLearn();
    tooltipWindow.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

juce::Component& SunwaveEditor::page (int index)
{
    juce::Component* const pages[numTabs] { &wavePanel, &islandPanel, &breezePanel, &tidePanel, &echoPanel, &shorePanel, &seaPanel, &tonePanel, &hostInfo, &browser };
    return *pages[juce::jlimit (0, numTabs - 1, index)];
}

void SunwaveEditor::setTheme (const juce::String& name)
{
    lookAndFeel.setTheme (ui::themes::byName (name));
    processor.getPresets().settings().setTheme (name);
    themeBox.setText (lookAndFeel.getTheme().name, juce::dontSendNotification);
    sendLookAndFeelChange();
    tooltipWindow.sendLookAndFeelChange();
    repaint();
}

void SunwaveEditor::paint (juce::Graphics& g)
{
    // Everything but the inside of the cards, which `content` paints: no pixel is filled twice.
    for (const auto& card : content.cards())
        g.excludeClipRegion (card.reduced (1, static_cast<int> (ui::shape::card)).toFloat().transformedBy (content.getTransform()).getLargestIntegerWithin());
    g.fillAll (lookAndFeel.getTheme().background);
}

void SunwaveEditor::resized()
{
    const float zoom = static_cast<float> (getWidth()) / static_cast<float> (ui::layout::baseWidth);
    content.setBounds (0, 0, ui::layout::baseWidth, ui::layout::baseHeight);
    content.setTransform (juce::AffineTransform::scale (zoom));
    if (constructed)
        processor.setUiScale (zoom);
}

SunwaveEditor::Content::Content (SunwaveEditor& o)
    : owner (o), version (juce::String ("v") + SUNWAVE_VERSION_STRING + "  " + o.processor.getFormatName())
{
    // A sun setting over two waves, 28 x 28.
    sun.addCentredArc (14.0f, 16.0f, 9.0f, 9.0f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    sun.closeSubPath();
    juce::Path swell;
    for (const float y : { 20.5f, 25.5f })
    {
        swell.startNewSubPath (2.0f, y);
        for (int i = 0; i < 3; ++i)
            swell.quadraticTo (6.0f + 8.0f * static_cast<float> (i), y + (i % 2 == 0 ? -3.5f : 3.5f), 10.0f + 8.0f * static_cast<float> (i), y);
    }
    juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (waves, swell);
}

void SunwaveEditor::Content::resized()
{
    using namespace ui::layout;
    auto& o = owner;
    auto r = getLocalBounds();
    o.headerArea = r.removeFromTop (grid * 6 + 4);
    o.footerArea = r.removeFromBottom (grid * 4 + 4);
    o.themeBox.setBounds (o.headerArea.withTrimmedRight (grid * 2).removeFromRight (grid * 17).withSizeKeepingCentre (grid * 17, grid * 4));
    o.presetBar.setBounds (o.headerArea.withSizeKeepingCentre (grid * 54, grid * 4));
    r.reduce (grid * 2, 0);
    leftCard = r.removeFromLeft (grid * 59 + 4);
    r.removeFromLeft (grid + 4);
    rightCard = r;

    // --- left, from the bottom up
    auto left = leftCard.reduced (grid * 2, grid + 4);
    auto divider = [&left] { return left.removeFromBottom (grid * 2).withSizeKeepingCentre (left.getWidth(), 1); };
    auto levels = left.removeFromBottom (grid * 9);
    o.inputGain.setBounds (levels.removeFromLeft (grid * 9));
    o.outputGain.setBounds (levels.removeFromRight (grid * 9));
    levels.reduce (grid * 2, 0);
    o.sync.setBounds (levels.removeFromTop (grid * 4));
    levels.removeFromTop (grid);
    o.inputMeter.setBounds (levels.removeFromTop (grid + 4));
    levels.removeFromTop (grid);
    o.outputMeter.setBounds (levels.removeFromTop (grid + 4));
    dividers[0] = divider();

    // Menus have a margin of half a grid step on each side: let it hang out of the column.
    auto keys = left.removeFromBottom (grid * 6).expanded (grid / 2, 0);
    o.key.setBounds (keys.removeFromLeft (grid * 10));
    o.scale.setBounds (keys.removeFromLeft (grid * 21));
    o.tuning.setBounds (keys.removeFromLeft (grid * 14));
    o.listen.setBounds (keys.withTrimmedTop (grid * 2).reduced (grid / 2, 0));
    left.removeFromBottom (grid);
    auto choices = left.removeFromBottom (grid * 6).expanded (grid / 2, 0);
    o.source.setBounds (choices.removeFromLeft (choices.getWidth() / 2));
    o.scene.setBounds (choices);
    dividers[1] = divider();

    const int sliderW = left.getWidth() / 6;
    left.setWidth (sliderW * 6);
    dividers[2] = { left.getX() + 2 * sliderW, left.getY() + grid * 3, 1, left.getHeight() - grid * 6 };
    dividers[3] = dividers[2].withX (left.getX() + 5 * sliderW);
    for (auto* s : { &o.summer, &o.sunset, &o.waveDrive, &o.islandMix, &o.tideDepth, &o.mix })
        s->setBounds (left.removeFromLeft (sliderW).reduced (1, 0));

    // --- right
    auto right = rightCard.reduced (grid + 4);
    auto path = right.removeFromTop (grid * 6);
    const int tabW = path.getWidth() / numModuleTabs;
    for (auto& tab : o.tabs)
        tab->setBounds (path.removeFromLeft (tabW));
    right.removeFromTop (grid / 2);
    for (int i = 0; i < numTabs; ++i)   // module pages start with the labels of their menus
        o.page (i).setBounds (i < numModuleTabs ? right : right.withTrimmedTop (grid));
    filledByChildren = { rightCard.reduced (grid + 4).withHeight (grid * 6), o.hostInfo.getBounds(), o.inputMeter.getBounds(), o.outputMeter.getBounds() };
}

void SunwaveEditor::Content::paint (juce::Graphics& g)
{
    const auto& laf = owner.lookAndFeel;
    const auto& theme = laf.getTheme();
    const auto& fonts = laf.getFonts();
    using namespace ui::layout;

    if (g.clipRegionIntersects (owner.headerArea))
    {
        auto header = owner.headerArea.reduced (grid * 2, 0);
        const auto mark = header.withWidth (30).withSizeKeepingCentre (30, 28);
        if (const ui::ScopedClip clip (g, mark); clip)
        {
            const auto place = juce::AffineTransform::translation (mark.getPosition().toFloat());
            g.setColour (theme.accent);
            g.fillPath (sun, place);
            g.setColour (theme.text);
            g.fillPath (waves, place);
        }
        g.setColour (theme.text);
        g.setFont (fonts.largeBold);
        g.drawText ("SUNWAVE", header.withTrimmedLeft (grid * 5), juce::Justification::centredLeft, false);
        g.setColour (theme.secondary);
        g.setFont (fonts.smallBold);
        g.drawText (version, header.withTrimmedRight (grid * 19), juce::Justification::centredRight, false);
    }
    if (g.clipRegionIntersects (leftCard) || g.clipRegionIntersects (rightCard))
    {
        const juce::Graphics::ScopedSaveState state (g);
        for (const auto& area : filledByChildren)
            if (g.clipRegionIntersects (area))
                g.excludeClipRegion (area);
        for (const auto& card : cards())
            if (g.clipRegionIntersects (card))
                laf.fillCard (g, card);
    }
    if (g.clipRegionIntersects (leftCard))
    {
        g.setColour (theme.line);
        for (const auto& line : dividers)
            g.fillRect (line);
    }
    if (g.clipRegionIntersects (owner.footerArea))
    {
        g.setColour (theme.text);
        g.setFont (fonts.mediumRegular);
        g.drawFittedText (owner.footerText, owner.footerArea.reduced (grid * 2, 0), juce::Justification::centredLeft, 2, 0.8f);
    }
}

void SunwaveEditor::timerCallback()
{
    // Meters tick even while hidden (a few atomics, cheap): it keeps draining the
    // peaks, so a re-shown window never displays a stale level or clip mark.
    inputMeter.setNumChannels (processor.getTotalNumInputChannels());
    outputMeter.setNumChannels (processor.getTotalNumOutputChannels());
    inputMeter.tick();
    outputMeter.tick();
    listen.refresh();   // finishes a recording even if the window is hidden

    if (! isShowing())
        return;   // nobody can see the readouts or the footer

    sync.refresh();
    updatePowerDots();
    refreshVisibleTab();
    const int marks = 2 * processor.getLocks().version() + (processor.isLearningAny() ? 1 : 0);
    if (std::exchange (shownMarks, marks) != marks)
        content.repaint();   // padlocks and MIDI marks
    presetBar.follow();   // scenes, project loads and automation change it from outside
    updateFooter();
}

void SunwaveEditor::showTab (int index)
{
    index = juce::jlimit (0, numTabs - 1, index);
    if (currentTab < numModuleTabs)
        tabBefore = currentTab;
    currentTab = index;
    if (index == presetsTab)
        browser.open();
    for (int i = 0; i < numTabs; ++i)
        page (i).setVisible (i == index);
    for (int i = 0; i < numModuleTabs; ++i)
        tabs[static_cast<size_t> (i)]->setToggleState (i == index, juce::dontSendNotification);
    sync.setToggleState (index == hostTab, juce::dontSendNotification);
    refreshVisibleTab();
}

void SunwaveEditor::refreshVisibleTab()
{
    switch (currentTab)
    {
        case waveTab:   wavePanel.refresh(); break;
        case islandTab: islandPanel.refresh(); break;
        case tideTab:   tidePanel.refresh(); break;
        case echoTab:   echoPanel.refresh(); break;
        case shoreTab:  shorePanel.refresh(); break;
        case seaTab:    seaPanel.refresh(); break;
        case toneTab:   tonePanel.refresh(); break;
        case hostTab:   updateHostInfo(); break;
        default: break;
    }
}

void SunwaveEditor::updatePowerDots()
{
    for (size_t i = 0; i < tabs.size(); ++i)
    {
        bool on = false;
        for (const auto* p : powers[i])
            on = on || p->load (std::memory_order_relaxed) > 0.5f;
        tabs[i]->setPowered (on);
    }
}

void SunwaveEditor::showMessage (const juce::String& text)
{
    message = text;
    messageTicks = 6 * timerHz;
    updateFooter();
}

/** With nothing under the mouse: the description of the preset, or of the scene. */
juce::String SunwaveEditor::idleText() const
{
    auto& presetManager = processor.getPresets();
    if (const auto text = presetManager.currentDescription(); text.isNotEmpty())
        return presetManager.currentName() + ": " + text;
    const int index = juce::roundToInt (processor.getState().getRawParameterValue (params::id::scene)->load());
    if (index >= 1 && index <= static_cast<int> (presets::factoryScenes().size()))
    {
        const auto& s = presets::factoryScenes()[static_cast<size_t> (index - 1)];
        return juce::String (s.name) + ": " + fromUtf8 (s.description);
    }
    return utf8 ("Elige una SCENE o un preset para empezar. Pasa el mouse sobre un control para ver qu\xc3\xa9 hace.");
}

void SunwaveEditor::updateFooter()
{
    auto text = messageTicks > 0 ? message : tooltipUnderMouse (*this);
    messageTicks = juce::jmax (0, messageTicks - 1);
    if (text.isEmpty())
        text = idleText();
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

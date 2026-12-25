#pragma once

#include "PluginProcessor.h"
#include "ui/SunwaveLookAndFeel.h"
#include "ui/components/PresetBar.h"
#include "ui/components/Text.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace sunwave::ui
{

/** Preset list with categories, search and favourites; saving, importing and exporting. */
class PresetBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    std::function<void()> onChange;                       // a preset was loaded or the list changed
    std::function<void (const juce::String&)> onMessage;  // results and errors, for the footer

    explicit PresetBrowser (SunwaveAudioProcessor& p) : presets (p.getPresets())
    {
        category.addItemList (presets::PresetManager::categories(), 1);
        category.setSelectedId (1, juce::dontSendNotification);
        category.onChange = [this] { updateList(); };
        category.setTooltip (utf8 ("CATEGOR\xc3\x8d" "A: filtra por tipo de sonido, tus favoritos (Favourites) o tus propios presets (User)."));
        search.setTooltip (utf8 ("BUSCAR: escribe parte del nombre o de la descripci\xc3\xb3n, por ejemplo \"cueva\", \"dembow\" o \"marimba\"."));
        search.onTextChange = [this] { updateList(); };
        nameField.setTooltip (utf8 ("NOMBRE: c\xc3\xb3mo se llamar\xc3\xa1 tu preset al guardarlo."));
        nameField.onReturnKey = [this] { save(); };
        saveButton.setTooltip (utf8 ("SAVE: guarda el sonido actual en Documentos/Sunwave/Presets. No guarda la tonalidad ni las ganancias, que son de cada canci\xc3\xb3n."));
        importButton.setTooltip (utf8 ("IMPORT: carga un archivo .sunwave y lo copia a tus presets."));
        exportButton.setTooltip (utf8 ("EXPORT: guarda el sonido actual en un archivo para compartirlo."));
        deleteButton.setTooltip (utf8 ("DELETE: mueve a la papelera el preset tuyo que est\xc3\xa1 seleccionado. Los de f\xc3\xa1" "brica no se borran."));
        saveButton.onClick = [this] { save(); };
        importButton.onClick = [this] { chooseImport(); };
        exportButton.onClick = [this] { chooseExport(); };
        deleteButton.onClick = [this] { removeSelected(); };
        list.setModel (this);
        list.setRowHeight (layout::grid * 3 + 4);
        for (auto* c : std::initializer_list<juce::Component*> { &category, &search, &list, &nameField, &saveButton, &importButton, &exportButton, &deleteButton })
            addAndMakeVisible (c);
        star = IconButton::star ({ -7.0f, -7.0f, 14.0f, 14.0f });
        juce::PathStrokeType (1.0f).createStrokedPath (hollowStar, star);
        setOpaque (true);
    }

    ~PresetBrowser() override { list.setModel (nullptr); }

    /** Call when it is shown: files may have changed meanwhile. */
    void open()
    {
        presets.settings().reload();
        presets.rescan();
        styleFields();
        nameField.setText (presets.current() >= 0 && presets.entries()[static_cast<size_t> (presets.current())].factory == nullptr ? presets.currentName() : juce::String(), false);
        updateList();
    }

    void lookAndFeelChanged() override { styleFields(); }

    void paint (juce::Graphics& g) override { g.fillAll (static_cast<SunwaveLookAndFeel&> (getLookAndFeel()).getTheme().panel); }

    void resized() override
    {
        constexpr int grid = layout::grid;
        auto r = getLocalBounds();
        auto top = r.removeFromTop (grid * 4);
        category.setBounds (top.removeFromLeft (grid * 24));
        top.removeFromLeft (grid);
        search.setBounds (top);
        r.removeFromTop (grid);
        auto bottom = r.removeFromBottom (grid * 4);
        r.removeFromBottom (grid);
        deleteButton.setBounds (bottom.removeFromRight (grid * 9));
        bottom.removeFromRight (grid / 2);
        exportButton.setBounds (bottom.removeFromRight (grid * 9));
        bottom.removeFromRight (grid / 2);
        importButton.setBounds (bottom.removeFromRight (grid * 9));
        bottom.removeFromRight (grid / 2);
        saveButton.setBounds (bottom.removeFromRight (grid * 7));
        bottom.removeFromRight (grid / 2);
        nameField.setBounds (bottom);
        list.setBounds (r);
    }

    juce::ListBox& getList() noexcept { return list; }
    juce::TextEditor& getSearch() noexcept { return search; }

private:
    void styleFields()
    {
        const auto* own = dynamic_cast<SunwaveLookAndFeel*> (&getLookAndFeel());
        if (own == nullptr)
            return;   // the window is closing and already gave its look back
        const auto& laf = *own;
        for (auto* e : { &search, &nameField })
        {
            e->applyFontToAllText (laf.getFonts().mediumRegular);
            e->applyColourToAllText (laf.getTheme().text);
            e->setIndents (layout::grid, (layout::grid * 4 - static_cast<int> (laf.getFonts().mediumRegular.getHeight())) / 2);
        }
        search.setTextToShowWhenEmpty (juce::String ("Buscar..."), laf.getTheme().secondary);
        nameField.setTextToShowWhenEmpty (juce::String ("Nombre..."), laf.getTheme().secondary);
        list.setColour (juce::ListBox::backgroundColourId, laf.getTheme().panel);
    }

    void updateList()
    {
        shown = presets.find (category.getText(), search.getText());
        list.updateContent();
        const auto it = std::find (shown.begin(), shown.end(), presets.current());
        if (it != shown.end())
            list.selectRow (static_cast<int> (it - shown.begin()), false, true);
        else
            list.deselectAllRows();
        list.repaint();
    }

    const presets::Entry& entry (int row) const { return presets.entries()[static_cast<size_t> (shown[static_cast<size_t> (row)])]; }
    bool valid (int row) const { return row >= 0 && row < static_cast<int> (shown.size()); }

    int getNumRows() override { return static_cast<int> (shown.size()); }
    juce::String getTooltipForRow (int row) override { return valid (row) ? entry (row).description : juce::String(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
    {
        if (! valid (row))
            return;
        const auto& laf = static_cast<SunwaveLookAndFeel&> (getLookAndFeel());
        const auto& theme = laf.getTheme();
        const auto& e = entry (row);
        const bool playing = shown[static_cast<size_t> (row)] == presets.current();
        if (playing)
            laf.fillRounded (g, juce::Rectangle<int> (width, height).reduced (0, 1).withTrimmedRight (layout::grid / 2), theme.accent, shape::small);
        auto r = juce::Rectangle<int> (width, height).reduced (layout::grid, 0);
        r.removeFromLeft (starWidth - layout::grid);
        const bool favourite = presets.settings().isFavourite (e.name);
        g.setColour (playing ? theme.onAccent : (favourite ? theme.accent : theme.secondary));
        g.fillPath (favourite ? star : hollowStar, juce::AffineTransform::translation (static_cast<float> (layout::grid) + 7.0f, 0.5f * static_cast<float> (height)));
        g.setColour (playing ? theme.onAccent : theme.secondary);
        g.setFont (laf.getFonts().smallBold);
        g.drawText (e.category, r.removeFromRight (layout::grid * 19), juce::Justification::centredRight, true);
        g.setColour (playing ? theme.onAccent : theme.text);
        g.setFont (laf.getFonts().mediumBold);
        g.drawText (e.name, r, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! valid (row))
            return;
        if (e.x < starWidth)
        {
            const auto name = entry (row).name;
            presets.settings().setFavourite (name, ! presets.settings().isFavourite (name));
            updateList();
            changed();
            return;
        }
        loadRow (row);
    }
    void returnKeyPressed (int row) override { loadRow (row); }

    void loadRow (int row)
    {
        if (! valid (row))
            return;
        if (! presets.load (shown[static_cast<size_t> (row)]))
            message (juce::Result::fail (juce::String ("No se pudo leer el preset.")), {});
        list.repaint();
        changed();
    }

    void save()
    {
        // Replacing a preset other than the one in use needs a second press.
        const auto wanted = nameField.getText().trim();
        if (presets.exists (wanted) && wanted != presets.currentName() && wanted != replacing)
        {
            replacing = wanted;
            message (juce::Result::fail (utf8 ("Ya tienes un preset con ese nombre: pulsa SAVE otra vez para reemplazarlo.")), {});
            return;
        }
        replacing.clear();
        const auto result = presets.save (nameField.getText());
        message (result, juce::String ("Guardado: ") + presets.currentName());
        if (result.wasOk())
            updateList();
        changed();
    }

    void chooseImport()
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String ("Importar preset de Sunwave"), presets.folder(), "*.sunwave");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<PresetBrowser> (this)] (const juce::FileChooser& c)
        {
            if (safe == nullptr || c.getResult() == juce::File())
                return;
            safe->message (safe->presets.importFile (c.getResult()), juce::String ("Importado: ") + c.getResult().getFileNameWithoutExtension());
            safe->updateList();
            safe->changed();
        });
    }

    void chooseExport()
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String ("Exportar preset de Sunwave"),
                                                       juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (presets.currentName() + ".sunwave"), "*.sunwave");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe = juce::Component::SafePointer<PresetBrowser> (this)] (const juce::FileChooser& c)
        {
            if (safe != nullptr && c.getResult() != juce::File())
                safe->message (safe->presets.exportTo (c.getResult()), juce::String ("Exportado: ") + c.getResult().getFileName());
        });
    }

    void removeSelected()
    {
        const int row = list.getSelectedRow();
        const auto name = valid (row) ? entry (row).name : juce::String();
        message (valid (row) ? presets.remove (shown[static_cast<size_t> (row)]) : juce::Result::fail (juce::String ("Elige primero un preset tuyo.")),
                 utf8 ("A la papelera: ") + name);
        updateList();
        changed();
    }

    void message (const juce::Result& result, const juce::String& success)
    {
        if (onMessage)
            onMessage (result.wasOk() ? success : result.getErrorMessage());
    }
    void changed()
    {
        if (onChange)
            onChange();
    }

    static constexpr int starWidth = layout::grid * 4;
    presets::PresetManager& presets;
    std::vector<int> shown;
    juce::String replacing;   // name waiting for the second press of SAVE
    juce::Path star, hollowStar;   // of the rows, centred on 0, 0
    juce::ComboBox category;
    juce::TextEditor search, nameField;
    juce::ListBox list;
    juce::TextButton saveButton { "SAVE" }, importButton { "IMPORT" }, exportButton { "EXPORT" }, deleteButton { "DELETE" };
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace sunwave::ui

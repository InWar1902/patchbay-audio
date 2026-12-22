#pragma once

#include "Catalogue.h"
#include "Look.h"
#include "ModuleIcons.h"
#include "PluginHost.h"
#include "ModuleFile.h"
#include <set>

// Panneau de gauche : modules et plugins ranges dans des dossiers (un par categorie). Clic sur un dossier = ouvrir / fermer.
// Double-clic = ajouter au centre du circuit ; glisser-deposer = ajouter a l'endroit voulu.

namespace pb
{
class LibraryPanel : public juce::Component, private juce::TextEditor::Listener
{
public:
    std::function<void (int)> onAdd;                // index : module du catalogue, ou pluginIndexBase + position dans la liste des plugins
    std::function<void()> onOpenPluginSettings;     // ligne "Ajouter des plugins..."
    std::function<void()> onCreateModule, onImportModule;      // lignes "Creer un module..." et "Importer un module..."
    std::function<void()> onOpenShop;               // ligne "Ouvrir la boutique..."
    std::function<void (int)> onModuleMenu;                    // clic droit sur un module cree (position dans PbLibrary)
    std::function<void()> onFoldersChanged;         // un dossier a ete ouvert ou ferme (pour s'en souvenir)

    LibraryPanel()
    {
        addAndMakeVisible (search);
        search.addListener (this);
        search.setFont (juce::Font (juce::FontOptions (13.5f)));
        search.setIndents (12, 7);
        search.setJustification (juce::Justification::centredLeft);
        search.setBorder (juce::BorderSize<int> (0));
        openFolders.insert ("made:mine");
        openFolders.insert ("made:shared");
        refreshTheme();
        rebuildRows();
    }

    void refreshPlugins() { rebuildRows(); }

    // Ouvre le dossier ou un module vient d'etre range.
    void revealCreated (bool shared)
    {
        openFolders.insert (shared ? "made:shared" : "made:mine");
        rebuildRows();
        if (onFoldersChanged)
            onFoldersChanged();
    }

    void scrollToEnd() { scrollY = 100000; clampScroll(); repaint(); }   // pour --snapshot

    void openAllPluginFolders()      // pour --snapshot
    {
        for (auto& d : PluginHost::get().plugins())
            openFolders.insert (pluginFolderKey (d));
        rebuildRows();
    }

    void openAllModuleFolders()      // pour --snapshot
    {
        for (int cat = 0; cat < numCategories; ++cat)
            openFolders.insert (moduleFolderKey (cat));
        rebuildRows();
    }

    // Dossiers ouverts, pour les reglages (identifiants independants de la langue).
    juce::String getOpenFolders() const
    {
        juce::StringArray a;
        for (auto& k : openFolders)
            a.add (k);
        return a.joinIntoString ("|");
    }

    void setOpenFolders (const juce::String& text)
    {
        openFolders.clear();
        for (auto& k : juce::StringArray::fromTokens (text, "|", {}))
            if (k.isNotEmpty())
                openFolders.insert (k);
        rebuildRows();
    }

    // Lignes affichees, pour l'auto-test : "[Dossier] n" ou "Module".
    juce::StringArray describeRows() const
    {
        juce::StringArray a;
        for (auto& r : rows)
            if (r.folder)                          a.add ("[" + r.text + "] " + juce::String (r.count));
            else if (! r.header && ! r.action && ! r.note) a.add (r.text);
        return a;
    }

    void setSearchText (const juce::String& s) { search.setText (s, false); rebuildRows(); }

    void refreshLanguage()
    {
        refreshTheme();
        rebuildRows();
    }

    void refreshTheme()
    {
        search.setTextToShowWhenEmpty (fr ("Chercher un module"), theme().textDim);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.03f), 0.0f, t.panel.darker (0.12f), (float) getHeight()));
        g.fillAll();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (getWidth() - 1, 0, 1, getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.fillRect (getWidth() - 2, 0, 1, getHeight());

        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (fr ("Modules"), 16, 10, getWidth() - 32, 26, juce::Justification::centredLeft);

        {
        juce::Graphics::ScopedSaveState rowsState (g);
        g.reduceClipRegion (0, listTop, getWidth(), getHeight() - listTop);   // la liste defile sous la barre de recherche
        g.setOrigin (0, -scrollY);

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& r = rows[(size_t) i];
            if (r.folder || r.action)
            {
                const auto row = juce::Rectangle<float> (8.0f, (float) r.y, (float) getWidth() - 18.0f, (float) r.h).reduced (0.0f, 1.0f);
                if (i == hover)
                {
                    g.setColour (t.accent.withAlpha (0.10f));
                    g.fillRoundedRectangle (row, 8.0f);
                }
                g.setColour (r.action ? t.accent : t.text.withAlpha (0.92f));
                if (r.action)
                {
                    g.setFont (juce::Font (juce::FontOptions (13.0f)));
                    g.drawText (juce::String (juce::CharPointer_UTF8 ("+  ")) + r.text, (int) row.getX() + 10, r.y, getWidth() - 40, r.h, juce::Justification::centredLeft);
                }
                else
                {
                    const bool open = openFolders.count (r.key) > 0 || search.getText().trim().isNotEmpty();
                    juce::Path chev;                                    // petite fleche : droite = ferme, bas = ouvert
                    const float cx = row.getX() + 14.0f, cy = row.getCentreY();
                    if (open) chev.addTriangle (cx - 4.0f, cy - 2.5f, cx + 4.0f, cy - 2.5f, cx, cy + 3.0f);
                    else      chev.addTriangle (cx - 2.5f, cy - 4.0f, cx - 2.5f, cy + 4.0f, cx + 3.0f, cy);
                    g.setColour (t.textDim);
                    g.fillPath (chev);

                    // dossier
                    const juce::Rectangle<float> fo (row.getX() + 26.0f, cy - 6.0f, 16.0f, 12.0f);
                    g.setColour (t.family[(size_t) r.family].withAlpha (0.85f));
                    g.fillRoundedRectangle (fo.withTrimmedTop (2.5f), 2.5f);
                    g.fillRoundedRectangle (fo.withHeight (5.0f).withWidth (7.0f), 1.8f);

                    g.setColour (t.text.withAlpha (0.92f));
                    g.setFont (juce::Font (juce::FontOptions (13.5f)));
                    g.drawFittedText (r.text, (int) row.getX() + 50, r.y, getWidth() - 92, r.h, juce::Justification::centredLeft, 1, 0.85f);
                    g.setColour (t.textDim);
                    g.setFont (juce::Font (juce::FontOptions (11.5f)));
                    g.drawText (juce::String (r.count), (int) row.getRight() - 40, r.y, 30, r.h, juce::Justification::centredRight);
                }
            }
            else if (r.note)
            {
                g.setColour (t.textDim);
                g.setFont (juce::Font (juce::FontOptions (12.0f)));
                g.drawFittedText (r.text, 36, r.y, getWidth() - 52, r.h, juce::Justification::centredLeft, 2, 0.9f);
            }
            else if (r.header)
            {
                g.setColour (t.textDim.withAlpha (0.9f));
                g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.09f));
                g.drawText (upperFr (r.text), 16, r.y, getWidth() - 32, r.h, juce::Justification::bottomLeft);
                g.setColour (juce::Colours::white.withAlpha (0.05f));
                g.fillRect (16, r.y + r.h + 1, getWidth() - 32, 1);
            }
            else
            {
                const auto row = juce::Rectangle<float> (8.0f, (float) r.y, (float) getWidth() - 18.0f, (float) r.h).reduced (0.0f, 1.0f);
                if (i == hover)
                {
                    g.setGradientFill (juce::ColourGradient (t.accent.withAlpha (0.16f), row.getX(), 0.0f,
                                                             t.accent.withAlpha (0.05f), row.getRight(), 0.0f, false));
                    g.fillRoundedRectangle (row, 8.0f);
                    g.setColour (t.accent.withAlpha (0.28f));
                    g.drawRoundedRectangle (row.reduced (0.5f), 8.0f, 1.0f);
                }
                const float ind = 14.0f;                 // decale : range dans son dossier
                drawModuleChip (g, iconKind (r.index), r.family, { row.getX() + 7.0f + ind, row.getCentreY() - 11.0f, 22.0f, 22.0f }, chipColour (r.index));
                g.setColour (i == hover ? t.text : t.text.withAlpha (0.88f));
                g.setFont (juce::Font (juce::FontOptions (13.5f)));
                g.drawText (r.text, (int) (row.getX() + 38.0f + ind), r.y, getWidth() - 62 - (int) ind, r.h, juce::Justification::centredLeft, true);
            }
        }

        }

        if (contentEnd + 8 < getHeight() - 50)     // la phrase d'aide n'apparait que s'il reste de la place
        {
            g.setColour (t.textDim.withAlpha (0.85f));
            g.setFont (11.0f);
            g.drawFittedText (fr ("Ouvre un dossier, puis double-clique ou glisse un module dans le circuit."),
                              16, getHeight() - 50, getWidth() - 32, 40, juce::Justification::topLeft, 3);
        }
    }

    void resized() override
    {
        search.setBounds (12, 44, getWidth() - 24, 30);
        clampScroll();
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scrollY -= juce::roundToInt (w.deltaY * 140.0f);
        clampScroll();
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int r = rowAt (e.y);
        if (r != hover) { hover = r; repaint(); }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hover = -1;
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        pressed = rowAt (e.y);
        dragging = false;

        if (pressed >= 0)
        {
            const auto r = rows[(size_t) pressed];
            if (r.folder)
            {
                pressed = -1;
                if (e.getNumberOfClicks() % 2 == 0)      // double-clic : compte pour un seul clic (sinon le dossier se refermerait)
                    return;
                if (openFolders.count (r.key) > 0) openFolders.erase (r.key); else openFolders.insert (r.key);
                rebuildRows();
                if (onFoldersChanged)
                    onFoldersChanged();
            }
            else if (r.action)
            {
                pressed = -1;
                auto& callback = r.key == "create" ? onCreateModule : r.key == "import" ? onImportModule : r.key == "shop" ? onOpenShop : onOpenPluginSettings;
                if (callback)
                    callback();
            }
            else if (e.mods.isPopupMenu())
            {
                pressed = -1;
                if (r.index >= communityIndexBase && onModuleMenu)
                    onModuleMenu (r.index - communityIndexBase);
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (pressed < 0 || dragging || e.getDistanceFromDragStart() < 6)
            return;

        dragging = true;
        const auto& r = rows[(size_t) pressed];
        if (r.folder || r.action)
            return;
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            container->startDragging (juce::var (r.index), this, juce::ScaledImage (makeDragImage (r.text, iconKind (r.index), r.family, chipColour (r.index))), false);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int r = rowAt (e.y);
        if (r >= 0 && onAdd && ! rows[(size_t) r].folder && ! rows[(size_t) r].action)
            onAdd (rows[(size_t) r].index);
    }

private:
    static constexpr int listTop = 80;
    int scrollY = 0, contentEnd = 0;

    struct Row
    {
        bool header;
        juce::String text;
        int index;
        Family family;
        int y, h;
        bool folder = false, action = false;   // dossier (clic = ouvrir / fermer) ; ligne d'action
        bool note = false;                     // petit texte dans un dossier vide
        juce::String key;                      // identifiant du dossier (ne depend pas de la langue)
        int count = 0;
    };

    static const PbLibraryEntry* created (int index)
    {
        const auto& l = PbLibrary::get().entries();
        const int i = index - communityIndexBase;
        return i >= 0 && i < (int) l.size() ? &l[(size_t) i] : nullptr;
    }
    static juce::Colour chipColour (int index) { auto* e = created (index); return e != nullptr ? e->module.colour : juce::Colour(); }
    static juce::String iconKind (int index)
    {
        if (auto* e = created (index))
            return e->module.icon;
        return builtInKind (index);
    }
    static juce::String builtInKind (int index) { return index >= 0 && index < (int) catalogue().size() ? catalogue()[(size_t) index].id : "plugin"; }
    static juce::String moduleFolderKey (int cat) { return "mod:" + juce::String (juce::CharPointer_UTF8 (categoryNames()[cat])); }
    static juce::String pluginFolderKey (const juce::PluginDescription& d) { return "plug:" + pluginCategoryKey (d); }

    // Renvoie l'index de la ligne "module" sous la souris, ou -1.
    int rowAt (int mouseY) const
    {
        if (mouseY < listTop)
            return -1;
        const int y = mouseY + scrollY;
        for (int i = 0; i < (int) rows.size(); ++i)
            if (! rows[(size_t) i].header && ! rows[(size_t) i].note && y >= rows[(size_t) i].y && y < rows[(size_t) i].y + rows[(size_t) i].h)
                return i;
        return -1;
    }

    void rebuildRows()
    {
        rows.clear();
        const auto filter = search.getText().trim();
        int y = 84;

        const bool searching = filter.isNotEmpty();

        // Modules : un dossier par categorie, tries par nom
        for (int cat = 0; cat < numCategories; ++cat)
        {
            const auto folderName = fr (categoryNames()[cat]);
            std::vector<int> ids;
            for (int i : modulesInCategory (cat))
                if (! searching || fr (catalogue()[(size_t) i].name).containsIgnoreCase (filter) || folderName.containsIgnoreCase (filter))
                    ids.push_back (i);

            if (ids.empty())
                continue;

            Row f { false, folderName, -1, catalogue()[(size_t) ids.front()].family, y, 32 };
            f.folder = true;
            f.key = moduleFolderKey (cat);
            f.count = (int) ids.size();
            rows.push_back (f);
            y += 32;

            if (searching || openFolders.count (f.key) > 0)
                for (int i : ids)
                {
                    const auto& info = catalogue()[(size_t) i];
                    rows.push_back ({ false, fr (info.name), i, info.family, y, 34 });
                    y += 34;
                }
        }

        // Modules crees (fichiers .pbmodule)
        {
            const auto& mine = PbLibrary::get().entries();
            std::vector<int> ids;                                   // resultats de recherche, ou tout
            for (int i = 0; i < (int) mine.size(); ++i)
                if (! searching || mine[(size_t) i].module.name.containsIgnoreCase (filter) || mine[(size_t) i].module.author.containsIgnoreCase (filter))
                    ids.push_back (i);

            if (! searching || ! ids.empty())
            {
                rows.push_back ({ true, fr ("Modules créés"), -1, Family::fx, y, 30 });
                y += 36;
            }
            auto action = [&] (const juce::String& text, const char* key)
            {
                Row a { false, text, -1, Family::fx, y, 30 };
                a.action = true;
                a.key = key;
                rows.push_back (a);
                y += 30;
            };
            if (! searching)
            {
                action (fr ("Créer un module…"), "create");
                action (fr ("Ouvrir la boutique…"), "shop");
            }
            for (bool shared : { false, true })
            {
                Row f { false, shared ? fr ("Boutique et partagés") : fr ("Mes modules"), -1, shared ? Family::tools : Family::fx, y, 32 };
                f.folder = true;
                f.key = shared ? "made:shared" : "made:mine";
                for (int i : ids)
                    f.count += mine[(size_t) i].shared == shared ? 1 : 0;
                if (searching && f.count == 0)
                    continue;
                rows.push_back (f);
                y += 32;
                if (! searching && openFolders.count (f.key) == 0)
                    continue;
                for (int i : ids)
                    if (mine[(size_t) i].shared == shared)
                    {
                        rows.push_back ({ false, mine[(size_t) i].module.name, communityIndexBase + i, Family::fx, y, 34 });
                        y += 34;
                    }
                if (f.count == 0)
                {
                    Row n { false, shared ? fr ("Vide. Va voir la boutique !") : fr ("Vide. Crée ton premier module !"), -1, Family::fx, y, 34 };
                    n.note = true;
                    rows.push_back (n);
                    y += 34;
                }
            }
            if (! searching)
                action (fr ("Importer un module…"), "import");
        }

        // Plugins VST3 : un dossier par categorie
        {
            const auto& list = PluginHost::get().plugins();
            const bool filtering = filter.isNotEmpty();

            std::vector<std::pair<juce::String, std::vector<int>>> groups;
            for (int i = 0; i < (int) list.size(); ++i)
            {
                const auto cat = fr (pluginCategoryKey (list[(size_t) i]).toRawUTF8());
                if (filtering && ! list[(size_t) i].name.containsIgnoreCase (filter) && ! cat.containsIgnoreCase (filter)
                    && ! list[(size_t) i].manufacturerName.containsIgnoreCase (filter))
                    continue;
                if (groups.empty() || groups.back().first != cat)
                    groups.push_back ({ cat, {} });
                groups.back().second.push_back (i);
            }

            if (! filtering || ! groups.empty())
            {
                rows.push_back ({ true, "Plugins", -1, Family::plugin, y, 30 });
                y += 36;

                if (list.empty())
                {
                    Row a { false, fr ("Ajouter des plugins…"), -1, Family::plugin, y, 34 };
                    a.action = true;
                    rows.push_back (a);
                    y += 34;
                }

                for (auto& [cat, ids] : groups)
                {
                    Row f { false, cat, -1, Family::plugin, y, 32 };
                    f.folder = true;
                    f.key = pluginFolderKey (list[(size_t) ids.front()]);
                    f.count = (int) ids.size();
                    rows.push_back (f);
                    y += 32;

                    if (filtering || openFolders.count (f.key) > 0)
                        for (int i : ids)
                        {
                            rows.push_back ({ false, list[(size_t) i].name, pluginIndexBase + i, Family::plugin, y, 34 });
                            y += 34;
                        }
                }
            }
        }

        contentEnd = y;
        clampScroll();
        hover = -1;
        repaint();
    }

    void clampScroll() { scrollY = juce::jlimit (0, juce::jmax (0, contentEnd + 12 - getHeight()), scrollY); }

    void textEditorTextChanged (juce::TextEditor&) override { rebuildRows(); }

    static juce::Image makeDragImage (const juce::String& text, const juce::String& kind, Family fam, juce::Colour custom)
    {
        constexpr int w = 190, h = 40, m = 6;
        juce::Image img (juce::Image::ARGB, w, h, true);
        juce::Graphics g (img);
        const juce::Rectangle<float> r ((float) m, (float) m - 2.0f, (float) w - 2.0f * m, (float) h - 2.0f * m + 2.0f);
        drawSoftShadow (g, r, 9.0f, 5.0f, 0.5f, juce::Colours::black, 2.0f);
        g.setGradientFill (juce::ColourGradient::vertical (theme().node.brighter (0.12f).withAlpha (0.97f), r.getY(),
                                                           theme().node.withAlpha (0.97f), r.getBottom()));
        g.fillRoundedRectangle (r, 9.0f);
        drawModuleChip (g, kind, fam, { r.getX() + 5.0f, r.getCentreY() - 10.0f, 20.0f, 20.0f }, custom);
        g.setColour (theme().text);
        g.setFont (juce::Font (juce::FontOptions (13.5f)));
        g.drawText (text, (int) r.getX() + 32, (int) r.getY(), (int) r.getWidth() - 38, (int) r.getHeight(), juce::Justification::centredLeft);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
        return img;
    }

    juce::TextEditor search;
    std::set<juce::String> openFolders;
    std::vector<Row> rows;
    int hover = -1, pressed = -1;
    bool dragging = false;
};

} // namespace pb

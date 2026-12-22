#pragma once

#include "Catalogue.h"
#include "Look.h"
#include "Help.h"
#include "ModuleFile.h"

// Fenetre "Guide des modules" : liste a gauche, explication a droite (a quoi ca sert, comment s'en servir, chaque reglage).

namespace pb
{
class HelpDocView : public juce::Component
{
public:
    void setEntry (const HelpEntry& h)
    {
        const auto& t = theme();
        const auto font = [] (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); };

        text.clear();
        text.setLineSpacing (3.0f);
        text.append (fr (h.title) + "\n", font (24.0f, true), t.text);
        text.append ("\n", font (6.0f), t.text);
        text.append (fr (h.summary) + "\n", font (14.5f), t.text.withAlpha (0.92f));

        auto heading = [&] (const char* s)
        {
            text.append ("\n", font (8.0f), t.text);
            text.append (upperFr (fr (s)) + "\n", font (11.5f, true), t.accent);
            text.append ("\n", font (4.0f), t.text);
        };

        if (! h.steps.empty())
        {
            heading ("Comment s'en servir");
            int n = 1;
            for (auto* s : h.steps)
            {
                text.append (juce::String (n++) + ".  ", font (14.0f, true), t.accent);
                text.append (fr (s) + "\n", font (14.0f), t.text.withAlpha (0.92f));
                text.append ("\n", font (3.0f), t.text);
            }
        }

        if (! h.params.empty())
        {
            heading ("Chaque élément");
            for (auto& p : h.params)
            {
                text.append (fr (p.name), font (14.0f, true), t.text);
                text.append ("   " + fr (p.text) + "\n", font (14.0f), t.text.withAlpha (0.85f));
                text.append ("\n", font (3.0f), t.text);
            }
        }

        if (! h.tips.empty())
        {
            heading ("Conseils et valeurs de départ");
            for (auto* s : h.tips)
            {
                text.append (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2")) + "  ", font (14.0f, true), t.accent);
                text.append (fr (s) + "\n", font (14.0f), t.text.withAlpha (0.92f));
                text.append ("\n", font (3.0f), t.text);
            }
        }

        layoutFor (getWidth());
    }

    void layoutFor (int width)
    {
        const int w = juce::jmax (200, width);
        layout.createLayout (text, (float) (w - 2 * margin));
        setSize (w, juce::roundToInt (layout.getHeight()) + 2 * margin);
    }

    void paint (juce::Graphics& g) override
    {
        layout.draw (g, juce::Rectangle<float> ((float) margin, (float) margin, (float) (getWidth() - 2 * margin), (float) (getHeight() - margin)));
    }

private:
    static constexpr int margin = 24;
    juce::AttributedString text;
    juce::TextLayout layout;
};

//==============================================================================
// Liste de gauche : toutes les fiches, reunies par rubrique. Posee dans une zone qui defile (voir HelpContent).
class HelpList : public juce::Component
{
public:
    std::function<void (int)> onSelect;      // position dans helpEntries()

    // Recalcule les lignes (langue, largeur) et la hauteur totale.
    void layoutFor (int width)
    {
        rows.clear();
        const auto& all = helpEntries();
        std::vector<bool> done (all.size(), false);
        float y = 0.0f;

        for (size_t i = 0; i < all.size(); ++i)
        {
            if (done[i])
                continue;
            y += 30.0f;                      // titre de la rubrique, au-dessus de sa premiere fiche
            const auto group = fr (all[i].group);
            for (size_t k = i; k < all.size(); ++k)
                if (! done[k] && fr (all[k].group) == group)
                {
                    done[k] = true;
                    rows.push_back ({ (int) k, { 8.0f, y, (float) width - 18.0f, 32.0f } });
                    y += 34.0f;
                }
        }
        setSize (width, juce::roundToInt (y) + 12);
        repaint();
    }

    void setSelected (int entry) { selected = entry; repaint(); }

    juce::Rectangle<int> areaOf (int entry) const
    {
        for (auto& r : rows)
            if (r.entry == entry)
                return r.area.getSmallestIntegerContainer();
        return {};
    }

    int getNumRows() const { return (int) rows.size(); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        juce::String lastGroup;
        for (auto& row : rows)
        {
            const int i = row.entry;
            const auto& h = helpEntries()[(size_t) i];
            const auto r = row.area;

            if (fr (h.group) != lastGroup)
            {
                lastGroup = fr (h.group);
                g.setColour (t.textDim.withAlpha (0.9f));
                g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.09f));
                g.drawText (upperFr (lastGroup), 16, (int) r.getY() - 26, getWidth() - 32, 22, juce::Justification::bottomLeft);
            }

            const bool sel = i == selected, hov = i == hover;
            if (sel || hov)
            {
                g.setGradientFill (juce::ColourGradient (t.accent.withAlpha (sel ? 0.22f : 0.12f), r.getX(), 0.0f,
                                                         t.accent.withAlpha (sel ? 0.08f : 0.04f), r.getRight(), 0.0f, false));
                g.fillRoundedRectangle (r, 8.0f);
                if (sel)
                {
                    g.setColour (t.accent.withAlpha (0.35f));
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
                }
            }

            const juce::Rectangle<float> chip (r.getX() + 7.0f, r.getCentreY() - 11.0f, 22.0f, 22.0f);
            const int idx = findModuleIndex (h.kind);
            if (idx >= 0)
            {
                drawModuleChip (g, h.kind, catalogue()[(size_t) idx].family, chip);
            }
            else if (juce::String (h.kind) == "pbmodule")
            {
                drawModuleChip (g, h.kind, Family::fx, chip, PbModule().colour);
            }
            else if (juce::String (h.kind) == "plugin")
            {
                drawModuleChip (g, h.kind, Family::plugin, chip);
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (t.accent.brighter (0.2f), chip.getX(), chip.getY(), t.accent.darker (0.3f), chip.getRight(), chip.getBottom(), false));
                g.fillRoundedRectangle (chip, 6.5f);
                g.setColour (juce::Colours::white.withAlpha (0.95f));
                g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
                g.drawText ("i", chip, juce::Justification::centred);
            }

            g.setColour (sel ? t.text : t.text.withAlpha (0.88f));
            g.setFont (juce::Font (juce::FontOptions (13.5f)));
            g.drawText (fr (h.title), (int) r.getX() + 38, (int) r.getY(), getWidth() - 62, (int) r.getHeight(), juce::Justification::centredLeft);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int r = entryAt (e.position);
        if (r != hover) { hover = r; repaint(); }
    }

    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int r = entryAt (e.position);
        if (r >= 0 && onSelect)
            onSelect (r);
    }

private:
    struct Row { int entry; juce::Rectangle<float> area; };

    int entryAt (juce::Point<float> p) const
    {
        for (auto& r : rows)
            if (r.area.contains (p))
                return r.entry;
        return -1;
    }

    std::vector<Row> rows;
    int selected = -1, hover = -1;
};

//==============================================================================
class HelpContent : public juce::Component
{
public:
    HelpContent()
    {
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&doc, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (listView);
        listView.setViewedComponent (&list, false);
        listView.setScrollBarsShown (true, false);
        list.onSelect = [this] (int entry) { select (helpEntries()[(size_t) entry].kind); };
        select ("general");
    }

    void select (const juce::String& kind)
    {
        for (size_t i = 0; i < helpEntries().size(); ++i)
            if (kind == helpEntries()[i].kind)
            {
                selected = (int) i;
                doc.setEntry (helpEntries()[i]);
                viewport.setViewPosition (0, 0);
                list.setSelected (selected);
                resized();
                showSelectedRow();
                repaint();
                return;
            }
    }

    void refreshTheme()
    {
        if (selected >= 0)
            doc.setEntry (helpEntries()[(size_t) selected]);
        resized();
        repaint();
    }

    // Pour l'auto-test
    int getNumRows() const { return list.getNumRows(); }
    int hiddenListHeight() const { return list.getHeight() - listView.getMaximumVisibleHeight(); }
    bool isRowVisible (const juce::String& kind) const
    {
        for (size_t i = 0; i < helpEntries().size(); ++i)
            if (kind == helpEntries()[i].kind)
                return listView.getViewArea().contains (list.areaOf ((int) i));
        return false;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.window);

        const auto side = juce::Rectangle<int> (0, 0, listW, getHeight());
        g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.03f), 0.0f, t.panel.darker (0.12f), (float) getHeight()));
        g.fillRect (side);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (listW - 1, 0, 1, getHeight());

        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (fr ("Guide"), 16, 10, listW - 32, 26, juce::Justification::centredLeft);

    }

    void resized() override
    {
        viewport.setBounds (listW, 0, getWidth() - listW, getHeight());
        doc.layoutFor (viewport.getWidth() - viewport.getScrollBarThickness());

        listView.setBounds (0, listTop, listW - 1, juce::jmax (0, getHeight() - listTop));
        list.layoutFor (listView.getWidth() - listView.getScrollBarThickness());
    }

private:
    static constexpr int listW = 240, listTop = 40;

    // Fait defiler la liste juste assez pour montrer la fiche choisie.
    void showSelectedRow()
    {
        const auto row = list.areaOf (selected);
        const auto view = listView.getViewArea();
        if (row.isEmpty() || view.isEmpty())
            return;
        if (row.getY() < view.getY())
            listView.setViewPosition (0, juce::jmax (0, row.getY() - 34));      // avec le titre de la rubrique
        else if (row.getBottom() > view.getBottom())
            listView.setViewPosition (0, row.getBottom() + 12 - view.getHeight());
    }

    juce::Viewport viewport, listView;
    HelpDocView doc;
    HelpList list;
    int selected = -1;
};

//==============================================================================
class HelpWindow : public juce::DocumentWindow
{
public:
    HelpWindow() : DocumentWindow (fr ("Guide des modules"), theme().window, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new HelpContent(), false);
        setResizable (true, true);
        setResizeLimits (640, 400, 1600, 1200);
        centreWithSize (900, 640);
    }

    void closeButtonPressed() override { setVisible (false); }

    void showEntry (const juce::String& kind)
    {
        setBackgroundColour (theme().window);
        setName (fr ("Guide des modules"));
        if (auto* c = dynamic_cast<HelpContent*> (getContentComponent()))
        {
            c->refreshTheme();
            c->select (kind);
        }
        setVisible (true);
        toFront (true);
    }
};

} // namespace pb

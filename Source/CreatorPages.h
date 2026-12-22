#pragma once

#include "CreatorModel.h"
#include "Help.h"
#include <juce_gui_extra/juce_gui_extra.h>

// Pages "Le son" et "Le code" de la fenetre de creation, et le catalogue de briques.
// Les pages ne changent jamais la liste des blocs elles-memes : elles le demandent (Edit), et la fenetre refait les pages ensuite.

namespace pb
{
//==============================================================================
// Un bloc dans la page "Le son" : son nom, ses boutons d'action et tous ses reglages.
class BlockCard : public juce::Component
{
public:
    std::function<void()> onValue;                   // un reglage a bouge
    std::function<void()> onToggleOpen;
    std::function<void()> onUp, onDown, onRemove, onCode;

    BlockCard (CreatorModel& m, int blockIndex, bool startOpen) : model (m), index (blockIndex), open (startOpen)
    {
        const auto& b = model.module.blocks[(size_t) index];
        for (auto* g : { &up, &down, &code, &remove })
            addAndMakeVisible (g);
        up.setVisible (model.canReorder() && model.module.blocks.size() > 1);
        down.setVisible (up.isVisible());
        up.setEnabled (index > 0);
        down.setEnabled (index + 1 < (int) model.module.blocks.size());
        code.setVisible (isScriptBlock (b.kind));
        up.onClick = [this] { if (onUp) onUp(); };
        down.onClick = [this] { if (onDown) onDown(); };
        remove.onClick = [this] { if (onRemove) onRemove(); };
        code.onClick = [this] { if (onCode) onCode(); };

        power.setToggleState (! b.off, juce::dontSendNotification);
        power.setTitle (fr ("Activer cette brique"));
        power.setTooltip (fr ("Activer cette brique"));
        power.onClick = [this] { model.setOff (index, ! power.getToggleState()); repaint(); if (onValue) onValue(); };
        addAndMakeVisible (power);

        for (int i = 0; i < (int) model.rows.size(); ++i)
            if (model.rows[(size_t) i].block == index)
                addLine (i);
        setOpen (open);
    }

    bool isOpen() const { return open; }
    void setOpen (bool o)
    {
        open = o;
        for (auto* l : lines)
        {
            l->eye.setVisible (open);
            if (l->slider != nullptr) l->slider->setVisible (open);
            if (l->combo != nullptr)  l->combo->setVisible (open);
        }
    }

    int heightFor (int width) const
    {
        const int cols = columnsFor (width);
        return headerH + (open && ! lines.isEmpty() ? ((lines.size() + cols - 1) / cols) * rowH + 12 : 0);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const auto& b = model.module.blocks[(size_t) index];
        const auto r = getLocalBounds().toFloat();
        g.setColour (t.node.withAlpha (b.off ? 0.45f : 0.9f));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (t.nodeBorder.withAlpha (0.5f));
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

        juce::Path chev;
        const float cx = 17.0f, cy = headerH * 0.5f;
        if (open) chev.addTriangle (cx - 4.0f, cy - 2.5f, cx + 4.0f, cy - 2.5f, cx, cy + 3.0f);
        else      chev.addTriangle (cx - 2.5f, cy - 4.0f, cx - 2.5f, cy + 4.0f, cx + 3.0f, cy);
        g.setColour (t.textDim);
        g.fillPath (chev);
        drawBlockChip (g, b.kind, { 30.0f, cy - 13.0f, 26.0f, 26.0f });
        g.setColour (t.text.withAlpha (b.off ? 0.5f : 1.0f));
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (juce::String (index + 1) + ".  " + blockName (b.kind, b.code), 66, 0, juce::jmax (40, buttonsLeft - 74), headerH, juce::Justification::centredLeft, true);

        if (! open)
            return;
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        for (auto* l : lines)
        {
            const auto& row = model.rows[(size_t) l->row];
            g.setColour (row.mode != CreatorModel::hidden ? t.text : t.text.withAlpha (0.7f));
            g.drawFittedText (row.param->getName (32), l->label, juce::Justification::centredLeft, 1, 0.75f);
        }
    }

    void resized() override
    {
        int x = getWidth() - 10;
        auto place = [&] (juce::Component& c, int w) { if (c.isVisible()) { x -= w; c.setBounds (x, (headerH - 26) / 2, w, 26); x -= 2; } };
        place (remove, 28);
        place (down, 28);
        place (up, 28);
        place (code, 28);
        x -= 4;
        x -= 38;
        power.setBounds (x, (headerH - 22) / 2, 38, 22);
        buttonsLeft = x;

        const int cols = columnsFor (getWidth()), w = (getWidth() - 24) / cols;
        for (int i = 0; i < lines.size(); ++i)
        {
            auto r = juce::Rectangle<int> (12 + (i % cols) * w, headerH + (i / cols) * rowH, w, rowH).reduced (4, 3);
            lines[i]->eye.setBounds (r.removeFromLeft (26).withSizeKeepingCentre (26, 24));
            r.removeFromLeft (4);
            lines[i]->label = r.removeFromLeft (juce::jlimit (84, 130, w / 3));
            r.removeFromLeft (4);
            if (lines[i]->slider != nullptr) lines[i]->slider->setBounds (r);
            if (lines[i]->combo != nullptr)  lines[i]->combo->setBounds (r.reduced (0, 1));
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.y < headerH && ! e.mouseWasDraggedSinceMouseDown() && onToggleOpen)
            onToggleOpen();
    }

private:
    static constexpr int headerH = 44, rowH = 34;
    static int columnsFor (int width) { return width >= 620 ? 2 : 1; }

    struct Line
    {
        int row = 0;
        GlyphButton eye { fr ("Montrer ce réglage sur le module"), "M0.9 8C4 2.6 12 2.6 15.1 8C12 13.4 4 13.4 0.9 8Z", "M5.6 8C5.6 4.8 10.4 4.8 10.4 8C10.4 11.2 5.6 11.2 5.6 8Z" };
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        juce::Rectangle<int> label;
    };

    void addLine (int rowIndex)
    {
        auto* l = lines.add (new Line());
        l->row = rowIndex;
        auto& row = model.rows[(size_t) rowIndex];
        l->eye.setClickingTogglesState (true);
        l->eye.setToggleState (row.mode != CreatorModel::hidden, juce::dontSendNotification);
        l->eye.onClick = [this, l]
        {
            if (! model.setShown (l->row, l->eye.getToggleState()))
                l->eye.setToggleState (false, juce::dontSendNotification);
            repaint();
            if (onValue) onValue();
        };
        addAndMakeVisible (l->eye);

        auto changed = [this, l] (float pos)
        {
            auto& r = model.rows[(size_t) l->row];
            r.current = pos;
            r.groupStart = pos;
            if (onValue) onValue();
        };
        const auto* choice = dynamic_cast<juce::AudioParameterChoice*> (row.param);
        if (choice != nullptr || isChoiceParam (*row.param))
        {
            l->combo = std::make_unique<juce::ComboBox>();
            l->combo->addItemList (choice != nullptr ? choice->choices : juce::StringArray { fr ("Non"), fr ("Oui") }, 1);
            const int last = juce::jmax (1, l->combo->getNumItems() - 1);
            l->combo->setSelectedItemIndex (juce::roundToInt (row.current * (float) last), juce::dontSendNotification);
            l->combo->onChange = [l, last, changed] { changed ((float) l->combo->getSelectedItemIndex() / (float) last); };
            l->combo->setTitle (row.param->getName (32));
            addAndMakeVisible (*l->combo);
            return;
        }

        l->slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
        auto& s = *l->slider;
        auto* p = row.param;
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 74, 24);
        s.setRange (0.0, 1.0);
        s.textFromValueFunction = [p] (double v) { return positionText (*p, (float) v); };
        s.valueFromTextFunction = [p] (const juce::String& t) { return (double) p->convertTo0to1 (t.replaceCharacter (',', '.').getFloatValue()); };
        s.setValue (row.current, juce::dontSendNotification);
        s.updateText();
        s.setDoubleClickReturnValue (true, (double) p->getDefaultValue());
        s.setScrollWheelEnabled (false);
        s.setTitle (p->getName (32));
        s.onValueChange = [l, changed] { changed ((float) l->slider->getValue()); };
        addAndMakeVisible (s);
    }

    CreatorModel& model;
    const int index;
    bool open;
    int buttonsLeft = 200;
    GlyphButton up { fr ("Monter"), "M3 10L8 5L13 10" }, down { fr ("Descendre"), "M3 6L8 11L13 6" },
                code { fr ("Voir et modifier le code"), "M4.8 4L1.2 8L4.8 12M11.2 4L14.8 8L11.2 12M9.4 2.4L6.6 13.6" },
                remove { fr ("Retirer"), "M2 4H14M6 4V2H10V4M3.6 4L4.4 14.4H11.6L12.4 4M6.6 7V11.6M9.4 7V11.6" };
    juce::ToggleButton power;
    juce::OwnedArray<Line> lines;
};

//==============================================================================
// Page "Le son" : les briques du module, dans l'ordre ou le son les traverse. Vide au depart : trois facons de commencer.
class SoundPage : public juce::Component
{
public:
    std::function<void()> onChange;                          // valeur modifiee
    std::function<void()> onPick, onWriteCode, onFromCircuit;
    std::function<void (int from, int to)> onMove;
    std::function<void (int)> onRemove, onShowCode;
    std::function<void()> onLayout;                          // la hauteur a change

    explicit SoundPage (CreatorModel& m) : model (m)
    {
        for (auto* b : { &addBrick, &addCode })
        {
            addChildComponent (b);
            b->getProperties().set ("primary", b == &addBrick);
        }
        addBrick.setButtonText (fr ("+  Ajouter une brique"));
        addCode.setButtonText (fr ("+  Ajouter du code"));
        addBrick.onClick = [this] { if (onPick) onPick(); };
        addCode.onClick = [this] { if (onWriteCode) onWriteCode(); };
        rebuild();
    }

    void rebuild()
    {
        cards.clear();
        const int n = (int) model.module.blocks.size();
        openCards.resize ((size_t) n, true);
        for (int i = 0; i < n; ++i)
        {
            auto* c = cards.add (new BlockCard (model, i, openCards[(size_t) i]));
            c->onValue = [this] { if (onChange) onChange(); };
            c->onUp = [this, i] { if (onMove) onMove (i, i - 1); };
            c->onDown = [this, i] { if (onMove) onMove (i, i + 1); };
            c->onRemove = [this, i] { if (onRemove) onRemove (i); };
            c->onCode = [this, i] { if (onShowCode) onShowCode (i); };
            c->onToggleOpen = [this, i, c]
            {
                openCards[(size_t) i] = ! openCards[(size_t) i];
                c->setOpen (openCards[(size_t) i]);
                if (onLayout) onLayout();
            };
            addAndMakeVisible (c);
        }
        addBrick.setVisible (n > 0);
        addCode.setVisible (n > 0);
        repaint();
    }

    // Garde les fiches ouvertes ou fermees quand la liste change.
    void noteAdded()                { openCards.push_back (true); }
    void noteRemoved (int i)        { if (i < (int) openCards.size()) openCards.erase (openCards.begin() + i); }
    void noteMoved (int a, int b)   { if (juce::jmax (a, b) < (int) openCards.size() && juce::jmin (a, b) >= 0) { const bool x = openCards[(size_t) a]; openCards[(size_t) a] = openCards[(size_t) b]; openCards[(size_t) b] = x; } }
    void closeAll()                 { std::fill (openCards.begin(), openCards.end(), false); rebuild(); }

    void layoutFor (int width)
    {
        const int w = juce::jmax (420, width);
        if (cards.isEmpty())
        {
            setSize (w, 420);
            return;
        }
        int y = 6;
        for (auto* c : cards)
        {
            const int h = c->heightFor (w - 40);
            c->setBounds (20, y, w - 40, h);
            y += h + 18;                                     // la fleche entre deux briques
        }
        addBrick.setBounds (20, y, 210, 34);
        addCode.setBounds (240, y, 190, 34);
        setSize (w, y + 52);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        for (int i = 0; i + 1 < cards.size(); ++i)           // sens du son
            if (model.canReorder())
            {
                const float x = 20.0f + 22.0f, y = (float) cards[i]->getBottom() + 4.0f;
                juce::Path p;
                p.addTriangle (x - 5.0f, y + 3.0f, x + 5.0f, y + 3.0f, x, y + 9.5f);
                g.setColour (t.accent.withAlpha (0.7f));
                g.fillPath (p);
            }
        if (! cards.isEmpty())
            return;

        for (int i = 0; i < 3; ++i)
        {
            const auto r = startRect (i).toFloat();
            g.setColour (t.node.withAlpha (i == hover ? 1.0f : 0.8f));
            g.fillRoundedRectangle (r, 12.0f);
            g.setColour (i == hover ? t.accent : t.nodeBorder.withAlpha (0.6f));
            g.drawRoundedRectangle (r.reduced (0.75f), 12.0f, i == hover ? 1.6f : 1.0f);
            static const char* const icon[] = { "puzzle", "code", "pbmodule" };
            static const juce::uint32 col[] = { 0xff8b5cf6, 0xff475569, 0xff2ec4b6 };
            static const char* const title[] = { "Assembler des briques", "Écrire du code", "Partir de mon circuit" };
            static const char* const text[] = { "Le plus simple : choisis des effets tout prêts, empile-les et règle-les. Plus de 60 briques, aucun code.",
                                                "Le plus libre : décris le son toi-même, ligne par ligne. Des exemples et une aide sont à côté.",
                                                "Reprend les effets déjà branchés dans ton circuit, avec leurs réglages." };
            drawModuleChip (g, icon[i], Family::fx, { r.getX() + 18.0f, r.getCentreY() - 23.0f, 46.0f, 46.0f }, juce::Colour (col[i]));
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (16.5f, juce::Font::bold)));
            g.drawText (fr (title[i]), startRect (i).withTrimmedLeft (84).withTrimmedRight (14).withHeight (46).translated (0, 10), juce::Justification::centredLeft);
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawFittedText (fr (text[i]), startRect (i).withTrimmedLeft (84).withTrimmedRight (14).withTrimmedTop (48).withTrimmedBottom (8), juce::Justification::topLeft, 3);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (startAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = startAt (e.getPosition());
        if (i == 0 && onPick)        onPick();
        if (i == 1 && onWriteCode)   onWriteCode();
        if (i == 2 && onFromCircuit) onFromCircuit();
    }

private:
    juce::Rectangle<int> startRect (int i) const { return { 20, 8 + i * 124, getWidth() - 40, 108 }; }
    int startAt (juce::Point<int> p) const
    {
        for (int i = 0; i < 3 && cards.isEmpty(); ++i)
            if (startRect (i).contains (p))
                return i;
        return -1;
    }
    void setHover (int h)
    {
        if (h == hover)
            return;
        hover = h;
        setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }

    CreatorModel& model;
    juce::OwnedArray<BlockCard> cards;
    std::vector<bool> openCards;
    juce::TextButton addBrick, addCode;
    int hover = -1;
};

//==============================================================================
// Catalogue des briques : recherche, rubriques a gauche, vignettes a droite. Couvre la page tant qu'il est ouvert.
class BrickPicker : public juce::Component, private juce::TextEditor::Listener
{
public:
    std::function<void (const juce::String& kind)> onPick;
    std::function<void()> onClose;

    BrickPicker()
    {
        for (auto& b : scriptBricks())
            items.push_back ({ b.id, fr (b.name), fr (b.help), juce::String (juce::CharPointer_UTF8 (b.group)) });
        for (auto& c : catalogue())
            if (isAllowedBlock (c.id))
            {
                auto* h = findHelp (c.id);
                items.push_back ({ c.id, fr (c.name), h != nullptr ? juce::String (juce::CharPointer_UTF8 (h->summary)) : juce::String(), juce::String (juce::CharPointer_UTF8 (brickGroupOf (c))) });
            }
        std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.name.compareNatural (b.name) < 0; });

        search.setFont (juce::Font (juce::FontOptions (14.0f)));
        search.setIndents (12, 7);
        search.setTextToShowWhenEmpty (fr ("Chercher une brique : écho, robot, graves…"), theme().textDim);
        search.addListener (this);
        search.onEscapeKey = [this] { close(); };
        addAndMakeVisible (search);
        closeButton.onClick = [this] { close(); };
        addAndMakeVisible (closeButton);
        viewport.setViewedComponent (&grid, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        grid.owner = this;
        setOpaque (true);
        filter();
    }

    int numShown() const { return (int) shown.size(); }
    int numItems() const { return (int) items.size(); }
    void setGroup (int g) { group = g; filter(); }
    void setSearch (const juce::String& s) { search.setText (s, false); filter(); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.window);
        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
        g.drawText (fr ("Choisis une brique"), 22, 14, getWidth() - 80, 30, juce::Justification::centredLeft);
        for (int i = 0; i <= (int) brickGroups().size(); ++i)
        {
            const auto r = groupRect (i).toFloat();
            const bool sel = i == group;
            if (sel || i == hoverGroup)
            {
                g.setColour (t.accent.withAlpha (sel ? 0.18f : 0.08f));
                g.fillRoundedRectangle (r, 7.0f);
            }
            if (i > 0)
            {
                g.setColour (brickColour (juce::String (juce::CharPointer_UTF8 (brickGroups()[(size_t) i - 1]))));
                g.fillEllipse (r.getX() + 9.0f, r.getCentreY() - 4.5f, 9.0f, 9.0f);
            }
            g.setColour (t.text.withAlpha (sel ? 1.0f : 0.85f));
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawFittedText (i == 0 ? fr ("Tout") : fr (brickGroups()[(size_t) i - 1]), groupRect (i).withTrimmedLeft (26).withTrimmedRight (4), juce::Justification::centredLeft, 1, 0.8f);
        }
        if (shown.empty())
        {
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawText (fr ("Aucune brique ne correspond."), viewport.getBounds().withHeight (60), juce::Justification::centred);
        }
    }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 46, 14, 30, 30);
        search.setBounds (22, 54, getWidth() - 44, 32);
        viewport.setBounds (groupW + 14, 96, getWidth() - groupW - 14, getHeight() - 96);
        grid.layout (viewport.getWidth() - viewport.getScrollBarThickness());
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = groupAt (e.getPosition()); if (h != hoverGroup) { hoverGroup = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hoverGroup = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { const int h = groupAt (e.getPosition()); if (h >= 0) { setGroup (h); viewport.setViewPosition (0, 0); } }

private:
    static constexpr int groupW = 172;
    struct Item { juce::String kind, name, help, group; };

    struct Grid : juce::Component
    {
        BrickPicker* owner = nullptr;
        int hover = -1, columns = 2;

        void layout (int width)
        {
            columns = width >= 700 ? 3 : 2;
            setSize (width, ((owner->numShown() + columns - 1) / columns) * 84 + 16);
            repaint();
        }
        juce::Rectangle<int> tile (int i) const
        {
            const int w = (getWidth() - 20) / columns;
            return juce::Rectangle<int> (6 + (i % columns) * w, 4 + (i / columns) * 84, w, 84).reduced (4);
        }
        int at (juce::Point<int> p) const
        {
            for (int i = 0; i < owner->numShown(); ++i)
                if (tile (i).contains (p))
                    return i;
            return -1;
        }
        void paint (juce::Graphics& g) override
        {
            const auto& t = theme();
            for (int i = 0; i < owner->numShown(); ++i)
            {
                const auto r = tile (i);
                if (! g.getClipBounds().intersects (r))
                    continue;
                const auto& it = owner->items[(size_t) owner->shown[(size_t) i]];
                g.setColour (t.node.withAlpha (i == hover ? 1.0f : 0.75f));
                g.fillRoundedRectangle (r.toFloat(), 9.0f);
                if (i == hover)
                {
                    g.setColour (t.accent);
                    g.drawRoundedRectangle (r.toFloat().reduced (0.75f), 9.0f, 1.5f);
                }
                drawBlockChip (g, it.kind, { (float) r.getX() + 10.0f, (float) r.getY() + 11.0f, 32.0f, 32.0f });
                g.setColour (t.text);
                g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
                g.drawFittedText (it.name, r.withTrimmedLeft (52).withTrimmedRight (8).withHeight (24).translated (0, 6), juce::Justification::centredLeft, 1, 0.8f);
                g.setColour (t.textDim);
                g.setFont (juce::Font (juce::FontOptions (12.0f)));
                g.drawFittedText (it.help, r.withTrimmedLeft (52).withTrimmedRight (8).withTrimmedTop (30).withTrimmedBottom (4), juce::Justification::topLeft, 3, 0.9f);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { setHover (at (e.getPosition())); }
        void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = at (e.getPosition());
            if (i >= 0 && ! e.mouseWasDraggedSinceMouseDown() && owner->onPick)
                owner->onPick (juce::String (owner->items[(size_t) owner->shown[(size_t) i]].kind));
        }
        void setHover (int h) { if (h != hover) { hover = h; repaint(); } }
    };

    juce::Rectangle<int> groupRect (int i) const { return { 14, 100 + i * 34, groupW - 10, 30 }; }
    int groupAt (juce::Point<int> p) const
    {
        for (int i = 0; i <= (int) brickGroups().size(); ++i)
            if (groupRect (i).contains (p))
                return i;
        return -1;
    }

    void filter()
    {
        const auto f = search.getText().trim();
        shown.clear();
        for (int i = 0; i < (int) items.size(); ++i)
        {
            const auto& it = items[(size_t) i];
            const bool inGroup = group == 0 || it.group == juce::String (juce::CharPointer_UTF8 (brickGroups()[(size_t) group - 1]));
            if (f.isNotEmpty() ? it.name.containsIgnoreCase (f) || it.help.containsIgnoreCase (f) : inGroup)
                shown.push_back (i);
        }
        grid.hover = -1;
        grid.layout (juce::jmax (200, viewport.getWidth() - viewport.getScrollBarThickness()));
        repaint();
    }
    void textEditorTextChanged (juce::TextEditor&) override { filter(); }
    void close() { if (onClose) onClose(); }

    std::vector<Item> items;
    std::vector<int> shown;
    int group = 0, hoverGroup = -1;
    juce::TextEditor search;
    GlyphButton closeButton { fr ("Fermer"), "M3 3L13 13M13 3L3 13" };
    juce::Viewport viewport;
    Grid grid;
};

//==============================================================================
// Couleurs du langage de Script.h dans l'editeur.
class ScriptTokeniser : public juce::CodeTokeniser
{
public:
    enum { plain = 0, comment, keyword, function, number, text, symbol };

    int readNextToken (juce::CodeDocument::Iterator& source) override
    {
        source.skipWhitespace();
        const auto c = source.peekNextChar();
        if (c == '#')
        {
            source.skipToEndOfLine();
            return comment;
        }
        if (c == '/')
        {
            source.skip();
            if (source.peekNextChar() != '/')
                return symbol;
            source.skipToEndOfLine();
            return comment;
        }
        if (c == '"')
        {
            source.skip();
            while (! source.isEOF() && source.peekNextChar() != '\n')
                if (source.nextChar() == '"')
                    break;
            return text;
        }
        if (c >= '0' && c <= '9')
        {
            while ((source.peekNextChar() >= '0' && source.peekNextChar() <= '9') || source.peekNextChar() == '.')
                source.skip();
            return number;
        }
        if (isLetter (c))
        {
            juce::String w;
            while (isLetter (source.peekNextChar()) || (source.peekNextChar() >= '0' && source.peekNextChar() <= '9'))
                w << juce::String::charToString (source.nextChar());
            static const juce::StringArray words { "param", "choice", "toggle", "var", "buffer", "start", "function", "channel", "repeat", "as", "if", "else", "return", "log",
                                                   "left", "right", "x", "side", "sr", "time", "pi" };
            if (words.contains (w) && ! (w == "log" && source.peekNextChar() == ' '))
                return keyword;
            for (auto& f : script::functions())
                if (w == f.name)
                    return function;
            return plain;
        }
        source.skip();
        return symbol;
    }

    juce::CodeEditorComponent::ColourScheme getDefaultColourScheme() override
    {
        const auto& t = theme();
        const bool dark = t.window.getPerceivedBrightness() < 0.5f;
        juce::CodeEditorComponent::ColourScheme s;
        s.set ("Plain", t.text);
        s.set ("Comment", t.textDim);
        s.set ("Keyword", juce::Colour (dark ? 0xffc792ea : 0xff7c3aed));
        s.set ("Function", juce::Colour (dark ? 0xff5ccfe6 : 0xff0e7490));
        s.set ("Number", juce::Colour (dark ? 0xfff6a96c : 0xffb45309));
        s.set ("Text", juce::Colour (dark ? 0xffa5d879 : 0xff3f7d20));
        s.set ("Symbol", t.text.withAlpha (0.75f));
        return s;
    }

private:
    static bool isLetter (juce::juce_wchar c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
};

//==============================================================================
// Aide-memoire du langage, a droite du code. Un clic insere l'exemple.
class ScriptReference : public juce::Component
{
public:
    std::function<void (const juce::String&)> onInsert;

    ScriptReference()
    {
        head ("Les bases");
        add ("channel { x = x * 0.5 }", "Traite la gauche puis la droite. x est le son.");
        add ("left = left", "Ou chaque côté à la main : left et right.");
        add ("param nom = 50, 0, 100, \"%\", \"Nom\"", "Un bouton : départ, minimum, maximum, unité, nom.");
        add ("param freq = 800, 20, 20000, \"Hz\", \"Fréquence\", log", "Avec log, un bouton agréable pour les fréquences.");
        add ("choice mode = 0, \"Mode\", \"Doux\", \"Dur\"", "Une liste de choix : le premier vaut 0.");
        add ("toggle actif = 1, \"Actif\"", "Un interrupteur : 0 ou 1.");
        add ("// mon commentaire", "Une note pour toi. La première donne son nom au bloc.");
        head ("Décider et répéter");
        add ("if (a > b) { a = b } else { a = 0 }", "Fait quelque chose seulement si c'est vrai.");
        add ("a = b > 0 ? 1 : 0", "La même chose, en une ligne.");
        add ("repeat (4) as i { a = a + i }", "Recopie plusieurs fois (64 au plus).");
        add ("function double (a) { return a * 2 }", "Ta propre fonction.");
        head ("Mémoire");
        add ("var niveau = 1", "Une valeur de départ. Sinon, tout commence à 0 et se garde d'un instant à l'autre.");
        add ("buffer boucle = 48000", "Un tableau de sons : boucle[i] pour lire et écrire.");
        add ("start { a = 0.5 }", "Exécuté une seule fois, au début.");
        add ("sr", "Nombre d'instants par seconde (48000 en général).");
        add ("time", "Temps écoulé, en secondes.");
        add ("side", "Dans channel : 0 à gauche, 1 à droite.");
        head ("Fonctions");
        for (auto& f : script::functions())
            add (f.usage, f.help);
    }

    void layoutFor (int width)
    {
        int y = 6;
        for (auto& i : items)
        {
            const int lines = i.help.isEmpty() ? 0 : (juce::GlyphArrangement::getStringWidthInt (helpFont(), i.help) > width - 34 ? 2 : 1);
            const int codeLines = i.heading ? 1 : (juce::GlyphArrangement::getStringWidthInt (codeFont(), i.code) > width - 34 ? 2 : 1);
            const int h = i.heading ? 32 : 9 + codeLines * 15 + lines * 15;
            i.codeH = codeLines * 15;
            i.area = { 8, y, width - 16, h };
            y += h + 3;
        }
        setSize (width, y + 12);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        for (int k = 0; k < (int) items.size(); ++k)
        {
            const auto& i = items[(size_t) k];
            if (! g.getClipBounds().intersects (i.area))
                continue;
            if (i.heading)
            {
                g.setColour (t.textDim);
                g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.09f));
                g.drawText (upperFr (i.help), i.area.withTrimmedTop (8).withTrimmedLeft (6), juce::Justification::centredLeft);
                continue;
            }
            if (k == hover)
            {
                g.setColour (t.accent.withAlpha (0.13f));
                g.fillRoundedRectangle (i.area.toFloat(), 6.0f);
            }
            auto r = i.area.reduced (8, 4);
            g.setColour (t.text);
            g.setFont (codeFont());
            g.drawFittedText (i.code, r.removeFromTop (i.codeH), juce::Justification::topLeft, 2, 0.9f);
            g.setColour (t.textDim);
            g.setFont (helpFont());
            g.drawFittedText (i.help, r, juce::Justification::topLeft, 2, 0.9f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = at (e.getPosition());
        if (i >= 0 && ! e.mouseWasDraggedSinceMouseDown() && onInsert)
            onInsert (items[(size_t) i].code);
    }

private:
    struct Item { juce::String code, help; bool heading = false; juce::Rectangle<int> area; int codeH = 15; };
    static juce::Font codeFont() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::plain)); }
    static juce::Font helpFont() { return juce::Font (juce::FontOptions (12.0f)); }
    void head (const char* s) { items.push_back ({ {}, fr (s), true, {}, 15 }); }
    void add (const char* code, const char* help) { items.push_back ({ fr (code), fr (help), false, {}, 15 }); }
    int at (juce::Point<int> p) const
    {
        for (int i = 0; i < (int) items.size(); ++i)
            if (! items[(size_t) i].heading && items[(size_t) i].area.contains (p))
                return i;
        return -1;
    }

    std::vector<Item> items;
    int hover = -1;
};

//==============================================================================
// Page "Le code" : un editeur pour les blocs ecrits dans le langage de Script.h. Le code est verifie pendant la frappe.
class CodePage : public juce::Component, private juce::CodeDocument::Listener, private juce::Timer
{
public:
    std::function<void()> onWriteCode;                                   // aucun code pour l'instant : en creer un
    std::function<void (int block, const juce::String& code)> onApply;   // code correct, a mettre dans le module

    explicit CodePage (CreatorModel& m) : model (m), editor (document, &tokeniser)
    {
        editor.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.5f, juce::Font::plain)));
        editor.setTabSize (4, true);
        editor.setScrollbarThickness (10);
        editor.setTitle (fr ("Code du module"));
        addChildComponent (editor);
        blocks.onChange = [this] { const int i = blocks.getSelectedId() - 1; if (i >= 0) showBlock (i); };
        addChildComponent (blocks);
        examples.setButtonText (fr ("Exemples"));
        examples.onClick = [this] { showExamples(); };
        addChildComponent (examples);
        write.setButtonText (fr ("Écrire du code"));
        write.getProperties().set ("primary", true);
        write.onClick = [this] { if (onWriteCode) onWriteCode(); };
        addChildComponent (write);
        reference.onInsert = [this] (const juce::String& s) { editor.insertTextAtCaret (s); editor.grabKeyboardFocus(); };
        refView.setViewedComponent (&reference, false);
        refView.setScrollBarsShown (true, false);
        addChildComponent (refView);
        document.addListener (this);
        sync();
    }

    ~CodePage() override { document.removeListener (this); }

    // Apres un changement de la liste des blocs : garde le bloc affiche s'il existe encore.
    void sync()
    {
        const int n = (int) model.module.blocks.size();
        if (current >= n || (current >= 0 && ! isScriptBlock (model.module.blocks[(size_t) current].kind)))
            current = -1;
        if (current < 0)
            for (int i = 0; i < n && current < 0; ++i)
                if (isScriptBlock (model.module.blocks[(size_t) i].kind))
                    current = i;
        fillList();
        const auto& t = theme();
        editor.setColour (juce::CodeEditorComponent::backgroundColourId, t.canvas);
        editor.setColour (juce::CodeEditorComponent::lineNumberBackgroundId, t.canvas.darker (0.1f));
        editor.setColour (juce::CodeEditorComponent::lineNumberTextId, t.textDim.withAlpha (0.7f));
        editor.setColour (juce::CodeEditorComponent::defaultTextColourId, t.text);
        editor.setColour (juce::CodeEditorComponent::highlightColourId, t.accent.withAlpha (0.3f));
        editor.setColour (juce::CaretComponent::caretColourId, t.accent);
        editor.setColourScheme (tokeniser.getDefaultColourScheme());
        if (current >= 0)
            load();
        const bool any = current >= 0;
        for (juce::Component* c : { (juce::Component*) &editor, (juce::Component*) &blocks, (juce::Component*) &examples, (juce::Component*) &refView })
            c->setVisible (any);
        write.setVisible (! any);
        repaint();
    }

    void showBlock (int i)
    {
        flush();
        current = i;
        shownText = {};
        sync();
    }

    // Le bloc affiche a change de place dans la liste.
    void follow (const std::function<int (int)>& newIndex)
    {
        stopTimer();
        if (current >= 0)
            current = newIndex (current);
    }

    int currentBlock() const { return current; }
    bool hasError() const { return current >= 0 && error.isNotEmpty(); }
    juce::String errorText() const { return fr ("Ligne ") + juce::String (errorLine) + (isFrench() ? " : " : ": ") + error; }

    juce::String getText() const { return document.getAllContent(); }
    void setText (const juce::String& s) { document.replaceAllContent (s); }

    // Verifie tout de suite ce qui vient d'etre tape.
    void flush()
    {
        if (isTimerRunning())
            timerCallback();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        if (current < 0)
        {
            drawModuleChip (g, "code", Family::fx, { (float) getWidth() * 0.5f - 32.0f, 60.0f, 64.0f, 64.0f }, juce::Colour (0xff475569));
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
            g.drawText (fr ("Écris ton propre effet"), 20, 140, getWidth() - 40, 28, juce::Justification::centred);
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (13.5f)));
            g.drawFittedText (fr ("Le code décrit ce qui arrive au son. Il ne peut toucher ni à tes fichiers ni à Internet : un module reçu reste sans danger. Tu peux aussi ouvrir le code d'une brique et le changer."),
                              juce::Rectangle<int> (getWidth() / 2 - 240, 172, 480, 60), juce::Justification::centredTop, 4);
            return;
        }

        const auto r = statusRect().toFloat();
        const auto col = hasError() ? t.meterHot : t.meterOk;
        g.setColour (col.withAlpha (0.14f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (col);
        g.fillEllipse (r.getX() + 11.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText (hasError() ? errorText() : status, statusRect().withTrimmedLeft (28).withTrimmedRight (8), juce::Justification::centredLeft, 2, 0.85f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 0).withTrimmedBottom (14);
        write.setBounds (getWidth() / 2 - 90, 250, 180, 34);
        auto top = r.removeFromTop (32);
        examples.setBounds (top.removeFromRight (120));
        top.removeFromRight (8);
        blocks.setBounds (top.removeFromLeft (juce::jmin (300, top.getWidth())));
        r.removeFromTop (8);
        r.removeFromBottom (38 + 8);
        const int refW = juce::jlimit (200, 300, getWidth() / 3);
        refView.setBounds (r.removeFromRight (refW));
        r.removeFromRight (6);
        editor.setBounds (r);
        reference.layoutFor (refW - refView.getScrollBarThickness());
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (hasError() && statusRect().contains (e.getPosition()))
        {
            editor.moveCaretTo (juce::CodeDocument::Position (document, juce::jmax (0, errorLine - 1), 0), false);
            editor.grabKeyboardFocus();
        }
    }

    // Point de depart d'un code tout neuf.
    static juce::String starter()
    {
        return "// " + fr ("Mon effet") + "\n\n"
               + "param drive = 12, 0, 36, \"dB\", \"" + fr ("Force") + "\"\n"
               + "param tone = 6000, 200, 18000, \"Hz\", \"" + fr ("Tonalité") + "\", log\n"
               + "param wet = 100, 0, 100, \"%\", \"" + fr ("Dosage") + "\"\n\n"
               + "// " + fr ("« x » est le son : la gauche, puis la droite.") + "\n"
               + "channel {\n"
               + "    y = tanh (x * gain (drive)) * gain (-drive * 0.6)\n"
               + "    y = lowpass (y, tone, 0.7)\n"
               + "    x = mix (x, y, wet / 100)\n"
               + "}\n";
    }

private:
    juce::Rectangle<int> statusRect() const { return { 20, getHeight() - 14 - 38, getWidth() - 40, 38 }; }

    void fillList()
    {
        blocks.clear (juce::dontSendNotification);
        for (int i = 0; i < (int) model.module.blocks.size(); ++i)
        {
            const auto& b = model.module.blocks[(size_t) i];
            if (isScriptBlock (b.kind))
                blocks.addItem (juce::String (i + 1) + ".  " + blockName (b.kind, b.code), i + 1);
        }
        blocks.setSelectedId (current + 1, juce::dontSendNotification);
    }

    void load()
    {
        const auto& b = model.module.blocks[(size_t) current];
        const auto text = (b.kind == "code" ? b.code : readableCode (*findBrick (b.kind))).trim();
        if (text == shownText)
            return;                                          // c'est notre propre frappe qui revient : ne pas bouger le curseur
        shownText = text;
        loading = true;
        document.replaceAllContent (text);
        document.clearUndoHistory();
        document.setSavePoint();
        loading = false;
        editor.moveCaretTo (juce::CodeDocument::Position (document, 0, 0), false);
        examine (text);
    }

    // Verifie un code et remplit la ligne d'etat. Vrai s'il est utilisable.
    bool examine (const juce::String& text)
    {
        const auto p = script::Compiler::compile (text);
        error = p.error;
        errorLine = juce::jmax (1, p.errorLine);
        if (p.ok)
        {
            int others = 0;
            double memory = p.memorySeconds();
            for (int i = 0; i < (int) model.protos.size(); ++i)
                if (i != current)
                {
                    others += costOf (*model.protos[(size_t) i]);
                    memory += memoryOf (*model.protos[(size_t) i]);
                }
            if (others + programCost (p) > pbm::maxCost)
                error = fr ("Ce code demande trop de calculs.");
            else if (memory > script::maxDelaySeconds)
                error = fr ("Ce code demande trop de mémoire.");
        }
        status = fr ("Code correct") + "  ·  " + juce::String ((int) p.params.size()) + fr (" réglage(s)") + "  ·  " + fr ("charge ") + juce::String (juce::jmin (100, programCost (p) * 100 / pbm::maxCost)) + " %";
        repaint (statusRect());
        return error.isEmpty();
    }

    void codeDocumentTextInserted (const juce::String&, int) override { typed(); }
    void codeDocumentTextDeleted (int, int) override { typed(); }
    void typed() { if (! loading) startTimer (350); }

    void timerCallback() override
    {
        stopTimer();
        if (current < 0)
            return;
        const auto text = pbm::cleanText (document.getAllContent(), script::maxCodeLength + 1, true);
        if (examine (text) && text != shownText)
        {
            shownText = text;
            if (onApply)
                onApply (current, text);
        }
    }

    void showExamples()
    {
        juce::PopupMenu m;
        m.addSectionHeader (fr ("Remplacer par le code d'une brique"));
        m.addItem (1000, fr ("Code de départ"));
        for (auto* group : brickGroups())
        {
            juce::PopupMenu sub;
            for (size_t i = 0; i < scriptBricks().size(); ++i)
                if (juce::String (juce::CharPointer_UTF8 (scriptBricks()[i].group)) == juce::String (juce::CharPointer_UTF8 (group)))
                    sub.addItem (1 + (int) i, fr (scriptBricks()[i].name));
            m.addSubMenu (fr (group), sub);
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (examples), [safe = juce::Component::SafePointer<CodePage> (this)] (int r)
        {
            if (safe.getComponent() == nullptr || r == 0)
                return;
            safe->document.newTransaction();                 // Ctrl+Z remet le code d'avant
            safe->document.replaceAllContent (r == 1000 ? starter() : readableCode (scriptBricks()[(size_t) r - 1]));
        });
    }

    CreatorModel& model;
    juce::CodeDocument document;
    ScriptTokeniser tokeniser;
    juce::CodeEditorComponent editor;
    juce::ComboBox blocks;
    juce::TextButton examples, write;
    juce::Viewport refView;
    ScriptReference reference;
    int current = -1, errorLine = 1;
    juce::String shownText, error, status;
    bool loading = false;
};

} // namespace pb

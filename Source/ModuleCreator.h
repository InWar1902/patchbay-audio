#pragma once

#include "CreatorPages.h"

// Fenetre "Creer un module" : on part de rien (des briques, du code, ou les deux) ou des boites du circuit.
// Cinq pages : Le son, Le code (CreatorPages.h), Les boutons, Le visuel, La fiche. L'apercu, a gauche, montre la boite telle qu'elle sera.

namespace pb
{
//==============================================================================
// La boite telle qu'elle apparaitra dans le circuit, avec de vrais boutons.
class ModulePreview : public juce::Component
{
public:
    void show (const PbModule& m)
    {
        panel.reset();
        module = CommunityModule::forPreview (m);
        panel = module->createPanel();
        addAndMakeVisible (*panel);
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.setColour (t.canvas);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        if (module == nullptr)
            return;

        const auto& d = module->definition();
        const auto r = box.toFloat();
        drawSoftShadow (g, r, 11.0f, 9.0f, 0.55f, juce::Colours::black, 4.0f);
        g.setColour (t.node);
        g.fillRoundedRectangle (r, 11.0f);
        const float hh = (float) metrics().headerH;
        juce::Path head;
        head.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), hh, 11.0f, 11.0f, true, true, false, false);
        g.setGradientFill (juce::ColourGradient (d.colour.brighter (0.18f), r.getX(), 0.0f, d.colour.darker (0.35f), r.getRight(), 0.0f, false));
        g.fillPath (head);
        drawModuleIcon (g, d.icon, Family::fx, { r.getX() + 9.0f, r.getY() + hh * 0.5f - 9.0f, 18.0f, 18.0f }, t.headerText.withAlpha (0.95f), 1.5f);
        g.setColour (t.headerText);
        g.setFont (juce::Font (juce::FontOptions (metrics().font, juce::Font::bold)));
        g.drawText (d.name.isNotEmpty() ? d.name : fr ("Sans nom"), box.withHeight ((int) hh).withTrimmedLeft (34).withTrimmedRight (8), juce::Justification::centredLeft, true);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (r.reduced (0.5f), 11.0f, 1.0f);
    }

    void resized() override
    {
        if (panel == nullptr)
            return;
        const auto& m = metrics();
        panel->setMetrics (m.rowH, m.font);
        const int w = module->preferredBodyWidth (m.bodyW);
        const int h = panel->heightForWidth (w - 16);
        const int total = m.headerH + 10 + h + 10;
        box = { (getWidth() - w) / 2, juce::jmax (8, (getHeight() - total) / 2), w, total };
        panel->setBounds (box.getX() + 8, box.getY() + m.headerH + 10, w - 16, h);

        const float scale = juce::jmin (1.0f, (float) (getWidth() - 20) / (float) w, (float) (getHeight() - 16) / (float) total);
        setTransformOrigin (scale);
    }

    int idealHeight() const { return box.getHeight() + 28; }

private:
    // une boite tres large est montree en plus petit
    void setTransformOrigin (float scale)
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        panel->setTransform (juce::AffineTransform::scale (scale, scale, c.x, c.y));
        const auto b = box.toFloat().transformedBy (juce::AffineTransform::scale (scale, scale, c.x, c.y));
        box = b.toNearestInt();
    }

    std::unique_ptr<CommunityModule> module;             // detruit apres le panneau
    std::unique_ptr<ModulePanel> panel;
    juce::Rectangle<int> box;
};

//==============================================================================
// Page "Les boutons" : une ligne par reglage de chaque bloc.
class ControlsPage : public juce::Component
{
public:
    std::function<void()> onChange;

    explicit ControlsPage (CreatorModel& m) : model (m)
    {
        for (size_t i = 0; i < model.rows.size(); ++i)
        {
            auto* l = lines.add (new Line());
            auto& r = model.rows[i];
            l->mode.addItem (fr ("Caché"), 1);
            l->mode.addItem (fr ("Son propre bouton"), 2);
            if (! isChoiceParam (*r.param))
                for (int g = 0; g < CreatorModel::numGroups; ++g)
                    l->mode.addItem (fr ("Bouton commun ") + juce::String::charToString ((juce::juce_wchar) ('A' + g)), 3 + g);
            l->mode.setTooltip (fr ("Un bouton commun règle plusieurs choses à la fois : donne la même lettre à plusieurs réglages."));
            l->mode.setSelectedId (r.mode + 1, juce::dontSendNotification);
            l->mode.onChange = [this, i]
            {
                model.rows[i].mode = lines[(int) i]->mode.getSelectedId() - 1;
                if (model.numControls() > pbm::maxControls)
                {
                    model.rows[i].mode = CreatorModel::hidden;
                    lines[(int) i]->mode.setSelectedId (1, juce::dontSendNotification);
                }
                syncLines();
                changed();
            };
            l->name.setTooltip (fr ("Nom affiché sur le module"));
            l->name.setInputRestrictions (24);
            l->name.onTextChange = [this, i]
            {
                auto& row = model.rows[i];
                const auto text = pbm::cleanText (lines[(int) i]->name.getText(), 24);
                if (row.mode >= CreatorModel::firstGroup)
                {
                    model.groupNames[row.mode - CreatorModel::firstGroup] = text;
                    for (size_t k = 0; k < model.rows.size(); ++k)            // meme bouton commun : meme nom partout
                        if (k != i && model.rows[k].mode == row.mode)
                            lines[(int) k]->name.setText (text, juce::dontSendNotification);
                }
                else
                {
                    row.name = text;
                }
                changed();
            };

            l->range.setSliderStyle (juce::Slider::TwoValueHorizontal);
            l->range.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            l->range.setRange (0.0, 1.0);
            l->range.setScrollWheelEnabled (false);
            l->range.setMinAndMaxValues (r.low, r.high, juce::dontSendNotification);
            l->range.setTooltip (fr ("Limites du bouton : de la valeur la plus basse à la plus haute"));
            l->range.onValueChange = [this, i]
            {
                auto& s = lines[(int) i]->range;
                auto& row = model.rows[i];
                row.low = juce::jmin ((float) s.getMinValue(), 0.99f);
                row.high = juce::jmax ((float) s.getMaxValue(), row.low + 0.01f);
                repaint (lines[(int) i]->area);
                changed();
            };

            l->target.setSliderStyle (juce::Slider::LinearHorizontal);
            l->target.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            l->target.setRange (0.0, 1.0);
            l->target.setScrollWheelEnabled (false);
            l->target.setValue (r.groupEnd, juce::dontSendNotification);
            l->target.setTooltip (fr ("Valeur de ce réglage quand le bouton commun est à 100 % (à 0 %, il garde sa valeur de départ)"));
            l->target.onValueChange = [this, i]
            {
                model.rows[i].groupEnd = (float) lines[(int) i]->target.getValue();
                repaint (lines[(int) i]->area);
                changed();
            };

            addAndMakeVisible (l->mode);
            addChildComponent (l->name);
            addChildComponent (l->range);
            addChildComponent (l->target);
        }
        syncLines();
    }

    void layoutFor (int width)
    {
        const int w = juce::jmax (560, width);
        int y = 8, lastBlock = -1;
        for (int i = 0; i < lines.size(); ++i)
        {
            const auto& r = model.rows[(size_t) i];
            if (r.block != lastBlock)
            {
                lastBlock = r.block;
                y += i == 0 ? 0 : 10;
                lines[i]->headerY = y;
                y += 36;
            }
            else
                lines[i]->headerY = -1;

            auto& l = *lines[i];
            l.area = { margin, y, w - 2 * margin, rowH };
            auto b = l.area.reduced (10, 5);
            b.removeFromLeft (labelW);
            l.mode.setBounds (b.removeFromLeft (156));
            b.removeFromLeft (8);
            l.name.setBounds (b.removeFromLeft (128));
            b.removeFromLeft (8);
            b.removeFromRight (valueW);
            l.range.setBounds (b);
            l.target.setBounds (b);
            y += rowH + 3;
        }
        setSize (w, juce::jmax (90, y + 12));
        repaint();
    }

    juce::ComboBox& modeBox (int row) { return lines[row]->mode; }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const auto clip = g.getClipBounds();
        if (lines.isEmpty())
        {
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawFittedText (fr ("Rien à régler pour l'instant : ajoute une brique dans « Le son », ou un « param » dans ton code."), getLocalBounds().withHeight (70).reduced (22, 8), juce::Justification::topLeft, 3);
        }
        for (int i = 0; i < lines.size(); ++i)
        {
            const auto& l = *lines[i];
            const auto& r = model.rows[(size_t) i];
            if (l.headerY >= 0 && clip.intersects (juce::Rectangle<int> (0, l.headerY, getWidth(), 34)))
            {
                const auto& b = model.module.blocks[(size_t) r.block];
                drawBlockChip (g, b.kind, { (float) margin, (float) l.headerY + 5.0f, 24.0f, 24.0f });
                g.setColour (t.text);
                g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
                g.drawText (juce::String (r.block + 1) + ".  " + blockName (b.kind, b.code), margin + 34, l.headerY, getWidth() - 2 * margin - 34, 34, juce::Justification::centredLeft);
            }
            if (! clip.intersects (l.area))
                continue;

            const auto a = l.area.toFloat();
            g.setColour (t.node.withAlpha (r.mode != CreatorModel::hidden ? 0.9f : 0.45f));
            g.fillRoundedRectangle (a, 7.0f);
            if (r.mode != CreatorModel::hidden)
            {
                g.setColour (model.module.colour);
                g.fillRoundedRectangle (a.withWidth (3.0f), 1.5f);
            }
            g.setColour (r.mode != CreatorModel::hidden ? t.text : t.textDim);
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawFittedText (r.param->getName (32), l.area.getX() + 12, l.area.getY(), labelW - 8, rowH, juce::Justification::centredLeft, 1, 0.8f);

            if (r.mode != CreatorModel::hidden)
            {
                juce::String text;
                if (r.mode == CreatorModel::own && ! isChoiceParam (*r.param)) text = positionText (*r.param, r.low) + " > " + positionText (*r.param, r.high);
                else if (r.mode >= CreatorModel::firstGroup)                   text = positionText (*r.param, r.groupStart) + " > " + positionText (*r.param, r.groupEnd);
                else                                                           text = fr ("Liste complète");
                g.setColour (t.textDim);
                g.setFont (juce::Font (juce::FontOptions (11.5f)));
                g.drawFittedText (text, l.area.getRight() - valueW - 4, l.area.getY(), valueW - 4, rowH, juce::Justification::centredRight, 1, 0.75f);
            }
        }
    }

private:
    static constexpr int margin = 20, rowH = 36, labelW = 118, valueW = 118;

    struct Line
    {
        juce::ComboBox mode;
        juce::TextEditor name;
        juce::Slider range, target;
        juce::Rectangle<int> area;
        int headerY = -1;
    };

    void syncLines()
    {
        for (int i = 0; i < lines.size(); ++i)
        {
            auto& l = *lines[i];
            const auto& r = model.rows[(size_t) i];
            const bool list = isChoiceParam (*r.param);
            l.name.setVisible (r.mode != CreatorModel::hidden);
            l.range.setVisible (r.mode == CreatorModel::own && ! list);
            l.target.setVisible (r.mode >= CreatorModel::firstGroup);
            if (r.mode != CreatorModel::hidden)
                l.name.setText (r.mode == CreatorModel::own ? r.name : model.groupNames[r.mode - CreatorModel::firstGroup], juce::dontSendNotification);
        }
        repaint();
    }

    void changed() { if (onChange) onChange(); }

    CreatorModel& model;
    juce::OwnedArray<Line> lines;
};

//==============================================================================
// Page "Le visuel" : couleur, forme des boutons, ecran et icone.
class LookPage : public juce::Component
{
public:
    std::function<void()> onChange;

    explicit LookPage (CreatorModel& m) : model (m)
    {
        juce::StringArray first { "pbmodule" }, bricks, free;
        for (auto& c : catalogue())
            first.add (c.id);
        for (auto& i : libraryIcons())
            (i.forBrick ? bricks : free).add (i.id);
        sections = { { "Dessins", free }, { "Effets", bricks }, { "Modules", first } };

        setup (style, { "Boutons ronds", "Curseurs en lignes", "Curseurs verticaux" }, model.module.style, [this] (int i) { model.module.style = i; sync(); });
        setup (face, { "Moderne", "Ancien", "Points lumineux" }, model.module.face, [this] (int i) { model.module.face = i; });
        setup (size, { "Petits", "Moyens", "Grands" }, model.module.size, [this] (int i) { model.module.size = i; });
        setup (screen, { "Aucun", "Onde", "Niveau", "Spectre" }, model.module.screen, [this] (int i) { model.module.screen = i; });
        for (int i = 1; i <= 6; ++i)
            columns.addItem (juce::String (i), i);
        columns.onChange = [this] { model.module.columns = columns.getSelectedId(); changed(); };
        addAndMakeVisible (columns);

        hex.setInputRestrictions (7, "#0123456789abcdefABCDEF");
        hex.setFont (juce::Font (juce::FontOptions (13.5f)));
        hex.setIndents (8, 6);
        hex.setTooltip (fr ("Code de la couleur, par exemple #2ec4b6"));
        hex.onTextChange = [this]
        {
            const auto s = hex.getText().trimCharactersAtStart ("#");
            if (s.length() == 6)
                setColour (juce::Colour ((juce::uint32) s.getHexValue32()).withAlpha (1.0f), false);
        };
        addAndMakeVisible (hex);
        sync();
    }

    // Les colonnes peuvent changer toutes seules quand on ajoute une brique.
    void sync()
    {
        columns.setSelectedId (model.module.columns, juce::dontSendNotification);
        style.setSelectedItemIndex (model.module.style, juce::dontSendNotification);
        face.setSelectedItemIndex (model.module.face, juce::dontSendNotification);
        size.setSelectedItemIndex (model.module.size, juce::dontSendNotification);
        screen.setSelectedItemIndex (model.module.screen, juce::dontSendNotification);
        face.setEnabled (model.module.style == 0);
        size.setEnabled (model.module.style != 1);
        if (! hex.hasKeyboardFocus (true))
            hex.setText ("#" + model.module.colour.toDisplayString (false).toLowerCase(), false);
    }

    static const std::vector<juce::uint32>& palette()
    {
        static const std::vector<juce::uint32> p { 0xff2ec4b6, 0xff3b82f6, 0xff6366f1, 0xff8b5cf6, 0xffd946ef, 0xffec4899, 0xffef4444, 0xfff97316,
                                                   0xffeab308, 0xff84cc16, 0xff22c55e, 0xff00c853, 0xff06b6d4, 0xff64748b, 0xff94a3b8, 0xff374151 };
        return p;
    }

    int numIcons() const { int n = 0; for (auto& s : sections) n += s.icons.size(); return n; }

    void layoutFor (int width)
    {
        const int w = juce::jmax (560, width);
        cells.clear();
        const int perRow = juce::jmax (4, (w - 40) / 46);
        int y = iconsTop;
        for (auto& s : sections)
        {
            s.y = y;
            y += 28;
            for (int i = 0; i < s.icons.size(); ++i)
                cells.push_back ({ s.icons[i], juce::Rectangle<int> (24 + 46 * (i % perRow), y + 46 * (i / perRow), 38, 38).toFloat() });
            y += ((s.icons.size() + perRow - 1) / perRow) * 46 + 10;
        }
        setSize (w, y + 10);
        const int cw = (w - 48 - 16) / 3;
        style.setBounds (24, 172, cw, 30);
        face.setBounds (32 + cw, 172, cw, 30);
        size.setBounds (40 + 2 * cw, 172, cw, 30);
        columns.setBounds (24, 238, cw, 30);
        screen.setBounds (32 + cw, 238, cw, 30);
        spectrum = { 380, 42, juce::jmin (240, w - 380 - 24), 70 };
        hex.setBounds (spectrum.getX(), 118, 96, 26);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        auto heading = [&] (const char* text, int x, int y)
        {
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
            g.drawText (fr (text), x, y, 260, 22, juce::Justification::centredLeft);
        };
        heading ("Couleur", 24, 10);
        heading ("Couleur libre", spectrum.getX(), 10);
        heading ("Style des boutons", style.getX(), 147);
        heading ("Aspect", face.getX(), 147);
        heading ("Taille", size.getX(), 147);
        heading ("Colonnes", columns.getX(), 213);
        heading ("Écran", screen.getX(), 213);

        for (int i = 0; i < (int) palette().size(); ++i)
        {
            const auto r = colourRect (i);
            g.setColour (juce::Colour (palette()[(size_t) i]));
            g.fillEllipse (r);
            if (model.module.colour == juce::Colour (palette()[(size_t) i]))
            {
                g.setColour (t.text);
                g.drawEllipse (r.expanded (3.0f), 2.0f);
            }
        }

        if (! spectrum.isEmpty())
        {
            if (! spectrumImage.isValid() || spectrumImage.getWidth() != spectrum.getWidth())
            {
                spectrumImage = juce::Image (juce::Image::RGB, spectrum.getWidth(), spectrum.getHeight(), false);
                juce::Image::BitmapData d (spectrumImage, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < d.height; ++y)
                    for (int x = 0; x < d.width; ++x)
                        d.setPixelColour (x, y, colourAt ({ x, y }));
            }
            g.drawImageAt (spectrumImage, spectrum.getX(), spectrum.getY());
            g.setColour (t.nodeBorder);
            g.drawRect (spectrum, 1);
        }
        g.setColour (model.module.colour);
        g.fillRoundedRectangle (juce::Rectangle<int> (hex.getRight() + 10, hex.getY(), 60, hex.getHeight()).toFloat(), 6.0f);

        for (auto& s : sections)
            heading (s.name, 24, s.y);
        for (auto& c : cells)
        {
            if (! g.getClipBounds().toFloat().intersects (c.area))
                continue;
            const bool sel = c.id == model.module.icon;
            g.setColour (sel ? model.module.colour : t.node);
            g.fillRoundedRectangle (c.area, 9.0f);
            drawModuleIcon (g, c.id, Family::fx, c.area.reduced (9.0f), sel ? juce::Colours::white : t.text.withAlpha (0.8f), 1.5f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < (int) palette().size(); ++i)
            if (colourRect (i).expanded (3.0f).contains (e.position))
                setColour (juce::Colour (palette()[(size_t) i]), true);
        for (auto& c : cells)
            if (c.area.contains (e.position))
            {
                model.module.icon = c.id;
                changed();
            }
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (spectrum.contains (e.getMouseDownPosition()))
            setColour (colourAt (spectrum.getConstrainedPoint (e.getPosition()) - spectrum.getPosition()), true);
    }

private:
    static constexpr int iconsTop = 284;
    struct Section { const char* name; juce::StringArray icons; int y = 0; };
    struct Cell { juce::String id; juce::Rectangle<float> area; };

    // Teinte de gauche a droite, du plus clair au plus fonce de haut en bas.
    juce::Colour colourAt (juce::Point<int> p) const
    {
        const float h = (float) p.x / (float) juce::jmax (1, spectrum.getWidth()), v = (float) p.y / (float) juce::jmax (1, spectrum.getHeight());
        return juce::Colour::fromHSV (h, juce::jmin (1.0f, 0.45f + v * 0.8f), 0.95f - 0.62f * v, 1.0f);
    }

    void setColour (juce::Colour c, bool updateText)
    {
        while (c.getPerceivedBrightness() > 0.80f)           // meme regle qu'a la lecture d'un fichier : le titre blanc doit rester lisible
            c = c.darker (0.1f);
        model.module.colour = c;
        if (updateText)
            hex.setText ("#" + c.toDisplayString (false).toLowerCase(), false);
        changed();
    }

    void setup (juce::ComboBox& box, std::initializer_list<const char*> items, int value, std::function<void (int)> set)
    {
        for (auto* i : items)
            box.addItem (fr (i), box.getNumItems() + 1);
        box.setSelectedItemIndex (value, juce::dontSendNotification);
        box.onChange = [this, &box, set] { set (box.getSelectedItemIndex()); changed(); };
        addAndMakeVisible (box);
    }
    juce::Rectangle<float> colourRect (int i) const { return { 26.0f + 42.0f * (float) (i % 8), 42.0f + 42.0f * (float) (i / 8), 28.0f, 28.0f }; }
    void changed() { repaint(); if (onChange) onChange(); }

    CreatorModel& model;
    std::vector<Section> sections;
    std::vector<Cell> cells;
    juce::ComboBox style, face, size, columns, screen;
    juce::TextEditor hex;
    juce::Rectangle<int> spectrum;
    juce::Image spectrumImage;
};

//==============================================================================
// Page "La fiche" : nom, auteur, description, version, licence.
class InfoPage : public juce::Component
{
public:
    std::function<void()> onChange;

    explicit InfoPage (CreatorModel& m) : model (m)
    {
        setup (name, model.module.name, 40, fr ("Chaleur vintage"), [this] (const juce::String& s) { model.module.name = s; });
        setup (author, model.module.author, 40, fr ("Ton pseudo (visible par les autres)"), [this] (const juce::String& s) { model.module.author = s; });
        setup (version, model.module.moduleVersion, 12, "1.0", [this] (const juce::String& s) { model.module.moduleVersion = s; });
        description.setMultiLine (true, true);
        description.setReturnKeyStartsNewLine (true);
        setup (description, model.module.description, 600, fr ("À quoi sert ton module, et comment le régler."), [this] (const juce::String& s) { model.module.description = s; });

        licence.addItem (fr ("Libre, en citant l'auteur (CC BY 4.0)"), 1);
        licence.addItem (fr ("Libre, sans condition (CC0 1.0)"), 2);
        licence.addItem (fr ("Libre, comme du code (MIT)"), 3);
        licence.addItem (fr ("Tous droits réservés"), 4);
        licence.setSelectedId (juce::jmax (0, pbLicences().indexOf (model.module.licence)) + 1, juce::dontSendNotification);
        licence.onChange = [this] { model.module.licence = pbLicences()[licence.getSelectedId() - 1]; changed(); };
        addAndMakeVisible (licence);
    }

    void layoutFor (int width)
    {
        const int w = juce::jmax (420, width);
        setSize (w, 430);
        name.setBounds (24, 34, w - 48, 32);
        author.setBounds (24, 102, w - 48 - 130, 32);
        version.setBounds (w - 24 - 114, 102, 114, 32);
        description.setBounds (24, 170, w - 48, 120);
        licence.setBounds (24, 326, juce::jmin (360, w - 48), 32);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        auto label = [&] (const char* s, int x, int y) { g.drawText (fr (s), x, y, 340, 22, juce::Justification::centredLeft); };
        label ("Nom du module", 24, 10);
        label ("Auteur", 24, 78);
        label ("Version", version.getX(), 78);
        label ("Description", 24, 146);
        label ("Ce que les autres ont le droit d'en faire", 24, 302);
        g.setColour (t.textDim);
        g.setFont (juce::Font (juce::FontOptions (12.5f)));
        g.drawFittedText (fr ("Rien n'est envoyé sur Internet : le module est enregistré sur ce PC. Le pseudo et la description seront visibles par ceux à qui tu donnes le fichier."),
                          24, 368, getWidth() - 48, 40, juce::Justification::topLeft, 3);
    }

    void focusName() { name.grabKeyboardFocus(); }

private:
    void setup (juce::TextEditor& e, const juce::String& value, int maxLen, const juce::String& hint, std::function<void (const juce::String&)> set)
    {
        e.setInputRestrictions (maxLen);
        e.setFont (juce::Font (juce::FontOptions (14.0f)));
        e.setIndents (10, 7);
        e.setText (value, juce::dontSendNotification);
        e.setTextToShowWhenEmpty (hint, theme().textDim.withAlpha (0.7f));
        auto* p = &e;
        e.onTextChange = [this, p, maxLen, set] { set (pbm::cleanText (p->getText(), maxLen, p->isMultiLine())); changed(); };
        addAndMakeVisible (e);
    }
    void changed() { if (onChange) onChange(); }

    CreatorModel& model;
    juce::TextEditor name, author, version, description;
    juce::ComboBox licence;
};

//==============================================================================
struct CreatorRequest
{
    PbModule module;                        // sans bloc : creation a partir de rien
    bool isNew = true;                      // propose des boutons de depart
    bool canReplace = false;                // cree depuis le circuit : propose de remplacer les boites
};

class ModuleCreatorContent : public juce::Component, private juce::AsyncUpdater
{
public:
    static constexpr int numPages = 5;
    enum { pageSound = 0, pageCode, pageControls, pageLook, pageInfo };

    std::function<bool (const PbModule&, bool replace, juce::String& error)> onSave;     // vrai = enregistre, la fenetre peut se fermer
    std::function<void (const PbModule&)> onTry;                                         // met l'etat actuel dans le circuit, pour l'ecouter
    std::function<void()> onFromCircuit;
    std::function<void()> onClose, onCancel;

    explicit ModuleCreatorContent (const CreatorRequest& r) : model (r.module), sound (model), codePage (model), info (model)
    {
        if (r.isNew && ! r.module.blocks.empty())
            model.suggestControls();
        controls = std::make_unique<ControlsPage> (model);
        lookPage = std::make_unique<LookPage> (model);

        addAndMakeVisible (preview);
        addAndMakeVisible (viewport);
        viewport.setScrollBarsShown (true, false);
        addChildComponent (codePage);
        addChildComponent (picker);
        for (auto* b : { &saveButton, &tryButton, &cancelButton })
            addAndMakeVisible (b);
        saveButton.getProperties().set ("primary", true);
        saveButton.setButtonText (fr ("Enregistrer le module"));
        tryButton.setButtonText (fr ("Essayer dans le circuit"));
        tryButton.setTooltip (fr ("Met le module dans le circuit pour l'écouter, ou le met à jour s'il y est déjà."));
        cancelButton.setButtonText (fr ("Annuler"));
        replaceBox.setButtonText ({});
        replaceBox.setTitle (fr ("Remplacer les boîtes du circuit"));
        replaceBox.setToggleState (true, juce::dontSendNotification);
        canReplace = r.canReplace;
        addChildComponent (replaceBox);
        replaceBox.setVisible (canReplace);
        tryButton.setVisible (! canReplace);     // ces boites sont deja dans le circuit : on les entend deja

        auto touch = [this] { message = {}; dirty = true; triggerAsyncUpdate(); };
        sound.onChange = [this, touch] { controlsDirty = true; touch(); };
        lookPage->onChange = touch;
        info.onChange = touch;
        sound.onLayout = [this] { layoutPages(); };
        sound.onPick = [this] { openPicker(); };
        sound.onWriteCode = [this] { addCode(); };
        sound.onFromCircuit = [this] { if (onFromCircuit) onFromCircuit(); };
        sound.onMove = [this] (int a, int b)
        {
            edit ([this, a, b]
            {
                model.moveBlock (a, b);
                sound.noteMoved (a, b);
                codePage.follow ([a, b] (int i) { return i == a ? b : (i == b ? a : i); });
            });
        };
        sound.onRemove = [this] (int i)
        {
            edit ([this, i]
            {
                model.removeBlock (i);
                sound.noteRemoved (i);
                codePage.follow ([i] (int k) { return k == i ? -1 : (k > i ? k - 1 : k); });
            });
        };
        sound.onShowCode = [this] (int i) { showPage (pageCode); codePage.showBlock (i); };
        codePage.onWriteCode = [this] { addCode(); };
        codePage.onApply = [this] (int i, const juce::String& text) { edit ([this, i, text] { model.setCode (i, text); }); };
        picker.onPick = [this] (const juce::String& kind) { picker.setVisible (false); addBrick (kind); };
        picker.onClose = [this] { picker.setVisible (false); };
        saveButton.onClick = [this] { save(); };
        tryButton.onClick = [this] { tryIt(); };
        cancelButton.onClick = [this] { if (onCancel) onCancel(); };

        attachControls();
        handleAsyncUpdate();
        showPage (r.canReplace ? pageControls : pageSound);
    }

    ~ModuleCreatorContent() override { cancelPendingUpdate(); }

    //--- actions (aussi utilisees par l'auto-test ; settle() les applique tout de suite)
    void addBrick (const juce::String& kind) { edit ([this, kind] { juce::String e; if (model.addBlock (kind, {}, e)) sound.noteAdded(); else message = e; }); }
    void addCode()
    {
        edit ([this]
        {
            juce::String e;
            if (! model.addBlock ("code", CodePage::starter(), e))
            {
                message = e;
                return;
            }
            sound.noteAdded();
            codeToShow = (int) model.module.blocks.size() - 1;
        });
    }
    void openPicker() { picker.setVisible (true); picker.toFront (true); }
    void settle() { codePage.flush(); handleUpdateNowIfNeeded(); }

    void showPage (int p)
    {
        if (page == pageCode && p != pageCode)
            codePage.flush();
        picker.setVisible (false);
        page = juce::jlimit (0, numPages - 1, p);
        refreshPages (false);
        codePage.setVisible (page == pageCode);
        viewport.setVisible (page != pageCode);
        if (page != pageCode)
            viewport.setViewedComponent (current(), false);
        viewport.setViewPosition (0, 0);
        resized();
        repaint();
    }

    void save()
    {
        settle();
        if (! ready())
            return;
        const auto m = model.build();
        if (m.name.isEmpty())
        {
            showPage (pageInfo);
            message = fr ("Donne un nom à ton module.");
            repaint();
            info.focusName();
            return;
        }
        juce::String error;
        if (onSave != nullptr && onSave (m, canReplace && replaceBox.getToggleState(), error))
        {
            dirty = false;
            if (onClose)
                onClose();
            return;
        }
        message = error;
        repaint();
    }

    bool isDirty() const { return dirty && ! model.module.blocks.empty(); }      // du travail serait perdu en fermant

    void tryIt()
    {
        settle();
        if (! ready() || onTry == nullptr)
            return;
        auto m = model.build();
        if (m.name.isEmpty())
            m.name = fr ("Essai");
        const auto check = readModuleText (writeModuleText (m));
        if (check.ok)
            onTry (m);
        else
            message = check.error;
        repaint();
    }

    CreatorModel& getModel() { return model; }
    ControlsPage& getControls() { return *controls; }
    SoundPage& getSound() { return sound; }
    CodePage& getCode() { return codePage; }
    LookPage& getLook() { return *lookPage; }
    BrickPicker& getPicker() { return picker; }
    juce::Viewport& getViewport() { return viewport; }
    const juce::String& getMessage() const { return message; }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.window);
        g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.03f), 0.0f, t.panel.darker (0.12f), (float) getHeight()));
        g.fillRect (0, 0, sideW, getHeight());
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (sideW - 1, 0, 1, getHeight());

        static const char* const icons[] = { "puzzle", "code", "gain", "exciter", "note" };
        static const juce::uint32 cols[] = { 0xff8b5cf6, 0xff475569, 0xff3b82f6, 0xffd946ef, 0xff14b8a6 };
        for (int i = 0; i < numPages; ++i)
        {
            const auto r = tabRect (i);
            const bool sel = i == page;
            if (sel || i == hover)
            {
                g.setColour (t.accent.withAlpha (sel ? 0.18f : 0.08f));
                g.fillRoundedRectangle (r, 8.0f);
                if (sel)
                {
                    g.setColour (t.accent.withAlpha (0.35f));
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
                }
            }
            drawModuleChip (g, icons[i], Family::fx, { r.getX() + 7.0f, r.getCentreY() - 11.0f, 22.0f, 22.0f }, juce::Colour (cols[i]));
            g.setColour (t.text.withAlpha (sel ? 1.0f : 0.88f));
            g.setFont (juce::Font (juce::FontOptions (13.5f)));
            g.drawText (fr (pageName (i)), r.withTrimmedLeft (38.0f), juce::Justification::centredLeft);
        }
        g.setColour (t.textDim);
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.09f));
        g.drawText (upperFr (fr ("Aperçu")), 16, preview.getY() - 24, sideW - 32, 20, juce::Justification::centredLeft);

        // place prise dans le module
        const float used = juce::jlimit (0.0f, 1.0f, (float) model.totalCost() / (float) pbm::maxCost);
        const juce::Rectangle<float> bar ((float) sideW - 100.0f, (float) preview.getY() - 16.0f, 84.0f, 5.0f);
        g.setFont (juce::Font (juce::FontOptions (10.5f)));
        g.drawText (fr ("Charge"), (int) bar.getX() - 74, preview.getY() - 24, 68, 20, juce::Justification::centredRight);
        g.setColour (t.canvas.darker (0.1f));
        g.fillRoundedRectangle (bar, 2.5f);
        g.setColour (used > 0.8f ? t.meterHot : t.meterOk);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (used > 0.0f ? 4.0f : 0.0f, bar.getWidth() * used)), 2.5f);

        if (canReplace)
        {
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (12.5f)));
            g.drawFittedText (fr ("Remplacer les boîtes du circuit"), replaceBox.getRight() + 8, replaceBox.getY() - 4, sideW - replaceBox.getRight() - 16, 30, juce::Justification::centredLeft, 2);
        }

        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
        g.drawText (fr (pageName (page)), sideW + 22, 14, getWidth() - sideW - 40, 30, juce::Justification::centredLeft);
        g.setColour (message.isNotEmpty() ? t.meterHot : t.textDim);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText (message.isNotEmpty() ? message : fr (pageHint (page)), sideW + 22, 46, getWidth() - sideW - 44, 36, juce::Justification::topLeft, 2);
    }

    void resized() override
    {
        int y = getHeight() - 12;
        auto fromBottom = [&] (juce::Component& c, int h) { y -= h; c.setBounds (12, y, sideW - 25, h); y -= 6; };
        fromBottom (saveButton, 34);
        if (tryButton.isVisible())
            fromBottom (tryButton, 30);
        fromBottom (cancelButton, 30);
        if (canReplace)
        {
            y -= 26;
            replaceBox.setBounds (14, y, 38, 22);
            y -= 6;
        }
        const int top = 12 + numPages * 36 + 34;
        preview.setBounds (12, top, sideW - 25, juce::jmax (80, y - 4 - top));
        viewport.setBounds (sideW, 88, getWidth() - sideW, getHeight() - 88);
        codePage.setBounds (viewport.getBounds());
        picker.setBounds (sideW, 0, getWidth() - sideW, getHeight());
        layoutPages();
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = tabAt (e.position); if (h != hover) { hover = h; repaint (0, 0, sideW, getHeight()); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint (0, 0, sideW, getHeight()); }
    void mouseDown (const juce::MouseEvent& e) override { const int h = tabAt (e.position); if (h >= 0) showPage (h); }

private:
    static constexpr int sideW = 286;

    static const char* pageName (int i)
    {
        static const char* const n[] = { "Le son", "Le code", "Les boutons", "Le visuel", "La fiche" };
        return n[i];
    }
    static const char* pageHint (int i)
    {
        static const char* const n[] = { "Le son traverse ces briques de haut en bas. L'œil choisit les réglages visibles sur le module.",
                                         "Le code est vérifié pendant que tu écris. Clique un exemple à droite pour l'insérer.",
                                         "Choisis ce qu'on pourra régler sur ton module. Le reste garde sa valeur actuelle.",
                                         "Donne-lui son apparence. L'aperçu à gauche se met à jour tout de suite.",
                                         "Présente ton module. Seul le nom est obligatoire." };
        return n[i];
    }

    juce::Rectangle<float> tabRect (int i) const { return { 8.0f, 12.0f + 36.0f * (float) i, (float) sideW - 17.0f, 32.0f }; }
    int tabAt (juce::Point<float> p) const
    {
        for (int i = 0; i < numPages; ++i)
            if (tabRect (i).contains (p))
                return i;
        return -1;
    }
    juce::Component* current()
    {
        if (page == pageSound)    return &sound;
        if (page == pageControls) return controls.get();
        if (page == pageLook)     return lookPage.get();
        return &info;
    }

    void layoutPages()
    {
        const int w = viewport.getWidth() - viewport.getScrollBarThickness();
        sound.layoutFor (w);
        controls->layoutFor (w);
        lookPage->layoutFor (w);
        info.layoutFor (w);
    }

    // Un module sans brique, ou dont le code affiche est faux, ne peut pas etre enregistre.
    bool ready()
    {
        if (model.module.blocks.empty())
        {
            showPage (pageSound);
            message = fr ("Ajoute d'abord une brique ou du code.");
        }
        else if (codePage.hasError())
        {
            showPage (pageCode);
            message = fr ("Corrige d'abord le code :") + " " + codePage.errorText();
        }
        else
            return true;
        repaint();
        return false;
    }

    void attachControls()
    {
        controls->onChange = [this] { soundDirty = dirty = true; message = {}; triggerAsyncUpdate(); };
    }

    // Refait une page quand l'autre a change les valeurs. Sans "all" : seulement celle qu'on regarde (l'autre attendra d'etre affichee).
    void refreshPages (bool all)
    {
        const auto view = viewport.getViewPosition();
        const bool one = controlsDirty && (all || page == pageControls), two = soundDirty && (all || page == pageSound);
        if (one)
        {
            auto old = std::move (controls);
            controls = std::make_unique<ControlsPage> (model);
            attachControls();
            if (page == pageControls)
                viewport.setViewedComponent (controls.get(), false);
            controlsDirty = false;
        }
        if (two)
        {
            sound.rebuild();
            soundDirty = false;
        }
        if (one || two)
        {
            layoutPages();
            viewport.setViewPosition (view);
        }
    }

    // Change la liste des blocs : jamais pendant qu'un bouton de ces blocs est en train de repondre, donc un peu plus tard.
    void edit (std::function<void()> action)
    {
        message = {};
        dirty = true;
        pending.push_back (std::move (action));
        triggerAsyncUpdate();
    }

    void handleAsyncUpdate() override
    {
        if (! pending.empty())
        {
            const auto actions = std::exchange (pending, {});
            codeToShow = -1;
            for (auto& a : actions)
            {
                a();
                soundDirty = controlsDirty = true;            // les lignes ont change : les deux pages sont refaites avant tout autre usage
                refreshPages (true);
                codePage.sync();
            }
            if (codeToShow >= 0)
            {
                codePage.showBlock (codeToShow);
                showPage (pageCode);
            }
        }
        lookPage->sync();

        // texte fonce sur les themes dont la couleur principale est claire
        saveButton.setColour (juce::TextButton::textColourOffId, theme().accent.getPerceivedBrightness() < 0.55f ? juce::Colours::white : juce::Colour (0xff04211d));
        preview.show (model.build());
        controls->repaint();
        repaint();
    }

    CreatorModel model;
    SoundPage sound;
    CodePage codePage;
    std::unique_ptr<ControlsPage> controls;
    std::unique_ptr<LookPage> lookPage;      // creee apres le choix des colonnes de depart
    InfoPage info;
    ModulePreview preview;
    BrickPicker picker;
    juce::Viewport viewport;
    juce::TextButton saveButton, tryButton, cancelButton;
    juce::ToggleButton replaceBox;
    juce::String message;
    std::vector<std::function<void()>> pending;
    bool canReplace = false, soundDirty = false, controlsDirty = false, dirty = false;
    int page = 0, hover = -1, codeToShow = -1;
};

//==============================================================================
class ModuleCreatorWindow : public juce::DocumentWindow
{
public:
    explicit ModuleCreatorWindow (std::unique_ptr<ModuleCreatorContent> content)
        : DocumentWindow (fr ("Créer un module"), theme().window, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        content->onClose = [this] { setVisible (false); };
        content->onCancel = [this] { closeButtonPressed(); };
        setContentOwned (content.release(), false);
        setResizable (true, true);
        setResizeLimits (920, 600, 1800, 1300);
        centreWithSize (1080, 760);
        if (testMode())                          // jamais de fenetre a l'ecran pendant les controles
            return;
        setVisible (true);
        toFront (true);
    }

    void closeButtonPressed() override
    {
        if (content() == nullptr || ! content()->isDirty())
        {
            setVisible (false);
            return;
        }
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, fr ("Fermer sans enregistrer ?"), fr ("Ce que tu as fait dans cette fenêtre sera perdu."),
                                            fr ("Fermer"), fr ("Continuer à modifier"), this,
                                            juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ModuleCreatorWindow> (this)] (int ok)
                                            {
                                                if (ok == 1 && safe.getComponent() != nullptr)
                                                    safe->setVisible (false);
                                            }));
    }
    ModuleCreatorContent* content() const { return dynamic_cast<ModuleCreatorContent*> (getContentComponent()); }
};

} // namespace pb

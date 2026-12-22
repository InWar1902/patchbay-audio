#pragma once

#include "Cables.h"
#include "ModuleIcons.h"
#include "I18n.h"
#include <functional>

// Fenetre "Parametres" : rubriques a gauche (comme le guide), options a droite. Tout s'applique tout de suite.

namespace pb
{
// Ce que la fenetre demande a la fenetre principale (les options simples sont dans uiOptions()).
struct SettingsHost
{
    std::function<void()> optionsChanged;                    // applique et enregistre uiOptions()
    std::function<void (int)> setTheme, setBoxSize;
    std::function<void (Language)> setLanguage;
    std::function<void (bool)> setMinimap, setLibrary;
    std::function<bool()> minimapShown, libraryShown;
};

//==============================================================================
// Apercu : deux cables avec un faux son, dessines exactement comme dans le circuit.
class CablePreview : public juce::Component, private juce::Timer
{
public:
    CablePreview() { setInterceptsMouseClicks (false, false); startTimerHz (30); }
    ~CablePreview() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (t.canvas);
        g.fillRoundedRectangle (r, 10.0f);

        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, 10.0f);
        g.reduceClipRegion (clip);

        if (uiOptions().grid)
        {
            g.setColour (t.dots);
            for (float x = 12.0f; x < r.getWidth(); x += 24.0f)
                for (float y = 12.0f; y < r.getHeight(); y += 24.0f)
                    g.fillEllipse (x - 0.9f, y - 0.9f, 1.8f, 1.8f);
        }

        const float x1 = 60.0f, x2 = r.getWidth() - 60.0f, y1 = 34.0f, y2 = r.getHeight() - 62.0f;
        const Family fams[] = { Family::input, Family::eq };
        for (int ch = 0; ch < 2; ++ch)
        {
            const juce::Point<float> a (x1, y1 + 16.0f * (float) ch), b (x2, y2 + 16.0f * (float) ch);
            CableLook look;
            look.from = familyColour (fams[0]).brighter (0.35f).interpolatedWith (t.cable, 0.35f);
            look.to = familyColour (fams[1]).brighter (0.35f).interpolatedWith (t.cable, 0.35f);
            look.peak = level;
            look.phase = phase;
            drawCable (g, makeCable (a, b, uiOptions().cableShape, ch), look);
        }

        auto box = [&] (float x, float y, Family f)
        {
            const juce::Rectangle<float> b (x, y, 60.0f, 50.0f);
            g.setColour (t.node);
            g.fillRoundedRectangle (b, 7.0f);
            juce::Path head;
            head.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), 11.0f, 7.0f, 7.0f, true, true, false, false);
            g.setColour (familyColour (f));
            g.fillPath (head);
        };
        box (x1 - 60.0f, y1 - 17.0f, fams[0]);
        box (x2, y2 - 17.0f, fams[1]);
        for (int ch = 0; ch < 2; ++ch)
            for (auto p : { juce::Point<float> (x1, y1 + 16.0f * (float) ch), juce::Point<float> (x2, y2 + 16.0f * (float) ch) })
            {
                g.setColour (t.node.darker (0.4f));
                g.fillEllipse (p.x - 5.5f, p.y - 5.5f, 11.0f, 11.0f);
                g.setColour (t.port);
                g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
            }
    }

private:
    void timerCallback() override
    {
        const int hz = uiOptions().smoothness == 1 ? 60 : 30;
        if (getTimerInterval() != 1000 / hz)
            startTimerHz (hz);
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.0, 0.1, (now - last) * 0.001);
        last = now;
        phase = std::fmod (phase + dt * flowPixelsPerSecond(), 58000.0f);
        level = juce::Decibels::decibelsToGain (-16.0f + 15.0f * (float) std::sin (now * 0.0016));     // le volume monte et descend
        if (isShowing() && (uiOptions().flowOn() || uiOptions().cableColour == 2))
            repaint();
    }

    double last = juce::Time::getMillisecondCounterHiRes();
    float phase = 30.0f, level = 0.35f;
};

//==============================================================================
// Une page d'options : titre, apercu eventuel, puis une carte par option.
class SettingsPage : public juce::Component
{
public:
    std::function<void()> onAnyChange;

    void clear (const juce::String& newTitle, const juce::String& newIntro, bool withPreview)
    {
        items.clear();
        title = newTitle;
        intro = newIntro;
        preview.reset();
        if (withPreview)
        {
            preview = std::make_unique<CablePreview>();
            addAndMakeVisible (*preview);
        }
    }

    void addToggle (const char* label, const char* text, std::function<bool()> get, std::function<void (bool)> set, std::function<bool()> enabledIf = {})
    {
        auto b = std::make_unique<juce::ToggleButton>();
        auto* p = b.get();
        p->onClick = [this, p, set] { set (p->getToggleState()); changed(); };
        add (std::move (b), label, text, [p, get] { p->setToggleState (get(), juce::dontSendNotification); }, std::move (enabledIf), 38, 22);
    }

    void addChoice (const char* label, const char* text, const juce::StringArray& choices, std::function<int()> get, std::function<void (int)> set,
                    std::function<bool()> enabledIf = {})
    {
        auto c = std::make_unique<juce::ComboBox>();
        auto* p = c.get();
        p->addItemList (choices, 1);
        p->onChange = [this, p, set] { set (p->getSelectedId() - 1); changed(); };
        add (std::move (c), label, text, [p, get] { p->setSelectedId (get() + 1, juce::dontSendNotification); }, std::move (enabledIf), 190, 28);
    }

    // Relit toutes les valeurs (elles peuvent aussi changer depuis la barre d'outils ou les menus).
    void sync()
    {
        for (auto& i : items)
        {
            i->pull();
            const bool on = i->enabledIf == nullptr || i->enabledIf();
            i->control->setEnabled (on);
            i->control->setAlpha (on ? 1.0f : 0.4f);
            i->enabled = on;
        }
        repaint();
    }

    void layoutFor (int width)
    {
        const int w = juce::jmax (340, width);
        int y = 24 + 34;
        introLayout = makeLayout (intro, 13.5f, theme().textDim, w - 2 * margin);
        y += juce::roundToInt (introLayout.getHeight()) + 16;
        if (preview != nullptr)
        {
            preview->setBounds (margin, y, w - 2 * margin, 150);
            y += 150 + 14;
        }
        for (auto& i : items)
        {
            const int textW = w - 2 * margin - 2 * inner - i->controlW - 16;
            i->layout = makeLayout (i->text, 12.5f, theme().textDim, textW);
            const int h = juce::jmax (54, 12 + 20 + juce::roundToInt (i->layout.getHeight()) + 12);
            i->area = { margin, y, w - 2 * margin, h };
            i->control->setBounds (i->area.getRight() - inner - i->controlW, y + (h - i->controlH) / 2, i->controlW, i->controlH);
            y += h + 8;
        }
        setSize (w, y + 14);
        repaint();
    }

    int getNumItems() const { return (int) items.size(); }
    juce::Component* getControl (int i) const { return items[(size_t) i]->control.get(); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
        g.drawText (title, margin, 18, getWidth() - 2 * margin, 32, juce::Justification::centredLeft);
        introLayout.draw (g, { (float) margin, 58.0f, (float) (getWidth() - 2 * margin), introLayout.getHeight() + 2.0f });

        for (auto& i : items)
        {
            const auto r = i->area.toFloat();
            g.setColour (t.node.withAlpha (0.75f));
            g.fillRoundedRectangle (r, 9.0f);
            g.setColour ((t.dark ? juce::Colours::white : juce::Colours::black).withAlpha (0.06f));
            g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);

            juce::Graphics::ScopedSaveState save (g);
            const int textW = i->area.getWidth() - 2 * inner - i->controlW - 16;
            const float textH = 20.0f + i->layout.getHeight();
            const float top = r.getCentreY() - textH * 0.5f;
            g.setColour (t.text.withAlpha (i->enabled ? 1.0f : 0.45f));
            g.setFont (juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
            g.drawText (i->label, i->area.getX() + inner, (int) top - 1, textW, 20, juce::Justification::centredLeft, true);
            if (! i->enabled)
                g.beginTransparencyLayer (0.45f);
            i->layout.draw (g, { r.getX() + (float) inner, top + 20.0f, (float) textW, i->layout.getHeight() + 2.0f });
            if (! i->enabled)
                g.endTransparencyLayer();
        }
    }

private:
    static constexpr int margin = 24, inner = 14;

    struct Item
    {
        std::unique_ptr<juce::Component> control;
        juce::String label, text;
        std::function<void()> pull;
        std::function<bool()> enabledIf;
        int controlW = 0, controlH = 0;
        bool enabled = true;
        juce::Rectangle<int> area;
        juce::TextLayout layout;
    };

    static juce::TextLayout makeLayout (const juce::String& s, float size, juce::Colour c, int width)
    {
        juce::AttributedString a;
        a.setLineSpacing (2.0f);
        a.append (s, juce::Font (juce::FontOptions (size)), c);
        juce::TextLayout l;
        l.createLayout (a, (float) juce::jmax (80, width));
        return l;
    }

    void add (std::unique_ptr<juce::Component> c, const char* label, const char* text, std::function<void()> pull, std::function<bool()> enabledIf, int w, int h)
    {
        auto i = std::make_unique<Item>();
        i->label = fr (label);
        i->text = fr (text);
        i->pull = std::move (pull);
        i->enabledIf = std::move (enabledIf);
        i->controlW = w;
        i->controlH = h;
        c->setTitle (i->label);
        addAndMakeVisible (*c);
        i->control = std::move (c);
        items.push_back (std::move (i));
    }

    void changed()
    {
        sync();
        if (preview != nullptr)
            preview->repaint();
        if (onAnyChange)
            onAnyChange();
    }

    juce::String title, intro;
    juce::TextLayout introLayout;
    std::unique_ptr<CablePreview> preview;
    std::vector<std::unique_ptr<Item>> items;
};

//==============================================================================
class SettingsContent : public juce::Component
{
public:
    static constexpr int numSections = 3;

    explicit SettingsContent (SettingsHost h) : host (std::move (h))
    {
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&page, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (resetButton);
        resetButton.onClick = [this]
        {
            uiOptions() = UiOptions();
            page.sync();
            notify();
        };
        page.onAnyChange = [this] { notify(); };
        showSection (0);
    }

    void showSection (int s)
    {
        section = juce::jlimit (0, numSections - 1, s);
        buildPage();
        viewport.setViewPosition (0, 0);
        repaint();
    }

    // Theme, taille... changes ailleurs dans le logiciel.
    void refresh()
    {
        page.sync();
        resized();
        repaint();
    }

    void refreshLanguage()
    {
        buildPage();
        repaint();
    }

    SettingsPage& getPage() { return page; }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.window);
        g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.03f), 0.0f, t.panel.darker (0.12f), (float) getHeight()));
        g.fillRect (0, 0, listW, getHeight());
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (listW - 1, 0, 1, getHeight());

        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (fr ("Paramètres"), 16, 10, listW - 32, 26, juce::Justification::centredLeft);

        for (int i = 0; i < numSections; ++i)
        {
            const auto r = rowRect (i);
            const bool sel = i == section;
            if (sel || i == hover)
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
            if (i == 1)            // cable : une courbe entre deux prises
            {
                drawChipBackground (g, Family::eq, chip);
                const auto c = chip.reduced (4.5f);
                juce::Path p;
                p.startNewSubPath (c.getX() + 1.5f, c.getY() + 2.0f);
                p.cubicTo (c.getRight(), c.getY() + 1.0f, c.getX(), c.getBottom() - 1.0f, c.getRight() - 1.5f, c.getBottom() - 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.95f));
                g.strokePath (p, juce::PathStrokeType (1.4f));
                g.fillEllipse (c.getX() - 0.6f, c.getY(), 4.0f, 4.0f);
                g.fillEllipse (c.getRight() - 3.4f, c.getBottom() - 4.0f, 4.0f, 4.0f);
            }
            else
            {
                drawModuleChip (g, i == 0 ? "eq3" : "exciter", i == 0 ? Family::input : Family::fx, chip);
            }

            g.setColour (sel ? t.text : t.text.withAlpha (0.88f));
            g.setFont (juce::Font (juce::FontOptions (13.5f)));
            g.drawText (fr (sectionName (i)), (int) r.getX() + 38, (int) r.getY(), listW - 62, (int) r.getHeight(), juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        resetButton.setBounds (12, getHeight() - 42, listW - 25, 30);
        viewport.setBounds (listW, 0, getWidth() - listW, getHeight());
        page.layoutFor (viewport.getWidth() - viewport.getScrollBarThickness());
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int r = rowAt (e.position);
        if (r != hover) { hover = r; repaint (0, 0, listW, getHeight()); }
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint (0, 0, listW, getHeight()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int r = rowAt (e.position);
        if (r >= 0 && r != section)
            showSection (r);
    }

private:
    static constexpr int listW = 208;

    static const char* sectionName (int i)
    {
        static const char* const names[] = { "Apparence", "Câbles", "Animations" };
        return names[i];
    }

    juce::Rectangle<float> rowRect (int i) const { return { 8.0f, 46.0f + 36.0f * (float) i, (float) listW - 17.0f, 32.0f }; }
    int rowAt (juce::Point<float> p) const
    {
        for (int i = 0; i < numSections; ++i)
            if (rowRect (i).contains (p))
                return i;
        return -1;
    }

    void notify() { if (host.optionsChanged) host.optionsChanged(); }

    void buildPage()
    {
        auto& o = uiOptions();
        resetButton.setButtonText (fr ("Remettre par défaut"));
        resetButton.setTooltip (fr ("Remet les câbles, les animations, la grille et les infobulles comme au départ. Le thème, la taille et la langue ne changent pas."));

        if (section == 0)
        {
            page.clear (fr ("Apparence"), fr ("L'allure générale du logiciel. Chaque changement s'applique tout de suite et reste mémorisé."), false);

            juce::StringArray themes, sizes;
            for (auto& t : allThemes())   themes.add (fr (t.name));
            for (auto& m : allMetrics())  sizes.add (fr (m.name));
            page.addChoice ("Thème", "Les couleurs de tout le logiciel.", themes,
                            [] { return currentThemeIndex(); }, [this] (int i) { if (host.setTheme) host.setTheme (i); });
            page.addChoice ("Taille des boîtes", "La taille des modules dans le circuit. Remet aussi les largeurs réglées à la main.", sizes,
                            [] { return currentSizeIndex(); }, [this] (int i) { if (host.setBoxSize) host.setBoxSize (i); });
            page.addChoice ("Langue", "La langue des menus, des modules et de l'aide.", { "English", juce::String (juce::CharPointer_UTF8 ("Fran\xc3\xa7" "ais")) },
                            [] { return isFrench() ? 1 : 0; }, [this] (int i) { if (host.setLanguage) host.setLanguage (i == 1 ? Language::french : Language::english); });
            page.addToggle ("Panneau des modules", "La liste des modules et des plugins, à gauche.",
                            [this] { return host.libraryShown == nullptr || host.libraryShown(); }, [this] (bool on) { if (host.setLibrary) host.setLibrary (on); });
            page.addToggle ("Mini-carte", "La vue d'ensemble du circuit, en bas à droite.",
                            [this] { return host.minimapShown == nullptr || host.minimapShown(); }, [this] (bool on) { if (host.setMinimap) host.setMinimap (on); });
            page.addToggle ("Grille de points", "Les petits points sur le fond du circuit.", [&o] { return o.grid; }, [&o] (bool on) { o.grid = on; });
            page.addToggle ("Infobulles", "Les petites explications qui apparaissent quand la souris reste sur un réglage.", [&o] { return o.tooltips; }, [&o] (bool on) { o.tooltips = on; });
        }
        else if (section == 1)
        {
            page.clear (fr ("Câbles"), fr ("La forme et les couleurs des câbles. L'aperçu montre le résultat avec un faux son."), true);
            page.addChoice ("Forme", "Souples : une courbe douce. Tombants : ils pendent comme de vrais câbles. Droits : des lignes avec des angles.",
                            { fr ("Souples"), fr ("Tombants"), fr ("Droits") }, [&o] { return o.cableShape; }, [&o] (int i) { o.cableShape = i; });
            page.addChoice ("Épaisseur", "La grosseur des câbles.", { fr ("Fins"), fr ("Moyens"), fr ("Épais") },
                            [&o] { return o.cableWidth; }, [&o] (int i) { o.cableWidth = i; });
            page.addChoice ("Couleur", "Selon le volume : vert quand tout va bien, orange quand c'est fort, rouge quand ça risque de saturer, gris sans son.",
                            { fr ("Selon les modules"), fr ("Couleur du thème"), fr ("Selon le volume") }, [&o] { return o.cableColour; }, [&o] (int i) { o.cableColour = i; });
            page.addToggle ("Halo lumineux", "Une lueur autour des câbles, plus forte quand le son passe.", [&o] { return o.cableGlow; }, [&o] (bool on) { o.cableGlow = on; });
        }
        else
        {
            page.clear (fr ("Animations"), fr ("Coupe ce que tu veux pour un affichage plus calme ou pour soulager un ordinateur lent. Le son n'est pas concerné."), true);
            page.addToggle ("Toutes les animations", "L'interrupteur général. Désactivé, plus rien ne bouge à part les vu-mètres et les écrans des modules.",
                            [&o] { return o.animations; }, [&o] (bool on) { o.animations = on; });
            page.addToggle ("Câbles animés", "Des lumières avancent dans les câbles quand le son passe : tu vois tout de suite où il s'arrête.",
                            [&o] { return o.cableFlow; }, [&o] (bool on) { o.cableFlow = on; }, [&o] { return o.animations; });
            page.addChoice ("Vitesse des lumières", "Seulement pour l'affichage : la vitesse ne dit rien sur le son.", { fr ("Lente"), fr ("Moyenne"), fr ("Rapide") },
                            [&o] { return o.flowSpeed; }, [&o] (int i) { o.flowSpeed = i; }, [&o] { return o.flowOn(); });
            page.addToggle ("Fondus et transitions", "Les boutons qui s'éclairent en douceur, les boîtes qui apparaissent en fondu, le voyant qui respire.",
                            [&o] { return o.fades; }, [&o] (bool on) { o.fades = on; }, [&o] { return o.animations; });
            page.addChoice ("Fluidité", "60 images par seconde est plus fluide, mais demande plus à la carte graphique.",
                            { fr ("30 images/s"), fr ("60 images/s") }, [&o] { return o.smoothness; }, [&o] (int i) { o.smoothness = i; }, [&o] { return o.animations; });
        }
        page.sync();
        resized();
    }

    SettingsHost host;
    juce::Viewport viewport;
    SettingsPage page;
    juce::TextButton resetButton;
    int section = 0, hover = -1;
};

//==============================================================================
class SettingsWindow : public juce::DocumentWindow
{
public:
    explicit SettingsWindow (SettingsHost host)
        : DocumentWindow (fr ("Paramètres"), theme().window, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new SettingsContent (std::move (host)), false);
        setResizable (true, true);
        setResizeLimits (600, 400, 1400, 1100);
        centreWithSize (820, 640);
    }

    void closeButtonPressed() override { setVisible (false); }

    SettingsContent& content() { return *dynamic_cast<SettingsContent*> (getContentComponent()); }

    void showWindow()
    {
        refresh();
        setVisible (true);
        toFront (true);
    }

    void refresh()
    {
        setBackgroundColour (theme().window);
        sendLookAndFeelChange();
        content().refresh();
    }

    void refreshLanguage()
    {
        setName (fr ("Paramètres"));
        content().refreshLanguage();
    }
};

//==============================================================================
// Bouton rond dente (parametres) de la barre d'outils.
class GearButton : public juce::Button
{
public:
    GearButton() : juce::Button ("settings") {}

    void paintButton (juce::Graphics& g, bool hi, bool down) override
    {
        getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), hi, down);

        const auto c = getLocalBounds().toFloat().getCentre();
        constexpr int teeth = 8;
        constexpr float pi = juce::MathConstants<float>::pi;
        juce::Path p;
        bool started = false;
        for (int i = 0; i < teeth; ++i)
        {
            const float m = 2.0f * pi * (float) i / (float) teeth, half = pi / (float) teeth;
            const std::pair<float, float> corners[] = { { m - half * 0.95f, 5.9f }, { m - half * 0.5f, 8.2f }, { m + half * 0.5f, 8.2f }, { m + half * 0.95f, 5.9f } };
            for (auto& [angle, radius] : corners)
            {
                const auto q = c.getPointOnCircumference (radius, angle);
                if (started) p.lineTo (q); else p.startNewSubPath (q);
                started = true;
            }
        }
        p.closeSubPath();
        p.addEllipse (c.x - 2.8f, c.y - 2.8f, 5.6f, 5.6f);
        p.setUsingNonZeroWinding (false);
        g.setColour (theme().text.withAlpha (hi ? 1.0f : 0.85f));
        g.fillPath (p);
    }
};

} // namespace pb

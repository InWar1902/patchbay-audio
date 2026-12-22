#pragma once

#include "Theme.h"
#include "UiOptions.h"
#include <vector>

// Apparence de l'application : boutons, curseurs, listes deroulantes, menus, petites animations, icones.
// Tout le dessin des controles passe ici (LookAndFeel) pour que l'ensemble reste coherent.

namespace pb
{
//==============================================================================
// Majuscules y compris pour les lettres accentuees.
inline juce::String upperFr (juce::String s)
{
    return s.toUpperCase().replace (juce::String (juce::CharPointer_UTF8 ("\xc3\xa9")), juce::String (juce::CharPointer_UTF8 ("\xc3\x89")))
                          .replace (juce::String (juce::CharPointer_UTF8 ("\xc3\xa8")), juce::String (juce::CharPointer_UTF8 ("\xc3\x88")))
                          .replace (juce::String (juce::CharPointer_UTF8 ("\xc3\xaa")), juce::String (juce::CharPointer_UTF8 ("\xc3\x8a")))
                          .replace (juce::String (juce::CharPointer_UTF8 ("\xc3\xa0")), juce::String (juce::CharPointer_UTF8 ("\xc3\x80")));
}

// Ombre douce : plusieurs rectangles arrondis empiles, de plus en plus larges et transparents.
inline void drawSoftShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float spread, float alpha,
                            juce::Colour colour = juce::Colours::black, float offsetY = 3.0f)
{
    constexpr int layers = 8;
    for (int i = layers; i >= 1; --i)
    {
        const float t = (float) i / (float) layers;
        g.setColour (colour.withAlpha (alpha * 0.22f * (1.0f - t * 0.55f) / (float) layers * 4.0f));
        g.fillRoundedRectangle (r.expanded (spread * t).translated (0.0f, offsetY * (1.0f - t * 0.4f)), radius + spread * t);
    }
}

// Petite icone vectorielle de la famille d'un module (dans une case de 16 x 16).
inline void drawFamilyIcon (juce::Graphics& g, Family f, juce::Rectangle<float> box, juce::Colour col, float stroke = 1.6f)
{
    const auto s = juce::jmin (box.getWidth(), box.getHeight()) / 16.0f;
    const auto o = box.getCentre() - juce::Point<float> (8.0f * s, 8.0f * s);
    auto P = [&] (float x, float y) { return juce::Point<float> (o.x + x * s, o.y + y * s); };

    g.setColour (col);
    const juce::PathStrokeType st (stroke * juce::jmax (0.8f, s), juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p;

    switch (f)
    {
        case Family::input:   // fleche qui entre dans une barre
            p.startNewSubPath (P (2.0f, 8.0f));  p.lineTo (P (10.0f, 8.0f));
            p.startNewSubPath (P (7.0f, 4.5f));  p.lineTo (P (10.5f, 8.0f));  p.lineTo (P (7.0f, 11.5f));
            p.startNewSubPath (P (13.0f, 3.0f)); p.lineTo (P (13.0f, 13.0f));
            break;
        case Family::output:  // fleche qui sort d'une barre
            p.startNewSubPath (P (3.0f, 3.0f));  p.lineTo (P (3.0f, 13.0f));
            p.startNewSubPath (P (6.5f, 8.0f));  p.lineTo (P (14.0f, 8.0f));
            p.startNewSubPath (P (10.5f, 4.5f)); p.lineTo (P (14.0f, 8.0f));  p.lineTo (P (10.5f, 11.5f));
            break;
        case Family::eq:      // courbe
            p.startNewSubPath (P (1.5f, 10.5f));
            p.cubicTo (P (4.5f, 10.5f), P (5.0f, 3.0f), P (8.0f, 4.0f));
            p.cubicTo (P (10.5f, 5.0f), P (11.0f, 12.5f), P (14.5f, 6.0f));
            break;
        case Family::dynamics: // barres decroissantes
            p.startNewSubPath (P (3.0f, 8.0f - 5.0f));  p.lineTo (P (3.0f, 8.0f + 5.0f));
            p.startNewSubPath (P (6.5f, 8.0f - 3.5f));  p.lineTo (P (6.5f, 8.0f + 3.5f));
            p.startNewSubPath (P (10.0f, 8.0f - 2.0f)); p.lineTo (P (10.0f, 8.0f + 2.0f));
            p.startNewSubPath (P (13.5f, 8.0f - 0.8f)); p.lineTo (P (13.5f, 8.0f + 0.8f));
            break;
        case Family::fx:      // un point et trois ondes qui s'eloignent (echo)
        {
            const float cx = 3.5f * s + o.x, cy = 8.0f * s + o.y;
            for (int k = 1; k <= 3; ++k)
                p.addCentredArc (cx, cy, 3.4f * (float) k * s, 3.4f * (float) k * s, 0.0f,
                                 juce::MathConstants<float>::halfPi - 0.85f, juce::MathConstants<float>::halfPi + 0.85f, true);
            g.strokePath (p, st);
            g.fillEllipse (cx - 1.6f * s, cy - 1.6f * s, 3.2f * s, 3.2f * s);
            return;
        }
        case Family::plugin:  // une fiche (prise) avec deux broches
            p.addRoundedRectangle (P (3.5f, 6.0f).x, P (3.5f, 6.0f).y, 9.0f * s, 6.5f * s, 1.8f * s);
            p.startNewSubPath (P (6.0f, 6.0f));  p.lineTo (P (6.0f, 2.5f));
            p.startNewSubPath (P (10.0f, 6.0f)); p.lineTo (P (10.0f, 2.5f));
            p.startNewSubPath (P (8.0f, 12.5f)); p.lineTo (P (8.0f, 14.5f));
            break;
        case Family::tools:   // deux curseurs
            p.startNewSubPath (P (2.0f, 5.0f));  p.lineTo (P (14.0f, 5.0f));
            p.startNewSubPath (P (2.0f, 11.0f)); p.lineTo (P (14.0f, 11.0f));
            g.strokePath (p, st);
            g.fillEllipse (P (10.0f, 5.0f).x - 2.2f * s, P (10.0f, 5.0f).y - 2.2f * s, 4.4f * s, 4.4f * s);
            g.fillEllipse (P (5.5f, 11.0f).x - 2.2f * s, P (5.5f, 11.0f).y - 2.2f * s, 4.4f * s, 4.4f * s);
            return;
    }
    g.strokePath (p, st);
}

// Fond colore d'une pastille d'icone (l'icone elle-meme : voir ModuleIcons.h).
inline void drawChipBackground (juce::Graphics& g, Family f, juce::Rectangle<float> r)
{
    const auto c = familyColour (f);
    g.setGradientFill (juce::ColourGradient (c.brighter (0.25f), r.getX(), r.getY(), c.darker (0.25f), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle (r, r.getHeight() * 0.3f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.3f, 1.0f);
}

//==============================================================================
class PremiumLookAndFeel : public juce::LookAndFeel_V4, private juce::Timer
{
public:
    PremiumLookAndFeel() { setDefaultSansSerifTypefaceName ("Segoe UI"); }
    ~PremiumLookAndFeel() override { stopTimer(); }

    // Valeur 0..1 qui rejoint doucement "target" (survol, etat actif...). A appeler pendant le dessin,
    // une seule fois par composant (il n'y a qu'une valeur memorisee pour chacun).
    float animLevel (juce::Component& c, bool target, float speed = 0.22f)
    {
        for (auto& a : anims)
        {
            if (a.comp.getComponent() == &c)
            {
                a.target = target ? 1.0f : 0.0f;
                a.speed = speed;
                if (! uiOptions().fadesOn())      // fondus desactives : l'etat change d'un coup
                    a.v = a.target;
                if (a.v != a.target && ! isTimerRunning())
                    startTimerHz (60);
                return a.v;
            }
        }

        Anim a;
        a.comp = &c;
        a.v = target ? 1.0f : 0.0f;       // premiere fois : pas d'animation, on affiche directement l'etat
        a.target = a.v;
        a.speed = speed;
        anims.push_back (a);
        return a.v;
    }

    // Pour l'auto-test : fait avancer les animations comme si le temps passait.
    void stepAnimations (int steps) { while (--steps >= 0) timerCallback(); }

    //--- polices ------------------------------------------------------------------------
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return juce::Font (juce::FontOptions (juce::jmin (13.0f, (float) b.getHeight() * 0.62f))); }
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (13.5f)); }
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override { return juce::Font (juce::FontOptions (13.5f)); }

    //--- boutons ------------------------------------------------------------------------
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool hi, bool down) override
    {
        const auto& t = theme();
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float radius = 9.0f;
        const bool primary = (bool) b.getProperties().getWithDefault ("primary", false);
        const bool active = b.getToggleState();
        const float hv = animLevel (b, (hi || down) && b.isEnabled(), 0.3f);

        juce::Colour top, bottom;
        const bool danger = (bool) b.getProperties().getWithDefault ("danger", false);
        if (primary || (danger && active))
        {
            const auto c = danger ? t.meterHot : (active ? t.meterOk : t.accent);
            top = c.brighter (0.10f + 0.06f * hv);
            bottom = c.darker (0.22f);
        }
        else
        {
            top = bg.brighter (0.10f + 0.07f * hv);
            bottom = bg.darker (0.10f);
        }
        if (down)
        {
            top = top.darker (0.12f);
            bottom = bottom.darker (0.12f);
        }

        if (! b.isEnabled())
        {
            top = top.withMultipliedAlpha (0.5f);
            bottom = bottom.withMultipliedAlpha (0.5f);
        }

        if (primary && active)   // halo quand le son est en marche
        {
            g.setColour (t.meterOk.withAlpha (0.10f + 0.06f * hv));
            g.fillRoundedRectangle (r.expanded (1.5f), radius + 1.5f);
        }

        g.setGradientFill (juce::ColourGradient::vertical (top, r.getY(), bottom, r.getBottom()));
        g.fillRoundedRectangle (r, radius);

        // reflet en haut
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (down ? 0.0f : 0.10f), r.getY(),
                                                           juce::Colours::transparentWhite, r.getY() + r.getHeight() * 0.55f));
        g.fillRoundedRectangle (r.reduced (1.0f, 1.0f), radius - 1.0f);

        g.setColour (primary ? (active ? t.meterOk : t.accent).brighter (0.35f).withAlpha (0.55f)
                             : juce::Colours::white.withAlpha (0.07f + 0.05f * hv));
        g.drawRoundedRectangle (r, radius, 1.0f);

        if (! primary && hv > 0.01f)
        {
            g.setColour (t.accent.withAlpha (0.38f * hv));
            g.drawRoundedRectangle (r, radius, 1.2f);
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hi, bool down) override
    {
        const auto& t = theme();
        auto r = b.getLocalBounds().toFloat();
        const float h = juce::jmin (18.0f, r.getHeight() - 2.0f), w = h * 1.8f;
        const juce::Rectangle<float> sw (r.getX() + 2.0f, r.getCentreY() - h * 0.5f, w, h);
        const float on = animLevel (b, b.getToggleState(), 0.24f);
        const float hv = hi || down ? 1.0f : 0.0f;      // pas d'animLevel ici : une seule animation par composant, deja prise par « on »

        const auto offCol = t.control.darker (0.15f);
        g.setColour (offCol.interpolatedWith (t.accent, on).brighter (0.05f * hv));
        g.fillRoundedRectangle (sw, h * 0.5f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (sw.reduced (0.5f), h * 0.5f, 1.0f);

        const float kd = h - 5.0f;
        const float kx = sw.getX() + 2.5f + on * (w - kd - 5.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillEllipse (kx, sw.getY() + 2.5f + 0.8f, kd, kd);
        g.setColour (juce::Colours::white.interpolatedWith (juce::Colour (0xffeef2f7), 0.5f));
        g.fillEllipse (kx, sw.getY() + 2.5f, kd, kd);

        g.setColour (b.findColour (juce::ToggleButton::textColourId));
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (b.getButtonText(), (int) sw.getRight() + 8, 0, b.getWidth() - (int) sw.getRight() - 8, b.getHeight(),
                    juce::Justification::centredLeft);
    }

    //--- liste deroulante ----------------------------------------------------------------
    void drawComboBox (juce::Graphics& g, int width, int height, bool down, int, int, int, int, juce::ComboBox& box) override
    {
        const auto& t = theme();
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        const float radius = juce::jmin (8.0f, r.getHeight() * 0.42f);
        const float hv = animLevel (box, (box.isMouseOver (true) || down) && box.isEnabled(), 0.3f);
        const auto bg = box.findColour (juce::ComboBox::backgroundColourId);

        g.setGradientFill (juce::ColourGradient::vertical (bg.brighter (0.07f + 0.05f * hv), r.getY(), bg.darker (0.12f), r.getBottom()));
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r, radius, 1.0f);
        if (hv > 0.01f)
        {
            g.setColour (t.accent.withAlpha (0.35f * hv));
            g.drawRoundedRectangle (r, radius, 1.1f);
        }

        const float cx = (float) width - 12.0f, cy = (float) height * 0.5f;
        juce::Path chevron;
        chevron.startNewSubPath (cx - 3.5f, cy - 1.8f);
        chevron.lineTo (cx, cy + 1.8f);
        chevron.lineTo (cx + 3.5f, cy - 1.8f);
        g.setColour (t.textDim.interpolatedWith (t.text, hv));
        g.strokePath (chevron, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (9, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    //--- curseurs --------------------------------------------------------------------------
    int getSliderThumbRadius (juce::Slider&) override { return 8; }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        const auto& t = theme();

        if (style == juce::Slider::LinearBar)
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (0.5f);
            const float radius = juce::jmin (7.0f, r.getHeight() * 0.42f);
            const auto col = s.findColour (juce::Slider::trackColourId);
            const float hv = animLevel (s, s.isMouseOverOrDragging() && s.isEnabled(), 0.3f);

            g.setColour (t.canvas.darker (0.1f));
            g.fillRoundedRectangle (r, radius);

            juce::Graphics::ScopedSaveState save (g);
            juce::Path clip;
            clip.addRoundedRectangle (r, radius);
            g.reduceClipRegion (clip);
            const float w = juce::jlimit (0.0f, r.getWidth(), pos - r.getX());
            g.setGradientFill (juce::ColourGradient (col.withAlpha (0.80f), r.getX(), 0.0f,
                                                     col.withAlpha (0.38f), r.getX() + juce::jmax (1.0f, w), 0.0f, false));
            g.fillRect (r.withWidth (w));
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.10f), r.getY(),
                                                               juce::Colours::transparentWhite, r.getCentreY()));
            g.fillRect (r);
            g.setColour (juce::Colours::white.withAlpha (0.06f + 0.06f * hv));
            g.drawRoundedRectangle (r, radius, 1.0f);
            return;
        }

        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, pos, minPos, maxPos, style, s);
            return;
        }

        const float cy = (float) y + (float) height * 0.5f;
        const float th = 5.0f;
        const juce::Rectangle<float> track ((float) x + 2.0f, cy - th * 0.5f, (float) width - 4.0f, th);
        const float hv = animLevel (s, s.isMouseOverOrDragging() && s.isEnabled(), 0.28f);

        g.setColour (t.canvas.darker (0.15f));
        g.fillRoundedRectangle (track.expanded (0.0f, 0.5f), th * 0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawRoundedRectangle (track.expanded (0.0f, 0.5f), th * 0.5f, 1.0f);

        const float fillW = juce::jlimit (0.0f, track.getWidth(), pos - track.getX());
        if (fillW > 0.5f)
        {
            g.setGradientFill (juce::ColourGradient (t.accent, track.getX(), 0.0f, t.cableDrag, track.getRight(), 0.0f, false));
            g.fillRoundedRectangle (track.withWidth (juce::jmax (th, fillW)), th * 0.5f);
        }

        const float d = 13.0f;
        const juce::Point<float> c (juce::jlimit (track.getX(), track.getRight(), pos), cy);

        g.setColour (t.accent.withAlpha (0.10f + 0.16f * hv));
        g.fillEllipse (c.x - d * 0.5f - 4.0f, c.y - d * 0.5f - 4.0f, d + 8.0f, d + 8.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f + 1.2f, d, d);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white, c.y - d * 0.5f, juce::Colour (0xffcfd6e2), c.y + d * 0.5f));
        g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
        g.setColour (t.accent.withAlpha (0.85f));
        g.drawEllipse (c.x - d * 0.5f + 0.5f, c.y - d * 0.5f + 0.5f, d - 1.0f, d - 1.0f, 1.2f);
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (juce::Font (juce::FontOptions (12.5f)));
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (auto* s = dynamic_cast<juce::Slider*> (l.getParentComponent()))
        {
            if (s->getSliderStyle() != juce::Slider::LinearBar && ! l.isBeingEdited())
            {
                const auto& t = theme();
                auto r = l.getLocalBounds().toFloat().reduced (0.5f);
                g.setColour (t.canvas.darker (0.1f));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.drawRoundedRectangle (r, 6.0f, 1.0f);
                g.setColour (t.text);
                g.setFont (l.getFont());
                g.drawText (l.getText(), l.getLocalBounds().reduced (3, 0), juce::Justification::centred, true);
                return;
            }
        }
        LookAndFeel_V4::drawLabel (g, l);
    }

    //--- champ de recherche --------------------------------------------------------------
    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        const auto& t = theme();
        g.setColour (t.canvas.darker (0.08f));
        g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 8.0f);
        juce::ignoreUnused (e);
    }

    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        const auto& t = theme();
        const bool focus = e.hasKeyboardFocus (true);
        g.setColour (focus ? t.accent.withAlpha (0.8f) : juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 8.0f, focus ? 1.4f : 1.0f);
    }

    //--- menus ---------------------------------------------------------------------------------
    int getPopupMenuBorderSize() override { return 6; }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override { paintPopupBackground (g, width, height); }
    void drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int width, int height, const juce::PopupMenu::Options&) override
    {
        paintPopupBackground (g, width, height);
    }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& w, int& h) override
    {
        LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, w, h);
        w += 26;
        h = isSeparator ? 10 : juce::jmax (28, h + 6);
    }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcut,
                            const juce::Drawable*, const juce::Colour* textColour) override
    {
        const auto& t = theme();
        if (isSeparator)
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (area.reduced (10, 0).withHeight (1).withY (area.getCentreY()));
            return;
        }

        auto r = area.toFloat().reduced (3.0f, 1.0f);
        if (isHighlighted && isActive)
        {
            g.setGradientFill (juce::ColourGradient (t.accent.withAlpha (0.22f), r.getX(), 0.0f, t.accent.withAlpha (0.10f), r.getRight(), 0.0f, false));
            g.fillRoundedRectangle (r, 7.0f);
        }

        auto col = textColour != nullptr ? *textColour : t.text;
        if (! isActive)
            col = col.withAlpha (0.4f);

        g.setColour (col);
        g.setFont (getPopupMenuFont());
        auto tr = area.reduced (14, 0);
        if (isTicked)
        {
            g.setColour (t.accent);
            g.fillEllipse (area.getX() + 6.0f, (float) area.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour (col);
        }
        g.drawText (text, tr, juce::Justification::centredLeft, true);

        if (shortcut.isNotEmpty())
        {
            g.setColour (t.textDim);
            g.drawText (shortcut, tr, juce::Justification::centredRight, true);
        }

        if (hasSubMenu)
        {
            const float cx = (float) area.getRight() - 14.0f, cy = (float) area.getCentreY();
            juce::Path p;
            p.startNewSubPath (cx - 2.0f, cy - 3.5f);
            p.lineTo (cx + 1.5f, cy);
            p.lineTo (cx - 2.0f, cy + 3.5f);
            g.setColour (col.withAlpha (0.7f));
            g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& text) override
    {
        g.setColour (theme().textDim);
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.08f));
        g.drawText (upperFr (text), area.reduced (14, 0).withTrimmedTop (6), juce::Justification::centredLeft, true);
    }

    // barre de menus
    void drawMenuBarBackground (juce::Graphics& g, int w, int h, bool, juce::MenuBarComponent&) override
    {
        const auto& t = theme();
        g.setGradientFill (juce::ColourGradient::vertical (t.window.brighter (0.03f), 0.0f, t.window, (float) h));
        g.fillRect (0, 0, w, h);
    }

    void drawMenuBarItem (juce::Graphics& g, int w, int h, int, const juce::String& text, bool over, bool open, bool,
                          juce::MenuBarComponent& m) override
    {
        const auto& t = theme();
        if (over || open)
        {
            g.setColour (open ? t.accent.withAlpha (0.20f) : juce::Colours::white.withAlpha (0.07f));
            g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f, 3.0f), 6.0f);
        }
        g.setColour (over || open ? t.text : t.text.withAlpha (0.82f));
        g.setFont (getMenuBarFont (m, 0, text));
        g.drawText (text, 0, 0, w, h, juce::Justification::centred, false);
    }

private:
    void paintPopupBackground (juce::Graphics& g, int width, int height)
    {
        const auto& t = theme();
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.10f), 0.0f, t.panel.brighter (0.02f), (float) height));
        g.fillRoundedRectangle (r, 11.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (r, 11.0f, 1.0f);
    }

    struct Anim
    {
        juce::Component::SafePointer<juce::Component> comp;
        float v = 0.0f, target = 0.0f, speed = 0.22f;
    };

    void timerCallback() override
    {
        bool moving = false;
        for (size_t i = anims.size(); i-- > 0;)
        {
            auto& a = anims[i];
            if (a.comp == nullptr)
            {
                anims.erase (anims.begin() + (std::ptrdiff_t) i);
                continue;
            }

            if (a.v != a.target)
            {
                a.v += (a.target - a.v) * a.speed + (a.target > a.v ? 0.004f : -0.004f);
                if (std::abs (a.target - a.v) < 0.01f)
                    a.v = a.target;
                a.comp->repaint();
                moving = moving || a.v != a.target;
            }
        }

        if (! moving)
            stopTimer();
    }

    std::vector<Anim> anims;
};

} // namespace pb

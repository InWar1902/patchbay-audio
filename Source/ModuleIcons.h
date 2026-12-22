#pragma once

#include "Look.h"
#include "IconLibrary.h"

// Une icone par module, dessinee par code dans une case de 16 x 16 (nette a toutes les tailles).
// Un module sans dessin propre garde l'icone de sa famille (drawFamilyIcon).

namespace pb
{
// Dessine l'icone du module "kind". Renvoie false s'il n'en a pas (rien n'est alors dessine).
inline bool drawOwnModuleIcon (juce::Graphics& g, const juce::String& kind, juce::Rectangle<float> box, juce::Colour col, float stroke)
{
    constexpr float pi = juce::MathConstants<float>::pi;
    const auto s = juce::jmin (box.getWidth(), box.getHeight()) / 16.0f;
    const auto o = box.getCentre() - juce::Point<float> (8.0f * s, 8.0f * s);
    const juce::PathStrokeType st (stroke * juce::jmax (0.8f, s), juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path lines, solid;          // en coordonnees 0..16 : traits et surfaces pleines
    auto line = [&] (float x1, float y1, float x2, float y2) { lines.startNewSubPath (x1, y1); lines.lineTo (x2, y2); };
    auto dot  = [&] (float x, float y, float r) { solid.addEllipse (x - r, y - r, 2.0f * r, 2.0f * r); };
    auto ring = [&] (float x, float y, float r) { lines.addEllipse (x - r, y - r, 2.0f * r, 2.0f * r); };
    auto wifi = [&] (float cx, float cy)      // reseau : un point et deux ondes vers le haut
    {
        for (float r : { 3.8f, 7.2f })
            lines.addCentredArc (cx, cy, r, r, 0.0f, -0.8f, 0.8f, true);
        dot (cx, cy, 1.3f);
    };
    auto sine = [&] (float y, float amp, float phase)
    {
        for (int i = 0; i <= 24; ++i)
        {
            const float x = 1.5f + 13.0f * (float) i / 24.0f;
            const float v = y - amp * std::sin (phase + 2.0f * pi * (float) i / 24.0f);
            if (i == 0) lines.startNewSubPath (x, v); else lines.lineTo (x, v);
        }
    };

    if (kind == "input")              // microphone
    {
        solid.addRoundedRectangle (5.6f, 1.0f, 4.8f, 8.4f, 2.4f);
        lines.startNewSubPath (3.0f, 7.2f);
        lines.cubicTo (3.0f, 13.6f, 13.0f, 13.6f, 13.0f, 7.2f);
        line (8.0f, 12.2f, 8.0f, 14.8f);
        line (5.4f, 14.8f, 10.6f, 14.8f);
    }
    else if (kind == "output")        // haut-parleur
    {
        solid.startNewSubPath (1.5f, 5.8f); solid.lineTo (4.2f, 5.8f); solid.lineTo (8.2f, 2.4f);
        solid.lineTo (8.2f, 13.6f); solid.lineTo (4.2f, 10.2f); solid.lineTo (1.5f, 10.2f); solid.closeSubPath();
        lines.addCentredArc (8.2f, 8.0f, 3.2f, 3.2f, 0.0f, pi * 0.5f - 0.8f, pi * 0.5f + 0.8f, true);
        lines.addCentredArc (8.2f, 8.0f, 6.2f, 6.2f, 0.0f, pi * 0.5f - 0.85f, pi * 0.5f + 0.85f, true);
    }
    else if (kind == "sysvol")        // ecran d'ordinateur avec un niveau dedans
    {
        lines.addRoundedRectangle (1.2f, 2.0f, 13.6f, 9.6f, 1.8f);
        line (8.0f, 11.8f, 8.0f, 14.4f);
        line (5.0f, 14.6f, 11.0f, 14.6f);
        solid.addRectangle (4.2f, 7.4f, 1.8f, 2.2f);
        solid.addRectangle (7.1f, 5.8f, 1.8f, 3.8f);
        solid.addRectangle (10.0f, 4.2f, 1.8f, 5.4f);
    }
    else if (kind == "vbanin" || kind == "vbanout")   // reseau + fleche vers le bas (recoit) ou vers le haut (envoie)
    {
        wifi (6.6f, 11.4f);
        const bool in = kind == "vbanin";
        const float tip = in ? 14.8f : 8.6f, tail = in ? 8.6f : 14.8f, back = in ? -2.3f : 2.3f;
        line (13.0f, tail, 13.0f, tip);
        lines.startNewSubPath (10.8f, tip + back); lines.lineTo (13.0f, tip); lines.lineTo (15.2f, tip + back);
    }
    else if (kind == "gain")          // bouton de volume
    {
        lines.addCentredArc (8.0f, 8.6f, 6.4f, 6.4f, 0.0f, -pi * 0.75f, pi * 0.75f, true);
        dot (8.0f, 8.6f, 3.5f);
        line (10.2f, 6.4f, 11.6f, 5.0f);
    }
    else if (kind == "eq8")           // courbe avec ses points
    {
        lines.startNewSubPath (1.0f, 11.5f);
        lines.cubicTo (3.0f, 11.5f, 3.2f, 4.0f, 5.4f, 4.0f);
        lines.cubicTo (7.8f, 4.0f, 7.8f, 11.4f, 10.4f, 11.4f);
        lines.cubicTo (12.6f, 11.4f, 12.8f, 6.0f, 15.0f, 6.0f);
        dot (5.4f, 4.0f, 2.0f);
        dot (10.4f, 11.4f, 2.0f);
    }
    else if (kind == "eq3")           // trois curseurs verticaux
    {
        const float knob[] = { 10.4f, 5.0f, 8.4f };
        for (int i = 0; i < 3; ++i)
        {
            const float x = 3.0f + 5.0f * (float) i;
            line (x, 1.8f, x, 14.2f);
            solid.addRoundedRectangle (x - 2.1f, knob[i] - 1.5f, 4.2f, 3.0f, 1.0f);
        }
    }
    else if (kind == "gate")          // portail : une arche et ses barreaux
    {
        lines.startNewSubPath (2.4f, 14.4f); lines.lineTo (2.4f, 7.2f);
        lines.cubicTo (2.4f, -0.4f, 13.6f, -0.4f, 13.6f, 7.2f);
        lines.lineTo (13.6f, 14.4f);
        line (6.1f, 2.6f, 6.1f, 14.4f);
        line (9.9f, 2.6f, 9.9f, 14.4f);
        line (2.4f, 8.6f, 13.6f, 8.6f);
    }
    else if (kind == "comp")          // deux fleches qui ecrasent une ligne
    {
        line (2.0f, 8.0f, 14.0f, 8.0f);
        line (8.0f, 0.8f, 8.0f, 4.0f);
        line (8.0f, 15.2f, 8.0f, 12.0f);
        solid.addTriangle (5.0f, 3.0f, 11.0f, 3.0f, 8.0f, 6.4f);
        solid.addTriangle (5.0f, 13.0f, 11.0f, 13.0f, 8.0f, 9.6f);
    }
    else if (kind == "limiter")       // une fleche arretee par un plafond
    {
        line (1.8f, 2.2f, 14.2f, 2.2f);
        line (8.0f, 14.6f, 8.0f, 8.0f);
        solid.addTriangle (4.2f, 9.2f, 11.8f, 9.2f, 8.0f, 4.6f);
    }
    else if (kind == "mbcomp")        // trois bandes, chacune avec son plafond
    {
        const float top[] = { 7.2f, 4.4f, 9.4f };
        for (int i = 0; i < 3; ++i)
        {
            const float x = 1.4f + 4.9f * (float) i;
            solid.addRoundedRectangle (x, top[i], 3.4f, 14.6f - top[i], 0.8f);
            line (x + 0.4f, top[i] - 2.6f, x + 3.0f, top[i] - 2.6f);
        }
    }
    else if (kind == "bassctl")       // caisson de basses
    {
        lines.addRoundedRectangle (1.6f, 1.6f, 12.8f, 12.8f, 2.6f);
        ring (8.0f, 8.0f, 4.0f);
        dot (8.0f, 8.0f, 1.5f);
    }
    else if (kind == "deess")         // un « S » barre
    {
        lines.startNewSubPath (11.2f, 4.2f);
        lines.cubicTo (10.2f, 1.2f, 4.6f, 1.4f, 4.8f, 4.9f);
        lines.cubicTo (5.0f, 8.4f, 11.4f, 7.2f, 11.4f, 11.0f);
        lines.cubicTo (11.4f, 14.8f, 5.2f, 14.8f, 4.4f, 11.6f);
        line (1.6f, 13.6f, 14.4f, 2.4f);
    }
    else if (kind == "denoise")       // du bruit qui devient une ligne calme
    {
        const float y[] = { 8.0f, 3.2f, 12.6f, 2.4f, 13.2f, 5.0f, 8.0f };
        for (int i = 0; i < 7; ++i)
            if (i == 0) lines.startNewSubPath (1.0f, y[i]); else lines.lineTo (1.0f + 1.45f * (float) i, y[i]);
        lines.lineTo (15.0f, 8.0f);
    }
    else if (kind == "sat")           // une flamme (chaleur)
    {
        solid.startNewSubPath (8.6f, 0.8f);
        solid.cubicTo (9.4f, 4.4f, 13.6f, 5.8f, 13.4f, 10.2f);
        solid.cubicTo (13.2f, 13.4f, 10.8f, 15.2f, 8.0f, 15.2f);
        solid.cubicTo (5.0f, 15.2f, 2.6f, 13.2f, 2.6f, 10.0f);
        solid.cubicTo (2.6f, 7.8f, 3.8f, 6.6f, 4.6f, 5.0f);
        solid.cubicTo (5.2f, 6.4f, 5.8f, 7.0f, 6.6f, 7.2f);
        solid.cubicTo (6.2f, 4.8f, 6.8f, 2.4f, 8.6f, 0.8f);
        solid.closeSubPath();
        solid.startNewSubPath (8.2f, 9.0f);                      // coeur creux
        solid.cubicTo (8.6f, 10.4f, 10.2f, 10.8f, 10.2f, 12.4f);
        solid.cubicTo (10.2f, 14.2f, 6.0f, 14.2f, 6.0f, 12.2f);
        solid.cubicTo (6.0f, 10.8f, 7.6f, 10.4f, 8.2f, 9.0f);
        solid.closeSubPath();
        solid.setUsingNonZeroWinding (false);
    }
    else if (kind == "exciter")       // etincelles
    {
        auto star = [&] (float x, float y, float r)
        {
            const float k = r * 0.16f;
            solid.startNewSubPath (x, y - r);
            solid.quadraticTo (x + k, y - k, x + r, y);
            solid.quadraticTo (x + k, y + k, x, y + r);
            solid.quadraticTo (x - k, y + k, x - r, y);
            solid.quadraticTo (x - k, y - k, x, y - r);
            solid.closeSubPath();
        };
        star (6.4f, 9.0f, 6.2f);
        star (12.8f, 3.4f, 3.2f);
    }
    else if (kind == "delay")         // horloge
    {
        ring (8.0f, 8.0f, 6.4f);
        lines.startNewSubPath (8.0f, 4.2f); lines.lineTo (8.0f, 8.2f); lines.lineTo (10.8f, 9.8f);
    }
    else if (kind == "reverb")        // une piece vue en perspective
    {
        lines.addRectangle (1.4f, 1.8f, 13.2f, 12.4f);
        lines.addRectangle (5.4f, 5.4f, 5.2f, 4.6f);
        line (1.4f, 1.8f, 5.4f, 5.4f);   line (14.6f, 1.8f, 10.6f, 5.4f);
        line (1.4f, 14.2f, 5.4f, 10.0f); line (14.6f, 14.2f, 10.6f, 10.0f);
    }
    else if (kind == "stereo")        // deux cercles qui se croisent
    {
        ring (5.7f, 8.0f, 4.5f);
        ring (10.3f, 8.0f, 4.5f);
    }
    else if (kind == "chorus")        // trois voix en parallele
    {
        for (float y : { 3.6f, 8.0f, 12.4f })
            sine (y, 1.7f, 0.0f);
    }
    else if (kind == "phaser")        // deux ondes en opposition
    {
        sine (8.0f, 5.0f, 0.0f);
        sine (8.0f, 5.0f, pi);
    }
    else if (kind == "xfeed")         // casque audio
    {
        lines.startNewSubPath (2.6f, 10.4f);
        lines.cubicTo (2.0f, -0.6f, 14.0f, -0.6f, 13.4f, 10.4f);
        solid.addRoundedRectangle (1.4f, 8.8f, 3.8f, 5.8f, 1.4f);
        solid.addRoundedRectangle (10.8f, 8.8f, 3.8f, 5.8f, 1.4f);
    }
    else if (kind == "pbmodule")      // module cree par un utilisateur : un cube
    {
        lines.startNewSubPath (8.0f, 1.4f);
        for (auto p : { juce::Point<float> (14.0f, 4.7f), { 14.0f, 11.3f }, { 8.0f, 14.6f }, { 2.0f, 11.3f }, { 2.0f, 4.7f } })
            lines.lineTo (p);
        lines.closeSubPath();
        line (8.0f, 8.0f, 8.0f, 14.6f);
        line (8.0f, 8.0f, 14.0f, 4.7f);
        line (8.0f, 8.0f, 2.0f, 4.7f);
    }
    else if (auto* extra = findLibraryIcon (kind))   // briques et collection libre (IconLibrary.h)
    {
        lines = extra->lines;
        solid = extra->solid;
    }
    else
        return false;

    const auto toBox = juce::AffineTransform::scale (s).translated (o.x, o.y);
    lines.applyTransform (toBox);
    g.setColour (col);
    g.fillPath (solid, toBox);
    g.strokePath (lines, st);
    return true;
}

inline void drawModuleIcon (juce::Graphics& g, const juce::String& kind, Family f, juce::Rectangle<float> box, juce::Colour col, float stroke = 1.6f)
{
    if (! drawOwnModuleIcon (g, kind, box, col, stroke))
        drawFamilyIcon (g, f, box, col, stroke);
}

// Pastille coloree avec l'icone du module (panneau de gauche, glisser-deposer, guide).
inline void drawModuleChip (juce::Graphics& g, const juce::String& kind, Family f, juce::Rectangle<float> r, juce::Colour custom = {})
{
    drawChipBackground (g, custom.isTransparent() ? familyColour (f) : custom, r);
    drawModuleIcon (g, kind, f, r.reduced (r.getHeight() * 0.18f), juce::Colours::white.withAlpha (0.95f), 1.35f);
}

} // namespace pb

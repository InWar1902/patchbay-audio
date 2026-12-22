#pragma once

#include "Look.h"
#include "UiOptions.h"
#include <algorithm>
#include <vector>

// Forme et dessin des cables. Utilise par l'editeur (GraphCanvas.h) et par l'apercu de la fenetre Parametres.

namespace pb
{
//==============================================================================
// Un cable : son trace, et le meme trace en petits segments avec la distance parcourue (clics, lumieres qui avancent).
struct CableShape
{
    juce::Path path;
    std::vector<juce::Point<float>> pts;
    std::vector<float> dist;

    float length() const { return dist.empty() ? 0.0f : dist.back(); }

    juce::Point<float> at (float d) const
    {
        if (pts.empty())
            return {};
        if (d <= 0.0f)
            return pts.front();
        const auto it = std::lower_bound (dist.begin(), dist.end(), d);
        if (it == dist.end())
            return pts.back();
        const auto i = (size_t) (it - dist.begin());
        const float seg = dist[i] - dist[i - 1];
        return pts[i - 1] + (pts[i] - pts[i - 1]) * (seg > 0.0f ? (d - dist[i - 1]) / seg : 0.0f);
    }

    float distanceTo (juce::Point<float> p) const
    {
        float best = 1.0e9f;
        juce::Point<float> unused;
        for (size_t i = 1; i < pts.size(); ++i)
            best = juce::jmin (best, juce::Line<float> (pts[i - 1], pts[i]).getDistanceFromPoint (p, unused));
        return best;
    }

    // Petits rectangles qui couvrent le cable : on ne redessine que la, pas tout le grand rectangle d'un cable en diagonale.
    template <typename Fn>
    void forEachArea (float margin, Fn&& fn) const
    {
        constexpr float chunk = 120.0f;
        for (size_t i = 1; i < pts.size();)
        {
            const float start = dist[i - 1];
            juce::Rectangle<float> r (pts[i - 1], pts[i]);
            for (++i; i < pts.size() && dist[i] - start < chunk; ++i)
                r = r.getUnion ({ pts[i - 1], pts[i] });
            fn (r.expanded (margin));
        }
    }
};

// Trace d'un cable de la sortie a jusqu'a l'entree b. lane = numero du canal (ecarte les cables gauche / droite dans les angles).
inline CableShape makeCable (juce::Point<float> a, juce::Point<float> b, int style, int lane = 0)
{
    CableShape s;
    s.path.startNewSubPath (a);
    const float dx = b.x - a.x, dy = b.y - a.y;

    if (style == 1)            // tombant : le cable pend sous son propre poids
    {
        const float sag = juce::jlimit (14.0f, 150.0f, 8.0f + a.getDistanceFrom (b) * 0.28f);
        const juce::Point<float> a2 (a.x + 13.0f, a.y), b2 (b.x - 13.0f, b.y);     // sort bien droit de la fiche
        const auto bottom = (a2 + b2) * 0.5f + juce::Point<float> (0.0f, sag);
        const float q = juce::jmax (14.0f, std::abs (b2.x - a2.x) * 0.22f);
        const float gap = juce::jmax (1.0f, a2.getDistanceFrom (b2));
        const auto dir = (b2 - a2) * (q / gap);
        s.path.lineTo (a2);
        s.path.cubicTo ({ a2.x + q, a2.y }, bottom - dir, bottom);
        s.path.cubicTo (bottom + dir, { b2.x - q, b2.y }, b2);
        s.path.lineTo (b);
    }
    else if (style == 2)       // droit, avec des angles arrondis
    {
        constexpr float out = 22.0f;
        const float shift = (dy > 0.0f ? -7.0f : 7.0f) * (float) lane;
        if (std::abs (dy) >= 1.0f && dx >= 2.0f * out)
        {
            const float mid = a.x + dx * 0.5f + shift;
            s.path.lineTo (mid, a.y);
            s.path.lineTo (mid, b.y);
        }
        else if (dx < 2.0f * out)          // l'entree est derriere : on contourne
        {
            const float right = a.x + out + 7.0f * (float) lane, left = b.x - out - 7.0f * (float) lane;
            const float y = (a.y + b.y) * 0.5f + 7.0f * (float) lane;
            s.path.lineTo (right, a.y);
            s.path.lineTo (right, y);
            s.path.lineTo (left, y);
            s.path.lineTo (left, b.y);
        }
        s.path.lineTo (b);
        s.path = s.path.createPathWithRoundedCorners (10.0f);
    }
    else                       // souple
    {
        const float c = juce::jmax (50.0f, std::abs (dx) * 0.5f);
        s.path.cubicTo (a.x + c, a.y, b.x - c, b.y, b.x, b.y);
    }

    juce::PathFlatteningIterator it (s.path, juce::AffineTransform(), 0.4f);
    float total = 0.0f;
    while (it.next())
    {
        if (s.pts.empty())
        {
            s.pts.push_back ({ it.x1, it.y1 });
            s.dist.push_back (0.0f);
        }
        const juce::Point<float> p (it.x2, it.y2);
        total += p.getDistanceFrom (s.pts.back());
        s.pts.push_back (p);
        s.dist.push_back (total);
    }
    return s;
}

//==============================================================================
// Niveau du son (0..1 sur l'echelle -60..0 dB).
inline float cableAmount (float peak)
{
    return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peak, -60.0f) + 60.0f) / 60.0f);
}

inline juce::Colour levelColour (float peak)
{
    const auto& t = theme();
    const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
    const auto warm = juce::Colour (0xfff2b84b);
    if (db <= -59.0f) return t.textDim;
    if (db < -12.0f)  return t.meterOk;
    if (db < -3.0f)   return t.meterOk.interpolatedWith (warm, (db + 12.0f) / 9.0f);
    return warm.interpolatedWith (t.meterHot, juce::jlimit (0.0f, 1.0f, (db + 3.0f) / 3.0f));
}

struct CableLook
{
    juce::Colour from, to;
    float peak = 0.0f;          // niveau du son qui passe (gain lineaire)
    float highlight = 0.0f;     // 0..1 : module selectionne ou cable survole
    float phase = 0.0f;         // avancee des lumieres, en pixels
    bool ownColours = false;    // garde from / to quel que soit le reglage (cable en cours de creation)
};

inline float cableCoreWidth()
{
    static constexpr float w[] = { 1.9f, 3.0f, 4.6f };
    return w[juce::jlimit (0, 2, uiOptions().cableWidth)];
}

// Marge a redessiner autour d'un cable (halo, ombre, lumieres).
inline float cableMargin() { return cableCoreWidth() * 0.5f + 9.0f; }

inline void drawCable (juce::Graphics& g, const CableShape& s, const CableLook& look)
{
    if (s.pts.size() < 2)
        return;

    const auto& t = theme();
    const auto& o = uiOptions();
    const float w = cableCoreWidth() * (1.0f + 0.18f * look.highlight);
    const float amount = cableAmount (look.peak);
    auto ca = look.from, cb = look.to;
    if (look.ownColours)         {}
    else if (o.cableColour == 1) ca = cb = t.cable;
    else if (o.cableColour == 2) ca = cb = levelColour (look.peak);
    if (look.highlight > 0.0f)
    {
        ca = ca.brighter (0.25f * look.highlight);
        cb = cb.brighter (0.25f * look.highlight);
    }
    const auto mid = ca.interpolatedWith (cb, 0.5f);
    const auto a = s.pts.front(), b = s.pts.back();

    auto stroke = [&] (float width, juce::AffineTransform at = {})
    {
        g.strokePath (s.path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
    };

    // ombre portee : le cable est pose au-dessus du fond
    g.setColour (juce::Colours::black.withAlpha (t.dark ? 0.40f : 0.14f));
    stroke (w + 2.4f, juce::AffineTransform::translation (0.0f, 2.2f));

    // halo : discret au repos, plus fort quand le son passe
    if (o.cableGlow)
    {
        const float live = o.flowOn() || o.cableColour == 2 ? amount : 0.0f;
        const float k = 1.0f + 1.4f * live + 1.2f * look.highlight;
        g.setColour (mid.withAlpha (juce::jmin (0.5f, 0.06f * k)));
        stroke (w + 10.0f);
        g.setColour (mid.withAlpha (juce::jmin (0.6f, 0.10f * k)));
        stroke (w + 5.0f);
    }

    // gaine sombre, ame coloree en degrade, reflet : donne du relief
    g.setColour (mid.darker (t.dark ? 1.1f : 0.6f));
    stroke (w + 1.7f);
    g.setGradientFill (juce::ColourGradient (ca, a.x, a.y, cb, b.x, b.y, false));
    stroke (w);
    g.setColour (juce::Colours::white.withAlpha (t.dark ? 0.26f : 0.38f));
    stroke (juce::jmax (0.7f, w * 0.26f), juce::AffineTransform::translation (0.0f, -w * 0.22f));

    // lumieres qui avancent dans le sens du son
    if (o.flowOn() && amount > 0.02f && s.length() > 12.0f)
    {
        constexpr float spacing = 58.0f, tail = 28.0f;
        const float strength = 0.45f + 0.55f * amount;
        const auto light = mid.interpolatedWith (juce::Colours::white, 0.82f);
        for (float head = std::fmod (look.phase, spacing); head < s.length() + tail; head += spacing)
        {
            constexpr int steps = 5;
            for (int k = 0; k < steps; ++k)          // trainee qui s'eteint vers l'arriere
            {
                const float d0 = head - tail * (float) (steps - k) / (float) steps, d1 = head - tail * (float) (steps - k - 1) / (float) steps;
                if (d1 <= 0.0f || d0 >= s.length())
                    continue;
                g.setColour (light.withAlpha (strength * 0.9f * (float) (k + 1) / (float) steps));
                g.drawLine (juce::Line<float> (s.at (d0), s.at (juce::jmin (d1, s.length()))), w * 0.72f);
            }
            if (head > 0.0f && head < s.length())
            {
                const auto h = s.at (head);
                const float r = w * 0.42f + 0.6f + 0.9f * amount;
                if (o.cableGlow)
                {
                    g.setColour (mid.brighter (0.5f).withAlpha (0.28f * strength));
                    g.fillEllipse (h.x - r * 2.0f, h.y - r * 2.0f, r * 4.0f, r * 4.0f);
                }
                g.setColour (light.withAlpha (strength));
                g.fillEllipse (h.x - r, h.y - r, r * 2.0f, r * 2.0f);
            }
        }
    }

    // fiches aux deux bouts
    auto plug = [&] (juce::Point<float> p, float dir, juce::Colour c)
    {
        const float len = 9.0f + w, th = w + 4.2f;
        const auto r = juce::Rectangle<float> (dir > 0.0f ? p.x + 4.0f : p.x - 4.0f - len, p.y - th * 0.5f, len, th);
        g.setGradientFill (juce::ColourGradient::vertical (c.darker (0.15f), r.getY(), c.darker (1.0f), r.getBottom()));
        g.fillRoundedRectangle (r, 2.4f);
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawRoundedRectangle (r.reduced (0.4f), 2.4f, 0.8f);
    };
    if (std::abs (b.x - a.x) > 44.0f || std::abs (b.y - a.y) > 30.0f)
    {
        plug (a, 1.0f, ca);
        plug (b, -1.0f, cb);
    }
}

// Avancee des lumieres, en pixels par seconde.
inline float flowPixelsPerSecond()
{
    static constexpr float v[] = { 45.0f, 95.0f, 190.0f };
    return v[juce::jlimit (0, 2, uiOptions().flowSpeed)];
}

} // namespace pb

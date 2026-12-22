#pragma once

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

// Icone du logiciel, dessinee par le code (aucun fichier image a fournir) :
// trois cables de patch colores qui se croisent entre deux rangees de prises, sur un fond sombre arrondi.
// Utilisee pour la fenetre et, via "--makeicon", pour fabriquer le fichier .ico integre a l'exe.

namespace pb
{
inline juce::Image makeAppIcon (int size)
{
    juce::Image img (juce::Image::ARGB, size, size, true);
    juce::Graphics g (img);
    const float S = (float) size;

    // fond : carre arrondi sombre avec un leger degrade et un liseré turquoise
    const auto box = juce::Rectangle<float> (S * 0.04f, S * 0.04f, S * 0.92f, S * 0.92f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a303c), 0.0f, box.getY(), juce::Colour (0xff0d0f14), 0.0f, box.getBottom(), false));
    g.fillRoundedRectangle (box, S * 0.22f);
    g.setColour (juce::Colour (0xff2dd4bf).withAlpha (0.55f));
    g.drawRoundedRectangle (box.reduced (S * 0.006f), S * 0.22f, juce::jmax (1.0f, S * 0.012f));

    const float xl = S * 0.27f, xr = S * 0.73f;
    const float rows[3] = { S * 0.30f, S * 0.50f, S * 0.70f };
    struct Cable { int from, to; juce::Colour c; };
    const Cable cables[3] = { { 0, 1, juce::Colour (0xff2dd4bf) }, { 1, 0, juce::Colour (0xff7aa2ff) }, { 2, 2, juce::Colour (0xfff59e0b) } };

    for (const auto& cb : cables)
    {
        juce::Path p;
        const float y1 = rows[cb.from], y2 = rows[cb.to], k = S * 0.20f;
        p.startNewSubPath (xl, y1);
        p.cubicTo (xl + k, y1, xr - k, y2, xr, y2);
        g.setColour (cb.c.withAlpha (0.22f));
        g.strokePath (p, juce::PathStrokeType (S * 0.11f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (cb.c);
        g.strokePath (p, juce::PathStrokeType (S * 0.06f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // prises
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 3; ++i)
        {
            const float x = side == 0 ? xl : xr;
            const float y = rows[i];
            int src = i;                                  // cable qui arrive sur cette prise de droite
            for (int k = 0; k < 3; ++k)
                if (cables[k].to == i)
                    src = k;
            const auto c = side == 0 ? cables[i].c : cables[src].c;
            const float r = S * 0.072f;
            g.setColour (juce::Colour (0xff0d0f14));
            g.fillEllipse (x - r * 1.25f, y - r * 1.25f, r * 2.5f, r * 2.5f);
            g.setColour (c);
            g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
            g.setColour (juce::Colour (0xff0d0f14));
            g.fillEllipse (x - r * 0.42f, y - r * 0.42f, r * 0.84f, r * 0.84f);
        }

    return img;
}

// Ecrit un fichier .ico avec plusieurs tailles (images PNG a l'interieur, accepte par Windows depuis Vista).
inline bool writeIconFile (const juce::File& file)
{
    const int sizes[] = { 16, 24, 32, 48, 64, 128, 256 };
    std::vector<juce::MemoryBlock> pngs;
    for (int s : sizes)
    {
        juce::MemoryOutputStream out;
        juce::PNGImageFormat png;
        if (! png.writeImageToStream (makeAppIcon (s), out))
            return false;
        pngs.emplace_back (out.getData(), out.getDataSize());
    }

    juce::MemoryOutputStream ico;
    ico.writeShort (0);
    ico.writeShort (1);
    ico.writeShort ((short) pngs.size());
    int offset = 6 + 16 * (int) pngs.size();
    for (size_t i = 0; i < pngs.size(); ++i)
    {
        const int s = sizes[i];
        ico.writeByte ((char) (s >= 256 ? 0 : s));
        ico.writeByte ((char) (s >= 256 ? 0 : s));
        ico.writeByte (0);
        ico.writeByte (0);
        ico.writeShort (1);
        ico.writeShort (32);
        ico.writeInt ((int) pngs[i].getSize());
        ico.writeInt (offset);
        offset += (int) pngs[i].getSize();
    }
    for (auto& p : pngs)
        ico.write (p.getData(), p.getSize());

    file.deleteFile();
    return file.replaceWithData (ico.getData(), ico.getDataSize());
}
} // namespace pb

#pragma once

#include "CommunityModule.h"

// Ce que l'utilisateur regle dans la fenetre "Creer un module" ; build() en fait un PbModule.

namespace pb
{
struct CreatorModel
{
    static constexpr int numGroups = 6;
    enum { hidden = 0, own = 1, firstGroup = 2 };

    struct Row
    {
        int block = 0;
        juce::RangedAudioParameter* param = nullptr;     // appartient a protos
        int mode = hidden;
        juce::String name;
        float low = 0.0f, high = 1.0f;                   // positions 0..1 : limites du bouton
        float current = 0.0f;                            // reglage de depart
        float groupEnd = 1.0f;                           // valeur quand le bouton commun est a 100 %
        float groupStart = 0.0f;
        juce::String id;                                 // identifiant deja attribue (module modifie)
    };

    PbModule module;
    std::vector<std::unique_ptr<ModuleBase>> protos;
    std::vector<Row> rows;
    juce::String groupNames[numGroups], groupIds[numGroups];
    float groupValues[numGroups] {};

    explicit CreatorModel (const PbModule& m) { load (m); }

    void load (const PbModule& source)
    {
        const PbModule copy = source;                    // "source" peut etre notre propre module
        module = copy;
        rows.clear();
        protos.clear();
        for (int g = 0; g < numGroups; ++g)
        {
            groupNames[g] = fr ("Bouton ") + juce::String::charToString ((juce::juce_wchar) ('A' + g));
            groupIds[g] = {};
            groupValues[g] = 0.0f;
        }

        for (size_t b = 0; b < module.blocks.size(); ++b)
        {
            auto& block = module.blocks[b];
            protos.push_back (makeBlock (block));
            for (auto* p : protos.back()->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    Row row;
                    row.block = (int) b;
                    row.param = r;
                    row.name = pbm::cleanText (r->getName (32), 24);
                    const auto it = block.params.find (r->paramID);
                    row.current = it != block.params.end() ? r->convertTo0to1 (it->second) : r->getDefaultValue();
                    row.groupStart = row.current;
                    row.groupEnd = 1.0f;
                    rows.push_back (row);
                }
        }

        int group = 0;
        for (auto& c : module.controls)
        {
            const bool shared = c.percent;
            if (shared && group >= numGroups)
                continue;
            for (auto& t : c.targets)
                for (auto& r : rows)
                    if (r.block == t.block && r.param->paramID == t.param)
                    {
                        r.mode = shared ? firstGroup + group : (int) own;
                        r.id = c.id;
                        if (shared)
                        {
                            r.groupStart = r.current = r.param->convertTo0to1 (t.from);
                            r.groupEnd = r.param->convertTo0to1 (t.to);
                        }
                        else
                        {
                            r.name = c.name;
                            r.low = r.param->convertTo0to1 (t.from);
                            r.high = r.param->convertTo0to1 (t.to);
                            if (r.high - r.low < 0.01f || isChoiceParam (*r.param))       // le reglage a pu changer de limites (code modifie)
                            {
                                r.low = 0.0f;
                                r.high = 1.0f;
                            }
                            r.current = r.low + (r.high - r.low) * c.value;
                        }
                    }
            if (shared)
            {
                groupNames[group] = c.name;
                groupIds[group] = c.id;
                groupValues[group] = c.value;
                ++group;
            }
        }
    }

    //--- blocs. Apres chacune de ces fonctions, les lignes ("rows") ont change : les pages doivent etre refaites.

    // Ajoute un bloc a la fin de la chaine. Renvoie faux (avec une explication) si le module serait trop gros.
    bool addBlock (const juce::String& kind, const juce::String& code, juce::String& error)
    {
        auto m = build();
        PbBlock b;
        b.kind = kind;
        b.code = code;
        const auto fresh = makeBlock (b);
        int cost = costOf (*fresh);
        double memory = memoryOf (*fresh);
        for (auto& p : protos)
        {
            cost += costOf (*p);
            memory += memoryOf (*p);
        }
        if ((int) m.blocks.size() >= pbm::maxBlocks || cost > pbm::maxCost || memory > script::maxDelaySeconds)
        {
            error = fr ("Ton module est plein : retire une brique pour en ajouter une autre.");
            return false;
        }

        const int index = (int) m.blocks.size();
        m.blocks.push_back (b);
        if (index == 0)
            m.cables = chainCables (1);
        else
        {
            for (auto& c : m.cables)
                if (c.dst == pbm::ioEnd)
                    c.dst = index;
            for (int ch = 0; ch < 2; ++ch)
                m.cables.push_back ({ index, ch, pbm::ioEnd, ch });
        }
        place (m);
        load (m);
        showMainSettings (index);
        return true;
    }

    void removeBlock (int index)
    {
        auto m = build();
        std::set<PbCable> kept;
        for (auto& c : m.cables)
            if (c.src != index && c.dst != index)
                kept.insert (c);
        for (auto& a : m.cables)                         // ce qui entrait dans le bloc va directement la ou il envoyait
            for (auto& b : m.cables)
                if (a.dst == index && b.src == index && a.dstCh == b.srcCh)
                    kept.insert ({ a.src, a.srcCh, b.dst, b.dstCh });
        m.cables.assign (kept.begin(), kept.end());
        m.blocks.erase (m.blocks.begin() + index);
        renumber (m, [index] (int b) { return b == index ? -2 : (b > index ? b - 1 : b); });
        if (m.blocks.empty())
            m.cables.clear();
        place (m);
        load (m);
    }

    bool canReorder() const { return isChain (module); }

    void moveBlock (int from, int to)
    {
        if (! canReorder() || to < 0 || to >= (int) module.blocks.size() || from == to)
            return;
        auto m = build();
        std::swap (m.blocks[(size_t) from], m.blocks[(size_t) to]);
        for (auto& c : m.controls)
            for (auto& t : c.targets)
                t.block = t.block == from ? to : (t.block == to ? from : t.block);
        place (m);
        load (m);
    }

    void setOff (int index, bool off) { module.blocks[(size_t) index].off = off; }

    // Nouveau code pour un bloc (deja verifie). Les reglages qui existent encore gardent leur valeur ; les nouveaux sont montres.
    void setCode (int index, const juce::String& code)
    {
        auto m = build();
        std::set<juce::String> before;
        for (auto& r : rows)
            if (r.block == index)
                before.insert (r.param->paramID);
        auto& b = m.blocks[(size_t) index];
        b.kind = "code";
        b.code = code;
        const auto fresh = makeBlock (b);
        for (auto it = b.params.begin(); it != b.params.end();)
            it = findParam (*fresh, it->first) == nullptr ? b.params.erase (it) : std::next (it);
        for (auto& c : m.controls)
            c.targets.erase (std::remove_if (c.targets.begin(), c.targets.end(),
                                             [&] (const PbTarget& t) { return t.block == index && findParam (*fresh, t.param) == nullptr; }), c.targets.end());
        m.controls.erase (std::remove_if (m.controls.begin(), m.controls.end(), [] (const PbControl& c) { return c.targets.empty(); }), m.controls.end());
        load (m);
        int shown = numControls();
        for (auto& r : rows)
            if (r.block == index && before.count (r.param->paramID) == 0 && shown < pbm::maxControls)
            {
                r.mode = own;
                ++shown;
            }
        fitColumns();
    }

    int totalCost() const
    {
        int c = 0;
        for (auto& p : protos)
            c += costOf (*p);
        return c;
    }

    // Premier choix raisonnable pour un module tire du circuit : les reglages principaux des premieres boites.
    void suggestControls()
    {
        const int perBlock = protos.size() <= 2 ? 3 : (protos.size() <= 4 ? 2 : 1);
        std::map<int, int> count;
        int total = 0;
        for (auto& r : rows)
        {
            if (total >= 8 || module.blocks[(size_t) r.block].kind == "eq8" || module.blocks[(size_t) r.block].off || isChoiceParam (*r.param))
                continue;
            if (count[r.block]++ < perBlock)
            {
                r.mode = own;
                if (protos.size() > 1 && nameUsedTwice (r))
                    r.name = pbm::cleanText (r.name + " " + juce::String (r.block + 1), 24);
                ++total;
            }
        }
        module.columns = juce::jlimit (1, 4, total <= 4 ? total : (total + 1) / 2);
    }

    int numControls() const
    {
        int n = 0;
        std::set<int> groups;
        for (auto& r : rows)
            if (r.mode == own) ++n;
            else if (r.mode >= firstGroup && groups.insert (r.mode).second) ++n;
        return n;
    }

    // Montre ou cache un reglage sur le module. Renvoie faux s'il y a deja trop de boutons.
    bool setShown (int row, bool shown)
    {
        auto& r = rows[(size_t) row];
        if (shown && r.mode == hidden && numControls() >= pbm::maxControls)
            return false;
        if (shown && r.mode == hidden)
            r.mode = own;
        else if (! shown)
            r.mode = hidden;
        return true;
    }

    PbModule build() const
    {
        auto m = module;
        m.controls.clear();
        for (auto& r : rows)
            m.blocks[(size_t) r.block].params[r.param->paramID] = r.param->convertFrom0to1 (r.current);

        std::set<juce::String> used;
        for (auto& r : rows)
            if (r.mode != hidden)
                used.insert (r.mode == own ? r.id : groupIds[r.mode - firstGroup]);
        int next = 1;
        auto freshId = [&] (const juce::String& existing)
        {
            if (existing.isNotEmpty())
                return existing;
            juce::String id;
            do { id = "c" + juce::String (next++); } while (used.count (id) > 0);
            return id;
        };

        std::map<int, size_t> groupIndex;
        for (auto& r : rows)
        {
            if (r.mode == own)
            {
                // le reglage de depart doit rester accessible : la plage s'agrandit pour le contenir s'il le faut
                const float cur = r.param->convertTo0to1 (r.param->convertFrom0to1 (r.current));
                const float lo = juce::jmin (r.low, cur), hi = juce::jmax (r.high, cur);
                PbControl c;
                c.id = freshId (r.id);
                c.name = r.name.isNotEmpty() ? r.name : pbm::cleanText (r.param->getName (32), 24);
                c.value = hi - lo > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, (cur - lo) / (hi - lo)) : 0.0f;
                c.targets.push_back ({ r.block, r.param->paramID, r.param->convertFrom0to1 (lo), r.param->convertFrom0to1 (hi) });
                m.controls.push_back (std::move (c));
            }
            else if (r.mode >= firstGroup)
            {
                const int g = r.mode - firstGroup;
                if (groupIndex.count (g) == 0)
                {
                    PbControl c;
                    c.id = freshId (groupIds[g]);
                    c.name = groupNames[g].isNotEmpty() ? groupNames[g] : juce::String (g + 1);
                    c.percent = true;
                    c.value = groupValues[g];
                    groupIndex[g] = m.controls.size();
                    m.controls.push_back (std::move (c));
                }
                auto& targets = m.controls[groupIndex[g]].targets;
                if ((int) targets.size() < pbm::maxTargets)
                    targets.push_back ({ r.block, r.param->paramID, r.param->convertFrom0to1 (r.groupStart), r.param->convertFrom0to1 (r.groupEnd) });
            }
        }
        if ((int) m.controls.size() > pbm::maxControls)
            m.controls.resize ((size_t) pbm::maxControls);
        m.columns = juce::jlimit (1, 6, m.columns);
        return m;
    }

private:
    bool nameUsedTwice (const Row& r) const
    {
        for (auto& o : rows)
            if (o.block != r.block && o.param->getName (32) == r.param->getName (32) && module.blocks[(size_t) o.block].kind != "eq8")
                return true;
        return false;
    }

    // Une brique qui vient d'etre ajoutee montre ses premiers reglages (tous, si c'est du code).
    void showMainSettings (int block)
    {
        const auto& kind = module.blocks[(size_t) block].kind;
        int left = kind == "eq8" ? 0 : (kind == "code" ? pbm::maxControls : 3), shown = numControls();
        for (auto& r : rows)
            if (r.block == block && left > 0 && shown < pbm::maxControls && (kind == "code" || ! isChoiceParam (*r.param)))
            {
                r.mode = own;
                --left;
                ++shown;
            }
        fitColumns();
    }

    void fitColumns()
    {
        if (module.style != 1)
        {
            const int n = numControls();
            module.columns = juce::jlimit (1, 6, n <= 4 ? n : (n <= 8 ? (n + 1) / 2 : 4));
        }
    }

    template <typename Map>
    static void renumber (PbModule& m, Map&& map)        // map : ancien numero -> nouveau (-2 = retire)
    {
        for (auto& c : m.cables)
        {
            if (c.src >= 0) c.src = map (c.src);
            if (c.dst >= 0) c.dst = map (c.dst);
        }
        for (auto& c : m.controls)
        {
            for (auto& t : c.targets)
                t.block = map (t.block);
            c.targets.erase (std::remove_if (c.targets.begin(), c.targets.end(), [] (const PbTarget& t) { return t.block < 0; }), c.targets.end());
        }
        m.controls.erase (std::remove_if (m.controls.begin(), m.controls.end(), [] (const PbControl& c) { return c.targets.empty(); }), m.controls.end());
    }

    static void place (PbModule& m)                      // positions des boites si le module est un jour ouvert en boites separees
    {
        if (isChain (m))
            for (size_t i = 0; i < m.blocks.size(); ++i)
            {
                m.blocks[i].x = (int) i * 320;
                m.blocks[i].y = 0;
            }
    }
};

//==============================================================================
// Aspect d'un bloc dans les listes.
inline void drawBlockChip (juce::Graphics& g, const juce::String& kind, juce::Rectangle<float> r)
{
    if (auto* b = findBrick (kind))
        drawModuleChip (g, b->icon, Family::fx, r, brickColour (juce::String (juce::CharPointer_UTF8 (b->group))));
    else if (const int i = findModuleIndex (kind); i >= 0)
        drawModuleChip (g, kind, catalogue()[(size_t) i].family, r);
    else
        drawModuleChip (g, "code", Family::fx, r, juce::Colour (0xff475569));
}

// Petit bouton avec un dessin (fleches, poubelle, oeil...), dans la meme case de 16 x 16 que les icones.
class GlyphButton : public juce::Button
{
public:
    GlyphButton (const juce::String& name, const char* linesSvg, const char* solidSvg = "")
        : Button (name), lines (juce::Drawable::parseSVGPath (linesSvg)), solid (juce::Drawable::parseSVGPath (solidSvg))
    {
        setTooltip (name);
        solid.setUsingNonZeroWinding (false);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& t = theme();
        const auto r = getLocalBounds().toFloat();
        if (isEnabled() && (over || down))
        {
            g.setColour (t.accent.withAlpha (down ? 0.3f : 0.16f));
            g.fillRoundedRectangle (r, 6.0f);
        }
        const bool lit = getToggleState();
        g.setColour (lit ? t.accent : t.text.withAlpha (isEnabled() ? (getClickingTogglesState() ? 0.35f : 0.75f) : 0.2f));
        const auto box = r.withSizeKeepingCentre (15.0f, 15.0f);
        const auto to = juce::AffineTransform::scale (box.getWidth() / 16.0f).translated (box.getX(), box.getY());
        g.strokePath (lines, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), to);
        g.fillPath (solid, to);
    }

private:
    juce::Path lines, solid;
};

inline juce::String positionText (const juce::RangedAudioParameter& p, float pos)
{
    const float v = p.convertFrom0to1 (pos);
    const auto unit = p.getLabel();
    return (unit == "Hz" || std::abs (v) >= 100.0f ? juce::String (juce::roundToInt (v)) : juce::String (v, std::abs (v) < 10.0f && unit.isEmpty() ? 2 : 1))
           + (unit.isNotEmpty() ? " " + unit : juce::String());
}

} // namespace pb

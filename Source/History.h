#pragma once

#include "Circuit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

// Annuler / Refaire.
//
// Principe : l'historique garde des "photos" du circuit (modules, reglages, positions, cables) sous forme de texte XML.
// L'interface appelle capture() regulierement (quand aucun bouton de souris n'est enfonce) : si le circuit a change
// depuis la derniere photo, l'ancienne photo est rangee dans la pile "annuler". Ainsi tout est annulable sans que chaque
// action ait besoin d'etre branchee a la main : ajout / suppression de module, cables, deplacements, reglages, prereglages,
// circuits charges...
//
// Au retour en arriere, si les modules et les cables sont les memes (simple changement de reglage ou de position),
// les valeurs sont remises en place SANS recreer les modules : le son n'est pas interrompu et les detecteurs ne sont pas remis a zero.
// Sinon le circuit est recharge.

namespace pb
{
// Photo "canonique" : sans la vue (zoom / position), numeros de module remplaces par leur rang, cables tries,
// valeurs arrondies. Deux circuits identiques donnent le meme texte, meme apres un rechargement.
inline std::unique_ptr<juce::XmlElement> canonicalState (Graph& g)
{
    ViewState vs;
    auto xml = saveCircuit (g, vs, false);        // sans l'etat interne des plugins : trop lourd, et change sans cesse
    xml->removeAttribute ("zoom");
    xml->removeAttribute ("ox");
    xml->removeAttribute ("oy");

    std::map<int, int> rank;
    int i = 0;
    for (auto* m : xml->getChildWithTagNameIterator ("MODULE"))
    {
        rank[m->getIntAttribute ("uid")] = i;
        m->setAttribute ("uid", i++);
        for (auto* p : m->getChildWithTagNameIterator ("PARAM"))
            p->setAttribute ("value", std::round (p->getDoubleAttribute ("value") * 10000.0) / 10000.0);
    }

    std::vector<std::array<int, 4>> cables;
    for (auto* c : xml->getChildWithTagNameIterator ("CABLE"))
        cables.push_back ({ rank[c->getIntAttribute ("src")], c->getIntAttribute ("srcCh"), rank[c->getIntAttribute ("dst")], c->getIntAttribute ("dstCh") });
    xml->deleteAllChildElementsWithTagName ("CABLE");
    std::sort (cables.begin(), cables.end());
    for (auto& c : cables)
    {
        auto* ce = xml->createNewChildElement ("CABLE");
        ce->setAttribute ("src", c[0]);
        ce->setAttribute ("srcCh", c[1]);
        ce->setAttribute ("dst", c[2]);
        ce->setAttribute ("dstCh", c[3]);
    }
    return xml;
}

inline juce::String stateText (Graph& g)
{
    return canonicalState (g)->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

// Ce qui oblige a recreer les modules : leur type, leur appareil, et les cables.
inline juce::String structureKey (const juce::XmlElement& xml)
{
    juce::String key;
    for (auto* m : xml.getChildWithTagNameIterator ("MODULE"))
    {
        key << m->getStringAttribute ("kind") << "|" << m->getStringAttribute ("device");
        if (auto* pe = m->getChildByName ("PLUGIN"))
            key << "|" << pe->getStringAttribute ("uid") << pe->getStringAttribute ("name");
        if (auto* pb = m->getChildByName ("PBMODULE"))
            key << "|" << pb->getStringAttribute ("key");
        key << ";";
    }
    key << "#";
    for (auto* c : xml.getChildWithTagNameIterator ("CABLE"))
        key << c->getIntAttribute ("src") << "." << c->getIntAttribute ("srcCh") << ">" << c->getIntAttribute ("dst") << "." << c->getIntAttribute ("dstCh") << ";";
    return key;
}

// Etat interne des plugins du circuit (identite + etat), pour le garder quand les modules sont recrees.
struct PluginStateEntry
{
    juce::String id;
    juce::MemoryBlock state;
};

inline std::vector<PluginStateEntry> collectPluginStates (Graph& g)
{
    std::vector<PluginStateEntry> out;
    for (int i = 0; i < g.getNumNodes(); ++i)
        if (auto* pm = dynamic_cast<PluginModule*> (g.getNode (i)->getProcessor()))
            if (pm->hasDescription())
            {
                PluginStateEntry e;
                e.id = pm->description().createIdentifierString();
                e.state = pm->getStateBlock();
                out.push_back (std::move (e));
            }
    return out;
}

inline void restorePluginStates (Graph& g, std::vector<PluginStateEntry>& states)
{
    for (int i = 0; i < g.getNumNodes(); ++i)
        if (auto* pm = dynamic_cast<PluginModule*> (g.getNode (i)->getProcessor()))
            if (pm->hasDescription())
            {
                const auto id = pm->description().createIdentifierString();
                for (auto it = states.begin(); it != states.end(); ++it)
                    if (it->id == id)
                    {
                        pm->applyStateBlock (it->state);
                        states.erase (it);
                        break;
                    }
            }
}

// Remet les reglages et les positions d'une photo dans les modules existants (meme structure).
inline void applyStateInPlace (Graph& g, const juce::XmlElement& target)
{
    std::vector<const juce::XmlElement*> mods;
    for (auto* e : target.getChildWithTagNameIterator ("MODULE"))
        mods.push_back (e);

    size_t j = 0;
    for (int i = 0; i < g.getNumNodes() && j < mods.size(); ++i)
    {
        auto n = g.getNode (i);
        auto* m = dynamic_cast<ModuleBase*> (n->getProcessor());
        if (m == nullptr)
            continue;

        const auto* e = mods[j++];
        n->properties.set ("x", e->getIntAttribute ("x"));
        n->properties.set ("y", e->getIntAttribute ("y"));
        n->properties.set ("w", e->getIntAttribute ("w"));
        n->properties.set ("c", e->getIntAttribute ("c"));
        n->properties.set ("off", e->getIntAttribute ("off"));

        for (auto* pe : e->getChildWithTagNameIterator ("PARAM"))
            for (auto* p : m->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (r->paramID == pe->getStringAttribute ("id"))
                        r->setValueNotifyingHost (r->convertTo0to1 ((float) pe->getDoubleAttribute ("value")));
    }
    applyBypass (g);
}

//==============================================================================
class CircuitHistory
{
public:
    explicit CircuitHistory (Graph& g) : graph (g) {}

    // Appelee apres un retour en arriere ; "structural" = les modules ont ete recrees (l'interface doit se reconstruire).
    std::function<void (bool structural)> afterRestore;

    // Point de depart : le circuit actuel, sans historique.
    void reset()
    {
        undoStack.clear();
        redoStack.clear();
        current = stateText (graph);
    }

    // Range le changement fait depuis la derniere photo, s'il y en a un. Renvoie true si quelque chose a ete enregistre.
    bool capture()
    {
        auto s = stateText (graph);
        if (s == current)
            return false;

        push (undoStack, current);
        redoStack.clear();
        current = std::move (s);
        return true;
    }

    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    bool undo() { return step (undoStack, redoStack); }
    bool redo() { return step (redoStack, undoStack); }

private:
    static constexpr size_t maxSteps = 100;

    static void push (std::vector<juce::String>& stack, const juce::String& s)
    {
        stack.push_back (s);
        if (stack.size() > maxSteps)
            stack.erase (stack.begin());
    }

    bool step (std::vector<juce::String>& from, std::vector<juce::String>& to)
    {
        capture();          // un changement tout juste fait (pas encore range) est d'abord range
        if (from.empty())
            return false;

        const auto text = from.back();
        from.pop_back();
        auto target = juce::XmlDocument::parse (text);
        if (target == nullptr)
            return false;

        push (to, current);

        const bool structural = structureKey (*canonicalState (graph)) != structureKey (*target);
        if (structural)
        {
            // l'etat interne des plugins n'est pas dans les photos : on le garde et on le remet aux plugins recrees
            auto states = collectPluginStates (graph);
            ViewState ignored;
            loadCircuit (graph, *target, ignored);
            restorePluginStates (graph, states);
        }
        else
        {
            applyStateInPlace (graph, *target);
        }

        current = stateText (graph);
        if (afterRestore)
            afterRestore (structural);
        return true;
    }

    Graph& graph;
    std::vector<juce::String> undoStack, redoStack;
    juce::String current;
};

} // namespace pb

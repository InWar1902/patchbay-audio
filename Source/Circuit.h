#pragma once

#include "Catalogue.h"
#include "PluginModule.h"
#include "CommunityModule.h"
#include <map>

// Sauvegarde / chargement d'un circuit en XML (modules, reglages, positions, cables, vue).

namespace pb
{
struct ViewState
{
    float zoom = 1.0f;
    float ox = 0.0f, oy = 0.0f;
    bool valid = false;
};

inline juce::File appDataDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PatchbayAudio");
    d.createDirectory();
    return d;
}

// withPluginState = false : n'ecrit pas l'etat interne des plugins (utilise par Annuler / Refaire, qui prend une photo 4 fois par seconde).
inline std::unique_ptr<juce::XmlElement> saveCircuit (Graph& graph, const ViewState& view, bool withPluginState = true)
{
    auto root = std::make_unique<juce::XmlElement> ("CIRCUIT");
    root->setAttribute ("version", 1);
    root->setAttribute ("zoom", (double) view.zoom);
    root->setAttribute ("ox", (double) view.ox);
    root->setAttribute ("oy", (double) view.oy);

    for (int i = 0; i < graph.getNumNodes(); ++i)
    {
        auto n = graph.getNode (i);
        auto* m = dynamic_cast<ModuleBase*> (n->getProcessor());
        if (m == nullptr)
            continue;

        auto* e = root->createNewChildElement ("MODULE");
        e->setAttribute ("uid", (int) n->nodeID.uid);
        e->setAttribute ("kind", juce::String (m->kindId()));
        e->setAttribute ("x", (int) n->properties.getWithDefault ("x", 0));
        e->setAttribute ("y", (int) n->properties.getWithDefault ("y", 0));
        e->setAttribute ("w", (int) n->properties.getWithDefault ("w", 0));
        e->setAttribute ("c", (int) n->properties.getWithDefault ("c", 0));
        if (auto* io = dynamic_cast<IoModule*> (m))
            if (io->deviceName.isNotEmpty())
                e->setAttribute ("device", io->deviceName);
        if (moduleIsOff (*n))
            e->setAttribute ("off", 1);

        m->saveExtra (*e, withPluginState);

        for (auto* p : m->getParameters())
        {
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                auto* pe = e->createNewChildElement ("PARAM");
                pe->setAttribute ("id", r->paramID);
                pe->setAttribute ("value", (double) r->convertFrom0to1 (r->getValue()));
            }
        }
    }

    for (auto& c : graph.getConnections())
    {
        auto* ce = root->createNewChildElement ("CABLE");
        ce->setAttribute ("src", (int) c.source.nodeID.uid);
        ce->setAttribute ("srcCh", c.source.channelIndex);
        ce->setAttribute ("dst", (int) c.destination.nodeID.uid);
        ce->setAttribute ("dstCh", c.destination.channelIndex);
    }

    return root;
}

inline bool loadCircuit (Graph& graph, const juce::XmlElement& xml, ViewState& view)
{
    if (! xml.hasTagName ("CIRCUIT"))
        return false;

    graph.clear();
    std::map<int, Graph::NodeID> ids;

    for (auto* e : xml.getChildWithTagNameIterator ("MODULE"))
    {
        const auto kind = e->getStringAttribute ("kind");
        std::unique_ptr<ModuleBase> proc;
        if (kind == "plugin")
        {
            proc = std::make_unique<PluginModule>();     // un plugin absent reste dans le circuit (le son le traverse, les cables sont gardes)
            proc->loadExtra (*e);
        }
        else if (kind == "pbmodule")
        {
            proc = CommunityModule::fromXml (*e);        // sa description voyage avec le circuit ; elle est verifiee comme un fichier recu
        }
        else
        {
            const int idx = findModuleIndex (kind);
            if (idx < 0)
                continue;
            proc = catalogue()[(size_t) idx].create();
        }

        if (auto* io = dynamic_cast<IoModule*> (proc.get()))
            io->deviceName = e->getStringAttribute ("device");

        for (auto* pe : e->getChildWithTagNameIterator ("PARAM"))
        {
            const auto id = pe->getStringAttribute ("id");
            for (auto* p : proc->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (r->paramID == id)
                        r->setValueNotifyingHost (r->convertTo0to1 ((float) pe->getDoubleAttribute ("value")));
        }

        auto node = graph.addNode (std::move (proc));
        if (node.get() == nullptr)
            continue;

        node->properties.set ("x", e->getIntAttribute ("x"));
        node->properties.set ("y", e->getIntAttribute ("y"));
        node->properties.set ("w", e->getIntAttribute ("w"));
        node->properties.set ("c", e->getIntAttribute ("c"));
        node->properties.set ("off", e->getIntAttribute ("off"));
        ids.emplace (e->getIntAttribute ("uid"), node->nodeID);
    }

    for (auto* ce : xml.getChildWithTagNameIterator ("CABLE"))
    {
        const auto s = ids.find (ce->getIntAttribute ("src"));
        const auto d = ids.find (ce->getIntAttribute ("dst"));
        if (s == ids.end() || d == ids.end())
            continue;

        graph.addConnection ({ { s->second, ce->getIntAttribute ("srcCh") }, { d->second, ce->getIntAttribute ("dstCh") } });
    }

    applyBypass (graph);

    view.zoom = (float) xml.getDoubleAttribute ("zoom", 1.0);
    view.ox = (float) xml.getDoubleAttribute ("ox", 0.0);
    view.oy = (float) xml.getDoubleAttribute ("oy", 0.0);
    view.valid = xml.hasAttribute ("zoom");
    return true;
}

} // namespace pb

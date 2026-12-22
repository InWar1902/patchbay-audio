#pragma once

#include "Circuit.h"

// Test de l'hebergement VST3 avec un VRAI plugin : "Patchbay Audio.exe --plugintest <dossier>" (ecrit plugintest.txt a cote de l'exe).
// Le dossier doit contenir un plugin d'effet VST3 stereo ; le test ne depend pas de lui (gain, nom...) : il verifie seulement le comportement de l'hote.

namespace pb
{
inline bool runPluginTest (const juce::String& folder, juce::String& report)
{
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what, const juce::String& detail = {})
    {
        report << (ok ? "OK    " : "ECHEC ") << what << (detail.isNotEmpty() ? " : " + detail : juce::String()) << "\n";
        if (! ok)
            ++failures;
    };

    testMode() = true;
    auto& host = PluginHost::get();
    host.clearKnown();

    // ---- scan dans des processus separes
    const auto files = PluginHost::findPluginFiles ({ folder });
    check (files.size() >= 1, "Scan : fichiers .vst3 trouves", juce::String (files.size()));
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto result = host.scanFiles (files, true, {}, [] (const juce::String&) {});
    check (result.failures.isEmpty() && ! result.found.empty(), "Scan : plugin lu sans erreur",
           juce::String ((int) result.found.size()) + " trouve(s), " + juce::String (result.failures.size()) + " echec(s), "
           + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s");
    for (auto& d : result.found)
        report << "  trouve : " << d.name << " | " << d.category << " | in " << d.numInputChannels << " out " << d.numOutputChannels
               << " | instrument " << (int) d.isInstrument << " | " << d.pluginFormatName << "\n";
    host.applyScan (result);
    check (! host.plugins().empty(), "Liste : le plugin est disponible");
    if (host.plugins().empty())
        return false;

    const auto desc = host.plugins().front();
    check (pluginCategoryKey (desc) == "Dynamique" || pluginCategoryKey (desc) == "Autres", "Categorie reconnue", pluginCategoryKey (desc));

    // ---- module : charge, traite, bypass
    auto module = std::make_unique<PluginModule>();
    check (module->load (desc, nullptr), "Module : le plugin se charge", module->error());
    module->prepareToPlay (48000.0, 256);

    auto run = [&] (PluginModule& m, float level)
    {
        juce::AudioBuffer<float> b (2, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
                b.setSample (c, i, level);
        juce::MidiBuffer midi;
        for (int k = 0; k < 4; ++k)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                    b.setSample (c, i, level);
            m.processBlock (b, midi);
        }
        return b.getSample (0, 255);
    };

    auto* inner = module->instance();
    juce::AudioProcessorParameter* first = inner != nullptr && inner->getParameters().size() > 0 ? inner->getParameters()[0] : nullptr;
    check (first != nullptr, "Module : le plugin expose ses reglages", first != nullptr ? first->getName (20) : juce::String());
    if (first != nullptr)
    {
        first->setValue (0.5f);             // gain 0 dB pour le plugin de test (-24..+24)
        const float neutral = run (*module, 0.25f);
        check (neutral > 0.2f, "Module : le son traverse le plugin", juce::String (neutral, 3));
        first->setValue (0.75f);            // +12 dB
        const float louder = run (*module, 0.25f);
        check (std::abs (louder - 0.25f) > 0.05f, "Module : le reglage du plugin change le son", juce::String (neutral, 3) + " -> " + juce::String (louder, 3));

    }

    // ---- circuit : etat interne du plugin enregistre et recharge
    juce::String savedValueText;
    std::unique_ptr<juce::XmlElement> xml;
    {
        Graph g;
        g.enableAllBuses();
        auto node = g.addNode (std::move (module));
        node->properties.set ("x", 40);
        auto* pm = dynamic_cast<PluginModule*> (node->getProcessor());
        pm->instance()->getParameters()[0]->setValue (0.9f);
        const float v = pm->instance()->getParameters()[0]->getValue();
        savedValueText = juce::String (v, 3);
        xml = saveCircuit (g, {});
        auto* me = xml->getChildByName ("MODULE");
        check (me != nullptr && me->getChildByName ("PLUGIN") != nullptr && me->hasAttribute ("state"), "Circuit : identite + etat du plugin enregistres");

        // l'etat n'est pas dans la photo d'Annuler / Refaire
        auto canon = saveCircuit (g, {}, false);
        check (canon->getChildByName ("MODULE") != nullptr && ! canon->getChildByName ("MODULE")->hasAttribute ("state"), "Annuler/Refaire : photo sans l'etat interne");

        // fenetre d'edition
        pm->openEditor();
        check (pm->isEditorOpen(), "Fenetre : l'interface du plugin s'ouvre");
    }

    {
        Graph g2;
        g2.enableAllBuses();
        ViewState vs;
        check (loadCircuit (g2, *xml, vs), "Circuit : rechargement");
        PluginModule* pm = nullptr;
        for (int i = 0; i < g2.getNumNodes(); ++i)
            if (auto* p = dynamic_cast<PluginModule*> (g2.getNode (i)->getProcessor()))
                pm = p;
        check (pm != nullptr && pm->isLoaded(), "Circuit : le plugin est recharge");
        if (pm != nullptr && pm->isLoaded())
            check (juce::String (pm->instance()->getParameters()[0]->getValue(), 3) == savedValueText, "Circuit : l'etat interne du plugin est restaure",
                   juce::String (pm->instance()->getParameters()[0]->getValue(), 3) + " (attendu " + savedValueText + ")");

        // ---- plugin absent : le module reste, le son passe, l'etat est garde
        auto broken = std::make_unique<juce::XmlElement> (*xml);
        if (auto* pe = broken->getChildByName ("MODULE")->getChildByName ("PLUGIN"))
        {
            pe->setAttribute ("file", "C:\\nulle-part\\inconnu.vst3");
            pe->setAttribute ("name", "Plugin disparu");
            pe->setAttribute ("uid", "deadbeef");
            pe->setAttribute ("id", "deadbeef");
        }
        PluginHost::get().clearKnown();            // aucun plugin connu : pas de remplacement possible
        Graph g3;
        g3.enableAllBuses();
        check (loadCircuit (g3, *broken, vs), "Plugin absent : le circuit se charge quand meme");
        PluginModule* missing = nullptr;
        for (int i = 0; i < g3.getNumNodes(); ++i)
            if (auto* p = dynamic_cast<PluginModule*> (g3.getNode (i)->getProcessor()))
                missing = p;
        check (missing != nullptr && ! missing->isLoaded(), "Plugin absent : la boite reste (grisee)", missing != nullptr ? missing->error() : juce::String());
        if (missing != nullptr)
        {
            check (std::abs (run (*missing, 0.25f) - 0.25f) < 0.001f, "Plugin absent : le son passe sans changement");
            auto again = saveCircuit (g3, {});
            auto* me = again->getChildByName ("MODULE");
            check (me != nullptr && me->hasAttribute ("state") && me->getChildByName ("PLUGIN") != nullptr, "Plugin absent : son etat est conserve a la sauvegarde");
            check (missing->getName() == "Plugin disparu", "Plugin absent : son nom reste affiche", missing->getName());
        }
    }

    report << (failures == 0 ? "\nTOUS LES TESTS SONT PASSES\n" : "\n" + juce::String (failures) + " TEST(S) EN ECHEC\n");
    return failures == 0;
}

} // namespace pb

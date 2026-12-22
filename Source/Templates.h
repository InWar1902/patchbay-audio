#pragma once

#include "Presets.h"

// Circuits prets a l'emploi (menu Circuit > Circuits prets a l'emploi).
// Chaque circuit est construit avec de vrais modules et des prereglages d'usine (voir Presets.h).
// Les noms et descriptions sont ecrits en francais et traduits par fr() (voir I18n.h).

namespace pb
{
struct TemplateStep
{
    const char* kind;       // identifiant du module (catalogue)
    const char* preset;     // nom (francais) d'un prereglage d'usine, ou nullptr pour les reglages par defaut
    float gainDb = 0.0f;    // utilise seulement par le module "gain"
};

struct CircuitTemplate
{
    const char* name;
    const char* description;
    void (*build) (Graph&);
};

namespace tpl
{
inline int stepWidth (const juce::String& kind)
{
    if (kind == "eq8") return 640;
    if (kind == "comp" || kind == "gate" || kind == "limiter") return 380;
    if (kind == "deess" || kind == "sat" || kind == "delay" || kind == "reverb" || kind == "stereo") return 340;
    if (kind == "eq3") return 340;
    if (kind == "mbcomp") return 380;
    if (kind == "denoise" || kind == "chorus" || kind == "phaser" || kind == "bassctl" || kind == "exciter" || kind == "xfeed") return 340;
    return 320;
}

// Prereglages cites par un modele mais introuvables (verifie par l'auto-test).
inline juce::StringArray& missingPresets()
{
    static juce::StringArray list;
    return list;
}

inline const Preset* findPreset (const juce::String& kind, const char* name)
{
    if (name == nullptr)
        return nullptr;
    for (auto& p : presetsFor (kind))
        if (std::strcmp (p.name, name) == 0)
            return &p;
    return nullptr;
}

// Construit une chaine Entree -> etapes -> Sortie sur la ligne verticale y. Les cables relient les deux canaux (gauche / droite).
inline void addChain (Graph& g, int y, int inPair, int outPair, std::initializer_list<TemplateStep> steps)
{
    int x = 0;
    auto place = [&] (Graph::Node::Ptr n, const juce::String& kind)
    {
        n->properties.set ("x", x);
        n->properties.set ("y", y);
        x += stepWidth (kind);
    };
    auto link = [&] (Graph::Node::Ptr a, Graph::Node::Ptr b)
    {
        for (int ch = 0; ch < 2; ++ch)
            g.addConnection ({ { a->nodeID, ch }, { b->nodeID, ch } });
    };

    auto in = std::make_unique<InputModule>();
    *in->pair = inPair;
    auto prev = g.addNode (std::move (in));
    place (prev, "input");

    for (auto& s : steps)
    {
        auto proc = catalogue()[(size_t) findModuleIndex (s.kind)].create();
        if (auto* p = findPreset (s.kind, s.preset))
            applyPreset (*proc, p);
        else if (s.preset != nullptr)
            missingPresets().add (juce::String (s.kind) + "/" + s.preset);
        if (juce::String (s.kind) == "gain")
            if (auto* gm = dynamic_cast<GainModule*> (proc.get()))
                *gm->gainDb = s.gainDb;

        auto node = g.addNode (std::move (proc));
        place (node, s.kind);
        link (prev, node);
        prev = node;
    }

    auto out = std::make_unique<OutputModule>();
    *out->pair = outPair;
    auto o = g.addNode (std::move (out));
    place (o, "output");
    link (prev, o);
}
} // namespace tpl

inline const std::vector<CircuitTemplate>& circuitTemplates()
{
    static const std::vector<CircuitTemplate> list {
        { "Voix de stream (micro)",
          "Micro propre pour le stream ou les appels : coupe le bruit de fond, clarifie la voix, égalise le volume et protège des pics.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "gate", "Voix au micro" }, { "eq8", "Clarté de la voix" },
                                           { "comp", "Voix podcast" }, { "limiter", "Sécurité (−1 dB)" } });
          } },

        { "Voix avec ambiance",
          "Voix de micro soignée avec une petite réverbération de studio : pour le chant, la narration ou les vidéos.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "gate", "Doux et naturel" }, { "eq8", "Clarté de la voix" }, { "deess", "Voix d'homme" },
                                           { "comp", "Voix douce" }, { "reverb", "Studio voix" }, { "limiter", "Sécurité (−1 dB)" } });
          } },

        { "Podcast chaleureux",
          "Voix douce et naturelle, plus ronde dans les graves, avec un volume régulier.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "gate", "Doux et naturel" }, { "eq8", "Voix chaude" },
                                           { "comp", "Voix douce" }, { "limiter", "Sécurité (−1 dB)" } });
          } },

        { "Micro + musique",
          "Deux chaînes séparées : ton micro (paire 1-2) est nettoyé, la musique (paire 3-4) est baissée et limitée. À brancher sur deux entrées / sorties.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "gate", "Voix au micro" }, { "eq3", "Clarté de la voix" }, { "comp", "Voix podcast" } });
              tpl::addChain (g, 620, 1, 1, { { "gain", nullptr, -6.0f }, { "limiter", "Sécurité casque (−3 dB)" } });
          } },

        { "Micro parfait + musique (drums et basses)",
          "Deux chaînes complètes. Micro : bruit retiré, silence quand tu te tais, voix claire, sifflantes adoucies, volume régulier, protection des pics. Musique : drums et basses mis en avant, contrôlés et protégés. Choisis ensuite les appareils des modules Entrée et Sortie.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "denoise", "Voix de micro" }, { "gate", "Doux et naturel" }, { "eq8", "Micro de casque" },
                                           { "deess", "Discret" }, { "comp", "Micro automatique" }, { "limiter", "Sécurité (−1 dB)" } });
              tpl::addChain (g, 620, 0, 0, { { "eq8", "Drums et basses en avant" }, { "mbcomp", "Drums et basses punchy" },
                                             { "bassctl", "Basses et drums en avant" }, { "limiter", "Sécurité casque (−3 dB)" } });
          } },

        { "Musique plus punchy",
          "Un peu d'air dans les aigus, un compresseur qui « colle » l'ensemble et un limiteur pour plus de volume sans saturer.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "eq8", "Air / brillance" }, { "comp", "Collage musique" }, { "limiter", "Plus fort" } });
          } },

        { "Casque en sécurité",
          "Aigus adoucis et limiteur à −3 dB : protège tes oreilles contre les pics de volume.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "eq8", "Adoucir les aigus" }, { "limiter", "Sécurité casque (−3 dB)" } });
          } },

        { "Micro propre (bruit retiré)",
          "Le trio classique d'un micro : Réduction de bruit (souffle, ventilateur), Gate (silence quand tu te tais), puis EQ, compresseur et limiteur.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "denoise", "Voix de micro" }, { "gate", "Doux et naturel" }, { "eq8", "Micro de casque" },
                                           { "comp", "Micro automatique" }, { "limiter", "Sécurité (−1 dB)" } });
          } },

        { "Musique pro (multibande)",
          "Retire le flou des graves, compresse chaque zone de fréquences séparément, ajoute de l'air et limite pour plus de volume.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "eq8", "Retirer le flou (boue)" }, { "mbcomp", "Musique homogène" }, { "exciter", "Air" }, { "limiter", "Plus fort" } });
          } },

        { "Musique au casque (confort)",
          "Moins de fatigue au casque : le son de chaque oreille se mélange un peu à l'autre, les basses sont mieux contrôlées et un limiteur te protège.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "xfeed", "Naturel" }, { "bassctl", "Basses nettes" }, { "limiter", "Sécurité casque (−3 dB)" } });
          } },

        { "Effet téléphone",
          "Le son d'un vieux téléphone : graves et aigus coupés, médiums en avant.",
          [] (Graph& g)
          {
              g.clear();
              tpl::addChain (g, 0, 0, 0, { { "eq8", "Téléphone" } });
          } }
    };
    return list;
}

} // namespace pb

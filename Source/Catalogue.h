#pragma once

#include "Modules.h"
#include "Eq8.h"
#include "Dynamics.h"
#include "Effects.h"
#include "MusicEffects.h"
#include "BassControl.h"
#include "Vban.h"
#include "SystemVolume.h"
#include <algorithm>
#include <cstring>

// Catalogue des modules : alimente le panneau de gauche, les menus et le chargement des circuits.
// Pour ajouter un module : l'ajouter ici (id unique, nom, categorie, famille).

namespace pb
{
struct ModuleInfo
{
    const char* id;
    const char* name;
    const char* category;
    Family family;
    std::unique_ptr<ModuleBase> (*create)();
};

template <typename T>
std::unique_ptr<ModuleBase> createModule() { return std::make_unique<T>(); }

inline const std::vector<ModuleInfo>& catalogue()
{
    static const std::vector<ModuleInfo> c {
        { "input",  "Entrée",      "Entrées",     Family::input,  &createModule<InputModule> },
        { "vbanin", "VBAN Entrée", "Entrées",     Family::input,  &createModule<VbanInModule> },
        { "gain",   "Gain",        "EQ et volume", Family::tools,  &createModule<GainModule> },
        { "eq8",    "EQ 8 bandes", "EQ et volume", Family::eq,     &createModule<Eq8Module> },
        { "eq3",    "EQ 3 bandes", "EQ et volume", Family::eq,     &createModule<EqModule> },
        { "gate",    "Gate",        "Micro et voix",   Family::dynamics, &createModule<GateModule> },
        { "comp",    "Compresseur", "Dynamique",   Family::dynamics, &createModule<CompressorModule> },
        { "limiter", "Limiteur",    "Dynamique",   Family::dynamics, &createModule<LimiterModule> },
        { "deess",   "De-esser",    "Micro et voix",   Family::dynamics, &createModule<DeEsserModule> },
        { "denoise", "Réduction de bruit", "Micro et voix", Family::dynamics, &createModule<DenoiserModule> },
        { "mbcomp",  "Multibande",  "Dynamique",   Family::dynamics, &createModule<MultibandModule> },
        { "bassctl", "Contrôle des basses", "Dynamique", Family::dynamics, &createModule<BassControlModule> },
        { "sat",     "Saturation",  "Couleur du son",      Family::fx,       &createModule<SaturationModule> },
        { "delay",   "Delay",       "Espace et stéréo",      Family::fx,       &createModule<DelayModule> },
        { "reverb",  "Réverbération", "Espace et stéréo",    Family::fx,       &createModule<ReverbModule> },
        { "stereo",  "Stéréo",      "Espace et stéréo",      Family::fx,       &createModule<StereoModule> },
        { "chorus",  "Chorus",      "Modulation",      Family::fx,       &createModule<ChorusModule> },
        { "phaser",  "Phaser",      "Modulation",      Family::fx,       &createModule<PhaserModule> },
        { "exciter", "Brillance",   "Couleur du son",      Family::fx,       &createModule<ExciterModule> },
        { "xfeed",   "Casque",      "Espace et stéréo",      Family::fx,       &createModule<CrossfeedModule> },
        { "output", "Sortie",      "Sorties",     Family::output, &createModule<OutputModule> },
        { "vbanout", "VBAN Sortie", "Sorties",    Family::output, &createModule<VbanOutModule> },
        { "sysvol", "Volume système", "Sorties",  Family::output, &createModule<SystemVolumeModule> }
    };
    return c;
}

inline const char* const* categoryNames()
{
    // un dossier du panneau de gauche par categorie, dans cet ordre
    static const char* const names[] = { "Entrées", "Sorties", "Micro et voix", "EQ et volume", "Dynamique",
                                         "Couleur du son", "Espace et stéréo", "Modulation" };
    return names;
}
inline constexpr int numCategories = 8;

// Modules d'une categorie (positions dans le catalogue), tries par nom dans la langue affichee.
inline std::vector<int> modulesInCategory (int cat)
{
    std::vector<int> ids;
    for (size_t i = 0; i < catalogue().size(); ++i)
        if (std::strcmp (catalogue()[i].category, categoryNames()[cat]) == 0)
            ids.push_back ((int) i);
    std::sort (ids.begin(), ids.end(), [] (int a, int b)
    {
        return fr (catalogue()[(size_t) a].name).compareNatural (fr (catalogue()[(size_t) b].name)) < 0;
    });
    return ids;
}

inline int findModuleIndex (const juce::String& id)
{
    for (size_t i = 0; i < catalogue().size(); ++i)
        if (id == catalogue()[i].id)
            return (int) i;
    return -1;
}

} // namespace pb

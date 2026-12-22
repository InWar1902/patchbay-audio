#pragma once

#include "Theme.h"
#include <vector>

namespace pb
{
struct HelpParam
{
    const char* id;     // identifiant du reglage (ou "" pour un element de l'interface)
    const char* name;
    const char* text;
};

struct HelpEntry
{
    const char* kind;                    // identifiant du module ("comp", "gate"...) ou "general"
    const char* title;
    const char* group;                   // rubrique dans la liste
    const char* summary;                 // a quoi ca sert
    std::vector<const char*> steps;      // comment s'en servir
    std::vector<HelpParam> params;       // chaque reglage
    std::vector<const char*> tips;       // conseils, valeurs de depart
};

} // namespace pb

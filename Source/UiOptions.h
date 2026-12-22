#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Options d'affichage choisies dans la fenetre Parametres (SettingsWindow.h), enregistrees dans settings.xml.

namespace pb
{
struct UiOptions
{
    bool animations = true;     // interrupteur general : coupe toutes les animations
    bool fades = true;          // fondus des boutons, du survol, de l'apparition des boites
    bool cableFlow = true;      // lumieres qui avancent dans les cables quand le son passe
    int  flowSpeed = 1;         // 0 lente, 1 normale, 2 rapide
    int  smoothness = 0;        // 0 = 30 images/s, 1 = 60 images/s

    int  cableShape = 0;        // 0 souple, 1 tombant, 2 droit (angles)
    int  cableWidth = 1;        // 0 fin, 1 normal, 2 epais
    int  cableColour = 0;       // 0 modules, 1 theme, 2 volume
    bool cableGlow = true;      // halo lumineux

    bool grid = true;           // points du fond
    bool tooltips = true;       // infobulles

    bool fadesOn() const { return animations && fades; }
    bool flowOn() const  { return animations && cableFlow; }

    void save (juce::XmlElement& x) const
    {
        x.setAttribute ("anim", animations);        x.setAttribute ("fades", fades);
        x.setAttribute ("flow", cableFlow);         x.setAttribute ("flowSpeed", flowSpeed);
        x.setAttribute ("smooth", smoothness);      x.setAttribute ("cableShape", cableShape);
        x.setAttribute ("cableWidth", cableWidth);  x.setAttribute ("cableColour", cableColour);
        x.setAttribute ("glow", cableGlow);         x.setAttribute ("grid", grid);
        x.setAttribute ("tips", tooltips);
    }

    void load (const juce::XmlElement& x)
    {
        const UiOptions d;                           // valeurs par defaut pour tout ce qui manque
        animations  = x.getBoolAttribute ("anim", d.animations);
        fades       = x.getBoolAttribute ("fades", d.fades);
        cableFlow   = x.getBoolAttribute ("flow", d.cableFlow);
        flowSpeed   = juce::jlimit (0, 2, x.getIntAttribute ("flowSpeed", d.flowSpeed));
        smoothness  = juce::jlimit (0, 1, x.getIntAttribute ("smooth", d.smoothness));
        cableShape  = juce::jlimit (0, 2, x.getIntAttribute ("cableShape", d.cableShape));
        cableWidth  = juce::jlimit (0, 2, x.getIntAttribute ("cableWidth", d.cableWidth));
        cableColour = juce::jlimit (0, 2, x.getIntAttribute ("cableColour", d.cableColour));
        cableGlow   = x.getBoolAttribute ("glow", d.cableGlow);
        grid        = x.getBoolAttribute ("grid", d.grid);
        tooltips    = x.getBoolAttribute ("tips", d.tooltips);
    }
};

inline UiOptions& uiOptions() { static UiOptions o; return o; }

} // namespace pb

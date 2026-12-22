#pragma once

#include "Presets.h"
#include <algorithm>
#include <cmath>
#include <map>

// Export / import des reglages d'un module en texte (JSON), et prereglages personnels de l'utilisateur.
//
// Format (un fichier ".pbpreset", ou du texte copie dans le presse-papiers) :
//   { "format": "patchbay-preset", "version": 1, "module": "comp", "name": "Ma voix",
//     "params": { "thr": -20.0, "ratio": 4.0, ... } }
// Le champ "module" est verifie a l'import : un preset d'EQ 8 bandes est refuse par un compresseur.

namespace pb
{
struct PresetFile
{
    bool ok = false;
    juce::String error;                 // message pour l'utilisateur si !ok
    juce::String kind, name;
    std::vector<std::pair<juce::String, double>> values;
};

inline juce::String moduleDisplayName (const juce::String& kind)
{
    const int i = findModuleIndex (kind);
    return i >= 0 ? fr (catalogue()[(size_t) i].name) : kind;
}

// Texte JSON des reglages actuels d'un module.
inline juce::String presetToText (ModuleBase& m, const juce::String& name)
{
    auto* params = new juce::DynamicObject();
    for (auto* prm : m.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (presetKeepsParam (*r))
                params->setProperty (r->paramID, std::round ((double) r->convertFrom0to1 (r->getValue()) * 10000.0) / 10000.0);

    auto* root = new juce::DynamicObject();
    root->setProperty ("format", "patchbay-preset");
    root->setProperty ("version", 1);
    root->setProperty ("module", juce::String (m.kindId()));
    root->setProperty ("name", name);
    root->setProperty ("params", juce::var (params));
    return juce::JSON::toString (juce::var (root), false);
}

// Lit un texte et verifie qu'il peut etre charge dans un module de type "targetKind".
inline PresetFile parsePresetText (const juce::String& text, const juce::String& targetKind)
{
    PresetFile f;

    juce::var v;
    const auto trimmed = text.trim();
    if (trimmed.isEmpty() || juce::JSON::parse (trimmed, v).failed() || ! v.isObject()
        || v.getProperty ("format", {}).toString() != "patchbay-preset")
    {
        f.error = fr ("Ce texte n'est pas un préréglage Patchbay Audio.");
        return f;
    }

    if ((int) v.getProperty ("version", 0) > 1)
    {
        f.error = fr ("Ce préréglage vient d'une version plus récente de Patchbay Audio.");
        return f;
    }

    f.kind = v.getProperty ("module", {}).toString();
    f.name = v.getProperty ("name", {}).toString();

    if (findModuleIndex (f.kind) < 0)
    {
        f.error = fr ("Ce préréglage est fait pour un module inconnu.");
        return f;
    }

    if (f.kind != targetKind)
    {
        f.error = fr ("Ce préréglage est fait pour le module « ") + moduleDisplayName (f.kind)
                  + fr (" » et ne peut pas être chargé dans « ") + moduleDisplayName (targetKind) + fr (" ».");
        return f;
    }

    if (auto* params = v.getProperty ("params", {}).getDynamicObject())
        for (auto& nv : params->getProperties())
        {
            const double d = (double) nv.value;
            if (nv.value.isDouble() || nv.value.isInt() || nv.value.isInt64() || nv.value.isBool())
                if (std::isfinite (d))
                    f.values.emplace_back (nv.name.toString(), d);
        }

    f.ok = true;
    return f;
}

// Applique un preset lu ; renvoie le nombre de reglages reconnus (les identifiants inconnus sont ignores, les valeurs hors limites ramenees dans les limites).
inline int applyPresetFile (ModuleBase& m, const PresetFile& f)
{
    int applied = 0;
    for (auto& [id, value] : f.values)
        for (auto* prm : m.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (r->paramID == id && presetKeepsParam (*r))
                {
                    r->setValueNotifyingHost (r->convertTo0to1 ((float) value));
                    ++applied;
                }
    return applied;
}

// Texte -> module, avec message d'erreur si impossible. Renvoie true si quelque chose a ete charge.
inline bool importPresetText (ModuleBase& m, const juce::String& text, juce::String& error)
{
    const auto f = parsePresetText (text, m.kindId());
    if (! f.ok)
    {
        error = f.error;
        return false;
    }
    if (applyPresetFile (m, f) == 0)
    {
        error = fr ("Aucun réglage reconnu dans ce préréglage.");
        return false;
    }
    return true;
}

//==============================================================================
// Prereglages personnels : un fichier par preset, dans %APPDATA%\PatchbayAudio\presets\<module>\.
inline juce::File userPresetDir (const juce::String& kind)
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("PatchbayAudio").getChildFile ("presets").getChildFile (kind);
}

inline juce::String safeFileName (const juce::String& name)
{
    return juce::File::createLegalFileName (name.trim()).replaceCharacters (" ", "_");
}

struct UserPreset
{
    juce::String name;
    juce::File file;
};

inline std::vector<UserPreset> userPresetList (const juce::String& kind)
{
    std::vector<UserPreset> list;
    for (auto& f : userPresetDir (kind).findChildFiles (juce::File::findFiles, false, "*.pbpreset"))
    {
        const auto p = parsePresetText (f.loadFileAsString(), kind);
        if (p.ok)
            list.push_back ({ p.name.isNotEmpty() ? p.name : f.getFileNameWithoutExtension(), f });
    }
    std::sort (list.begin(), list.end(), [] (const UserPreset& x, const UserPreset& y) { return x.name.compareNatural (y.name) < 0; });
    return list;
}

inline juce::File userPresetFile (const juce::String& kind, const juce::String& name)
{
    return userPresetDir (kind).getChildFile (safeFileName (name) + ".pbpreset");
}

inline bool saveUserPreset (ModuleBase& m, const juce::String& name)
{
    if (name.trim().isEmpty())
        return false;
    const auto f = userPresetFile (m.kindId(), name);
    f.getParentDirectory().createDirectory();
    return f.replaceWithText (presetToText (m, name.trim()));
}

} // namespace pb

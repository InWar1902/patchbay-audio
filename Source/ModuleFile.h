#pragma once

#include "Catalogue.h"
#include "Bricks.h"
#include "IconLibrary.h"
#include "PresetIO.h"
#include <map>
#include <set>
#include <tuple>

// Format ".pbmodule" : un module cree par un utilisateur, dans UN fichier texte (JSON).
//
// Un .pbmodule ne contient jamais de programme Windows : seulement la liste des blocs a utiliser, leurs reglages, leurs cables,
// les boutons visibles et l'apparence. Un bloc est un module maison ("comp"), une brique ("fx:echo", voir Bricks.h) ou du code ecrit par
// l'auteur ("code"), dans le petit langage de Script.h qui ne sait faire que des calculs de son. Le fichier peut venir d'Internet : tout est donc verifie ici AVANT d'etre utilise
// (taille, profondeur, nombre d'elements, identifiants connus, valeurs finies et dans les limites, pas de boucle).
//
//   { "format": "patchbay-module", "version": 1, "name", "author", "description", "licence", "moduleVersion",
//     "sound":    { "blocks": [ { "kind": "comp", "x": 0, "y": 0, "off": false, "params": { "thr": -20 } } ],
//                   "cables": [ [ -1, 0, 0, 0 ], ... ] },        source, canal, destination, canal ; -1 = entree / sortie du module
//     "controls": [ { "id": "c1", "name": "Chaleur", "percent": true, "value": 0.5,
//                     "targets": [ { "block": 0, "param": "drive", "from": 0, "to": 12 } ] } ],
//     "look":     { "colour": "#2ec4b6", "icon": "sat", "style": "knobs", "face": "arc", "size": 1, "columns": 3, "screen": "none" },
//     "presets":  [ { "name": "Doux", "values": { "c1": 0.2 } } ] }

namespace pb
{
namespace pbm
{
inline constexpr int maxFileBytes = 256 * 1024;
inline constexpr int maxDepth = 12, maxKeys = 6000, maxItems = 20000;
inline constexpr int maxBlocks = 24, maxCables = 256, maxControls = 24, maxTargets = 8, maxPresets = 24, maxCost = 40;
inline constexpr int ioEnd = -1;            // "l'exterieur" du module, dans les cables
}

struct PbBlock
{
    juce::String kind;
    juce::String code;                      // seulement pour le genre "code"
    int x = 0, y = 0;
    bool off = false;
    std::map<juce::String, float> params;   // en unites reelles (dB, Hz...)
};

struct PbCable
{
    int src = 0, srcCh = 0, dst = 0, dstCh = 0;
    bool operator< (const PbCable& o) const { return std::tie (src, srcCh, dst, dstCh) < std::tie (o.src, o.srcCh, o.dst, o.dstCh); }
};

struct PbTarget
{
    int block = 0;
    juce::String param;
    float from = 0.0f, to = 1.0f;           // valeurs du reglage quand le bouton est a 0 et a 100 %
};

struct PbControl
{
    juce::String id, name;
    bool percent = false;                   // affiche 0..100 % (sinon : la vraie valeur du reglage)
    float value = 0.0f;                     // position de depart, 0..1
    std::vector<PbTarget> targets;
};

struct PbPreset
{
    juce::String name;
    std::map<juce::String, float> values;   // bouton -> position 0..1
};

struct PbModule
{
    juce::String name, author, description, licence = "CC BY 4.0", moduleVersion = "1.0";
    std::vector<PbBlock> blocks;
    std::vector<PbCable> cables;
    std::vector<PbControl> controls;
    std::vector<PbPreset> presets;
    juce::Colour colour { 0xff2ec4b6 };
    juce::String icon = "pbmodule";
    int style = 0, face = 0, size = 1;      // positions dans pbStyles(), pbFaces() ; taille des boutons ronds 0..2
    int columns = 3;
    int screen = 0;                         // position dans pbScreens()
};

inline const juce::StringArray& pbStyles()  { static const juce::StringArray l { "knobs", "sliders", "faders" }; return l; }
inline const juce::StringArray& pbFaces()   { static const juce::StringArray l { "arc", "vintage", "dots" }; return l; }
inline const juce::StringArray& pbScreens() { static const juce::StringArray l { "none", "wave", "level", "spectrum" }; return l; }

inline const juce::StringArray& pbLicences()
{
    static const juce::StringArray l { "CC BY 4.0", "CC0 1.0", "MIT", "All rights reserved" };
    return l;
}

// Bloc decrit par du code : une brique ou le code de l'auteur.
inline bool isScriptBlock (const juce::String& kind) { return kind == "code" || findBrick (kind) != nullptr; }

// Blocs autorises dans un .pbmodule : les traitements maison (jamais une entree, une sortie, le reseau ou un plugin), les briques et le code.
inline bool isAllowedBlock (const juce::String& kind)
{
    if (isScriptBlock (kind))
        return true;
    const int i = findModuleIndex (kind);
    if (i < 0)
        return false;
    const auto f = catalogue()[(size_t) i].family;
    return f != Family::input && f != Family::output && f != Family::plugin;
}

// Poids approximatif d'un bloc pour le processeur.
inline int blockCost (const juce::String& kind)
{
    if (kind == "denoise") return 6;
    if (kind == "mbcomp" || kind == "bassctl") return 3;
    if (kind == "eq8" || kind == "reverb") return 2;
    return 1;
}
inline int programCost (const script::Program& p) { return 1 + p.weight / 100; }

// Nom affiche d'un bloc. Pour du code : son premier commentaire ("// Mon effet").
inline juce::String blockName (const juce::String& kind, const juce::String& code = {})
{
    if (auto* b = findBrick (kind))
        return fr (b->name);
    if (const int i = findModuleIndex (kind); i >= 0)
        return fr (catalogue()[(size_t) i].name);
    const auto first = code.trimStart().upToFirstOccurrenceOf ("\n", false, false).trim();
    const auto title = first.startsWith ("//") ? first.substring (2).trim().substring (0, 40) : juce::String();
    return title.isNotEmpty() ? title : fr ("Mon code");
}

// Fabrique le traitement d'un bloc (reglages de depart).
inline std::unique_ptr<ModuleBase> makeBlock (const juce::String& kind, const juce::String& code = {})
{
    if (auto* b = findBrick (kind))
        return std::make_unique<ScriptModule> (fr (b->name), kind, juce::String::fromUTF8 (b->code), true);
    if (kind == "code")
        return std::make_unique<ScriptModule> (blockName (kind, code), kind, code, false);
    return catalogue()[(size_t) findModuleIndex (kind)].create();
}
inline std::unique_ptr<ModuleBase> makeBlock (const PbBlock& b) { return makeBlock (b.kind, b.code); }

// Poids et memoire reels d'un bloc deja fabrique.
inline int costOf (const ModuleBase& m)
{
    if (auto* s = dynamic_cast<const ScriptModule*> (&m))
        return programCost (s->program());
    return blockCost (m.kindId());
}
inline double memoryOf (const ModuleBase& m)
{
    auto* s = dynamic_cast<const ScriptModule*> (&m);
    return s != nullptr ? s->program().memorySeconds() : 0.0;
}

// Cables d'une simple chaine : entree > bloc 1 > bloc 2 > ... > sortie, en stereo.
inline std::vector<PbCable> chainCables (int numBlocks)
{
    std::vector<PbCable> c;
    for (int i = 0; i <= numBlocks; ++i)
        for (int ch = 0; ch < 2 && numBlocks > 0; ++ch)
            c.push_back ({ i - 1, ch, i == numBlocks ? pbm::ioEnd : i, ch });
    return c;
}
inline bool isChain (const PbModule& m)
{
    const auto c = chainCables ((int) m.blocks.size());
    const std::set<PbCable> a (c.begin(), c.end()), b (m.cables.begin(), m.cables.end());
    auto same = [] (const PbCable& x, const PbCable& y) { return ! (x < y) && ! (y < x); };
    return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), same);
}

inline juce::RangedAudioParameter* findParam (juce::AudioProcessor& p, const juce::String& id)
{
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (r->paramID == id)
                return r;
    return nullptr;
}

inline bool isChoiceParam (const juce::RangedAudioParameter& p)
{
    return dynamic_cast<const juce::AudioParameterChoice*> (&p) != nullptr || dynamic_cast<const juce::AudioParameterBool*> (&p) != nullptr;
}

//==============================================================================
namespace pbm
{
// Texte affiche a l'ecran : une seule ligne, sans caracteres invisibles (certains inversent le sens de lecture), longueur limitee.
inline juce::String cleanText (const juce::String& s, int maxLen, bool multiLine = false)
{
    juce::MemoryOutputStream out;
    int n = 0;
    for (auto p = s.getCharPointer(); ! p.isEmpty() && n < maxLen;)
    {
        const auto c = p.getAndAdvance();
        const bool newline = c == '\n';
        const bool invisible = c < 32 || c == 127 || (c >= 0x80 && c < 0xa0) || (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e)
                               || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff;
        if (newline && multiLine)      out << "\n";
        else if (newline || c == '\t') out << " ";
        else if (invisible)            continue;
        else                           out.appendUTF8Char (c);
        ++n;
    }
    return out.toUTF8().trim();
}

inline bool isPlainId (const juce::String& s)
{
    return s.isNotEmpty() && s.length() <= 24 && s.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
}

// Nombre fini, compris entre lo et hi. Tout autre type est refuse.
inline bool number (const juce::var& v, double lo, double hi, double& out)
{
    if (! (v.isDouble() || v.isInt() || v.isInt64()))
        return false;
    out = (double) v;
    return std::isfinite (out) && out >= lo && out <= hi;
}

inline bool integer (const juce::var& v, int lo, int hi, int& out)
{
    double d = 0.0;
    if (! number (v, lo, hi, d) || d != std::floor (d))
        return false;
    out = (int) d;
    return true;
}

// Premier controle, sur les octets bruts, avant le lecteur JSON : un fichier trop gros ou trop imbrique ne l'atteint jamais.
inline bool looksSafe (const char* data, size_t size, size_t byteLimit = (size_t) maxFileBytes, int depthLimit = maxDepth, int keyLimit = maxKeys, int itemLimit = maxItems)
{
    if (size == 0 || size > byteLimit || ! juce::CharPointer_UTF8::isValidString (data, (int) size))
        return false;

    int depth = 0, keys = 0, items = 0;
    bool inString = false;
    for (size_t i = 0; i < size; ++i)
    {
        const auto c = (unsigned char) data[i];
        if (c < 32 && c != '\n' && c != '\r' && c != '\t')
            return false;
        if (inString)
        {
            if (c == '\\')     ++i;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"')                       inString = true;
        else if (c == '{' || c == '[')      { if (++depth > depthLimit) return false; }
        else if (c == '}' || c == ']')      { if (--depth < 0) return false; }
        else if (c == ':')                  { if (++keys > keyLimit) return false; }
        else if (c == ',')                  { if (++items > itemLimit) return false; }
    }
    return depth == 0 && ! inString;
}

// Pas de boucle entre les blocs, et le son doit pouvoir aller de l'entree a la sortie.
inline bool cablesAreSound (int numBlocks, const std::vector<PbCable>& cables, bool& hasLoop)
{
    std::vector<int> incoming ((size_t) numBlocks, 0);
    for (auto& c : cables)
        if (c.src >= 0 && c.dst >= 0)
            ++incoming[(size_t) c.dst];

    std::vector<int> ready;
    for (int i = 0; i < numBlocks; ++i)
        if (incoming[(size_t) i] == 0)
            ready.push_back (i);
    int seen = 0;
    while (! ready.empty())
    {
        const int b = ready.back();
        ready.pop_back();
        ++seen;
        for (auto& c : cables)
            if (c.src == b && c.dst >= 0 && --incoming[(size_t) c.dst] == 0)
                ready.push_back (c.dst);
    }
    hasLoop = seen != numBlocks;
    if (hasLoop)
        return false;

    std::set<int> reached;
    bool out = false, grew = true;
    while (grew)
    {
        grew = false;
        for (auto& c : cables)
            if (c.src == ioEnd || reached.count (c.src) > 0)
            {
                if (c.dst == ioEnd) out = true;
                else                grew = reached.insert (c.dst).second || grew;
            }
    }
    return out;
}
} // namespace pbm

//==============================================================================
struct PbReadResult
{
    bool ok = false;
    juce::String error;
    PbModule module;
};

// Lit un texte .pbmodule. En cas de doute sur le contenu : refus, avec une explication.
inline PbReadResult readModuleText (const juce::String& text)
{
    using namespace pbm;
    PbReadResult r;
    auto fail = [&r] (const char* message) { r.ok = false; r.error = fr (message); return r; };

    const auto trimmed = text.trimCharactersAtStart (juce::String::charToString (0xfeff)).trim();
    if ((int) trimmed.getNumBytesAsUTF8() > maxFileBytes)
        return fail ("Ce fichier est trop gros pour être un module.");
    if (! looksSafe (trimmed.toRawUTF8(), trimmed.getNumBytesAsUTF8()))
        return fail ("Ce fichier est abîmé ou n'est pas un module.");

    juce::var v;
    if (juce::JSON::parse (trimmed, v).failed() || v.getDynamicObject() == nullptr || v.getProperty ("format", {}).toString() != "patchbay-module")
        return fail ("Ce fichier est abîmé ou n'est pas un module.");

    int version = 0;
    if (! integer (v.getProperty ("version", {}), 1, 1000000, version))
        return fail ("Ce fichier est abîmé ou n'est pas un module.");
    if (version > 1)
        return fail ("Ce module demande une version plus récente du logiciel.");

    auto& m = r.module;
    auto textOf = [&v] (const char* key, int maxLen, bool multi = false)
    {
        const auto t = v.getProperty (key, {});
        return t.isString() ? cleanText (t.toString(), maxLen, multi) : juce::String();
    };
    m.name = textOf ("name", 40);
    m.author = textOf ("author", 40);
    m.description = textOf ("description", 600, true);
    m.licence = textOf ("licence", 40);
    m.moduleVersion = textOf ("moduleVersion", 12);
    if (m.name.isEmpty())
        return fail ("Ce module n'a pas de nom.");

    //--- son : blocs
    const auto sound = v.getProperty ("sound", {});
    auto* blocks = sound.getProperty ("blocks", {}).getArray();
    if (blocks == nullptr || blocks->isEmpty())
        return fail ("Ce module ne contient aucun bloc.");
    if (blocks->size() > maxBlocks)
        return fail ("Ce module contient trop de blocs.");

    int cost = 0;
    double memory = 0.0;
    std::vector<std::unique_ptr<ModuleBase>> protos;       // sert a verifier les reglages et leurs limites
    for (auto& b : *blocks)
    {
        PbBlock block;
        block.kind = b.getProperty ("kind", {}).toString();
        if (! isAllowedBlock (block.kind))
            return fail ("Ce module utilise un bloc inconnu ou interdit.");
        if (block.kind == "code")
        {
            const auto code = b.getProperty ("code", {});
            if (! code.isString() || code.toString().length() > script::maxCodeLength)
                return fail ("Le code de ce module contient une erreur.");
            block.code = cleanText (code.toString(), script::maxCodeLength, true);
        }

        integer (b.getProperty ("x", 0), -20000, 20000, block.x);
        integer (b.getProperty ("y", 0), -20000, 20000, block.y);
        const auto off = b.getProperty ("off", false);
        block.off = off.isBool() && (bool) off;

        auto proto = makeBlock (block);
        if (auto* s = dynamic_cast<ScriptModule*> (proto.get()); s != nullptr && ! s->program().ok)
        {
            fail ("Le code de ce module contient une erreur.");
            r.error << " (" << fr ("ligne ") << s->program().errorLine << (isFrench() ? " : " : ": ") << s->program().error << ")";
            return r;
        }
        if ((cost += costOf (*proto)) > maxCost)
            return fail ("Ce module demanderait trop de puissance à l'ordinateur.");
        if ((memory += memoryOf (*proto)) > script::maxDelaySeconds)
            return fail ("Ce module demanderait trop de mémoire à l'ordinateur.");
        if (auto* params = b.getProperty ("params", {}).getDynamicObject())
            for (auto& nv : params->getProperties())
            {
                auto* prm = findParam (*proto, nv.name.toString());
                double d = 0.0;
                if (prm == nullptr)
                    continue;                                   // reglage d'une autre version : ignore
                if (! number (nv.value, -1.0e6, 1.0e6, d))
                    return fail ("Ce module contient un réglage impossible.");
                block.params[prm->paramID] = prm->convertFrom0to1 (prm->convertTo0to1 ((float) d));      // ramene dans les limites
            }
        protos.push_back (std::move (proto));
        m.blocks.push_back (std::move (block));
    }

    //--- son : cables
    const int n = (int) m.blocks.size();
    auto* cables = sound.getProperty ("cables", {}).getArray();
    if (cables == nullptr || cables->size() > maxCables)
        return fail ("Les câbles de ce module sont incorrects.");
    std::set<PbCable> unique;
    for (auto& c : *cables)
    {
        auto* a = c.getArray();
        PbCable k;
        if (a == nullptr || a->size() != 4 || ! integer ((*a)[0], ioEnd, n - 1, k.src) || ! integer ((*a)[1], 0, 1, k.srcCh)
            || ! integer ((*a)[2], ioEnd, n - 1, k.dst) || ! integer ((*a)[3], 0, 1, k.dstCh))
            return fail ("Les câbles de ce module sont incorrects.");
        if (unique.insert (k).second)
            m.cables.push_back (k);
    }
    bool loop = false;
    if (! cablesAreSound (n, m.cables, loop))
        return fail (loop ? "Les câbles de ce module forment une boucle." : "Aucun son ne peut sortir de ce module.");

    //--- boutons
    if (auto* controls = v.getProperty ("controls", {}).getArray())
    {
        if (controls->size() > maxControls)
            return fail ("Ce module contient trop de boutons.");
        std::set<juce::String> ids;
        std::set<std::pair<int, juce::String>> used;
        for (auto& c : *controls)
        {
            PbControl k;
            k.id = c.getProperty ("id", {}).toString();
            k.name = cleanText (c.getProperty ("name", {}).toString(), 24);
            double val = 0.0;
            auto* targets = c.getProperty ("targets", {}).getArray();
            if (! isPlainId (k.id) || ! ids.insert (k.id).second || k.name.isEmpty() || ! number (c.getProperty ("value", {}), 0.0, 1.0, val)
                || targets == nullptr || targets->isEmpty() || targets->size() > maxTargets)
                return fail ("Un bouton de ce module est incorrect.");
            k.value = (float) val;
            const auto pc = c.getProperty ("percent", false);
            k.percent = targets->size() > 1 || (pc.isBool() && (bool) pc);

            for (auto& t : *targets)
            {
                PbTarget g;
                double from = 0.0, to = 0.0;
                if (! integer (t.getProperty ("block", {}), 0, n - 1, g.block) || ! number (t.getProperty ("from", {}), -1.0e6, 1.0e6, from)
                    || ! number (t.getProperty ("to", {}), -1.0e6, 1.0e6, to))
                    return fail ("Un bouton de ce module est incorrect.");
                g.param = t.getProperty ("param", {}).toString();
                auto* prm = findParam (*protos[(size_t) g.block], g.param);
                if (prm == nullptr || ! used.insert ({ g.block, g.param }).second)
                    return fail ("Un bouton de ce module est incorrect.");
                g.from = prm->convertFrom0to1 (prm->convertTo0to1 ((float) from));
                g.to = prm->convertFrom0to1 (prm->convertTo0to1 ((float) to));

                if (! k.percent)
                {
                    if (isChoiceParam (*prm))                    // une liste de choix est toujours proposee en entier
                    {
                        g.from = prm->convertFrom0to1 (0.0f);
                        g.to = prm->convertFrom0to1 (1.0f);
                    }
                    if (g.from > g.to)
                    {
                        std::swap (g.from, g.to);
                        k.value = 1.0f - k.value;
                    }
                    if (prm->convertTo0to1 (g.to) - prm->convertTo0to1 (g.from) < 1.0e-4f)
                        return fail ("Un bouton de ce module est incorrect.");
                }
                k.targets.push_back (g);
            }
            m.controls.push_back (std::move (k));
        }
    }

    //--- apparence (une valeur bizarre est remplacee par celle de depart, sans refuser le module)
    {
        const auto look = v.getProperty ("look", {});
        const auto hex = look.getProperty ("colour", {}).toString();
        if (hex.length() == 7 && hex[0] == '#' && hex.substring (1).containsOnly ("0123456789abcdefABCDEF"))
            m.colour = juce::Colour ((juce::uint32) hex.substring (1).getHexValue32()).withAlpha (1.0f);
        while (m.colour.getPerceivedBrightness() > 0.80f)           // le titre, en clair, doit rester lisible
            m.colour = m.colour.darker (0.1f);
        const auto icon = look.getProperty ("icon", {}).toString();
        if (findModuleIndex (icon) >= 0 || findLibraryIcon (icon) != nullptr)
            m.icon = icon;
        auto choice = [&look] (const char* key, const juce::StringArray& names) { return juce::jmax (0, names.indexOf (look.getProperty (key, {}).toString())); };
        m.style = choice ("style", pbStyles());
        m.face = choice ("face", pbFaces());
        m.screen = choice ("screen", pbScreens());
        integer (look.getProperty ("size", {}), 0, 2, m.size);
        integer (look.getProperty ("columns", {}), 1, 6, m.columns);
    }

    //--- prereglages
    if (auto* presets = v.getProperty ("presets", {}).getArray())
    {
        if (presets->size() > maxPresets)
            return fail ("Ce module contient trop de préréglages.");
        for (auto& p : *presets)
        {
            PbPreset q;
            q.name = cleanText (p.getProperty ("name", {}).toString(), 40);
            if (auto* values = p.getProperty ("values", {}).getDynamicObject())
                for (auto& c : m.controls)
                {
                    double d = 0.0;
                    if (number (values->getProperty (c.id), 0.0, 1.0, d))
                        q.values[c.id] = (float) d;
                }
            if (q.name.isNotEmpty() && ! q.values.empty())
                m.presets.push_back (std::move (q));
        }
    }

    r.ok = true;
    return r;
}

// Lit un fichier : la taille est controlee avant de charger quoi que ce soit en memoire.
inline PbReadResult readModuleFile (const juce::File& f, juce::String* textOut = nullptr)
{
    PbReadResult r;
    juce::MemoryBlock data;
    if (! f.existsAsFile() || f.getSize() <= 0)
        r.error = fr ("Ce fichier est abîmé ou n'est pas un module.");
    else if (f.getSize() > pbm::maxFileBytes)
        r.error = fr ("Ce fichier est trop gros pour être un module.");
    else
    {
        juce::FileInputStream in (f);
        if (in.openedOk())
            in.readIntoMemoryBlock (data, pbm::maxFileBytes);
        const auto* bytes = static_cast<const char*> (data.getData());
        size_t size = data.getSize();
        if (size >= 3 && (unsigned char) bytes[0] == 0xef && (unsigned char) bytes[1] == 0xbb && (unsigned char) bytes[2] == 0xbf)
        {
            bytes += 3;                                         // marque ajoutee par certains editeurs de texte
            size -= 3;
        }
        if (! pbm::looksSafe (bytes, size))
            r.error = fr ("Ce fichier est abîmé ou n'est pas un module.");
        else
        {
            const auto text = juce::String::fromUTF8 (bytes, (int) size);
            r = readModuleText (text);
            if (textOut != nullptr)
                *textOut = text;
        }
    }
    return r;
}

//==============================================================================
inline juce::String writeModuleText (const PbModule& m)
{
    auto round = [] (float v) { return std::round ((double) v * 1.0e5) / 1.0e5; };
    auto* root = new juce::DynamicObject();
    const juce::var result (root);
    root->setProperty ("format", "patchbay-module");
    root->setProperty ("version", 1);
    root->setProperty ("name", m.name);
    root->setProperty ("author", m.author);
    root->setProperty ("description", m.description);
    root->setProperty ("licence", m.licence);
    root->setProperty ("moduleVersion", m.moduleVersion);

    juce::Array<juce::var> blocks, cables, controls, presets;
    for (auto& b : m.blocks)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("kind", b.kind);
        if (b.kind == "code")
            o->setProperty ("code", b.code);
        o->setProperty ("x", b.x);
        o->setProperty ("y", b.y);
        if (b.off)
            o->setProperty ("off", true);
        auto* params = new juce::DynamicObject();
        for (auto& [id, value] : b.params)
            params->setProperty (id, round (value));
        o->setProperty ("params", juce::var (params));
        blocks.add (juce::var (o));
    }
    for (auto& c : m.cables)
        cables.add (juce::Array<juce::var> { c.src, c.srcCh, c.dst, c.dstCh });

    auto* sound = new juce::DynamicObject();
    sound->setProperty ("blocks", blocks);
    sound->setProperty ("cables", cables);
    root->setProperty ("sound", juce::var (sound));

    for (auto& c : m.controls)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", c.id);
        o->setProperty ("name", c.name);
        if (c.percent)
            o->setProperty ("percent", true);
        o->setProperty ("value", round (c.value));
        juce::Array<juce::var> targets;
        for (auto& t : c.targets)
        {
            auto* to = new juce::DynamicObject();
            to->setProperty ("block", t.block);
            to->setProperty ("param", t.param);
            to->setProperty ("from", round (t.from));
            to->setProperty ("to", round (t.to));
            targets.add (juce::var (to));
        }
        o->setProperty ("targets", targets);
        controls.add (juce::var (o));
    }
    root->setProperty ("controls", controls);

    auto* look = new juce::DynamicObject();
    look->setProperty ("colour", "#" + m.colour.toDisplayString (false).toLowerCase());
    look->setProperty ("icon", m.icon);
    look->setProperty ("style", pbStyles()[m.style]);
    look->setProperty ("face", pbFaces()[m.face]);
    look->setProperty ("size", m.size);
    look->setProperty ("columns", m.columns);
    look->setProperty ("screen", pbScreens()[m.screen]);
    root->setProperty ("look", juce::var (look));

    for (auto& p : m.presets)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", p.name);
        auto* values = new juce::DynamicObject();
        for (auto& [id, value] : p.values)
            values->setProperty (id, round (value));
        o->setProperty ("values", juce::var (values));
        presets.add (juce::var (o));
    }
    root->setProperty ("presets", presets);
    return juce::JSON::toString (result, false).replace ("\r\n", "\n");      // meme texte dans un fichier et dans un circuit XML
}

//==============================================================================
// Bibliotheque : les .pbmodule de l'utilisateur, dans %APPDATA%\PatchbayAudio\modules. Ceux qui viennent de quelqu'un d'autre
// (fichier importe, ou boutique : voir Shop.h) sont ranges a part, dans le sous-dossier "shared".
inline constexpr int communityIndexBase = 1000000;      // index >= : un module de cette liste (voir aussi pluginIndexBase)

struct PbLibraryEntry
{
    PbModule module;
    juce::String text;
    juce::File file;
    bool shared = false;                                // vient de quelqu'un d'autre
};

class PbLibrary
{
public:
    static PbLibrary& get() { static PbLibrary l; return l; }

    std::function<void()> onChanged;
    juce::File folder { juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PatchbayAudio").getChildFile ("modules") };

    const std::vector<PbLibraryEntry>& entries() const { return list; }
    int getNumUnreadable() const { return unreadable; }
    juce::File sharedFolder() const { return folder.getChildFile ("shared"); }

    void reload()
    {
        list.clear();
        unreadable = 0;
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.pbmodule");
        files.sort();
        const int own = files.size();
        auto others = sharedFolder().findChildFiles (juce::File::findFiles, false, "*.pbmodule");
        others.sort();
        files.addArray (others);
        for (int i = 0; i < juce::jmin (500, files.size()); ++i)
        {
            PbLibraryEntry e;
            auto r = readModuleFile (files[i], &e.text);
            if (! r.ok)
            {
                ++unreadable;
                continue;
            }
            e.module = std::move (r.module);
            e.file = files[i];
            e.shared = i >= own;
            list.push_back (std::move (e));
        }
        std::stable_sort (list.begin(), list.end(), [] (const PbLibraryEntry& a, const PbLibraryEntry& b) { return a.module.name.compareNatural (b.module.name) < 0; });
        if (onChanged)
            onChanged();
    }

    // Verifie un texte puis l'ajoute a la bibliotheque. "replace" : fichier a remplacer (modification d'un module existant).
    bool install (const juce::String& text, juce::String& error, const juce::File& replace = {}, juce::File* written = nullptr, bool shared = false)
    {
        const auto where = shared ? sharedFolder() : folder;
        auto r = readModuleText (text);
        if (! r.ok)
        {
            error = r.error;
            return false;
        }

        const auto clean = writeModuleText (r.module);          // on n'enregistre que ce qui a ete compris, jamais le texte recu tel quel
        auto target = replace;
        if (target == juce::File())
        {
            const auto base = fileNameFor (r.module.name);
            for (int i = 1; i < 1000; ++i)
            {
                target = where.getChildFile (base + (i > 1 ? "_" + juce::String (i) : juce::String()) + ".pbmodule");
                if (! target.existsAsFile() || target.loadFileAsString() == clean)
                    break;
            }
        }
        if (! target.getParentDirectory().createDirectory() || ! target.replaceWithText (clean, false, false, "\n"))
        {
            error = fr ("Le fichier n'a pas pu être écrit.");
            return false;
        }
        if (written != nullptr)
            *written = target;
        reload();
        return true;
    }

    static juce::String fileNameFor (const juce::String& name)
    {
        auto s = safeFileName (name).retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
        static const juce::StringArray reserved { "CON", "PRN", "AUX", "NUL" };
        if (s.isEmpty() || reserved.contains (s, true) || ((s.startsWithIgnoreCase ("COM") || s.startsWithIgnoreCase ("LPT")) && s.length() == 4))
            s = "module_" + s;
        return s;
    }

private:
    std::vector<PbLibraryEntry> list;
    int unreadable = 0;
};

} // namespace pb

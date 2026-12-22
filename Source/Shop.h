#pragma once

#include <juce_cryptography/juce_cryptography.h>
#include "ModuleFile.h"

// Boutique de modules : la liste (index.json) et les .pbmodule sont servis par GitHub Pages (depot "patchbay-modules").
//
// Rien n'est demande a Internet tant que la page Boutique n'est pas ouverte. Tout ce qui arrive est considere comme ecrit par un inconnu :
// taille coupee pendant le telechargement, une seule adresse possible, empreinte SHA-256 comparee a la liste, puis la meme verification
// que pour un fichier importe (readModuleText). Seul ce qui a ete compris est enregistre.

namespace pb
{
namespace shop
{
inline const char* const siteUrl = "https://inwar1902.github.io/patchbay-modules/";
inline const char* const requestUrl = "https://github.com/InWar1902/patchbay-modules/issues/new";
inline constexpr int maxIndexBytes = 4 * 1024 * 1024, maxModules = 5000, maxPublishBytes = 60000;
}

struct ShopItem
{
    juce::String id, name, author, account, description, licence, version, icon = "pbmodule", sha, date;
    juce::Colour colour { 0xff2ec4b6 };
    int size = 0;

    // Nom du fichier sur le site : construit ici, jamais lu dans la liste.
    juce::String path() const { return "modules/" + id + "." + sha.substring (0, 12) + ".pbmodule"; }
};

struct ShopIndex
{
    bool ok = false;
    std::vector<ShopItem> items;
    std::map<juce::String, juce::String> removed;       // identifiant -> nom
};

//==============================================================================
// D'ou viennent les fichiers : le site, ou un dossier (controles).
class ShopSource
{
public:
    enum Result { done, notFound, offline, tooBig };
    virtual ~ShopSource() = default;
    virtual Result fetch (const juce::String& path, int maxBytes, juce::MemoryBlock& out) = 0;
    virtual void cancel() {}
};

class WebShopSource : public ShopSource
{
public:
    explicit WebShopSource (juce::String address = shop::siteUrl) : base (std::move (address)) {}

    Result fetch (const juce::String& path, int maxBytes, juce::MemoryBlock& out) override
    {
        juce::WebInputStream in (juce::URL (base + path), false);
        in.withConnectionTimeout (10000).withNumRedirectsToFollow (0);
        {
            const juce::ScopedLock sl (lock);
            if (stopped)
                return offline;
            current = &in;
        }
        const auto result = read (in, maxBytes, out);
        const juce::ScopedLock sl (lock);
        current = nullptr;
        return stopped ? offline : result;
    }

    void cancel() override
    {
        const juce::ScopedLock sl (lock);
        stopped = true;
        if (current != nullptr)
            current->cancel();
    }

private:
    static Result read (juce::WebInputStream& in, int maxBytes, juce::MemoryBlock& out)
    {
        if (! in.connect (nullptr) || in.isError())
            return offline;
        const int code = in.getStatusCode();
        if (code == 404)
            return notFound;
        if (code != 200)
            return offline;
        const auto expected = in.getTotalLength();          // -1 : inconnue
        if (expected > maxBytes)
            return tooBig;
        const auto until = juce::Time::getMillisecondCounter() + 60000u;
        std::vector<char> chunk (16384);
        for (;;)
        {
            const int n = in.read (chunk.data(), (int) chunk.size());
            if (n < 0 || juce::Time::getMillisecondCounter() > until)
                return offline;
            if (n == 0)
                break;
            if ((int) out.getSize() + n > maxBytes)
                return tooBig;
            out.append (chunk.data(), (size_t) n);
        }
        return expected >= 0 && (juce::int64) out.getSize() < expected ? offline : done;       // coupe en route : on ne garde rien
    }

    const juce::String base;
    juce::CriticalSection lock;
    juce::WebInputStream* current = nullptr;
    bool stopped = false;
};

// Boutique dans un dossier : jamais d'acces a Internet.
class FolderShopSource : public ShopSource
{
public:
    explicit FolderShopSource (juce::File f) : folder (std::move (f)) {}

    Result fetch (const juce::String& path, int maxBytes, juce::MemoryBlock& out) override
    {
        const auto f = folder.getChildFile (path);
        if (! folder.isDirectory())      return offline;
        if (! f.existsAsFile())          return notFound;
        if (f.getSize() > maxBytes)      return tooBig;
        return f.loadFileAsData (out) ? done : offline;
    }

private:
    juce::File folder;
};

//==============================================================================
namespace shop
{
inline bool isId (const juce::String& s) { return s.isNotEmpty() && s.length() <= 60 && s.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-"); }

// "1.2.3" -> trois nombres. Faux si ce n'est pas une version simple.
inline bool parseVersion (const juce::String& text, std::array<int, 3>& v)
{
    const auto parts = juce::StringArray::fromTokens (text, ".", {});
    v = { 0, 0, 0 };
    if (parts.isEmpty() || parts.size() > 3)
        return false;
    for (int i = 0; i < parts.size(); ++i)
    {
        if (parts[i].isEmpty() || parts[i].length() > 4 || ! parts[i].containsOnly ("0123456789"))
            return false;
        v[(size_t) i] = parts[i].getIntValue();
    }
    return true;
}

inline bool hasLink (const juce::String& s) { return s.contains ("://") || s.containsIgnoreCase ("www."); }

inline ShopIndex parseIndex (const juce::MemoryBlock& data)
{
    ShopIndex r;
    const auto* bytes = static_cast<const char*> (data.getData());
    if (! pbm::looksSafe (bytes, data.getSize(), (size_t) maxIndexBytes, 6, maxModules * 20, maxModules * 20))
        return r;
    juce::var v;
    int version = 0;
    if (juce::JSON::parse (juce::String::fromUTF8 (bytes, (int) data.getSize()), v).failed() || v.getProperty ("format", {}).toString() != "patchbay-shop"
        || ! pbm::integer (v.getProperty ("version", {}), 1, 1, version))
        return r;
    auto* modules = v.getProperty ("modules", {}).getArray();
    if (modules == nullptr || modules->size() > maxModules)
        return r;

    std::set<juce::String> ids;
    for (auto& m : *modules)
    {
        auto text = [&m] (const char* key, int maxLen, bool multi = false)
        {
            const auto t = m.getProperty (key, {});
            return t.isString() ? pbm::cleanText (t.toString(), maxLen, multi) : juce::String();
        };
        ShopItem i;
        i.id = text ("id", 60);
        i.name = text ("name", 40);
        i.author = text ("author", 40);
        i.account = text ("account", 40);
        i.description = text ("description", 600, true);
        i.licence = text ("licence", 40);
        i.version = text ("version", 12);
        i.sha = text ("sha256", 64);
        i.date = text ("date", 10);
        std::array<int, 3> numbers;
        // une ligne incorrecte est ignoree : elle ne doit pas cacher toute la boutique
        if (! isId (i.id) || i.name.isEmpty() || i.sha.length() != 64 || ! i.sha.containsOnly ("0123456789abcdef") || ! parseVersion (i.version, numbers)
            || ! pbm::integer (m.getProperty ("size", {}), 1, pbm::maxFileBytes, i.size) || ! ids.insert (i.id).second)
            continue;
        const auto icon = text ("icon", 40);
        if (findModuleIndex (icon) >= 0 || findLibraryIcon (icon) != nullptr)
            i.icon = icon;
        const auto hex = text ("colour", 7);
        if (hex.length() == 7 && hex[0] == '#' && hex.substring (1).containsOnly ("0123456789abcdefABCDEF"))
            i.colour = juce::Colour ((juce::uint32) hex.substring (1).getHexValue32()).withAlpha (1.0f);
        r.items.push_back (std::move (i));
    }
    if (auto* removed = v.getProperty ("removed", {}).getArray())
        for (auto& m : *removed)
            if (const auto id = m.getProperty ("id", {}).toString(); isId (id))
                r.removed[id] = pbm::cleanText (m.getProperty ("name", {}).toString(), 40);
    r.ok = true;
    return r;
}

//==============================================================================
// Modules installes depuis la boutique : modules\shop.json. Un module dont le fichier a disparu n'est plus "installe".
struct Installed { juce::String file, version, sha; };

inline juce::File registerFile() { return PbLibrary::get().folder.getChildFile ("shop.json"); }
inline juce::File savedIndexFile() { return PbLibrary::get().folder.getChildFile ("shop-index.json"); }

inline std::map<juce::String, Installed> loadInstalled()
{
    std::map<juce::String, Installed> r;
    const auto f = registerFile();
    if (! f.existsAsFile() || f.getSize() > maxIndexBytes)
        return r;
    const auto v = juce::JSON::parse (f.loadFileAsString());
    if (auto* o = v.getDynamicObject())
        for (auto& p : o->getProperties())
        {
            Installed i { p.value.getProperty ("file", {}).toString(), p.value.getProperty ("version", {}).toString(), p.value.getProperty ("sha256", {}).toString() };
            const bool plain = i.file.endsWith (".pbmodule") && ! i.file.containsAnyOf ("/\\:");
            if (isId (p.name.toString()) && plain && PbLibrary::get().sharedFolder().getChildFile (i.file).existsAsFile())
                r[p.name.toString()] = i;
        }
    return r;
}

inline bool saveInstalled (const std::map<juce::String, Installed>& all)
{
    auto* root = new juce::DynamicObject();
    const juce::var v (root);
    for (auto& [id, i] : all)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("file", i.file);
        o->setProperty ("version", i.version);
        o->setProperty ("sha256", i.sha);
        root->setProperty (id, juce::var (o));
    }
    return registerFile().replaceWithText (juce::JSON::toString (v));
}

enum class State { available, update, installed };

inline State stateOf (const ShopItem& item, const std::map<juce::String, Installed>& all)
{
    const auto i = all.find (item.id);
    return i == all.end() ? State::available : (i->second.sha == item.sha ? State::installed : State::update);
}

// Verifie les octets recus, puis range le module dans "Boutique et partages". Renvoie une explication en cas de refus.
inline juce::String install (const ShopItem& item, const juce::MemoryBlock& data)
{
    const auto refused = fr ("Ce fichier ne correspond pas à la liste : rien n'a été installé. Réessaie dans quelques minutes.");
    if ((int) data.getSize() != item.size || juce::SHA256 (data).toHexString() != item.sha)
        return refused;
    const auto* bytes = static_cast<const char*> (data.getData());
    if (! pbm::looksSafe (bytes, data.getSize()))
        return fr ("Ce fichier est abîmé ou n'est pas un module.");
    const auto r = readModuleText (juce::String::fromUTF8 (bytes, (int) data.getSize()));
    if (! r.ok)
        return r.error;
    if (r.module.name != item.name || r.module.author != item.author)
        return refused;

    auto all = loadInstalled();
    const auto old = all.find (item.id);
    const auto target = old != all.end() ? PbLibrary::get().sharedFolder().getChildFile (old->second.file) : juce::File();
    juce::String error;
    juce::File written;
    if (! PbLibrary::get().install (writeModuleText (r.module), error, target, &written, true))
        return error;
    all[item.id] = { written.getFileName(), item.version, item.sha };
    return saveInstalled (all) ? juce::String() : fr ("Le fichier n'a pas pu être écrit.");
}

//==============================================================================
// Publication. Texte a coller dans la demande GitHub ; compact si le module est gros.
inline juce::String publishText (const PbModule& m)
{
    const auto text = writeModuleText (m);
    if ((int) text.getNumBytesAsUTF8() <= maxPublishBytes)
        return text;
    return juce::JSON::toString (juce::JSON::parse (text), true);
}

// Ce qui manque a un module pour etre publie, ou un texte vide. Memes regles que le robot de la boutique.
inline juce::String publishProblem (const PbModule& m)
{
    std::array<int, 3> numbers;
    if (m.name.isEmpty() || m.author.isEmpty() || m.description.isEmpty())
        return fr ("Il manque le nom, ton pseudo ou la description.");
    if (m.licence == "All rights reserved" || ! pbLicences().contains (m.licence))
        return fr ("Choisis une licence libre : avec « Tous droits réservés », les autres n'auraient pas le droit d'utiliser ton module.");
    if (! parseVersion (m.moduleVersion, numbers))
        return fr ("La version doit être faite de nombres et de points, par exemple 1.0 ou 1.2.3.");
    if (hasLink (m.name) || hasLink (m.author) || hasLink (m.description))
        return fr ("Les liens sont interdits dans le nom, le pseudo et la description.");
    const auto text = publishText (m);
    if (const auto r = readModuleText (text); ! r.ok)
        return r.error;
    if ((int) text.getNumBytesAsUTF8() > maxPublishBytes)
        return fr ("Ce module est trop gros pour la boutique.");
    return {};
}

// Ou corriger : les erreurs de code ne se corrigent pas sur la meme page que le reste.
inline juce::String publishHelp (const juce::String& problem)
{
    return problem.startsWith (fr ("Le code de ce module contient une erreur."))
               ? fr ("Rien n'a été copié ni envoyé. Pour corriger : clic droit sur le module > « Modifier ce module… », page « Le code ».")
               : fr ("Rien n'a été copié ni envoyé. Pour le changer : clic droit sur le module > « Modifier ce module… », page « La fiche ».");
}

inline juce::URL publishPage (const PbModule& m)
{
    return juce::URL (requestUrl).withParameter ("template", "publish.yml").withParameter ("title", "[Module] " + m.name);
}

inline juce::URL reportPage (const ShopItem& i)
{
    return juce::URL (requestUrl).withParameter ("template", "report.yml").withParameter ("title", "[Report] " + i.name).withParameter ("module", i.id);
}
} // namespace shop
} // namespace pb

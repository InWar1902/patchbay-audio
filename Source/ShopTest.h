#pragma once

#include "ShopWindow.h"
#include "CreatorModel.h"

// Controles de la boutique : toujours avec une fausse boutique dans un dossier, jamais avec Internet.

namespace pb
{
// Un petit module par bloc autorise ; sert aussi a verifier que le robot de la boutique accepte tout ce que Patchbay sait faire.
inline PbModule sampleModule (const juce::String& kind)
{
    PbModule m;
    m.name = "Essai " + kind.replaceCharacter (':', ' ');
    m.author = "Testeur";
    m.description = juce::String (juce::CharPointer_UTF8 ("Module d'essai \xc3\xa9\xc3\xa0.\nDeuxi\xc3\xa8me ligne \"entre guillemets\" {[:,]}"));
    PbBlock b;
    b.kind = kind;
    if (kind == "code")
        b.code = "// Essai {[\"\nparam vol = 0.5, 0, 1, \"\", \"Volume\"\nleft = left * vol\nright = right * vol";
    m.blocks = { b };
    m.cables = chainCables (1);
    CreatorModel model (m);
    model.suggestControls();
    return model.build();
}

inline juce::StringArray allowedKinds()
{
    juce::StringArray k;
    for (auto& i : catalogue())
        if (isAllowedBlock (i.id))
            k.add (i.id);
    for (auto& b : scriptBricks())
        k.add (b.id);
    k.add ("code");
    return k;
}

// --shoprules DOSSIER : rules.json (blocs, reglages et icones connus) pour le robot, et un module d'essai par bloc.
inline bool writeShopRules (const juce::File& dir)
{
    auto* blocks = new juce::DynamicObject();
    const auto samples = dir.getChildFile ("samples");
    bool ok = samples.createDirectory().wasOk();
    int n = 0;
    for (auto& kind : allowedKinds())
    {
        const auto m = sampleModule (kind);
        ok = samples.getChildFile (juce::String (n++) + ".pbmodule").replaceWithText (shop::publishText (m), false, false, "\n") && ok;
        if (kind == "code")
        {
            blocks->setProperty (kind, juce::var());          // reglages libres
            continue;
        }
        juce::Array<juce::var> params;
        auto block = makeBlock (kind);
        for (auto* p : block->getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                params.add (r->paramID);
        blocks->setProperty (kind, params);
    }
    juce::Array<juce::var> icons;
    for (auto& i : catalogue())    icons.add (juce::String (i.id));
    for (auto& i : libraryIcons()) icons.add (juce::String (i.id));
    icons.add ("pbmodule");
    auto* root = new juce::DynamicObject();
    const juce::var v (root);
    root->setProperty ("blocks", juce::var (blocks));
    root->setProperty ("icons", icons);
    return dir.getChildFile ("rules.json").replaceWithText (juce::JSON::toString (v) + "\n", false, false, "\n") && ok;
}

// Fabrique une boutique dans un dossier, comme le fait le robot.
inline void writeFakeShop (const juce::File& dir, const std::vector<PbModule>& modules, const juce::StringArray& removedIds = {}, const juce::String& dates = "2026-12-")
{
    juce::Array<juce::var> list, removed;
    dir.getChildFile ("modules").createDirectory();
    int day = 10;
    for (auto& m : modules)
    {
        const auto text = writeModuleText (m);
        const juce::MemoryBlock data (text.toRawUTF8(), text.getNumBytesAsUTF8());
        ShopItem i;
        i.id = PbLibrary::fileNameFor (m.name).toLowerCase().replaceCharacter ('_', '-');
        i.sha = juce::SHA256 (data).toHexString();
        dir.getChildFile (i.path()).replaceWithData (data.getData(), data.getSize());
        auto* o = new juce::DynamicObject();
        for (auto& [k, value] : std::initializer_list<std::pair<const char*, juce::String>> { { "id", i.id }, { "name", m.name }, { "author", m.author }, { "account", "compte-" + m.author.toLowerCase() },
                 { "description", m.description }, { "licence", m.licence }, { "version", m.moduleVersion }, { "icon", m.icon }, { "colour", "#" + m.colour.toDisplayString (false) }, { "sha256", i.sha }, { "date", dates + juce::String (day) } })
            o->setProperty (k, value);
        o->setProperty ("size", (int) data.getSize());
        list.add (juce::var (o));
        ++day;
    }
    for (auto& id : removedIds)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", id);
        o->setProperty ("name", id);
        removed.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    const juce::var v (root);
    root->setProperty ("format", "patchbay-shop");
    root->setProperty ("version", 1);
    root->setProperty ("modules", list);
    root->setProperty ("removed", removed);
    dir.getChildFile ("index.json").replaceWithText (juce::JSON::toString (v), false, false, "\n");
}

// Installe tout ce que contient un dossier "site" fabrique par le vrai robot : --shopcheck DOSSIER.
inline juce::String checkShopSite (const juce::File& site)
{
    FolderShopSource source (site);
    juce::MemoryBlock data;
    if (source.fetch ("index.json", shop::maxIndexBytes, data) != ShopSource::done)
        return "ECHEC pas de liste";
    const auto index = shop::parseIndex (data);
    juce::StringArray bad;
    for (auto& i : index.items)
    {
        juce::MemoryBlock m;
        const auto r = source.fetch (i.path(), pbm::maxFileBytes, m);
        const auto error = r == ShopSource::done ? shop::install (i, m) : juce::String ("introuvable");
        if (error.isNotEmpty() || shop::stateOf (i, shop::loadInstalled()) != shop::State::installed)
            bad.add (i.id + " : " + error);
    }
    return (index.ok && bad.isEmpty() ? "OK " : "ECHEC ") + juce::String (index.items.size()) + " modules, " + juce::String (index.removed.size()) + " retires " + bad.joinIntoString (" | ");
}

inline void runShopTests (const std::function<void (const juce::String&, bool, const juce::String&)>& check)
{
    auto& lib = PbLibrary::get();
    const auto realFolder = lib.folder;
    const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pb-selftest-shop");
    base.deleteRecursively();
    lib.folder = base.getChildFile ("library");
    lib.folder.createDirectory();
    lib.reload();
    const auto site = base.getChildFile ("site");

    auto radio = sampleModule ("comp"), tape = sampleModule ("fx:tape");
    radio.name = "Voix radio";
    radio.author = "Alex";
    tape.name = "Bande";
    writeFakeShop (site, { radio, tape });

    ShopHost host;
    host.source = std::make_shared<FolderShopSource> (site);
    host.wait = true;
    juce::StringArray installed;
    juce::String page;
    host.onInstalled = [&] (const juce::String& n) { installed.add (n); };
    host.openPage = [&] (const juce::URL& u) { page = u.toString (true); };

    // liste, recherche, tri, installation, mise a jour, retrait
    {
        ShopContent c (host);
        c.setSize (860, 660);
        const bool nothingYet = c.numShown() == 0;                        // rien n'est demande tant que la page n'est pas ouverte
        c.opened();
        const bool listed = c.numShown() == 2 && c.nameAt (0) == "Bande";                                  // plus recent d'abord
        c.setSearch ("radio");
        const bool found = c.numShown() == 1 && c.nameAt (0) == "Voix radio";
        c.install (c.itemAt (0));
        const auto first = shop::loadInstalled();
        const bool in = installed.size() == 1 && first.count ("voix-radio") == 1 && lib.entries().size() == 1 && lib.entries()[0].shared && ! c.isWarning();
        c.setSearch ({});
        c.setSort (2);
        const bool sorted = c.nameAt (0) == "Bande" && shop::stateOf (c.itemAt (1), shop::loadInstalled()) == shop::State::installed;

        radio.moduleVersion = "1.1";
        radio.description = "Nouvelle version";
        writeFakeShop (site, { radio }, { "bande" });
        c.install (c.itemAt (0));                                         // la liste affichee est vieille : le fichier existe encore sur ce faux site
        c.load();
        const bool update = c.numShown() == 1 && shop::stateOf (c.itemAt (0), shop::loadInstalled()) == shop::State::update && c.getRemovedText().contains ("bande");
        c.install (c.itemAt (0));
        int radios = 0;
        juce::String version;
        for (auto& e : lib.entries())
            if (e.module.name == "Voix radio") { ++radios; version = e.module.moduleVersion; }
        const bool updated = radios == 1 && version == "1.1" && lib.entries().size() == 2;                  // remplace, sans doublon ; "Bande" est garde
        check ("Boutique : liste, recherche, installation, mise a jour, module retire garde", nothingYet && listed && found && in && sorted && update && updated,
               juce::StringArray { nothingYet ? "" : "trop tot", listed ? "" : "liste", found ? "" : "recherche", in ? "" : "installe", sorted ? "" : "tri", update ? "" : "maj", updated ? "" : "remplace" }.joinIntoString (" ") + c.getMessage());

        // sans Internet, puis boutique fermee : message clair et derniere liste connue
        host.source = std::make_shared<FolderShopSource> (base.getChildFile ("nowhere"));
        ShopContent off (host);
        off.opened();
        const bool offline = off.isWarning() && off.numShown() == 1;
        off.install (off.itemAt (0));
        const bool refused = off.isWarning() && installed.size() == 3;
        base.getChildFile ("empty").createDirectory();
        shop::savedIndexFile().deleteFile();
        host.source = std::make_shared<FolderShopSource> (base.getChildFile ("empty"));
        ShopContent closed (host);
        closed.opened();
        check ("Boutique : sans Internet ou pas encore ouverte, message clair", offline && refused && closed.numShown() == 0 && closed.getMessage() == fr ("La boutique n'est pas encore ouverte."),
               off.getMessage() + " / " + closed.getMessage() + " / " + juce::String (installed.size()));
    }

    // fichiers pieges
    {
        juce::StringArray bad;
        auto item = [] (const PbModule& m, const juce::String& text)
        {
            ShopItem i;
            i.id = "piege"; i.name = m.name; i.author = m.author; i.version = "1.0";
            i.size = (int) text.getNumBytesAsUTF8();
            i.sha = juce::SHA256 (text.toRawUTF8(), (size_t) i.size).toHexString();
            return i;
        };
        auto bytes = [] (const juce::String& s) { return juce::MemoryBlock (s.toRawUTF8(), s.getNumBytesAsUTF8()); };
        const auto text = writeModuleText (tape);
        const auto count = lib.entries().size();
        auto refuse = [&] (const char* what, const ShopItem& i, const juce::MemoryBlock& d)
        {
            if (shop::install (i, d).isEmpty() || lib.entries().size() != count || shop::loadInstalled().count ("piege") > 0)
                bad.add (what);
        };
        auto i = item (tape, text);
        refuse ("contenu change", i, bytes (text.replace ("Testeur", "Pirate_")));
        refuse ("coupe", i, bytes (text.substring (0, text.length() / 2)));
        refuse ("vide", i, {});
        i.name = "Autre nom";
        refuse ("nom different de la liste", i, bytes (text));
        for (auto& evil : juce::StringArray { "MZ\x01\x02 programme", "PK\x03\x04 zip", "{}", juce::String::repeatedString ("[", 5000), text.replace ("fx:tape", "input"), text.replace ("fx:tape", "vst3") })
            refuse ("contenu interdit", item (tape, evil), bytes (evil));

        // listes abimees
        auto parse = [&] (const juce::String& s) { return shop::parseIndex (bytes (s)); };
        const auto good = site.getChildFile ("index.json").loadFileAsString();
        for (auto& s : juce::StringArray { "", "{}", "<html>404</html>", good.substring (0, good.length() - 5), good.replace ("patchbay-shop", "autre"), juce::String::repeatedString ("{\"a\":", 200) })
            if (parse (s).ok) bad.add ("liste acceptee : " + s.substring (0, 20));
        for (auto& s : juce::StringArray { good.replace ("voix-radio", "../../evil"), good.replace ("voix-radio", "C:evil"), good.replace ("\"1.1\"", "\"abc\""), good.replace ("\"size\": ", "\"size\": 9999") })
            if (const auto r = parse (s); s == good || ! r.ok || ! r.items.empty()) bad.add ("ligne acceptee");
        if (! parse (good).ok || parse (good).items.size() != 1) bad.add ("bonne liste refusee");

        // trop gros : la limite du telechargement
        juce::MemoryBlock out;
        site.getChildFile ("big").replaceWithText (juce::String::repeatedString ("x", 5000));
        FolderShopSource s (site);
        if (s.fetch ("big", 4999, out) != ShopSource::tooBig || out.getSize() > 0 || s.fetch ("big", 5000, out) != ShopSource::done) bad.add ("limite de taille");

        // registre abime ou trafique : jamais un fichier hors du dossier
        const auto keep = shop::registerFile().loadFileAsString();
        for (auto* r : { "", "[]", "{\"x\":{\"file\":\"..\\\\..\\\\a.pbmodule\"}}", "{\"x\":{\"file\":\"C:\\\\a.pbmodule\"}}", "{\"x\":5}" })
        {
            shop::registerFile().replaceWithText (r);
            if (! shop::loadInstalled().empty()) bad.add ("registre");
        }
        shop::registerFile().replaceWithText (keep);
        check ("Boutique : fichiers, listes et registre pieges tous refuses", bad.isEmpty(), bad.joinIntoString (", "));
    }

    // une parenthese, une accolade ou un crochet en moins dans du code : jamais publie, avec le numero de ligne
    {
        juce::StringArray bad;
        int tried = 0;
        for (auto& brick : scriptBricks())
        {
            auto m = sampleModule ("code");
            m.controls.clear();
            const auto code = juce::String::fromUTF8 (brick.code).trim();
            m.blocks[0].code = code;
            m.blocks[0].params.clear();
            if (shop::publishProblem (m).isNotEmpty()) bad.add (juce::String (brick.id) + " refuse a tort : " + shop::publishProblem (m));
            for (int i = 0; i < code.length(); ++i)
            {
                if (! juce::String ("(){}[]").containsChar (code[i]))
                    continue;
                m.blocks[0].code = code.substring (0, i) + code.substring (i + 1);
                const auto problem = shop::publishProblem (m);
                ++tried;
                if (! problem.startsWith (fr ("Le code de ce module contient une erreur.")) || ! problem.contains (fr ("ligne ")) || ! shop::publishHelp (problem).contains (fr ("Le code")))
                    bad.add (juce::String (brick.id) + " caractere " + juce::String (i) + " : " + problem);
            }
        }
        check ("Boutique : une parenthese ou une accolade en moins bloque la publication", bad.isEmpty() && tried > 200, juce::String (tried) + " essais " + bad.joinIntoString (" | ").substring (0, 600));
    }

    // publication : regles, adresses
    {
        juce::StringArray bad;
        const auto good = sampleModule ("comp");
        if (shop::publishProblem (good).isNotEmpty()) bad.add (shop::publishProblem (good));
        auto refuse = [&] (const char* what, std::function<void (PbModule&)> change)
        {
            auto m = good;
            change (m);
            if (shop::publishProblem (m).isEmpty()) bad.add (what);
        };
        refuse ("auteur", [] (PbModule& m) { m.author = {}; });
        refuse ("description", [] (PbModule& m) { m.description = {}; });
        refuse ("licence", [] (PbModule& m) { m.licence = "All rights reserved"; });
        refuse ("version", [] (PbModule& m) { m.moduleVersion = "un"; });
        refuse ("lien", [] (PbModule& m) { m.description = "va sur http://exemple.test"; });
        refuse ("trop gros", [&bad] (PbModule& m)
        {
            PbBlock b;
            b.kind = "code";
            b.code = "channel { x = x }\n" + juce::String::repeatedString ("// remplissage du fichier\n", 900);
            m.blocks = { b, b, b };
            m.controls.clear();
            m.cables = chainCables (3);
            if (shop::publishProblem (m) != fr ("Ce module est trop gros pour la boutique.")) bad.add ("taille : " + shop::publishProblem (m));
        });
        auto odd = good;
        odd.name = juce::String (juce::CharPointer_UTF8 ("\xc3\x89t\xc3\xa9 & <b>#1?"));
        const auto url = shop::publishPage (odd).toString (true);
        if (! url.startsWith (juce::String (shop::requestUrl) + "?template=publish.yml&title=") || url.containsAnyOf ("<># ") || url.fromFirstOccurrenceOf ("title=", false, false).contains ("&"))
            bad.add ("adresse " + url);
        ShopItem i;
        i.id = "voix-radio"; i.name = "Voix radio";
        const auto report = shop::reportPage (i).toString (true);
        if (! report.contains ("template=report.yml") || ! report.contains ("module=voix-radio")) bad.add ("signaler " + report);
        std::array<int, 3> v;
        if (! shop::parseVersion ("1.10", v) || v[1] != 10 || shop::parseVersion ("1..2", v) || shop::parseVersion ("1.2.3.4", v) || shop::parseVersion ("-1", v)) bad.add ("versions");
        check ("Boutique : regles de publication et adresses GitHub", bad.isEmpty(), bad.joinIntoString (", "));
    }

    base.deleteRecursively();
    lib.folder = realFolder;
    lib.reload();
}
} // namespace pb

#pragma once

#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

// Hote de plugins VST3 : liste des plugins connus, dossiers a scanner, scan en arriere-plan.
//
// Securite : un plugin mal fait peut planter ou bloquer pendant sa lecture. Chaque fichier est donc analyse par un
// PETIT PROCESSUS SEPARE (le meme programme lance avec "--scanplugin"). S'il plante ou depasse le delai, seul ce
// processus s'arrete : le logiciel continue, et ce plugin est mis de cote (liste des "echecs") au lieu d'etre recharge a chaque fois.
//
// Les noms de categories sont ecrits en francais et traduits par fr() (voir I18n.h).

namespace pb
{
constexpr int pluginIndexBase = 1000;       // les index >= 1000 designent un plugin (sinon : un module du catalogue)

// Categorie principale d'un plugin VST3 (champ "Fx|Dynamics|Compressor" -> "Dynamique").
inline juce::String pluginCategoryKey (const juce::PluginDescription& d)
{
    struct Map { const char* en; const char* key; };
    static const Map map[] = {
        { "EQ", "EQ" }, { "Dynamics", "Dynamique" }, { "Reverb", "Réverbération" }, { "Delay", "Delay" },
        { "Distortion", "Distorsion" }, { "Filter", "Filtres" }, { "Modulation", "Modulation" },
        { "Pitch Shift", "Hauteur (pitch)" }, { "Mastering", "Mastering" }, { "Restoration", "Restauration" },
        { "Spatial", "Spatialisation" }, { "Surround", "Surround" }, { "Tools", "Outils" },
        { "Analyzer", "Analyseurs" }, { "Generator", "Générateurs" }, { "Network", "Réseau" } };

    for (auto& part : juce::StringArray::fromTokens (d.category, "|", {}))
    {
        const auto p = part.trim();
        if (p.isEmpty() || p.equalsIgnoreCase ("Fx"))
            continue;
        for (auto& m : map)
            if (p.equalsIgnoreCase (m.en))
                return juce::String::fromUTF8 (m.key);
        return p;
    }
    return "Autres";
}

// Un effet : pas un instrument, et pas un generateur pur. (Pour beaucoup de VST3, les nombres de canaux lus pendant le scan valent 0 : on ne s'y fie que s'ils sont connus.)
inline bool isUsableEffect (const juce::PluginDescription& d) { return ! d.isInstrument && ! (d.numInputChannels == 0 && d.numOutputChannels > 0); }

//==============================================================================
// Mode "--scanplugin fichier sortie.xml" : lit un plugin et ecrit sa description. Lance en processus separe par PluginHost.
inline int scanPluginChild (const juce::String& file, const juce::File& out)
{
    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> found;
    fmt.findAllTypesForFile (found, file);

    juce::XmlElement root ("PLUGINS");
    for (auto* d : found)
        root.addChildElement (d->createXml().release());
    return root.writeTo (out) ? 0 : 2;
}

//==============================================================================
class PluginHost
{
public:
    static PluginHost& get()
    {
        static PluginHost host;
        return host;
    }

    ~PluginHost() { stopScan(); }

    // Appeles dans le thread de l'interface.
    std::function<void()> onListChanged;       // la liste des plugins a change
    std::function<void()> onScanChanged;       // progression / fin du scan (fenetre des reglages)

    juce::StringArray folders;                 // dossiers a scanner
    juce::StringArray failed;                  // plugins qui ont plante ou bloque
    juce::StringArray log;                     // dernieres lignes du scan
    juce::String progress;
    bool scanning = false;

    const std::vector<juce::PluginDescription>& plugins() const { return list; }

    struct ScanResult
    {
        std::vector<juce::PluginDescription> found;
        juce::StringArray failures, notes;
        int scanned = 0, skipped = 0;
    };

    //------------------------------------------------------------------------------
    // Fichiers .vst3 trouves dans un ensemble de dossiers (recursif).
    static juce::StringArray findPluginFiles (const juce::StringArray& dirs)
    {
        juce::StringArray files;
        juce::VST3PluginFormat fmt;
        for (auto& d : dirs)
        {
            juce::FileSearchPath path;
            path.add (juce::File (d));
            files.addArray (fmt.searchPathsForPlugins (path, true, false));
        }
        files.removeDuplicates (false);
        return files;
    }

    bool isUpToDate (const juce::String& file)
    {
        juce::VST3PluginFormat fmt;
        return known.isListingUpToDate (file, fmt);
    }

    // Analyse chaque fichier dans un processus separe. Peut etre appele depuis n'importe quel thread (le scan l'appelle en arriere-plan).
    ScanResult scanFiles (const juce::StringArray& files, bool force, const std::function<bool()>& shouldStop,
                          const std::function<void (const juce::String&)>& say)
    {
        ScanResult r;
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        const auto knownFailed = failed;

        for (int i = 0; i < files.size(); ++i)
        {
            if (shouldStop && shouldStop())
                break;

            const auto& file = files[i];
            const auto name = juce::File (file).getFileNameWithoutExtension();
            if (! force && (knownFailed.contains (file) || isUpToDate (file)))
            {
                ++r.skipped;
                continue;
            }

            say ("(" + juce::String (i + 1) + "/" + juce::String (files.size()) + ") " + name);
            auto outFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("patchbay-scan", ".xml", false);

            juce::ChildProcess child;
            const bool started = child.start (juce::StringArray { exe, "--scanplugin", file, outFile.getFullPathName() }, 0);

            // attend la fin de l'analyse (45 s au plus) ; si on quitte le logiciel entre-temps, le petit processus est arrete
            const auto t0 = juce::Time::getMillisecondCounter();
            bool stopped = false;
            while (started && child.isRunning())
            {
                if (juce::Time::getMillisecondCounter() - t0 > 45000 || (shouldStop && shouldStop()))
                {
                    stopped = true;
                    child.kill();
                    break;
                }
                juce::Thread::sleep (50);
            }

            if (! started || stopped || child.getExitCode() != 0)
            {
                if (! (shouldStop && shouldStop()))
                {
                    r.failures.add (file);
                    r.notes.add (name + " : " + (stopped ? fr ("délai dépassé") : fr ("plantage ou lecture impossible")));
                }
                outFile.deleteFile();
                continue;
            }

            const auto before = r.found.size();
            if (auto xml = juce::XmlDocument::parse (outFile))
                for (auto* e : xml->getChildIterator())
                {
                    juce::PluginDescription d;
                    if (d.loadFromXml (*e))
                        r.found.push_back (d);
                }
            outFile.deleteFile();

            if (r.found.size() == before)           // le fichier ne contient aucun plugin utilisable : mis de cote lui aussi
            {
                r.failures.add (file);
                r.notes.add (name + " : " + fr ("aucun plugin utilisable dans ce fichier"));
            }
            else
            {
                ++r.scanned;
            }
        }
        return r;
    }

    // Integre un resultat de scan (thread de l'interface).
    void applyScan (const ScanResult& r)
    {
        for (auto& d : r.found)
            known.addType (d);
        for (auto& f : r.failures)
            failed.addIfNotAlreadyThere (f);
        for (auto& n : r.notes)
            addLog (juce::String (juce::CharPointer_UTF8 ("\xe2\x9c\x97 ")) + n);

        rebuildList();
        save();
    }

    void startScan (bool force)
    {
        if (scanning || folders.isEmpty())
            return;

        scanning = true;
        progress = {};
        if (force)
            failed.clear();
        scanner = std::make_unique<ScanThread> (*this, force, folders);
        scanner->startThread();
        notifyScan();
    }

    void stopScan()
    {
        if (scanner != nullptr)
        {
            scanner->signalThreadShouldExit();
            scanner->stopThread (60000);
            scanner.reset();
        }
        scanning = false;
    }

    //------------------------------------------------------------------------------
    // Liste des plugins utilisables (effets), triee par categorie puis par nom.
    void rebuildList()
    {
        list.clear();
        for (auto& d : known.getTypes())
            if (isUsableEffect (d))
                list.push_back (d);

        std::sort (list.begin(), list.end(), [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
        {
            const auto ca = fr (pluginCategoryKey (a).toRawUTF8()), cb = fr (pluginCategoryKey (b).toRawUTF8());
            if (ca != cb)
                return ca.compareNatural (cb) < 0;
            return a.name.compareNatural (b.name) < 0;
        });
        if (onListChanged)
            onListChanged();
    }

    // Retrouve un plugin dans la liste, meme si son fichier a change de place.
    const juce::PluginDescription* findMatching (const juce::PluginDescription& wanted) const
    {
        for (auto& d : list)
            if (d.fileOrIdentifier == wanted.fileOrIdentifier && d.uniqueId == wanted.uniqueId)
                return &d;
        for (auto& d : list)
            if (d.name == wanted.name && d.manufacturerName == wanted.manufacturerName)
                return &d;
        return nullptr;
    }

    std::unique_ptr<juce::AudioPluginInstance> instantiate (const juce::PluginDescription& d, double sampleRate, int blockSize, juce::String& error)
    {
        return formats.createPluginInstance (d, sampleRate, blockSize, error);
    }

    //------------------------------------------------------------------------------
    juce::File stateFile() const
    {
        auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PatchbayAudio");
        d.createDirectory();
        return d.getChildFile ("plugins.xml");
    }

    void load()
    {
        if (testMode())
            return;

        if (auto xml = juce::XmlDocument::parse (stateFile()))
        {
            folders.clear();
            failed.clear();
            for (auto* e : xml->getChildWithTagNameIterator ("FOLDER"))
                folders.addIfNotAlreadyThere (e->getStringAttribute ("path"));
            for (auto* e : xml->getChildWithTagNameIterator ("FAILED"))
                failed.addIfNotAlreadyThere (e->getStringAttribute ("path"));
            if (auto* k = xml->getChildByName ("KNOWN"))
                known.recreateFromXml (*k);
        }
        rebuildList();
    }

    void save() const
    {
        if (testMode())
            return;

        juce::XmlElement root ("PLUGINSTATE");
        for (auto& f : folders)
            root.createNewChildElement ("FOLDER")->setAttribute ("path", f);
        for (auto& f : failed)
            root.createNewChildElement ("FAILED")->setAttribute ("path", f);
        if (auto k = known.createXml())
        {
            k->setTagName ("KNOWN");
            root.addChildElement (k.release());
        }
        root.writeTo (stateFile());
    }

    void addFolder (const juce::String& path)
    {
        if (path.isNotEmpty())
            folders.addIfNotAlreadyThere (path);
        save();
    }

    void removeFolder (int index)
    {
        if (index >= 0 && index < folders.size())
        {
            folders.remove (index);
            save();
        }
    }

    // Pour les tests : ajoute / vide la liste sans passer par un scan.
    void clearKnown() { known.clear(); list.clear(); failed.clear(); }
    void addKnownForTest (const juce::PluginDescription& d) { known.addType (d); rebuildList(); }

    void addLog (const juce::String& line)
    {
        log.add (line);
        while (log.size() > 200)
            log.remove (0);
    }

private:
    PluginHost() { formats.addFormat (new juce::VST3PluginFormat()); }

    void notifyScan()
    {
        if (onScanChanged)
            onScanChanged();
    }

    class ScanThread : public juce::Thread
    {
    public:
        ScanThread (PluginHost& h, bool f, juce::StringArray dirs) : Thread ("Plugin scan"), host (h), force (f), folders (std::move (dirs)) {}

        void run() override
        {
            const auto files = findPluginFiles (folders);
            auto result = host.scanFiles (files, force, [this] { return threadShouldExit(); },
                                          [this] (const juce::String& s)
                                          {
                                              juce::MessageManager::callAsync ([this, s, alive = alive] { if (*alive) { host.progress = s; host.notifyScan(); } });
                                          });

            juce::MessageManager::callAsync ([this, alive = alive, r = std::move (result), n = files.size()]
            {
                if (! *alive)
                    return;
                host.applyScan (r);
                host.scanning = false;
                host.progress = {};
                host.addLog (fr ("Scan terminé : ") + juce::String (r.scanned) + fr (" analysés, ") + juce::String (r.skipped) + fr (" déjà à jour, ")
                             + juce::String (r.failures.size()) + fr (" en échec (") + juce::String (n) + fr (" fichiers)"));
                host.notifyScan();
            });
        }

        ~ScanThread() override
        {
            *alive = false;
            stopThread (60000);
        }

    private:
        PluginHost& host;
        bool force;
        juce::StringArray folders;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    };

    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList known;
    std::vector<juce::PluginDescription> list;
    std::unique_ptr<ScanThread> scanner;
};

// Sous-menu "Plugins" (un sous-menu par categorie). Les identifiants sont idBase + position dans la liste des plugins.
inline void addPluginSubMenu (juce::PopupMenu& parent, int idBase)
{
    const auto& list = PluginHost::get().plugins();
    juce::PopupMenu all, sub;
    juce::String current;

    auto flush = [&]
    {
        if (current.isNotEmpty())
            all.addSubMenu (current, sub);
        sub = juce::PopupMenu();
    };

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto cat = fr (pluginCategoryKey (list[(size_t) i]).toRawUTF8());
        if (cat != current)
        {
            flush();
            current = cat;
        }
        sub.addItem (idBase + i, list[(size_t) i].name);
    }
    flush();

    if (list.empty())
        all.addItem (-1, fr ("Aucun plugin pour l'instant : menu Audio > Plugins VST3…"), false);
    parent.addSubMenu ("Plugins", all);
}

} // namespace pb

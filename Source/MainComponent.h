#pragma once

#include "Engine.h"
#include "Look.h"
#include "GraphCanvas.h"
#include "LibraryPanel.h"
#include "SettingsWindow.h"
#include "HelpWindow.h"
#include "History.h"
#include "Templates.h"
#include "PluginSettings.h"
#include "ModuleCreator.h"
#include "ShopWindow.h"

namespace pb
{
class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      public juce::DragAndDropContainer,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer
{
public:
    MainComponent() : engine (graph), canvas (graph), menuBar (this)
    {
        loadSettings();
        PluginHost::get().load();                // plugins deja connus : disponibles tout de suite, avant meme le scan
        setLookAndFeel (&lnf);
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

        graph.enableAllBuses();
        // Les appareils sont choisis dans les modules Entree / Sortie ; l'appareil qui cadence le circuit
        // est deduit du circuit (voir updateMasterDevices).
        const auto error = deviceManager.initialise (16, 16, nullptr, true);
        Hub::get().scanDevices (deviceManager);

        addAndMakeVisible (canvas);
        addAndMakeVisible (library);
        addAndMakeVisible (menuBar);

        for (auto* b : { &powerButton, &addButton, &bypassButton, &shopButton, &zoomOutButton, &zoomInButton, &fitButton })
            addAndMakeVisible (*b);
        for (auto* l : { &zoomLabel, &themeLabel, &sizeLabel, &status })
            addAndMakeVisible (*l);
        addAndMakeVisible (settingsButton);
        settingsButton.onClick = [this] { showSettings(); };
        addAndMakeVisible (themeBox);
        addAndMakeVisible (sizeBox);
        addAndMakeVisible (rateBox);
        addAndMakeVisible (bufferBox);
        rateBox.setTextWhenNothingSelected ("Hz");
        powerButton.getProperties().set ("primary", true);
        bypassButton.getProperties().set ("danger", true);      // rouge quand le bypass general est actif
        bypassButton.setClickingTogglesState (false);
        bypassButton.onClick = [this] { setGlobalBypass (! globalBypass().load()); };
        shopButton.onClick = [this] { showShop(); };
        zoomOutButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")));
        zoomInButton.setButtonText ("+");
        zoomLabel.setJustificationType (juce::Justification::centred);
        status.setFont (juce::Font (juce::FontOptions (12.0f)));
        refreshTexts();

        powerButton.onClick = [this] { setRunning (! running); };
        rateBox.onChange = [this]
        {
            const int i = rateBox.getSelectedId() - 1;
            if (i >= 0 && i < rateList.size())
            {
                wantedRate = rateList[i];
                updateMasterDevices();
                saveSettings();
            }
        };
        bufferBox.onChange = [this]
        {
            const int i = bufferBox.getSelectedId() - 1;
            if (i >= 0 && i < bufferList.size())
            {
                wantedBuffer = bufferList[i];
                updateMasterDevices();
                saveSettings();
            }
        };
        if (! testMode())
            menuAutoClose.start();
        addButton.onClick = [this] { canvas.showAddMenuAtCentre(); };
        zoomOutButton.onClick = [this] { canvas.zoomOut(); };
        zoomInButton.onClick = [this] { canvas.zoomIn(); };
        fitButton.onClick = [this] { canvas.fitView(); };
        themeBox.onChange = [this] { setTheme (themeBox.getSelectedId() - 1); };
        sizeBox.onChange = [this] { setBoxSize (sizeBox.getSelectedId() - 1); };
        library.onAdd = [this] (int index) { canvas.addModuleAtCentre (index); };
        library.onOpenPluginSettings = [this] { showPluginSettings(); };
        library.onFoldersChanged = [this] { saveSettings(); };
        library.onCreateModule = [this] { createBlankModule(); };
        library.onImportModule = [this] { importModule(); };
        library.onOpenShop = [this] { showShop(); };
        library.onModuleMenu = [this] (int i) { showLibraryModuleMenu (i); };
        canvas.onCreateModule = [this] (const std::vector<Graph::NodeID>& nodes) { createModule (nodes); };
        canvas.onModuleAction = [this] (Graph::NodeID id, GraphCanvas::ModuleAction a) { moduleAction (id, a); };
        canvas.onHelp = [this] (const juce::String& kind) { showGuide (kind); };
        canvas.onViewChanged = [this] { zoomLabel.setText (juce::String (juce::roundToInt (canvas.getZoom() * 100.0f)) + " %", juce::dontSendNotification); };

        canvas.setMiniMapVisible (showMinimap);
        library.setVisible (showLibrary);
        applyTheme();
        applyUiOptions();

        if (! loadLastCircuit())
            buildDefaultCircuit();

        PluginHost::get().onListChanged = [this] { library.refreshPlugins(); };
        PbLibrary::get().onChanged = [this] { library.refreshPlugins(); };
        if (! testMode())
            PbLibrary::get().reload();
        library.refreshPlugins();
        if (! testMode())
            PluginHost::get().startScan (false);     // au demarrage : relit en arriere-plan les plugins nouveaux ou modifies

        updateMasterDevices();
        history.reset();
        history.afterRestore = [this] (bool structural)
        {
            if (structural) canvas.rebuild(); else canvas.syncFromGraph();
        };
        setWantsKeyboardFocus (true);

        if (error.isNotEmpty())
            status.setText (error, juce::dontSendNotification);

        setSize (1280, 760);
        startTimerHz (4);
    }

    ~MainComponent() override
    {
        stopTimer();
        helpWindow.reset();
        settingsWindow.reset();
        pluginSettings.reset();
        creatorWindow.reset();
        shopWindow.reset();
        PbLibrary::get().onChanged = nullptr;
        PluginHost::get().onListChanged = nullptr;
        PluginHost::get().stopScan();
        deviceManager.removeAudioCallback (&engine);
        Hub::get().closeAll();
        saveLastCircuit();
        saveSettings();
        setLookAndFeel (nullptr);
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.window);

        // barre d'outils : verre sombre avec un reflet fin en haut et un filet en bas
        const auto bar = juce::Rectangle<float> (0.0f, (float) toolbarY, (float) getWidth(), (float) toolbarH);
        g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.07f), bar.getY(), t.panel.brighter (0.01f), bar.getBottom()));
        g.fillRect (bar);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (bar.withHeight (1.0f));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (bar.withTop (bar.getBottom() - 1.0f));

        // groupes de boutons
        for (auto r : { zoomGroup, audioGroup })
        {
            if (r.isEmpty())
                continue;
            g.setColour (t.canvas.withAlpha (0.55f));
            g.fillRoundedRectangle (r.toFloat(), 11.0f);
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 11.0f, 1.0f);
        }

        // barre d'etat
        const auto sb = juce::Rectangle<float> (0.0f, (float) getHeight() - 26.0f, (float) getWidth(), 26.0f);
        g.setColour (t.panel);
        g.fillRect (sb);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (sb.withHeight (1.0f));

        // voyant : respire doucement quand le son est en marche
        const float pulse = running ? (! uiOptions().fadesOn()) ? 1.0f : 0.65f + 0.35f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.004f) : 0.0f;
        const auto led = juce::Point<float> (18.0f, sb.getCentreY());
        if (running)
        {
            g.setColour (t.meterOk.withAlpha (0.18f * pulse));
            g.fillEllipse (led.x - 8.0f, led.y - 8.0f, 16.0f, 16.0f);
        }
        g.setColour (running ? t.meterOk.withAlpha (0.55f + 0.45f * pulse) : t.textDim.withAlpha (0.55f));
        g.fillEllipse (led.x - 3.5f, led.y - 3.5f, 7.0f, 7.0f);
    }

    // Circuit de demonstration (utilise par --snapshot) : plusieurs entrees/sorties, boites larges et repliees.
    void buildDemoCircuit()
    {
        graph.clear();
        auto place = [] (Graph::Node::Ptr n, int x, int y, int w = 0, bool collapsed = false)
        {
            n->properties.set ("x", x);
            n->properties.set ("y", y);
            if (w > 0) n->properties.set ("w", w);
            if (collapsed) n->properties.set ("c", 1);
        };
        auto link = [this] (Graph::Node::Ptr a, Graph::Node::Ptr b)
        {
            for (int ch = 0; ch < 2; ++ch)
                graph.addConnection ({ { a->nodeID, ch }, { b->nodeID, ch } });
        };
        auto makeIn = [] (int pair) { auto m = std::make_unique<InputModule>(); *m->pair = pair; return m; };
        auto makeOut = [] (int pair) { auto m = std::make_unique<OutputModule>(); *m->pair = pair; return m; };

        auto in1 = graph.addNode (makeIn (0));   place (in1, 0, 0);
        auto e8 = std::make_unique<Eq8Module>();
        *e8->bands[0].on = true;
        *e8->bands[1].gain = 3.5f;
        *e8->bands[2].freq = 650.0f;  *e8->bands[2].gain = -3.0f;  *e8->bands[2].q = 1.6f;
        *e8->bands[3].freq = 2800.0f; *e8->bands[3].gain = 4.5f;   *e8->bands[3].q = 1.2f;
        *e8->bands[4].freq = 5200.0f; *e8->bands[4].gain = -4.0f;  *e8->bands[4].q = 2.5f;
        *e8->bands[6].gain = 3.0f;
        *e8->bands[7].on = true;
        auto eq = graph.addNode (std::move (e8)); place (eq, 320, 0);
        auto out1 = graph.addNode (makeOut (0)); place (out1, 960, 0);

        auto in2 = graph.addNode (makeIn (1));   place (in2, 0, 448);
        auto gn = graph.addNode (std::make_unique<GainModule>()); place (gn, 320, 448);
        auto out2 = graph.addNode (makeOut (1)); place (out2, 960, 448);

        auto in3 = graph.addNode (makeIn (2));   place (in3, 0, 648);
        auto gn2 = graph.addNode (std::make_unique<GainModule>()); place (gn2, 320, 648, 0, true);
        auto out3 = graph.addNode (makeOut (2)); place (out3, 960, 648, 0, true);

        link (in1, eq); link (eq, out1);
        link (in2, gn); link (gn, out2);
        link (in3, gn2); link (gn2, out3);

        canvas.rebuild();
        canvas.requestFit();
    }

    // Pour --snapshot (option "dyn") : gate, compresseur et limiteur cote a cote.
    void buildDynamicsDemo()
    {
        graph.clear();
        auto place = [] (Graph::Node::Ptr n, int x, int y)
        {
            n->properties.set ("x", x);
            n->properties.set ("y", y);
        };
        auto link = [this] (Graph::Node::Ptr a, Graph::Node::Ptr b)
        {
            for (int ch = 0; ch < 2; ++ch)
                graph.addConnection ({ { a->nodeID, ch }, { b->nodeID, ch } });
        };

        auto in = graph.addNode (std::make_unique<InputModule>());       place (in, 0, 0);
        auto gate = graph.addNode (std::make_unique<GateModule>());       place (gate, 280, 0);
        auto comp = graph.addNode (std::make_unique<CompressorModule>()); place (comp, 640, 0);
        auto lim = graph.addNode (std::make_unique<LimiterModule>());     place (lim, 1000, 0);
        auto out = graph.addNode (std::make_unique<OutputModule>());      place (out, 1360, 0);
        link (in, gate); link (gate, comp); link (comp, lim); link (lim, out);

        canvas.rebuild();
        canvas.requestFit();
    }

    // Pour --snapshot (option "fx") : les nouveaux modules d'effets cote a cote.
    void buildEffectsDemo()
    {
        graph.clear();
        int x = 0;
        Graph::Node::Ptr prev;
        auto add = [&] (std::unique_ptr<ModuleBase> m, int step)
        {
            auto n = graph.addNode (std::move (m));
            n->properties.set ("x", x);
            n->properties.set ("y", 0);
            x += step;
            if (prev != nullptr)
                for (int ch = 0; ch < 2; ++ch)
                    graph.addConnection ({ { prev->nodeID, ch }, { n->nodeID, ch } });
            prev = n;
        };
        add (std::make_unique<InputModule>(), 330);
        add (std::make_unique<VbanInModule>(), 360);
        add (std::make_unique<VbanOutModule>(), 360);
        add (std::make_unique<DenoiserModule>(), 340);
        add (std::make_unique<BassControlModule>(), 440);
        add (std::make_unique<OutputModule>(), 330);
        canvas.rebuild();
        canvas.requestFit();
    }

    // Pour --snapshot (option "addmenu N") : menu du clic droit, N-ieme dossier ouvert.
    void showAddMenuDemo (int folder)
    {
        canvas.showAddMenu ({}, juce::PopupMenu::Options().withParentComponent (this).withTargetScreenArea ({ 420, 120, 1, 1 }));
        for (int i = 0; i < folder; ++i)
            if (auto* menu = juce::Component::getCurrentlyModalComponent())
                menu->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        if (auto* menu = juce::Component::getCurrentlyModalComponent())
            menu->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    }

    // Pour --snapshot (option "small") : les petits modules a boutons ronds et le volume systeme.
    void buildSmallDemo (int page)
    {
        graph.clear();
        int i = 0;
        const std::vector<const char*> first { "input", "output", "sysvol", "gain", "eq3", "stereo" }, second { "denoise", "sat", "delay", "exciter", "vbanin", "vbanout" };
        for (auto* kind : page == 0 ? first : second)
        {
            auto n = graph.addNode (catalogue()[(size_t) findModuleIndex (kind)].create());
            n->properties.set ("x", (i % 3) * 290);
            n->properties.set ("y", (i / 3) * 220);
            ++i;
        }
        canvas.rebuild();
        setDemoView (1.15f);
        for (int k = 0; k < 8; ++k)                 // laisse le volume systeme lire son (faux) appareil
        {
            juce::Thread::sleep (25);
            canvas.refreshSystemVolume();
        }
    }

    // Pour --snapshot (option "community") : deux modules crees, un avec des boutons ronds, un avec des curseurs, et un fichier illisible.
    void buildCommunityDemo (float zoom)
    {
        buildDynamicsDemo();
        std::vector<Graph::NodeID> all;
        for (int i = 0; i < graph.getNumNodes(); ++i)
            all.push_back (graph.getNode (i)->nodeID);
        auto x = extractModule (graph, all);
        auto first = demoModule (x.module);
        if (auto n = replaceWithModule (graph, x.nodes, std::make_unique<CommunityModule> (first)))
            n->properties.set ("x", 330);
        auto second = first;
        second.name = isFrench() ? juce::String (juce::CharPointer_UTF8 ("Podcast propre")) : "Clean podcast";
        second.style = 1;
        second.columns = 1;
        second.icon = "comp";
        second.colour = juce::Colour (0xffd946ef);
        auto b = graph.addNode (std::make_unique<CommunityModule> (second));
        b->properties.set ("x", 330);  b->properties.set ("y", 330);
        auto c = graph.addNode (CommunityModule::fromText ("{}"));
        c->properties.set ("x", 760);  c->properties.set ("y", 330);
        for (int i = 0; i < graph.getNumNodes(); ++i)
            if (auto* io = dynamic_cast<OutputModule*> (graph.getNode (i)->getProcessor()))
            {
                juce::ignoreUnused (io);
                graph.getNode (i)->properties.set ("x", 1000);
            }
        canvas.rebuild();
        if (zoom > 0.0f) canvas.setViewState ({ zoom, -300.0f * zoom, 30.0f, true });
        else             canvas.requestFit();
    }

    // Pour --snapshot (option "chains") : le choix entre deux chaines separees.
    std::unique_ptr<juce::AlertWindow> makeChainDemo()
    {
        for (size_t i = 0; i < circuitTemplates().size(); ++i)
        {
            loadTemplate ((int) i);
            std::vector<Graph::NodeID> all;
            for (int k = 0; k < graph.getNumNodes(); ++k)
                all.push_back (graph.getNode (k)->nodeID);
            const auto chains = effectChains (graph, all);
            if (chains.size() > 1 && ! extractModule (graph, all).ok)
                return std::unique_ptr<juce::AlertWindow> (makeChainChooser (chains));
        }
        return nullptr;
    }

    static PbModule demoModule (PbModule m)
    {
        m.name = isFrench() ? "Voix radio" : "Radio voice";
        m.author = "Demo";
        CreatorModel model (m);
        model.suggestControls();
        int macro = 0;
        for (auto& r : model.rows)
            if (r.block == 1 && r.mode == CreatorModel::own && macro++ < 2)
                r.mode = CreatorModel::firstGroup;
        model.groupNames[0] = isFrench() ? "Punch" : "Punch";
        model.groupValues[0] = 0.4f;
        return model.build();
    }

    // Pour --snapshot (option "creator N") : la fenetre de creation, page N, sur le circuit de demonstration.
    std::unique_ptr<ModuleCreatorContent> makeCreatorDemo (int page)
    {
        buildDynamicsDemo();
        std::vector<Graph::NodeID> all;
        for (int i = 0; i < graph.getNumNodes(); ++i)
            all.push_back (graph.getNode (i)->nodeID);
        CreatorRequest r;
        r.module = demoModule (extractModule (graph, all).module);
        r.isNew = false;
        r.canReplace = true;
        auto c = std::make_unique<ModuleCreatorContent> (r);
        c->setSize (980, 680);
        c->showPage (page);
        return c;
    }

    // Pour --snapshot (option "blank N") : creation a partir de rien. 0 vide, 1 catalogue, 2 briques, 3 code, 4 visuel, 5 code faux, 6 boutons.
    std::unique_ptr<ModuleCreatorContent> makeBlankDemo (int step)
    {
        auto c = std::make_unique<ModuleCreatorContent> (CreatorRequest());
        c->setSize (1080, 760);
        if (step == 1)
            c->openPicker();
        if (step >= 2)
        {
            for (auto* kind : { "fx:tape", "fx:echo", "reverb" })
                c->addBrick (kind);
            c->settle();
            auto& m = c->getModel().module;
            m.name = isFrench() ? juce::String (juce::CharPointer_UTF8 ("Cassette rêveuse")) : "Dreamy tape";
            m.icon = "cassette";
            m.colour = juce::Colour (0xfff97316);
            m.face = 1;
            m.screen = 1;
        }
        if (step == 3 || step == 5)
        {
            c->addCode();
            c->settle();
            if (step == 5)
            {
                c->getCode().setText (c->getCode().getText().replace ("lowpass (y", "lopass (y"));
                c->settle();
            }
        }
        if (step == 4) c->showPage (ModuleCreatorContent::pageLook);
        if (step == 6) c->showPage (ModuleCreatorContent::pageControls);
        c->getLook().onChange();
        c->settle();
        return c;
    }

    // Controle du parcours complet (option "flow" de --snapshot), avec une bibliotheque temporaire. Renvoie "OK" ou l'etape qui echoue.
    juce::String runModuleFlow()
    {
        auto& lib = PbLibrary::get();
        const auto realFolder = lib.folder;
        lib.folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pb-flow-modules");
        lib.folder.deleteRecursively();
        const auto result = moduleFlowSteps();
        lib.folder.deleteRecursively();
        lib.folder = realFolder;
        return result;
    }

    juce::String moduleFlowSteps()
    {
        auto created = [this]() -> Graph::NodeID
        {
            for (int i = 0; i < graph.getNumNodes(); ++i)
                if (dynamic_cast<CommunityModule*> (graph.getNode (i)->getProcessor()) != nullptr)
                    return graph.getNode (i)->nodeID;
            return {};
        };
        buildDynamicsDemo();
        history.reset();
        std::vector<Graph::NodeID> all;
        for (int i = 0; i < graph.getNumNodes(); ++i)
            all.push_back (graph.getNode (i)->nodeID);
        const auto x = extractModule (graph, all);
        const auto m = demoModule (x.module);
        juce::String error;
        if (! saveNewModule (m, x, true, error) || graph.getNumNodes() != 3 || communityAt (created()) == nullptr || graph.getConnections().size() != 4)
            return "creation " + error;
        if (PbLibrary::get().entries().size() != 1 || libraryFileOf (*communityAt (created())) == juce::File())
            return "bibliotheque";

        communityAt (created())->setControlPosition (0, 0.9f);
        addModulePreset (created(), "Fort");
        auto* now = communityAt (created());
        if (now == nullptr || now->definition().presets.size() != 1 || std::abs (now->getControlPosition (0) - 0.9f) > 0.02f
            || PbLibrary::get().entries().size() != 1 || PbLibrary::get().entries()[0].module.presets.size() != 1 || graph.getConnections().size() != 4)
            return "prereglage";

        moduleAction (created(), GraphCanvas::ModuleAction::explode);
        if (graph.getNumNodes() != 5 || graph.getConnections().size() != 8)
            return "boites separees";
        undo();
        if (graph.getNumNodes() != 3 || communityAt (created()) == nullptr || communityAt (created())->definition().presets.size() != 1)
            return "annuler";
        while (history.canUndo())
            history.undo();
        if (graph.getNumNodes() != 5 || graph.getConnections().size() != 8)
            return "tout annuler";

        // un circuit modifie pendant que la fenetre est ouverte n'est pas remplace a tort
        const auto y = extractModule (graph, [this] { std::vector<Graph::NodeID> v; for (int i = 0; i < graph.getNumNodes(); ++i) v.push_back (graph.getNode (i)->nodeID); return v; }());
        graph.removeNode (y.nodes.front());
        if (! saveNewModule (m, y, true, error) || graph.getNumNodes() != 4 || communityAt (created()) != nullptr)
            return "circuit modifie";

        // fichiers glisses sur la fenetre
        const auto file = PbLibrary::get().folder.getSiblingFile ("pb-flow.pbmodule");
        auto other = m;
        other.name = "Glisse";
        file.replaceWithText (writeModuleText (other));
        const bool interested = isInterestedInFileDrag ({ file.getFullPathName() }) && ! isInterestedInFileDrag ({ "C:\\x.exe" });
        const auto count = PbLibrary::get().entries().size();
        filesDropped ({ file.getFullPathName() }, 0, 0);
        file.deleteFile();
        if (! interested || PbLibrary::get().entries().size() != count + 1)
            return "fichier glisse";
        return blankFlowSteps();
    }

    // Module cree a partir de rien : essayer, enregistrer, puis modifier le sien et celui de quelqu'un d'autre.
    juce::String blankFlowSteps()
    {
        auto shelf = [] (bool shared) { juce::StringArray s; for (auto& e : PbLibrary::get().entries()) if (e.shared == shared) s.add (e.module.name); s.sort (false); return s.joinIntoString (","); };
        if (shelf (true) != "Glisse")
            return "dossier partage " + shelf (true);
        const int boxes = graph.getNumNodes();
        const auto mine = shelf (false);
        createBlankModule();
        auto* w = creatorWindow->content();
        w->addBrick ("fx:tape");
        w->settle();
        w->getModel().module.name = "Neuf";
        w->tryIt();
        if (graph.getNumNodes() != boxes + 1 || communityAt (creatorNode) == nullptr)
            return "essayer";
        w->addBrick ("fx:echo");
        w->settle();
        w->tryIt();
        auto* tried = communityAt (creatorNode);
        if (graph.getNumNodes() != boxes + 1 || tried == nullptr || tried->definition().blocks.size() != 2)
            return "essayer encore";
        w->save();
        if (graph.getNumNodes() != boxes + 1 || shelf (false) != "Neuf," + mine || libraryFileOf (*communityAt (creatorNode)) == juce::File())
            return "enregistrer " + shelf (false) + w->getMessage();

        // modifier le mien : le fichier est mis a jour, la boite du circuit aussi
        const auto id = creatorNode;
        moduleAction (id, GraphCanvas::ModuleAction::edit);
        w = creatorWindow->content();
        w->addBrick ("reverb");
        w->settle();
        w->save();
        if (graph.getNumNodes() != boxes + 1 || shelf (false) != "Neuf," + mine || communityAt (creatorNode) == nullptr || communityAt (creatorNode)->definition().blocks.size() != 3)
            return "modifier " + shelf (false) + w->getMessage();

        // modifier celui d'un autre : l'original ne bouge pas, ma version va dans mes modules
        const auto entries = PbLibrary::get().entries();
        for (auto& e : entries)
            if (e.shared)
            {
                const auto before = e.file.loadFileAsString();
                editModule (e.module, e.file, true, {});
                w = creatorWindow->content();
                w->getModel().module.description = "autre";
                w->save();
                if (e.file.loadFileAsString() != before || shelf (true) != "Glisse" || ! shelf (false).contains ("Glisse") || graph.getNumNodes() != boxes + 1)
                    return "modifier celui d'un autre " + shelf (false) + w->getMessage();
            }
        return "OK";
    }

    void showDemoSound (float peak) { canvas.setDemoSound (peak); }     // pour --snapshot (option "sound")
    void openModuleFolders() { library.openAllModuleFolders(); }      // pour --snapshot (option "folders")

    // Pour --snapshot (option "plug <dossier>") : un vrai plugin trouve dans le dossier, et un plugin absent.
    void buildPluginDemo (const juce::String& folder)
    {
        auto& host = PluginHost::get();
        host.applyScan (host.scanFiles (PluginHost::findPluginFiles ({ folder }), true, {}, [] (const juce::String&) {}));
        library.openAllPluginFolders();
        library.scrollToEnd();

        graph.clear();
        int x = 0;
        Graph::Node::Ptr prev;
        auto add = [&] (std::unique_ptr<ModuleBase> m, int step)
        {
            auto n = graph.addNode (std::move (m));
            n->properties.set ("x", x);
            n->properties.set ("y", 0);
            x += step;
            if (prev != nullptr)
                for (int ch = 0; ch < 2; ++ch)
                    graph.addConnection ({ { prev->nodeID, ch }, { n->nodeID, ch } });
            prev = n;
        };
        add (std::make_unique<InputModule>(), 330);
        if (! host.plugins().empty())
        {
            add (makePluginModule (host.plugins().front()), 330);

            auto gone = host.plugins().front();
            gone.name = "Old Reverb";
            gone.fileOrIdentifier = "C:\\gone\\Old Reverb.vst3";
            gone.uniqueId = 12345;
            auto missing = std::make_unique<PluginModule>();
            missing->load (gone, nullptr);
            add (std::move (missing), 330);
        }
        add (std::make_unique<CompressorModule>(), 340);
        add (std::make_unique<OutputModule>(), 330);
        canvas.rebuild();
        canvas.setViewState ({ 1.5f, -330.0f * 1.5f + 20.0f, 120.0f, true });
    }

    // Pour --snapshot (option "offdemo") : un module eteint et le bypass general actif.
    void showBypassDemo()
    {
        for (int i = 0; i < graph.getNumNodes(); ++i)
            if (auto* m = dynamic_cast<ModuleBase*> (graph.getNode (i)->getProcessor()))
                if (juce::String (m->kindId()) == "comp")
                    graph.getNode (i)->properties.set ("off", 1);
        setGlobalBypass (true);
    }

    // Pour --snapshot (option "tpl N") : charge le circuit pret a l'emploi numero N.
    void showTemplateDemo (int index) { loadTemplate (index); }

    // Pour --snapshot : vue a l'echelle donnee, calee en haut a gauche sur l'EQ.
    void setDemoView (float zoom)
    {
        canvas.setViewState ({ zoom, -300.0f * zoom, 30.0f, true });
    }

    void resized() override
    {
        auto b = getLocalBounds();
        menuBar.setBounds (b.removeFromTop (28));

        toolbarY = b.getY();
        toolbarH = 52;
        auto tb = b.removeFromTop (toolbarH).reduced (12, 9);
        powerButton.setBounds (tb.removeFromLeft (96));       tb.removeFromLeft (8);
        addButton.setBounds (tb.removeFromLeft (134));        tb.removeFromLeft (8);
        bypassButton.setBounds (tb.removeFromLeft (80));      tb.removeFromLeft (8);
        shopButton.setBounds (tb.removeFromLeft (84));        tb.removeFromLeft (14);

        // fenetre etroite : le theme (menu Affichage), puis le texte du zoom, laissent leur place
        const bool showTheme = getWidth() >= 1160, showZoom = getWidth() >= 1040;
        themeBox.setVisible (showTheme);
        zoomLabel.setVisible (showZoom);

        // zoom : un seul groupe arrondi
        zoomGroup = tb.removeFromLeft (4 + 30 + 2 + 30 + 2 + 66 + 4 + (showZoom ? 52 + 4 : 0));
        auto zg = zoomGroup.reduced (4, 3);
        zoomOutButton.setBounds (zg.removeFromLeft (30));     zg.removeFromLeft (2);
        zoomInButton.setBounds (zg.removeFromLeft (30));      zg.removeFromLeft (2);
        fitButton.setBounds (zg.removeFromLeft (66));         zg.removeFromLeft (4);
        zoomLabel.setBounds (zg);

        // a droite : theme, boites, frequence, tampon
        const bool labels = tb.getWidth() >= 604;
        settingsButton.setBounds (tb.removeFromRight (34));
        tb.removeFromRight (8);
        sizeBox.setBounds (tb.removeFromRight (96));
        sizeLabel.setBounds (labels ? tb.removeFromRight (50) : juce::Rectangle<int>());
        tb.removeFromRight (labels ? 10 : 6);
        if (showTheme)
            themeBox.setBounds (tb.removeFromRight (118));
        themeLabel.setBounds (labels ? tb.removeFromRight (46) : juce::Rectangle<int>());
        tb.removeFromRight (14);

        audioGroup = tb.removeFromRight (4 + 92 + 4 + 118 + 4);
        auto ag = audioGroup.reduced (4, 3);
        rateBox.setBounds (ag.removeFromLeft (92));           ag.removeFromLeft (4);
        bufferBox.setBounds (ag);

        auto sb = b.removeFromBottom (26);
        status.setBounds (sb.reduced (10, 2).withTrimmedLeft (18));
        if (showLibrary)
            library.setBounds (b.removeFromLeft (216));
        canvas.setBounds (b);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k.getModifiers().isCommandDown() && ! k.getModifiers().isAltDown())
        {
            const auto c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
            if (c == 'z') { if (k.getModifiers().isShiftDown()) redo(); else undo(); return true; }
            if (c == 'y') { redo(); return true; }
            if (k.getKeyCode() == ',') { showSettings(); return true; }
        }
        return false;
    }

    void parentHierarchyChanged() override
    {
        updateTitle();
        applyWindowColour();
    }

    //==============================================================================
    // Menus
    juce::StringArray getMenuBarNames() override
    {
        return { fr ("Fichier"), fr ("Circuit"), fr ("Affichage"), fr ("Audio"), fr ("Aide") };
    }

    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu m;
        if (index == 0)
        {
            m.addItem (1, fr ("Nouveau circuit"));
            m.addItem (2, fr ("Ouvrir…"));
            m.addItem (3, fr ("Enregistrer"));
            m.addItem (4, fr ("Enregistrer sous…"));
            m.addSeparator();
            m.addItem (5, fr ("Quitter"));
        }
        else if (index == 1)
        {
            history.capture();
            m.addItem (14, fr ("Tout supprimer (vider le circuit)"));
            m.addSeparator();
            juce::PopupMenu::Item undoItem (fr ("Annuler la dernière action")), redoItem (fr ("Refaire"));
            undoItem.itemID = 12;  undoItem.isEnabled = history.canUndo();  undoItem.shortcutKeyDescription = "Ctrl+Z";
            redoItem.itemID = 13;  redoItem.isEnabled = history.canRedo();  redoItem.shortcutKeyDescription = "Ctrl+Y";
            m.addItem (undoItem);
            m.addItem (redoItem);
            m.addSeparator();

            juce::PopupMenu ready;
            for (size_t i = 0; i < circuitTemplates().size(); ++i)
                ready.addItem (500 + (int) i, fr (circuitTemplates()[i].name));
            m.addSubMenu (fr ("Circuits prêts à l'emploi"), ready);
            m.addSeparator();

            juce::PopupMenu add;
            fillAddMenu (add, 100, communityIndexBase, 10000);
            m.addSubMenu (fr ("Ajouter un module"), add);
            m.addItem (17, fr ("Créer un module…"));
            m.addItem (15, canvas.getNumSelected() > 1 ? fr ("Créer un module avec ces boîtes…") : fr ("Créer un module avec ce circuit…"));
            m.addItem (16, fr ("Importer un module…"));
            m.addItem (18, fr ("Boutique de modules…"));
            m.addSeparator();
            m.addItem (10, fr ("Supprimer la sélection"));
            m.addItem (11, fr ("Largeur par défaut de toutes les boîtes"));
        }
        else if (index == 2)
        {
            m.addItem (20, fr ("Zoom avant"));
            m.addItem (21, fr ("Zoom arrière"));
            m.addItem (23, fr ("Zoom 100 %"));
            m.addItem (22, fr ("Ajuster à la fenêtre"));
            m.addSeparator();
            m.addItem (24, fr ("Mini-carte"), true, canvas.isMiniMapVisible());
            m.addItem (25, fr ("Panneau des modules"), true, showLibrary);
            m.addSeparator();

            juce::PopupMenu themes;
            for (size_t i = 0; i < allThemes().size(); ++i)
                themes.addItem (200 + (int) i, fr (allThemes()[i].name), true, (int) i == currentThemeIndex());
            m.addSubMenu (fr ("Thème"), themes);

            juce::PopupMenu sizes;
            for (size_t i = 0; i < allMetrics().size(); ++i)
                sizes.addItem (300 + (int) i, fr (allMetrics()[i].name), true, (int) i == currentSizeIndex());
            m.addSubMenu (fr ("Taille des boîtes"), sizes);

            juce::PopupMenu langs;
            langs.addItem (400, "English", true, ! isFrench());
            langs.addItem (401, juce::String (juce::CharPointer_UTF8 ("Fran\xc3\xa7" "ais")), true, isFrench());
            m.addSubMenu ("Language / Langue", langs);
            m.addSeparator();
            juce::PopupMenu::Item settingsItem (fr ("Paramètres…"));
            settingsItem.itemID = 26;
            settingsItem.shortcutKeyDescription = "Ctrl+,";
            m.addItem (settingsItem);
        }
        else if (index == 3)
        {
            m.addItem (31, running ? fr ("Arrêter le son") : fr ("Démarrer le son"));
            m.addSeparator();
            m.addItem (34, fr ("Bypass général"), true, globalBypass().load());
            m.addItem (32, fr ("Actualiser la liste des appareils"));
            m.addSeparator();
            m.addItem (33, fr ("Plugins VST3…"));
        }
        else
        {
            m.addItem (42, fr ("Guide des modules…"));
            m.addItem (40, fr ("Navigation et raccourcis"));
            m.addItem (41, fr ("À propos"));
        }
        return m;
    }

    void menuItemSelected (int id, int) override
    {
        if (id >= 100 && id < 200)      { canvas.addModuleAtCentre (id - 100); return; }
        if (id >= communityIndexBase)   { canvas.addModuleAtCentre (id); return; }
        if (id >= 10000)                { canvas.addModuleAtCentre (pluginIndexBase + id - 10000); return; }
        if (id >= 500 && id < 600)      { loadTemplate (id - 500); return; }
        if (id >= 200 && id < 300)      { setTheme (id - 200); return; }
        if (id >= 300 && id < 400)      { setBoxSize (id - 300); return; }
        if (id == 400 || id == 401)     { setLanguage (id == 400 ? Language::english : Language::french); return; }

        switch (id)
        {
            case 1:  newCircuit(); break;
            case 2:  openCircuit(); break;
            case 3:  if (currentFile.existsAsFile()) saveToFile (currentFile); else saveCircuitAs(); break;
            case 4:  saveCircuitAs(); break;
            case 5:  juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
            case 10: canvas.deleteSelected(); break;
            case 12: undo(); break;
            case 13: redo(); break;
            case 14: clearCircuit(); break;
            case 17: createBlankModule(); break;
            case 15: createModuleFromSelection(); break;
            case 16: importModule(); break;
            case 18: showShop(); break;
            case 11: canvas.resetCustomWidths(); break;
            case 20: canvas.zoomIn(); break;
            case 21: canvas.zoomOut(); break;
            case 22: canvas.fitView(); break;
            case 23: canvas.zoomReset(); break;
            case 24: setMinimapShown (! showMinimap); break;
            case 25: setLibraryShown (! showLibrary); break;
            case 26: showSettings(); break;
            case 31: setRunning (! running); break;
            case 32: Hub::get().scanDevices (deviceManager); lastMasterKey.clear(); updateMasterDevices(); break;
            case 33: showPluginSettings(); break;
            case 34: setGlobalBypass (! globalBypass().load()); break;
            case 42: showGuide ("general"); break;
            case 40: showHelp(); break;
            case 41: showAbout(); break;
            default: break;
        }
    }

private:
    //==============================================================================
    void setRunning (bool on)
    {
        if (on == running)
            return;

        running = on;
        if (on)
        {
            Hub::get().scanDevices (deviceManager);
            deviceManager.addAudioCallback (&engine);
        }
        else
        {
            deviceManager.removeAudioCallback (&engine);
        }

        refreshPowerButton();
        timerCallback();
    }

    // L'appareil qui cadence le circuit (celui sans correction d'horloge) est celui de la premiere Sortie du circuit ;
    // la premiere Entree donne l'appareil d'entree associe. Les autres appareils passent par la file de rattrapage.
    // Tous les canaux (jusqu'a 16) sont ouverts : chaque paire devient utilisable dans les modules.
    void updateMasterDevices()
    {
        if (testMode())
            return;

        auto& hub = Hub::get();
        juce::String wantIn, wantOut;
        bool haveIn = false, haveOut = false;

        for (int i = 0; i < graph.getNumNodes(); ++i)
        {
            auto* io = dynamic_cast<IoModule*> (graph.getNode (i)->getProcessor());
            if (io == nullptr)
                continue;

            const auto name = io->deviceName.isNotEmpty() ? io->deviceName : (io->isInputModule ? hub.defaultInName : hub.defaultOutName);
            if (io->isInputModule && ! haveIn)   { wantIn = name;  haveIn = true; }
            if (! io->isInputModule && ! haveOut) { wantOut = name; haveOut = true; }
        }

        // appareil absent (debranche) : on retombe sur celui de Windows
        if (! hub.inputNames.contains (wantIn))   wantIn = haveIn ? hub.defaultInName : juce::String();
        if (! hub.outputNames.contains (wantOut)) wantOut = hub.defaultOutName;

        const auto key = wantIn + "|" + wantOut + "|" + juce::String (wantedRate) + "|" + juce::String (wantedBuffer);
        if (key == lastMasterKey)
            return;
        lastMasterKey = key;

        auto setup = deviceManager.getAudioDeviceSetup();
        setup.inputDeviceName = wantIn;
        setup.outputDeviceName = wantOut;
        setup.useDefaultInputChannels = false;
        setup.useDefaultOutputChannels = false;
        setup.inputChannels.clear();
        if (wantIn.isNotEmpty())
            setup.inputChannels.setRange (0, 16, true);
        setup.outputChannels.clear();
        setup.outputChannels.setRange (0, 16, true);
        setup.sampleRate = wantedRate;
        setup.bufferSize = wantedBuffer;

        const auto err = deviceManager.setAudioDeviceSetup (setup, false);
        audioError = err;
        refreshAudioCombos();
    }

    // Remplit les listes Frequence / Tampon avec ce que l'appareil principal accepte.
    void refreshAudioCombos()
    {
        auto* dev = deviceManager.getCurrentAudioDevice();
        if (dev == nullptr)
            return;

        const auto rates = dev->getAvailableSampleRates();
        const auto sizes = dev->getAvailableBufferSizes();
        const double rate = dev->getCurrentSampleRate();
        const int size = dev->getCurrentBufferSizeSamples();

        juce::String key = dev->getName();
        for (auto r : rates) key << "r" << r;
        for (auto s : sizes) key << "b" << s;
        const auto state = key + "|" + juce::String (rate) + "|" + juce::String (size);
        if (state == lastComboState)
            return;
        lastComboState = state;

        rateList = rates;
        rateBox.clear (juce::dontSendNotification);
        for (int i = 0; i < rates.size(); ++i)
        {
            const double r = rates[i];
            rateBox.addItem ((std::abs (r - std::round (r / 1000.0) * 1000.0) < 1.0 ? juce::String (juce::roundToInt (r / 1000.0))
                                                                                     : juce::String (r / 1000.0, 1)) + " kHz", i + 1);
            if (std::abs (r - rate) < 1.0)
                rateBox.setSelectedId (i + 1, juce::dontSendNotification);
        }

        bufferList = sizes;
        bufferBox.clear (juce::dontSendNotification);
        for (int i = 0; i < sizes.size(); ++i)
        {
            const double ms = rate > 0.0 ? 1000.0 * sizes[i] / rate : 0.0;
            bufferBox.addItem (juce::String (sizes[i]) + fr (" éch. · ") + juce::String (ms, 1) + " ms", i + 1);
            if (sizes[i] == size)
                bufferBox.setSelectedId (i + 1, juce::dontSendNotification);
        }
    }

    void refreshPowerButton()
    {
        powerButton.setButtonText (running ? fr ("Arrêt") : fr ("Marche"));
        powerButton.setToggleState (running, juce::dontSendNotification);
        powerButton.setColour (juce::TextButton::textColourOffId, running || theme().accent.getPerceivedBrightness() < 0.55f ? juce::Colours::white : juce::Colour (0xff04211d));
        powerButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        repaint();
    }

    void setGlobalBypass (bool on)
    {
        globalBypass() = on;
        bypassButton.setToggleState (on, juce::dontSendNotification);
        canvas.applyBypassAndRefresh();
        showNotice (on ? fr ("Bypass général activé : le son passe sans traitement") : fr ("Bypass général désactivé"));
        menuItemsChanged();
        repaint();
    }

    void showPluginSettings()
    {
        if (pluginSettings == nullptr)
            pluginSettings = std::make_unique<PluginSettingsWindow>();
        pluginSettings->showWindow();
    }

    //==============================================================================
    // Modules crees (.pbmodule)
    void warn (const juce::String& title, const juce::String& message)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, message);
    }

    // Les boites choisies s'il y en a plusieurs, sinon tous les effets du circuit.
    // Module cree a partir de rien : des briques, du code, ou les deux.
    void createBlankModule()
    {
        if (creatorWindow != nullptr && creatorWindow->isVisible())      // un travail est deja en cours
        {
            creatorWindow->toFront (true);
            return;
        }
        openCreator (CreatorRequest(), [this] (const PbModule& m, bool, juce::String& error)
        {
            juce::File file;
            if (! PbLibrary::get().install (writeModuleText (m), error, {}, &file))
                return false;
            if (communityAt (creatorNode) != nullptr)
                swapInCircuit (creatorNode, makeFromFile (file, m), false);
            library.revealCreated (false);
            showNotice (fr ("Module enregistré : ") + m.name + fr (". Il est à gauche, dans le dossier « Mes modules »."), 7000);
            return true;
        });
    }

    void createModuleFromSelection()
    {
        auto nodes = canvas.getSelectedNodes();
        if (nodes.size() < 2)
        {
            nodes.clear();
            for (int i = 0; i < graph.getNumNodes(); ++i)
                nodes.push_back (graph.getNode (i)->nodeID);
        }
        createModule (nodes);
    }

    void createModule (const std::vector<Graph::NodeID>& nodes)
    {
        const auto x = extractModule (graph, nodes);
        if (! x.ok)
        {
            const auto chains = effectChains (graph, nodes);        // micro et musique separes, par exemple : un module par chaine
            if (chains.size() > 1)
                askWhichChain (chains);
            else
                warn (fr ("Module impossible à créer"), x.error);
            return;
        }
        CreatorRequest r;
        r.module = x.module;
        r.canReplace = true;
        openCreator (r, [this, x] (const PbModule& m, bool replace, juce::String& error) { return saveNewModule (m, x, replace, error); });
    }

    void askWhichChain (const std::vector<std::vector<Graph::NodeID>>& chains)
    {
        auto* aw = makeChainChooser (chains);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, chains, safe = juce::Component::SafePointer<MainComponent> (this)] (int result)
        {
            const int i = aw->getComboBoxComponent ("chain")->getSelectedItemIndex();
            if (result == 1 && safe.getComponent() != nullptr && i >= 0 && i < (int) chains.size())
                safe->createModule (chains[(size_t) i]);
        }), true);
    }

    juce::AlertWindow* makeChainChooser (const std::vector<std::vector<Graph::NodeID>>& chains)
    {
        auto nameOf = [this] (Graph::NodeID id) { return graph.getNodeForId (id)->getProcessor()->getName(); };
        juce::StringArray items;
        for (auto& c : chains)
            items.add (juce::String (items.size() + 1) + ".  " + nameOf (c.front())
                       + (c.size() > 1 ? " > " + juce::String (c.size() > 2 ? "... > " : "") + nameOf (c.back()) + "  (" + juce::String ((int) c.size()) + fr (" boîtes)") : juce::String()));

        auto* aw = new juce::AlertWindow (fr ("Quelle chaîne mettre dans le module ?"),
                                          fr ("Tes boîtes forment plusieurs chaînes séparées, et un module n'en contient qu'une. Tu pourras faire un autre module avec les autres."),
                                          juce::MessageBoxIconType::NoIcon);
        aw->addComboBox ("chain", items);
        aw->addButton (fr ("Continuer"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton (fr ("Annuler"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        return aw;
    }

    // node : boite du circuit a mettre a jour avec "Essayer" et a l'enregistrement (aucune pour un module neuf).
    void openCreator (const CreatorRequest& r, std::function<bool (const PbModule&, bool, juce::String&)> onSave, Graph::NodeID node = {})
    {
        if (creatorWindow != nullptr && creatorWindow->isVisible() && creatorWindow->content() != nullptr && creatorWindow->content()->isDirty())
        {
            creatorWindow->toFront (true);
            showNotice (fr ("Un module est déjà en cours de création : enregistre-le ou ferme sa fenêtre d'abord."), 6000);
            return;
        }
        creatorNode = node;
        auto content = std::make_unique<ModuleCreatorContent> (r);
        content->onSave = std::move (onSave);
        content->onTry = [this] (const PbModule& m) { tryModule (m); };
        content->onFromCircuit = [safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            juce::MessageManager::callAsync ([safe]                // plus tard : cette fenetre va etre remplacee
            {
                if (safe.getComponent() == nullptr)
                    return;
                if (safe->creatorWindow != nullptr)
                    safe->creatorWindow->setVisible (false);
                safe->createModuleFromSelection();
            });
        };
        creatorWindow = std::make_unique<ModuleCreatorWindow> (std::move (content));
    }

    void tryModule (const PbModule& m)
    {
        const bool there = communityAt (creatorNode) != nullptr;
        if (there)
            swapInCircuit (creatorNode, std::make_unique<CommunityModule> (m), false);
        else
        {
            history.capture();
            creatorNode = canvas.addProcessorAtCentre (std::make_unique<CommunityModule> (m));
            history.capture();
        }
        showNotice (there ? fr ("Module mis à jour dans le circuit.") : fr ("Module ajouté au circuit : relie-le pour l'écouter, puis clique encore sur « Essayer » après chaque changement."), 7000);
    }

    // Modifie un module du circuit, de la bibliotheque, ou des deux.
    void editModule (const PbModule& module, const juce::File& file, bool shared, Graph::NodeID node)
    {
        CreatorRequest r;
        r.module = module;
        r.isNew = false;
        openCreator (r, [this, file, shared, name = module.name] (const PbModule& changed, bool, juce::String& error)
        {
            // meme nom : le fichier est mis a jour. Nouveau nom, ou module de quelqu'un d'autre : l'original est garde, une copie va dans "Mes modules".
            const auto target = ! shared && changed.name == name ? file : juce::File();
            juce::File written;
            if (! PbLibrary::get().install (writeModuleText (changed), error, target, &written))
                return false;
            if (communityAt (creatorNode) != nullptr)
                swapInCircuit (creatorNode, makeFromFile (written, changed), false);
            library.revealCreated (false);
            showNotice (fr ("Module enregistré : ") + changed.name, 5000);
            return true;
        }, node);
    }

    bool saveNewModule (const PbModule& m, const PbExtraction& from, bool replace, juce::String& error)
    {
        juce::File file;
        if (! PbLibrary::get().install (writeModuleText (m), error, {}, &file))
            return false;

        // le circuit a pu changer pendant que la fenetre etait ouverte : on ne remplace que si les boites sont toujours les memes
        const auto now = replace ? extractModule (graph, from.nodes) : PbExtraction();
        bool same = now.ok && now.nodes == from.nodes && now.module.cables.size() == from.module.cables.size();
        for (size_t i = 0; same && i < now.module.cables.size(); ++i)
            same = ! (now.module.cables[i] < from.module.cables[i]) && ! (from.module.cables[i] < now.module.cables[i]);

        if (same)
        {
            history.capture();
            auto node = replaceWithModule (graph, from.nodes, makeFromFile (file, m));
            canvas.rebuild();
            if (node != nullptr)
                canvas.selectNode ((int) node->nodeID.uid);
            history.capture();
        }
        library.revealCreated (false);
        showNotice (fr ("Module enregistré : ") + m.name + fr (". Il est à gauche, dans le dossier « Mes modules »."), 7000);
        return true;
    }

    static std::unique_ptr<CommunityModule> makeFromFile (const juce::File& file, const PbModule& fallback)
    {
        for (auto& e : PbLibrary::get().entries())
            if (e.file == file)
                return CommunityModule::fromText (e.text);
        return std::make_unique<CommunityModule> (fallback);
    }

    // Fichier de la bibliotheque dont vient un module du circuit (s'il y est encore).
    static juce::File libraryFileOf (const CommunityModule& m)
    {
        for (auto& e : PbLibrary::get().entries())
            if (e.text == m.definitionText())
                return e.file;
        return {};
    }

    CommunityModule* communityAt (Graph::NodeID id) const
    {
        auto n = graph.getNodeForId (id);
        return n != nullptr ? dynamic_cast<CommunityModule*> (n->getProcessor()) : nullptr;
    }

    void swapInCircuit (Graph::NodeID id, std::unique_ptr<CommunityModule> fresh, bool keepPositions)
    {
        history.capture();
        const bool followed = id == creatorNode;
        auto node = swapModule (graph, id, std::move (fresh), keepPositions);
        canvas.rebuild();
        if (node != nullptr)
            canvas.selectNode ((int) node->nodeID.uid);
        if (followed && node != nullptr)
            creatorNode = node->nodeID;
        history.capture();
    }

    void moduleAction (Graph::NodeID id, GraphCanvas::ModuleAction action)
    {
        using Action = GraphCanvas::ModuleAction;
        auto* m = communityAt (id);
        if (m == nullptr)
            return;

        if (action == Action::info)
        {
            const auto& d = m->definition();
            juce::String text;
            if (! m->isValid())
                text = m->error();
            else
            {
                if (d.author.isNotEmpty())      text << fr ("Auteur : ") << d.author << "\n";
                if (d.moduleVersion.isNotEmpty()) text << fr ("Version : ") << d.moduleVersion << "\n";
                if (d.licence.isNotEmpty())     text << fr ("Licence : ") << fr (d.licence.toRawUTF8()) << "\n";
                if (d.description.isNotEmpty()) text << "\n" << d.description;
            }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, d.name, text);
        }
        else if (action == Action::explode)
        {
            history.capture();
            if (explodeModule (graph, id))
                showNotice (fr ("Module ouvert en boîtes séparées (Ctrl+Z pour annuler)."), 5000);
            canvas.rebuild();
            history.capture();
        }
        else if (action == Action::exportFile)
        {
            exportModule (m->definition());
        }
        else if (action == Action::edit)
        {
            const auto file = libraryFileOf (*m);
            editModule (m->definition(), file, file.isAChildOf (PbLibrary::get().sharedFolder()), id);
        }
        else if (action == Action::addPreset)
        {
            auto* aw = new juce::AlertWindow (fr ("Ajouter un préréglage au module"), fr ("Donne un nom à ces réglages :"), juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", {}, {});
            aw->addButton (fr ("Enregistrer"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton (fr ("Annuler"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, id, safe = juce::Component::SafePointer<MainComponent> (this)] (int result)
            {
                if (result == 1 && safe.getComponent() != nullptr)
                    safe->addModulePreset (id, aw->getTextEditorContents ("name"));
            }), true);
        }
    }

    void addModulePreset (Graph::NodeID id, const juce::String& wantedName)
    {
        auto* m = communityAt (id);
        const auto name = pbm::cleanText (wantedName, 40);
        if (m == nullptr || name.isEmpty())
            return;

        auto d = m->definition();
        PbPreset p;
        p.name = name;
        for (int i = 0; i < (int) d.controls.size(); ++i)
            p.values[d.controls[(size_t) i].id] = m->getControlPosition (i);
        const auto same = std::find_if (d.presets.begin(), d.presets.end(), [&] (const PbPreset& o) { return o.name == name; });
        if (same != d.presets.end()) *same = p; else d.presets.push_back (p);

        juce::String error;
        juce::File file;
        const auto target = libraryFileOf (*m);
        if (target != juce::File() && ! PbLibrary::get().install (writeModuleText (d), error, target, &file))
        {
            warn (fr ("Préréglage impossible"), error);
            return;
        }
        swapInCircuit (id, makeFromFile (file, d), true);
    }

    //==============================================================================
    // Boutique
    void showShop()
    {
        if (shopWindow == nullptr)
        {
            ShopHost h;
            h.source = std::make_shared<WebShopSource>();
            h.onInstalled = [this] (const juce::String&) { library.revealCreated (true); };
            h.onPublish = [this] { choosePublished(); };
            shopWindow = std::make_unique<ShopWindow> (std::move (h));
        }
        shopWindow->showWindow();
    }

    // Bouton « Publier un module… » de la boutique : lequel de mes modules ?
    void choosePublished()
    {
        juce::PopupMenu m;
        m.addSectionHeader (fr ("Mes modules"));
        const auto& all = PbLibrary::get().entries();
        for (int i = 0; i < (int) all.size(); ++i)
            if (! all[(size_t) i].shared)
                m.addItem (i + 1, all[(size_t) i].module.name, true, false, moduleMenuIcon (all[(size_t) i].module.icon, Family::fx, all[(size_t) i].module.colour));
        if (m.getNumItems() <= 1)
            m.addItem (-1, fr ("Crée d'abord un module : « Créer un module… », dans le panneau de gauche."), false);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<MainComponent> (this)] (int r)
        {
            const auto& list = PbLibrary::get().entries();
            if (safe.getComponent() != nullptr && r > 0 && r <= (int) list.size())
                safe->publishModule (list[(size_t) r - 1].module);
        });
    }

    // Copie le module et ouvre le formulaire GitHub. Rien n'est envoye par Patchbay : c'est la personne qui colle et valide.
    void publishModule (const PbModule& m)
    {
        const auto problem = shop::publishProblem (m);
        if (problem.isNotEmpty())
        {
            warn (fr ("Pas encore prêt pour la boutique"), problem + "\n\n" + shop::publishHelp (problem));
            return;
        }
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::NoIcon, fr ("Publier « ") + m.name + fr (" » ?"),
            fr ("Une page GitHub va s'ouvrir dans ton navigateur. Il faut un compte GitHub (gratuit).") + "\n\n"
                + fr ("1. Connecte-toi si GitHub le demande.") + "\n" + fr ("2. Clique dans la case « Module », puis appuie sur Ctrl+V.") + "\n" + fr ("3. Coche la règle, puis valide en bas de la page.") + "\n\n"
                + fr ("Un robot vérifie le module, puis le responsable de la boutique l'accepte ou non. Le module, ton pseudo, la description et ton nom de compte GitHub seront publics."),
            fr ("Copier et ouvrir GitHub"), fr ("Annuler"), this, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), m] (int ok)
            {
                if (ok != 1 || safe.getComponent() == nullptr)
                    return;
                juce::SystemClipboard::copyTextToClipboard (shop::publishText (m));
                shop::publishPage (m).launchInDefaultBrowser();
                safe->showNotice (fr ("Module copié : colle-le dans la page GitHub avec Ctrl+V."), 15000);
            }));
    }

    void exportModule (const PbModule& m)
    {
        chooser = std::make_unique<juce::FileChooser> (fr ("Exporter le module"), circuitsDir().getChildFile (PbLibrary::fileNameFor (m.name) + ".pbmodule"), "*.pbmodule");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe = juce::Component::SafePointer<MainComponent> (this), text = writeModuleText (m)] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (safe.getComponent() == nullptr || f == juce::File())
                                      return;
                                  if (f.withFileExtension ("pbmodule").replaceWithText (text, false, false, "\n"))
                                      safe->showNotice (fr ("Module exporté : ") + f.withFileExtension ("pbmodule").getFileName(), 5000);
                                  else
                                      safe->warn (fr ("Export impossible"), fr ("Le fichier n'a pas pu être écrit."));
                              });
    }

    void importModule()
    {
        chooser = std::make_unique<juce::FileChooser> (fr ("Importer un module"), circuitsDir(), "*.pbmodule");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe.getComponent() != nullptr)
                                      safe->importModuleFiles (fc.getResults());
                              });
    }

    void importModuleFiles (const juce::Array<juce::File>& files)
    {
        juce::StringArray added, problems;
        for (int i = 0; i < juce::jmin (50, files.size()); ++i)
        {
            auto r = readModuleFile (files[i]);
            juce::String error = r.error;
            if (r.ok && PbLibrary::get().install (writeModuleText (r.module), error, {}, nullptr, true))
                added.add (r.module.name);
            else
                problems.add (files[i].getFileName() + " : " + error);
        }
        if (! added.isEmpty())
        {
            library.revealCreated (true);
            showNotice (fr ("Module importé : ") + added.joinIntoString (", ") + fr (". Il est à gauche, dans le dossier « Boutique et partagés »."), 7000);
        }
        if (! problems.isEmpty())
            warn (fr ("Import impossible"), problems.joinIntoString ("\n"));
    }

    void showLibraryModuleMenu (int index)
    {
        const auto& all = PbLibrary::get().entries();
        if (index < 0 || index >= (int) all.size())
            return;
        juce::PopupMenu m;
        m.addSectionHeader (all[(size_t) index].module.name);
        m.addItem (1, fr ("Ajouter au circuit"));
        m.addItem (4, fr ("Modifier ce module…"));
        m.addItem (2, fr ("Exporter pour partager…"));
        if (! all[(size_t) index].shared)                   // seulement les siens : jamais le module de quelqu'un d'autre
            m.addItem (5, fr ("Publier dans la boutique…"));
        m.addSeparator();
        m.addItem (3, fr ("Retirer de la liste…"));
        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<MainComponent> (this), entry = all[(size_t) index], index] (int r)
        {
            if (safe.getComponent() == nullptr)
                return;
            if (r == 1) safe->canvas.addModuleAtCentre (communityIndexBase + index);
            if (r == 2) safe->exportModule (entry.module);
            if (r == 5) safe->publishModule (entry.module);
            if (r == 4) safe->editModule (entry.module, entry.file, entry.shared, {});
            if (r == 3)
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, fr ("Retirer ce module ?"),
                    entry.module.name + "\n\n" + fr ("Son fichier part dans la corbeille de Windows. Les circuits qui l'utilisent continuent de marcher."),
                    fr ("Retirer"), fr ("Annuler"), safe.getComponent(), juce::ModalCallbackFunction::create ([file = entry.file] (int ok)
                    {
                        if (ok == 1)
                        {
                            file.moveToTrash();
                            PbLibrary::get().reload();
                        }
                    }));
        });
    }

public:
    // Fichiers .pbmodule glisses depuis Windows sur la fenetre.
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files)
            if (f.endsWithIgnoreCase (".pbmodule"))
                return true;
        return false;
    }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        juce::Array<juce::File> list;
        for (auto& f : files)
            if (f.endsWithIgnoreCase (".pbmodule"))
                list.add (juce::File (f));
        importModuleFiles (list);
    }

private:
    //==============================================================================
    // Fenetre Parametres
    void showSettings()
    {
        if (settingsWindow == nullptr)
            settingsWindow = std::make_unique<SettingsWindow> (makeSettingsHost());
        settingsWindow->showWindow();
    }

    SettingsHost makeSettingsHost()
    {
        SettingsHost h;
        h.optionsChanged = [this] { applyUiOptions(); saveSettings(); };
        h.setTheme = [this] (int i) { setTheme (i); };
        h.setBoxSize = [this] (int i) { setBoxSize (i); };
        h.setLanguage = [this] (Language l) { setLanguageLater (l); };
        h.setMinimap = [this] (bool on) { setMinimapShown (on); };
        h.setLibrary = [this] (bool on) { setLibraryShown (on); };
        h.minimapShown = [this] { return showMinimap; };
        h.libraryShown = [this] { return showLibrary; };
        return h;
    }

    // Apres le clic en cours : la page des parametres est reconstruite dans la nouvelle langue.
    void setLanguageLater (Language l)
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        juce::MessageManager::callAsync ([safe, l]
        {
            if (safe.getComponent() != nullptr)
                safe->setLanguage (l);
        });
    }

    void setMinimapShown (bool on)
    {
        showMinimap = on;
        canvas.setMiniMapVisible (on);
        settingsTouched();
    }

    void setLibraryShown (bool on)
    {
        showLibrary = on;
        library.setVisible (on);
        resized();
        settingsTouched();
    }

    // Un reglage affiche dans la fenetre Parametres a change ailleurs : enregistre et met la fenetre a jour.
    void settingsTouched()
    {
        saveSettings();
        if (settingsWindow != nullptr)
            settingsWindow->refresh();
    }

    void applyUiOptions()
    {
        if (! uiOptions().tooltips)          tooltips.reset();
        else if (tooltips == nullptr)        tooltips = std::make_unique<juce::TooltipWindow> (this, 600);
        canvas.optionsChanged();
        repaint();
    }

    void showGuide (const juce::String& kind)
    {
        if (helpWindow == nullptr)
            helpWindow = std::make_unique<HelpWindow>();
        helpWindow->showEntry (kind);
    }

    void showHelp()
    {
        const char* lines[] = {
            "Déplacer le circuit : clique et glisse sur le fond (ou bouton du milieu n'importe où).",
            "Zoom : molette de la souris, ou boutons − / + / Ajuster.",
            "Mini-carte (en bas à droite) : clique ou glisse pour aller quelque part.",
            "Ajouter un module : panneau de gauche (double-clic ou glisser), bouton Ajouter, ou clic droit sur le fond.",
            "Relier : tire un câble d'une prise de sortie (à droite) vers une prise d'entrée (à gauche).",
            "Supprimer : clic droit sur un câble ou un module, ou sélectionne un module puis touche Suppr.",
            "Choisir plusieurs boîtes : Ctrl + clic sur chacune. Elles se déplacent alors ensemble, et le clic droit permet d'en faire un module.",
            "Taille d'une boîte : tire le coin en bas à droite. Replier : flèche dans le titre.",
            "Touches : + et − (zoom), 0 (zoom 100 %), F (ajuster).",
            "Annuler : Ctrl+Z. Refaire : Ctrl+Y (ou Ctrl+Maj+Z). Menu Circuit > Circuits prêts à l'emploi pour partir d'un modèle." };

        juce::StringArray text;
        for (auto* l : lines)
            text.add (fr (l));

        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, fr ("Navigation et raccourcis"), text.joinIntoString ("\n"));
    }

    // Met a jour tous les textes de la fenetre dans la langue courante.
    void refreshTexts()
    {
        rateBox.setTooltip (fr ("Fréquence d'échantillonnage"));
        bufferBox.setTooltip (fr ("Taille du tampon : plus petit = moins de délai, mais plus de risque de craquements"));
        bufferBox.setTextWhenNothingSelected (fr ("Tampon"));
        addButton.setButtonText (fr ("Ajouter un module"));
        settingsButton.setTooltip (fr ("Paramètres : apparence, câbles, animations"));
        settingsButton.setTitle (fr ("Paramètres"));
        bypassButton.setButtonText ("Bypass");
        shopButton.setButtonText (fr ("Boutique"));
        shopButton.setTooltip (fr ("Modules gratuits créés par les autres"));
        bypassButton.setTooltip (fr ("Bypass général : met tous les modules de traitement de côté, le son passe sans changement (les Entrées et les Sorties restent actives)"));
        fitButton.setButtonText (fr ("Ajuster"));
        themeLabel.setText (fr ("Thème"), juce::dontSendNotification);
        sizeLabel.setText (fr ("Boîtes"), juce::dontSendNotification);

        themeBox.clear (juce::dontSendNotification);
        for (size_t i = 0; i < allThemes().size(); ++i)
            themeBox.addItem (fr (allThemes()[i].name), (int) i + 1);
        themeBox.setSelectedId (currentThemeIndex() + 1, juce::dontSendNotification);

        sizeBox.clear (juce::dontSendNotification);
        for (size_t i = 0; i < allMetrics().size(); ++i)
            sizeBox.addItem (fr (allMetrics()[i].name), (int) i + 1);
        sizeBox.setSelectedId (currentSizeIndex() + 1, juce::dontSendNotification);

        lastComboState.clear();
        refreshAudioCombos();
        refreshPowerButton();
        library.refreshLanguage();
        menuItemsChanged();
        updateTitle();
        resized();
        repaint();
    }

    // Change la langue sans perdre le circuit : les modules sont recrees (leurs noms sont traduits a la creation).
    void setLanguage (Language l)
    {
        if (l == currentLanguage())
            return;

        auto xml = saveCircuit (graph, canvas.getViewState());
        currentLanguage() = l;
        helpWindow.reset();
        pluginSettings.reset();
        creatorWindow.reset();
        shopWindow.reset();
        saveSettings();

        if (xml != nullptr)
            loadXml (*xml);
        refreshTexts();
        if (settingsWindow != nullptr)
            settingsWindow->refreshLanguage();
    }

    void showAbout()
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, fr ("À propos"),
            "Patchbay Audio " JUCE_APPLICATION_VERSION_STRING "\n" + fr ("Circuit audio temps réel avec modules maison.\n\nLogiciel libre sous licence GNU AGPL v3, fourni sans aucune garantie. Construit avec JUCE."));
    }

    //==============================================================================
    // Thème et taille
    void refreshShopTheme() { if (shopWindow != nullptr) shopWindow->refreshTheme(); }

    void setTheme (int index)
    {
        if (index < 0 || index >= (int) allThemes().size())
            return;
        currentThemeIndex() = index;
        applyTheme();
        settingsTouched();
        refreshShopTheme();
    }

    void setBoxSize (int index)
    {
        if (index < 0 || index >= (int) allMetrics().size())
            return;
        currentSizeIndex() = index;
        canvas.resetCustomWidths();
        sizeBox.setSelectedId (index + 1, juce::dontSendNotification);
        settingsTouched();
    }

    void applyTheme()
    {
        const auto& t = theme();
        lnf.setColourScheme (juce::LookAndFeel_V4::ColourScheme (t.window, t.node, t.panel, t.nodeBorder, t.text,
                                                                 t.accent, t.headerText, t.accent, t.text));
        lnf.setColour (juce::Slider::thumbColourId, t.accent);
        lnf.setColour (juce::Slider::trackColourId, t.accent.withAlpha (0.55f));
        lnf.setColour (juce::Slider::backgroundColourId, t.canvas);
        lnf.setColour (juce::TextButton::buttonColourId, t.control);
        lnf.setColour (juce::TextButton::textColourOffId, t.text);
        lnf.setColour (juce::TextButton::textColourOnId, t.text);
        lnf.setColour (juce::ComboBox::backgroundColourId, t.control);
        lnf.setColour (juce::ComboBox::textColourId, t.text);
        lnf.setColour (juce::ComboBox::arrowColourId, t.text);
        lnf.setColour (juce::ComboBox::outlineColourId, t.nodeBorder);
        lnf.setColour (juce::Label::textColourId, t.text);
        lnf.setColour (juce::TextEditor::backgroundColourId, t.canvas);
        lnf.setColour (juce::TextEditor::textColourId, t.text);
        lnf.setColour (juce::TextEditor::outlineColourId, t.nodeBorder);
        lnf.setColour (juce::ToggleButton::textColourId, t.text);
        lnf.setColour (juce::PopupMenu::backgroundColourId, t.panel.withAlpha (0.99f));   // pas tout a fait opaque : coins arrondis
        lnf.setColour (juce::PopupMenu::textColourId, t.text);
        lnf.setColour (juce::TooltipWindow::backgroundColourId, t.panel.brighter (0.1f));
        lnf.setColour (juce::TooltipWindow::textColourId, t.text);
        lnf.setColour (juce::TooltipWindow::outlineColourId, t.nodeBorder);

        status.setColour (juce::Label::textColourId, t.textDim);
        zoomLabel.setColour (juce::Label::textColourId, t.textDim);
        themeLabel.setColour (juce::Label::textColourId, t.textDim);
        sizeLabel.setColour (juce::Label::textColourId, t.textDim);

        themeBox.setSelectedId (currentThemeIndex() + 1, juce::dontSendNotification);
        sizeBox.setSelectedId (currentSizeIndex() + 1, juce::dontSendNotification);

        refreshPowerButton();
        applyWindowColour();
        library.refreshTheme();
        canvas.refreshLayouts();
        sendLookAndFeelChange();
        repaint();
    }

    void applyWindowColour()
    {
        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
            w->setBackgroundColour (theme().window);
    }

    void updateTitle()
    {
        if (auto* top = getTopLevelComponent())
            top->setName (fr ("Patchbay Audio — ") + (currentFile.existsAsFile() ? currentFile.getFileNameWithoutExtension() : fr ("circuit sans titre")));
    }

    //==============================================================================
    // Circuits
    void buildDefaultCircuit()
    {
        graph.clear();

        auto in = graph.addNode (std::make_unique<InputModule>());
        auto gainProc = std::make_unique<GainModule>();
        *gainProc->gainDb = -12.0f; // prudence : evite un larsen si l'entree est un micro
        auto gain = graph.addNode (std::move (gainProc));
        auto out = graph.addNode (std::make_unique<OutputModule>());

        in->properties.set ("x", 0);    in->properties.set ("y", 0);
        gain->properties.set ("x", 320); gain->properties.set ("y", 0);
        out->properties.set ("x", 640);  out->properties.set ("y", 0);

        for (int ch = 0; ch < 2; ++ch)
        {
            graph.addConnection ({ { in->nodeID, ch }, { gain->nodeID, ch } });
            graph.addConnection ({ { gain->nodeID, ch }, { out->nodeID, ch } });
        }

        canvas.rebuild();
        canvas.requestFit();
        currentFile = juce::File();
        updateTitle();
    }

    void newCircuit() { buildDefaultCircuit(); }

    // Annuler / Refaire (Ctrl+Z / Ctrl+Y)
    void undo()
    {
        if (history.undo())
            showNotice (fr ("Annulé."));
        else
            showNotice (fr ("Rien à annuler."));
    }

    void redo()
    {
        if (history.redo())
            showNotice (fr ("Rétabli."));
        else
            showNotice (fr ("Rien à refaire."));
    }

    void showNotice (const juce::String& text, int ms = 2500)
    {
        notice = text;
        noticeUntil = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        status.setText (text, juce::dontSendNotification);
    }

    // Remplace le circuit par un circuit pret a l'emploi (annulable avec Ctrl+Z).
    // Vide tout le circuit (modules et cables). Annulable avec Ctrl+Z.
    void clearCircuit()
    {
        if (graph.getNumNodes() == 0)
            return;
        history.capture();
        graph.clear();
        canvas.rebuild();
        updateTitle();
        history.capture();
        showNotice (fr ("Circuit vidé (Ctrl+Z pour annuler)."), 6000);
    }

    void loadTemplate (int index)
    {
        if (index < 0 || index >= (int) circuitTemplates().size())
            return;

        history.capture();
        const auto& t = circuitTemplates()[(size_t) index];
        t.build (graph);
        canvas.rebuild();
        canvas.requestFit();
        currentFile = juce::File();
        updateTitle();
        history.capture();
        showNotice (fr ("Circuit « ") + fr (t.name) + fr (" » chargé (Ctrl+Z pour annuler). ") + fr (t.description), 9000);
    }

    juce::File circuitsDir() const { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory); }

    void openCircuit()
    {
        chooser = std::make_unique<juce::FileChooser> (fr ("Ouvrir un circuit"), circuitsDir(), "*.circuit");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (safe.getComponent() != nullptr && f.existsAsFile())
                                      safe->loadFromFile (f);
                              });
    }

    void saveCircuitAs()
    {
        chooser = std::make_unique<juce::FileChooser> (fr ("Enregistrer le circuit"), circuitsDir().getChildFile ("mon-circuit.circuit"), "*.circuit");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (safe.getComponent() != nullptr && f != juce::File())
                                      safe->saveToFile (f.withFileExtension ("circuit"));
                              });
    }

    void saveToFile (const juce::File& f)
    {
        auto xml = saveCircuit (graph, canvas.getViewState());
        if (xml != nullptr && xml->writeTo (f))
        {
            currentFile = f;
            updateTitle();
        }
        else
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Enregistrement impossible"),
                                                    fr ("Le fichier n'a pas pu être écrit."));
        }
    }

    bool loadXml (const juce::XmlElement& xml)
    {
        ViewState vs;
        if (! loadCircuit (graph, xml, vs))
            return false;

        canvas.rebuild();
        canvas.setViewState (vs);
        return true;
    }

    void loadFromFile (const juce::File& f)
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml != nullptr && loadXml (*xml))
        {
            currentFile = f;
            updateTitle();
        }
        else
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Circuit illisible"),
                                                    fr ("Ce fichier n'est pas un circuit valide."));
        }
    }

    bool loadLastCircuit()
    {
        const auto f = appDataDir().getChildFile ("last-circuit.xml");
        if (testMode() || ! f.existsAsFile())
            return false;

        auto xml = juce::XmlDocument::parse (f);
        return xml != nullptr && loadXml (*xml) && graph.getNumNodes() > 0;
    }

    void saveLastCircuit()
    {
        if (testMode())
            return;

        if (auto xml = saveCircuit (graph, canvas.getViewState()))
            xml->writeTo (appDataDir().getChildFile ("last-circuit.xml"));
    }

    //==============================================================================
    // Réglages
    juce::File settingsFile() const { return appDataDir().getChildFile ("settings.xml"); }
    juce::File deviceStateFile() const { return appDataDir().getChildFile ("audio-devices.xml"); }

    void loadSettings()
    {
        if (testMode())
            return;

        if (auto xml = juce::XmlDocument::parse (settingsFile()))
        {
            const auto themeName = xml->getStringAttribute ("theme");
            for (size_t i = 0; i < allThemes().size(); ++i)
                if (themeName == allThemes()[i].name)
                    currentThemeIndex() = (int) i;

            currentSizeIndex() = juce::jlimit (0, (int) allMetrics().size() - 1, xml->getIntAttribute ("size", 1));
            showMinimap = xml->getBoolAttribute ("minimap", true);
            showLibrary = xml->getBoolAttribute ("library", true);
            library.setOpenFolders (xml->getStringAttribute ("folders"));
            uiOptions().load (*xml);
            wantedRate = xml->getDoubleAttribute ("rate", 0.0);
            wantedBuffer = xml->getIntAttribute ("buffer", 0);
            currentLanguage() = xml->getStringAttribute ("lang", "en") == "fr" ? Language::french : Language::english;
        }
    }

    void saveSettings() const
    {
        if (testMode())
            return;

        juce::XmlElement xml ("SETTINGS");
        xml.setAttribute ("theme", juce::String (theme().name));
        xml.setAttribute ("size", currentSizeIndex());
        xml.setAttribute ("minimap", showMinimap);
        xml.setAttribute ("library", showLibrary);
        xml.setAttribute ("folders", library.getOpenFolders());
        uiOptions().save (xml);
        xml.setAttribute ("rate", wantedRate);
        xml.setAttribute ("buffer", wantedBuffer);
        xml.setAttribute ("lang", isFrench() ? "fr" : "en");
        xml.writeTo (settingsFile());
    }

    std::unique_ptr<juce::XmlElement> loadDeviceState() const
    {
        const auto f = deviceStateFile();
        return (f.existsAsFile() && ! testMode()) ? juce::XmlDocument::parse (f) : nullptr;
    }

    void saveDeviceState() const
    {
        if (testMode())
            return;

        if (auto xml = deviceManager.createStateXml())
            xml->writeTo (deviceStateFile());
    }

    void timerCallback() override
    {
        if (! testMode())
        {
            updateMasterDevices();
            syncDevices (graph, deviceManager, running);
            applyBypass (graph);                         // garde les interrupteurs et le bypass general a jour (circuit charge, annuler...)
            refreshAudioCombos();
        }

        // l'historique range les changements faits a la souris / au clavier (pas pendant un glissement)
        if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
            history.capture();

        if (juce::Time::getMillisecondCounter() < noticeUntil)
        {
            status.setText (notice, juce::dontSendNotification);
            return;
        }

        juce::String s = running ? fr ("En marche") : fr ("Arrêté — choisis les appareils dans les modules Entrée / Sortie puis clique sur Marche");

        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            const double sr = dev->getCurrentSampleRate();
            const int latency = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples() + graph.getLatencySamples();

            s << fr (" · Délai ≈ ") << juce::String (sr > 0 ? latency * 1000.0 / sr : 0.0, 1) << " ms"
              << fr (" · CPU ") << juce::String (juce::roundToInt (deviceManager.getCpuUsage() * 100.0)) << " %";
        }
        else
        {
            s << fr (" · Aucun périphérique audio ouvert");
            if (audioError.isNotEmpty())
                s << " (" << audioError << ")";
        }

        auto& hub = Hub::get();
        for (int i = 0; i < hub.getNumExtras(); ++i)
        {
            auto* e = hub.getExtra (i);
            if (e->running.load())
                s << fr (" · + ") << e->name << " (" << juce::String (juce::roundToInt (e->deviceRate.load())) << " Hz, "
                  << juce::String (e->ring.getUnderruns()) << fr (" coupures)");
            else if (e->error.isNotEmpty() && running)
                s << fr (" · ") << e->name << " : " << e->error;
        }

        status.setText (s, juce::dontSendNotification);
    }

    //==============================================================================
    PremiumLookAndFeel lnf;
    std::unique_ptr<HelpWindow> helpWindow;
    std::unique_ptr<SettingsWindow> settingsWindow;
    GearButton settingsButton;
    std::unique_ptr<PluginSettingsWindow> pluginSettings;
    std::unique_ptr<ModuleCreatorWindow> creatorWindow;
    std::unique_ptr<ShopWindow> shopWindow;
    MenuAutoClose menuAutoClose;             // referme les dossiers des menus quand la souris en sort
    Graph::NodeID creatorNode;               // boite du circuit suivie par la fenetre de creation
    juce::AudioDeviceManager deviceManager;
    Graph graph;
    Engine engine;
    GraphCanvas canvas;
    LibraryPanel library;
    juce::MenuBarComponent menuBar;

    juce::TextButton powerButton, addButton, bypassButton, shopButton, zoomOutButton, zoomInButton, fitButton;
    juce::ComboBox rateBox, bufferBox;
    juce::Array<double> rateList;
    juce::Array<int> bufferList;
    double wantedRate = 0.0;          // 0 = reglage par defaut de l'appareil
    int wantedBuffer = 0;
    juce::String lastMasterKey, lastComboState, audioError, notice;
    juce::uint32 noticeUntil = 0;
    CircuitHistory history { graph };
    int toolbarY = 28, toolbarH = 52;
    juce::Rectangle<int> zoomGroup, audioGroup;
    std::unique_ptr<juce::TooltipWindow> tooltips;            // absent si les infobulles sont desactivees
    juce::VBlankAttachment ledPulse { this, [this] { if (running && uiOptions().fadesOn()) repaint (0, getHeight() - 26, 40, 26); } };
    juce::Label zoomLabel, themeLabel, sizeLabel, status;
    juce::ComboBox themeBox, sizeBox;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::File currentFile;
    bool running = false, showMinimap = true, showLibrary = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace pb

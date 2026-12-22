#include "MainComponent.h"
#include "SelfTest.h"
#include "PluginTest.h"
#include "AppIcon.h"
#if JUCE_WINDOWS
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shellapi.h>
#endif

class PatchbayApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Patchbay Audio"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    // Une seule fenetre normale ; mais les modes de test et le scanner de plugins ("--...") peuvent tourner a cote.
    bool moreThanOneInstanceAllowed() override { return getCommandLineParameters().contains ("--"); }

    void initialise (const juce::String& commandLine) override
    {
#if JUCE_WINDOWS
        // Bouton « Autoriser le réseau » du module VBAN Entrée : Windows affiche lui-meme sa fenetre d'autorisation (administrateur).
        pb::firewallHook() = []
        {
            const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName().replace ("'", "''");
            const juce::String script = "Get-NetFirewallRule -DisplayName 'Patchbay Audio (VBAN)' -ErrorAction SilentlyContinue | Remove-NetFirewallRule; "
                                        "New-NetFirewallRule -DisplayName 'Patchbay Audio (VBAN)' -Direction Inbound -Program '" + exe + "' -Protocol UDP -Action Allow -Profile Any | Out-Null";
            const std::wstring wide (script.toWideCharPointer());
            const auto encoded = juce::Base64::toBase64 (wide.data(), wide.size() * sizeof (wchar_t));
            const juce::String params = "-NoProfile -WindowStyle Hidden -EncodedCommand " + encoded;
            ::ShellExecuteW (nullptr, L"runas", L"powershell.exe", params.toWideCharPointer(), nullptr, SW_HIDE);
        };
#endif

        if (commandLine.contains ("--scanplugin"))
        {
            // Petit processus lance par le scanner de plugins : lit UN plugin et ecrit sa description. S'il plante, seul lui s'arrete.
#if JUCE_WINDOWS
            // jamais de fenetre d'erreur Windows (fichier incorrect, plantage) : le logiciel principal est prevenu par le code de sortie
            ::SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
            const auto args = juce::StringArray::fromTokens (commandLine, true);
            const int at = args.indexOf ("--scanplugin");
            int code = 3;
            if (at >= 0 && at + 2 < args.size())
                code = pb::scanPluginChild (args[at + 1].unquoted(), juce::File (args[at + 2].unquoted()));
            setApplicationReturnValue (code);
            quit();
            return;
        }

        if (commandLine.contains ("--makeicon"))
        {
            // Fabrique l'icone : --makeicon <dossier>  ->  icon.png (256) et PatchbayAudio.ico
            const auto args = juce::StringArray::fromTokens (commandLine, true);
            const int at = args.indexOf ("--makeicon");
            bool ok = false;
            if (at >= 0 && at + 1 < args.size())
            {
                const juce::File dir (args[at + 1].unquoted());
                dir.createDirectory();
                juce::PNGImageFormat png;
                const auto pngFile = dir.getChildFile ("icon.png");
                pngFile.deleteFile();
                juce::FileOutputStream stream (pngFile);
                ok = stream.openedOk() && png.writeImageToStream (pb::makeAppIcon (256), stream);
                stream.flush();
                ok = pb::writeIconFile (dir.getChildFile ("PatchbayAudio.ico")) && ok;
            }
            setApplicationReturnValue (ok ? 0 : 1);
            quit();
            return;
        }

        if (commandLine.contains ("--iconsheet"))
        {
            // Planche de toutes les icones de modules (controle visuel) : --iconsheet fichier.png
            const auto args = juce::StringArray::fromTokens (commandLine, true);
            const juce::File file (args[args.indexOf ("--iconsheet") + 1].unquoted());
            const int cols = 6, cw = 200, ch = 150, n = (int) pb::catalogue().size();
            juce::Image img (juce::Image::ARGB, cols * cw, ((n + cols - 1) / cols) * ch, true);
            {
                juce::Graphics g (img);
                g.fillAll (juce::Colour (0xff1b1f27));
                for (int i = 0; i < n; ++i)
                {
                    const auto& info = pb::catalogue()[(size_t) i];
                    const float x = (float) (i % cols * cw), y = (float) (i / cols * ch);
                    pb::drawModuleChip (g, info.id, info.family, { x + 20.0f, y + 14.0f, 96.0f, 96.0f });
                    pb::drawModuleChip (g, info.id, info.family, { x + 136.0f, y + 50.0f, 22.0f, 22.0f });
                    g.setColour (juce::Colours::white);
                    g.setFont (juce::Font (juce::FontOptions (14.0f)));
                    g.drawText (juce::String (juce::CharPointer_UTF8 (info.name)), (int) x + 10, (int) y + 116, cw - 20, 22, juce::Justification::centredLeft);
                }
            }
            file.deleteFile();
            juce::FileOutputStream stream (file);
            const bool ok = stream.openedOk() && juce::PNGImageFormat().writeImageToStream (img, stream);
            setApplicationReturnValue (ok ? 0 : 1);
            quit();
            return;
        }

        if (commandLine.contains ("--plugintest"))
        {
            const auto args = juce::StringArray::fromTokens (commandLine, true);
            const int at = args.indexOf ("--plugintest");
            juce::String report;
            const bool ok = at >= 0 && at + 1 < args.size() && pb::runPluginTest (args[at + 1].unquoted(), report);
            juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("plugintest.txt").replaceWithText (report);
            setApplicationReturnValue (ok ? 0 : 1);
            quit();
            return;
        }

        if (commandLine.contains ("--selftest"))
        {
            juce::String report;
            const bool ok = pb::runSelfTest (report);
            juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                .getSiblingFile ("selftest.txt").replaceWithText (report);
            setApplicationReturnValue (ok ? 0 : 1);
            quit();
            return;
        }

        if (commandLine.contains ("--devprobe"))
        {
            // Teste l'ouverture de chaque appareil comme "entree/sortie supplementaire" (silence uniquement, rien n'est emis).
            juce::AudioDeviceManager dm;
            dm.initialise (16, 16, nullptr, true);
            auto& hub = pb::Hub::get();
            hub.scanDevices (dm);

            juce::String report;
            report << "Pilote : " << (dm.getCurrentDeviceTypeObject() != nullptr ? dm.getCurrentDeviceTypeObject()->getTypeName() : "aucun") << "\n";
            for (int pass = 0; pass < 2; ++pass)
            {
                const bool input = pass == 0;
                for (auto& name : (input ? hub.inputNames : hub.outputNames))
                {
                    auto* e = hub.acquire (name, input);
                    const bool ok = e != nullptr && hub.open (*e, dm);
                    if (ok)
                        juce::Thread::sleep (700);
                    report << (input ? "ENTREE  " : "SORTIE  ") << name << " : "
                           << (ok ? "ouvert, " + juce::String (e->numCh.load()) + " canaux, " + juce::String (juce::roundToInt (e->deviceRate.load())) + " Hz, file "
                                        + juce::String ((int) e->ring.getFill()) + " images"
                                  : "ECHEC (" + (e != nullptr ? e->error : juce::String ("?")) + ")") << "\n";
                    if (e != nullptr)
                        hub.close (*e);
                }
            }
            juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("devices.txt").replaceWithText (report);
            quit();
            return;
        }

        if (commandLine.contains ("--snapshot"))
        {
            // Mode test : dessine la fenetre (avec un circuit de demo) dans un PNG, sans rien ecrire dans les reglages.
            // Usage : --snapshot fichier.png [indice_theme] [indice_taille]
            pb::testMode() = true;
            const auto args = juce::StringArray::fromTokens (commandLine, true);
            const int at = args.indexOf ("--snapshot");
            const juce::File outFile (args[at + 1].unquoted());
            pb::currentThemeIndex() = juce::jlimit (0, (int) pb::allThemes().size() - 1, args[at + 2].getIntValue());
            pb::currentSizeIndex() = juce::jlimit (0, (int) pb::allMetrics().size() - 1, args.size() > at + 3 ? args[at + 3].getIntValue() : 1);

            if (args.contains ("--lang") && args[args.indexOf ("--lang") + 1] == "fr")
                pb::currentLanguage() = pb::Language::french;

            // options des cables : cable <forme 0-2> <epaisseur 0-2> <couleur 0-2>
            if (args.contains ("cable"))
            {
                const int c = args.indexOf ("cable");
                pb::uiOptions().cableShape = juce::jlimit (0, 2, args[c + 1].getIntValue());
                pb::uiOptions().cableWidth = juce::jlimit (0, 2, args[c + 2].getIntValue());
                pb::uiOptions().cableColour = juce::jlimit (0, 2, args[c + 3].getIntValue());
            }

            snapshotComponent = std::make_unique<pb::MainComponent>();
            const bool dynDemo = args.contains ("dyn"), guideDemo = args.contains ("guide");
            if (args.contains ("plug")) snapshotComponent->buildPluginDemo (args[args.indexOf ("plug") + 1].unquoted());
            else if (args.contains ("fx")) snapshotComponent->buildEffectsDemo();
            else if (dynDemo) snapshotComponent->buildDynamicsDemo(); else snapshotComponent->buildDemoCircuit();
            snapshotComponent->setSize (1280, 760);
            if (args.contains ("tpl"))
                snapshotComponent->showTemplateDemo (args[args.indexOf ("tpl") + 1].getIntValue());
            if (args.contains ("sound"))
                snapshotComponent->showDemoSound (0.35f);
            if (args.contains ("settings"))
            {
                optionsContent = std::make_unique<pb::SettingsContent> (pb::SettingsHost());
                optionsContent->setSize (820, 640);
                optionsContent->showSection (args[args.indexOf ("settings") + 1].getIntValue());
            }
            if (args.contains ("folders"))
                snapshotComponent->openModuleFolders();
            if (args.contains ("offdemo"))
                snapshotComponent->showBypassDemo();
            if ((dynDemo || args.contains ("fx")) && args.size() > at + 5 && args[at + 5].containsOnly ("0123456789."))
                snapshotComponent->setDemoView (args[at + 5].getFloatValue());
            else if (args.size() > at + 4 && ! dynDemo && ! guideDemo && ! args.contains ("tpl") && ! args.contains ("fx") && ! args.contains ("plug"))
                snapshotComponent->setDemoView (args[at + 4].getFloatValue());
            if (guideDemo)
            {
                guideContent = std::make_unique<pb::HelpContent>();
                guideContent->setSize (1000, 760);
                guideContent->select (args[args.indexOf ("guide") + 1]);
            }

            if (args.contains ("pluginsettings"))
            {
                auto& host = pb::PluginHost::get();
                host.folders.add ("C:\\Program Files\\Common Files\\VST3");
                host.folders.add ("D:\\Mes plugins\\Dossier introuvable");
                host.addLog (pb::fr ("Scan terminé : ") + "12" + pb::fr (" analysés, ") + "30" + pb::fr (" déjà à jour, ") + "1" + pb::fr (" en échec (") + "43" + pb::fr (" fichiers)"));
                host.addLog (juce::String (juce::CharPointer_UTF8 ("\xe2\x9c\x97 ")) + "Broken Synth : plantage ou lecture impossible");
                host.failed.add ("C:\\Program Files\\Common Files\\VST3\\Broken Synth.vst3");
                settingsContent = std::make_unique<pb::PluginSettingsContent>();
                settingsContent->setSize (640, 560);
            }

            juce::Timer::callAfterDelay (900, [this, outFile]
            {
                auto image = optionsContent != nullptr ? optionsContent->createComponentSnapshot (optionsContent->getLocalBounds())
                           : settingsContent != nullptr ? settingsContent->createComponentSnapshot (settingsContent->getLocalBounds())
                           : guideContent != nullptr ? guideContent->createComponentSnapshot (guideContent->getLocalBounds())
                                                     : snapshotComponent->createComponentSnapshot (snapshotComponent->getLocalBounds());
                juce::PNGImageFormat png;
                outFile.deleteFile();
                juce::FileOutputStream stream (outFile);
                if (stream.openedOk())
                    png.writeImageToStream (image, stream);
                quit();
            });
            return;
        }

        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        guideContent = nullptr;
        settingsContent = nullptr;
        optionsContent = nullptr;
        snapshotComponent = nullptr;
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override { quit(); }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, juce::Colour (0xff202227), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new pb::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (1000, 580, 4000, 3000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            if (auto* peer = getPeer())
                peer->setIcon (pb::makeAppIcon (64));
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<pb::MainComponent> snapshotComponent;
    std::unique_ptr<pb::HelpContent> guideContent;
    std::unique_ptr<pb::PluginSettingsContent> settingsContent;
    std::unique_ptr<pb::SettingsContent> optionsContent;
};

START_JUCE_APPLICATION (PatchbayApplication)

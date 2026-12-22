#pragma once

#include "PluginHost.h"
#include "Look.h"

// Fenetre "Plugins VST3" : dossiers a scanner, scan, resultat. Les plugins trouves apparaissent dans le panneau de gauche,
// ranges par categorie. Le scan se fait en arriere-plan, plugin par plugin, dans un petit processus separe :
// un plugin qui plante ou se bloque est simplement mis de cote.

namespace pb
{
class PluginSettingsContent : public juce::Component, private juce::ListBoxModel
{
public:
    PluginSettingsContent()
    {
        for (auto* b : { &addButton, &removeButton, &scanButton, &rescanButton, &standardButton })
            addAndMakeVisible (*b);
        for (auto* l : { &title, &hint, &statusLabel, &countLabel })
            addAndMakeVisible (*l);
        addAndMakeVisible (folderList);
        addAndMakeVisible (log);

        title.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
        hint.setFont (juce::Font (juce::FontOptions (12.5f)));
        hint.setJustificationType (juce::Justification::topLeft);
        statusLabel.setFont (juce::Font (juce::FontOptions (12.5f)));
        countLabel.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        countLabel.setJustificationType (juce::Justification::centredRight);

        folderList.setModel (this);
        folderList.setRowHeight (28);
        folderList.setOutlineThickness (1);

        log.setMultiLine (true);
        log.setReadOnly (true);
        log.setScrollbarsShown (true);
        log.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)));

        addButton.onClick = [this] { chooseFolder(); };
        removeButton.onClick = [this]
        {
            PluginHost::get().removeFolder (folderList.getSelectedRow());
            folderList.updateContent();
            folderList.deselectAllRows();
            refresh();
        };
        scanButton.onClick = [] { PluginHost::get().startScan (false); };
        rescanButton.onClick = [] { PluginHost::get().startScan (true); };
        standardButton.onClick = [this]
        {
            addFolder (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                           .getChildFile ("Common Files").getChildFile ("VST3").getFullPathName());
        };

        auto& host = PluginHost::get();
        host.onScanChanged = [this] { refresh(); };
        refreshTexts();
        refresh();
        setSize (640, 560);
    }

    ~PluginSettingsContent() override
    {
        PluginHost::get().onScanChanged = nullptr;
    }

    void refreshTexts()
    {
        title.setText (fr ("Plugins VST3"), juce::dontSendNotification);
        hint.setText (fr ("Choisis un dossier qui contient tes plugins (par exemple C:\\Program Files\\Common Files\\VST3). Le logiciel le scanne en arrière-plan, "
                          "puis les plugins apparaissent tout seuls dans le panneau de gauche, rangés par catégorie. Au démarrage, seuls les plugins nouveaux ou modifiés sont relus."),
                      juce::dontSendNotification);
        addButton.setButtonText (fr ("Ajouter un dossier…"));
        removeButton.setButtonText (fr ("Retirer"));
        scanButton.setButtonText (fr ("Scanner maintenant"));
        rescanButton.setButtonText (fr ("Tout rescanner"));
        standardButton.setButtonText (fr ("Dossier VST3 standard"));
        rescanButton.setTooltip (fr ("Relit tous les plugins, y compris ceux qui avaient échoué"));
        standardButton.setTooltip (fr ("Ajoute C:\\Program Files\\Common Files\\VST3"));
        for (auto* c : { &addButton, &removeButton, &scanButton, &rescanButton, &standardButton })
            c->setColour (juce::TextButton::buttonColourId, theme().panel);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme().window);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (18, 14);
        title.setBounds (b.removeFromTop (28));
        hint.setBounds (b.removeFromTop (58));
        b.removeFromTop (6);

        auto row = b.removeFromTop (30);
        addButton.setBounds (row.removeFromLeft (150));       row.removeFromLeft (8);
        standardButton.setBounds (row.removeFromLeft (170));  row.removeFromLeft (8);
        removeButton.setBounds (row.removeFromLeft (90));

        b.removeFromTop (8);
        folderList.setBounds (b.removeFromTop (110));
        b.removeFromTop (10);

        row = b.removeFromTop (30);
        scanButton.setBounds (row.removeFromLeft (170));      row.removeFromLeft (8);
        rescanButton.setBounds (row.removeFromLeft (150));    row.removeFromLeft (8);
        countLabel.setBounds (row);

        b.removeFromTop (6);
        statusLabel.setBounds (b.removeFromTop (22));
        b.removeFromTop (4);
        log.setBounds (b);
    }

    void refresh()
    {
        auto& host = PluginHost::get();
        folderList.updateContent();
        folderList.repaint();
        removeButton.setEnabled (folderList.getSelectedRow() >= 0);
        scanButton.setEnabled (! host.scanning && host.folders.size() > 0);
        rescanButton.setEnabled (! host.scanning && host.folders.size() > 0);

        statusLabel.setText (host.scanning ? fr ("Scan en cours… ") + host.progress : juce::String(), juce::dontSendNotification);
        countLabel.setText (juce::String ((int) host.plugins().size()) + fr (" plugins disponibles"), juce::dontSendNotification);

        juce::String text;
        for (int i = host.log.size() - 1; i >= 0; --i)
            text << host.log[i] << "\n";
        if (host.failed.size() > 0)
        {
            text << "\n" << fr ("Mis de côté (ils ont planté ou se sont bloqués ; « Tout rescanner » réessaie) :") << "\n";
            for (auto& f : host.failed)
                text << "  " << juce::File (f).getFileName() << "\n";
        }
        if (text != log.getText())
            log.setText (text, false);
    }

private:
    void addFolder (const juce::String& path)
    {
        auto& host = PluginHost::get();
        if (path.isEmpty() || ! juce::File (path).isDirectory())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Dossier introuvable"),
                                                    fr ("Ce dossier n'existe pas sur cet ordinateur."));
            return;
        }
        host.addFolder (path);
        refresh();
        host.startScan (false);        // le scan démarre tout de suite : les plugins arrivent seuls
    }

    void chooseFolder()
    {
        chooser = std::make_shared<juce::FileChooser> (fr ("Choisis un dossier de plugins"),
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe = juce::Component::SafePointer<PluginSettingsContent> (this), c = chooser] (const juce::FileChooser& fc)
                              {
                                  if (safe != nullptr && fc.getResult() != juce::File())
                                      safe->addFolder (fc.getResult().getFullPathName());
                              });
    }

    // ListBoxModel
    int getNumRows() override { return PluginHost::get().folders.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        const auto& t = theme();
        if (selected)
        {
            g.setColour (t.accent.withAlpha (0.18f));
            g.fillRect (0, 0, w, h);
        }
        if (row >= 0 && row < PluginHost::get().folders.size())
        {
            const auto path = PluginHost::get().folders[row];
            g.setColour (juce::File (path).isDirectory() ? t.text : t.meterHot);
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawText (path + (juce::File (path).isDirectory() ? juce::String() : fr (" (introuvable)")), 10, 0, w - 20, h,
                        juce::Justification::centredLeft, true);
        }
    }

    void selectedRowsChanged (int) override { removeButton.setEnabled (folderList.getSelectedRow() >= 0); }

    juce::Label title, hint, statusLabel, countLabel;
    juce::TextButton addButton, removeButton, scanButton, rescanButton, standardButton;
    juce::ListBox folderList;
    juce::TextEditor log;
    std::shared_ptr<juce::FileChooser> chooser;
};

class PluginSettingsWindow : public juce::DocumentWindow
{
public:
    PluginSettingsWindow() : DocumentWindow (fr ("Plugins VST3"), theme().window, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new PluginSettingsContent(), true);
        setResizable (true, false);
        setResizeLimits (520, 460, 1200, 900);
        centreWithSize (getWidth(), getHeight());
    }

    void closeButtonPressed() override { setVisible (false); }

    void showWindow()
    {
        setBackgroundColour (theme().window);
        setName (fr ("Plugins VST3"));
        if (auto* c = dynamic_cast<PluginSettingsContent*> (getContentComponent()))
        {
            c->refreshTexts();
            c->refresh();
        }
        setVisible (true);
        toFront (true);
    }
};

} // namespace pb

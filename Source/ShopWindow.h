#pragma once

#include "Shop.h"
#include "Look.h"
#include "ModuleIcons.h"

// Page "Boutique" : liste, recherche, installation. Les telechargements se font dans un fil a part.

namespace pb
{
struct ShopHost
{
    std::shared_ptr<ShopSource> source;
    bool wait = false;                                              // controles : tout se fait sur place, sans fil a part
    std::function<void (const juce::String& name)> onInstalled;
    std::function<void()> onPublish;
    std::function<void (const juce::URL&)> openPage = [] (const juce::URL& u) { u.launchInDefaultBrowser(); };
};

class ShopContent : public juce::Component, private juce::ListBoxModel
{
public:
    explicit ShopContent (ShopHost h) : host (std::move (h))
    {
        search.setFont (juce::Font (juce::FontOptions (14.0f)));
        search.setIndents (12, 7);
        search.onTextChange = [this] { filter(); };
        sort.onChange = [this] { filter(); };
        refreshButton.onClick = [this] { load(); };
        publishButton.onClick = [this] { if (host.onPublish) host.onPublish(); };
        publishButton.getProperties().set ("primary", true);
        list.setModel (this);
        list.setRowHeight (rowH);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        for (auto* c : std::initializer_list<juce::Component*> { &search, &sort, &refreshButton, &publishButton, &list })
            addAndMakeVisible (c);
        refreshLanguage();
    }

    ~ShopContent() override
    {
        host.source->cancel();
        pool.removeAllJobs (true, 20000);
        list.setModel (nullptr);
    }

    void refreshLanguage()
    {
        const int kept = juce::jmax (1, sort.getSelectedId());
        sort.clear (juce::dontSendNotification);
        sort.addItem (fr ("Plus récents"), 1);
        sort.addItem (fr ("Par nom"), 2);
        sort.setSelectedId (kept, juce::dontSendNotification);
        refreshButton.setButtonText (fr ("Actualiser"));
        publishButton.setButtonText (fr ("Publier un module…"));
        refreshTheme();
        filter();
    }

    void refreshTheme()
    {
        search.setTextToShowWhenEmpty (fr ("Chercher dans la boutique"), theme().textDim);
        repaint();
    }

    // La fenetre vient d'etre ouverte : la liste n'est redemandee que si elle a plus de cinq minutes.
    void opened()
    {
        if (! busy && (! loadedOnce || juce::Time::getMillisecondCounter() - loadedAt > 300000u))
            load();
        else
            filter();
    }

    void load()
    {
        if (busy)
            return;
        setBusy (true, fr ("Chargement de la boutique…"));
        auto data = std::make_shared<juce::MemoryBlock>();
        auto parsed = std::make_shared<ShopIndex>();
        run ([data, parsed, s = host.source]
             {
                 const auto r = s->fetch ("index.json", shop::maxIndexBytes, *data);
                 if (r == ShopSource::done)
                     *parsed = shop::parseIndex (*data);
                 return r;
             },
             [this, data, parsed] (ShopSource::Result r)
             {
                 setBusy (false, {});
                 if (parsed->ok)
                 {
                     index = std::move (*parsed);
                     loadedOnce = true;
                     loadedAt = juce::Time::getMillisecondCounter();
                     PbLibrary::get().folder.createDirectory();
                     shop::savedIndexFile().replaceWithData (data->getData(), data->getSize());
                 }
                 else
                 {
                     message = r == ShopSource::notFound ? fr ("La boutique n'est pas encore ouverte.")
                               : r == ShopSource::offline ? fr ("Impossible de joindre la boutique. Vérifie ta connexion à Internet, puis clique sur « Actualiser ».")
                                                          : fr ("La liste de la boutique est abîmée. Réessaie plus tard.");
                     warning = true;
                     juce::MemoryBlock saved;
                     const auto f = shop::savedIndexFile();
                     if (index.items.empty() && r == ShopSource::offline && f.existsAsFile() && f.getSize() <= shop::maxIndexBytes && f.loadFileAsData (saved))
                         index = shop::parseIndex (saved);
                     if (! index.items.empty())
                         message << " " << fr ("Voici la dernière liste connue.");
                 }
                 filter();
             });
    }

    void install (const ShopItem& item)
    {
        if (busy)
            return;
        setBusy (true, fr ("Installation : ") + item.name + "…");
        auto data = std::make_shared<juce::MemoryBlock>();
        run ([data, item, s = host.source] { return s->fetch (item.path(), pbm::maxFileBytes, *data); },
             [this, data, item] (ShopSource::Result r)
             {
                 setBusy (false, {});
                 const auto error = r == ShopSource::done ? shop::install (item, *data)
                                    : r == ShopSource::offline ? fr ("Impossible de joindre la boutique. Vérifie ta connexion à Internet, puis clique sur « Actualiser ».")
                                                               : fr ("Ce fichier ne correspond pas à la liste : rien n'a été installé. Réessaie dans quelques minutes.");
                 warning = error.isNotEmpty();
                 message = warning ? item.name + " : " + error : fr ("Installé : ") + item.name + fr (". Il est à gauche, dans le dossier « Boutique et partagés ».");
                 filter();
                 if (! warning && host.onInstalled)
                     host.onInstalled (item.name);
             });
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.window);
        g.setColour (t.text);
        g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
        g.drawText (fr ("Boutique de modules"), 24, 14, 360, 30, juce::Justification::centredLeft);
        g.setColour (t.textDim);
        g.setFont (juce::Font (juce::FontOptions (12.5f)));
        g.drawFittedText (fr ("Des modules gratuits créés par les utilisateurs. Aucun compte n'est nécessaire pour les installer."), 24, 44, getWidth() - 48, 20, juce::Justification::centredLeft, 1);

        if (gone.isNotEmpty())
        {
            const juce::Rectangle<int> r (24, listTop(), getWidth() - 48, goneH - 8);
            g.setColour (t.meterHot.withAlpha (0.16f));
            g.fillRoundedRectangle (r.toFloat(), 8.0f);
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (12.5f)));
            g.drawFittedText (gone, r.reduced (12, 2), juce::Justification::centredLeft, 2);
        }
        if (shown.empty() && ! busy)
        {
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            const auto text = index.items.empty() ? (loadedOnce ? fr ("La boutique est vide pour l'instant. Publie le premier module !") : juce::String())
                                                  : fr ("Aucun module ne correspond à ta recherche.");
            g.drawFittedText (text, list.getBounds().reduced (40), juce::Justification::centred, 3);
        }

        g.setColour (warning ? t.meterHot : t.textDim);
        g.setFont (juce::Font (juce::FontOptions (12.5f)));
        const auto bottom = message.isNotEmpty() ? message
                            : juce::String (shown.size()) + " " + (shown.size() > 1 ? fr ("modules") : fr ("module")) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))
                                  + fr ("Patchbay ne contacte GitHub que lorsque cette page est ouverte.");
        g.drawFittedText (bottom, 24, getHeight() - 42, getWidth() - 48, 34, juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto top = juce::Rectangle<int> (24, 74, getWidth() - 48, 32);
        publishButton.setBounds (top.removeFromRight (170));      top.removeFromRight (8);
        refreshButton.setBounds (top.removeFromRight (100));      top.removeFromRight (8);
        sort.setBounds (top.removeFromRight (130));               top.removeFromRight (8);
        search.setBounds (top);
        list.setBounds (juce::Rectangle<int> (16, listTop() + (gone.isNotEmpty() ? goneH : 0), getWidth() - 32, 0).withBottom (getHeight() - 46));
    }

    // Pour les controles.
    int numShown() const { return (int) shown.size(); }
    juce::String nameAt (int i) const { return shown[(size_t) i].name; }
    const ShopItem& itemAt (int i) const { return shown[(size_t) i]; }
    juce::String getMessage() const { return message; }
    juce::String getRemovedText() const { return gone; }
    bool isWarning() const { return warning; }
    bool isBusy() const { return busy; }
    void setSearch (const juce::String& s) { search.setText (s, false); filter(); }
    void setSort (int id) { sort.setSelectedId (id, juce::dontSendNotification); filter(); }

private:
    static constexpr int rowH = 98, goneH = 46;
    static int listTop() { return 118; }

    class Row : public juce::Component
    {
    public:
        explicit Row (ShopContent& o) : owner (o)
        {
            action.onClick = [this] { owner.install (item); };
            report.onClick = [this] { owner.host.openPage (shop::reportPage (item)); };
            addAndMakeVisible (action);
            addAndMakeVisible (report);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void set (const ShopItem& i, shop::State s, bool busy)
        {
            item = i;
            action.setButtonText (s == shop::State::available ? fr ("Installer") : s == shop::State::update ? fr ("Mettre à jour") : fr ("Installé"));
            action.setEnabled (s != shop::State::installed && ! busy);
            action.getProperties().set ("primary", s != shop::State::installed);
            report.setButtonText (fr ("Signaler…"));
            setTitle (i.name);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto& t = theme();
            const auto r = getLocalBounds().reduced (8, 4).toFloat();
            g.setColour (isMouseOver (true) ? t.panel.brighter (0.06f) : t.panel);
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (t.text.withAlpha (0.08f));
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            drawModuleChip (g, item.icon, Family::fx, { r.getX() + 14.0f, r.getY() + 16.0f, 44.0f, 44.0f }, item.colour);

            const int x = (int) r.getX() + 72, w = action.getX() - x - 14, y = (int) r.getY();
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
            g.drawText (item.name, x, y + 8, w, 20, juce::Justification::centredLeft, true);
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
            g.drawText (fr ("par ") + item.author + dot + "v" + item.version + dot + item.licence + (item.date.isNotEmpty() ? dot + item.date : juce::String()), x, y + 28, w, 17, juce::Justification::centredLeft, true);
            g.setColour (t.text.withAlpha (0.85f));
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawFittedText (item.description.replaceCharacter ('\n', ' '), x, y + 46, w, 36, juce::Justification::topLeft, 2, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 4).reduced (12, 12).removeFromRight (124);
            action.setBounds (r.removeFromTop (32));
            r.removeFromTop (6);
            report.setBounds (r.removeFromTop (26));
        }

        // clic sur la fiche : la description en entier
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, item.name,
                    fr ("Auteur : ") + item.author + "\n" + fr ("Compte GitHub : ") + item.account + "\n" + fr ("Version : ") + item.version + "\n" + fr ("Licence : ") + item.licence
                        + "\n\n" + item.description, {}, this);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }

    private:
        ShopContent& owner;
        ShopItem item;
        juce::TextButton action, report;
    };

    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override
    {
        std::unique_ptr<juce::Component> old (existing);
        if (! juce::isPositiveAndBelow (row, (int) shown.size()))
            return nullptr;
        if (dynamic_cast<Row*> (old.get()) == nullptr)
            old = std::make_unique<Row> (*this);
        static_cast<Row*> (old.get())->set (shown[(size_t) row], shop::stateOf (shown[(size_t) row], installed), busy);
        return old.release();
    }

    void filter()
    {
        installed = shop::loadInstalled();
        const auto text = search.getText().trim();
        shown.clear();
        for (auto& i : index.items)
            if (text.isEmpty() || i.name.containsIgnoreCase (text) || i.author.containsIgnoreCase (text) || i.description.containsIgnoreCase (text))
                shown.push_back (i);
        const bool byName = sort.getSelectedId() == 2;
        std::stable_sort (shown.begin(), shown.end(), [byName] (const ShopItem& a, const ShopItem& b)
        {
            if (! byName && a.date != b.date)
                return a.date > b.date;
            return a.name.compareNatural (b.name) < 0;
        });

        juce::StringArray names;
        for (auto& [id, name] : index.removed)
            if (installed.count (id) > 0)
                names.add (name);
        gone = names.isEmpty() ? juce::String()
                               : fr ("Retiré de la boutique : ") + names.joinIntoString (", ") + fr (". Tu peux le garder, ou l'enlever avec un clic droit dans le panneau de gauche.");
        resized();
        list.updateContent();
        list.repaint();
        repaint();
    }

    void setBusy (bool b, const juce::String& text)
    {
        busy = b;
        message = text;
        warning = false;
        refreshButton.setEnabled (! b);
        list.updateContent();
        repaint();
    }

    // Travail dans un fil a part, puis suite dans le fil de l'interface (jamais si la page a ete fermee entre-temps).
    void run (std::function<ShopSource::Result()> work, std::function<void (ShopSource::Result)> then)
    {
        if (host.wait)
        {
            then (work());
            return;
        }
        pool.addJob ([safe = juce::Component::SafePointer<ShopContent> (this), work = std::move (work), then = std::move (then)]
        {
            const auto r = work();
            juce::MessageManager::callAsync ([safe, then, r] { if (safe.getComponent() != nullptr) then (r); });
        });
    }

    ShopHost host;
    ShopIndex index;
    std::vector<ShopItem> shown;
    std::map<juce::String, shop::Installed> installed;
    juce::TextEditor search;
    juce::ComboBox sort;
    juce::TextButton refreshButton, publishButton;
    juce::ListBox list;
    juce::String message, gone;
    bool busy = false, warning = false, loadedOnce = false;
    juce::uint32 loadedAt = 0;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1) };
};

class ShopWindow : public juce::DocumentWindow
{
public:
    explicit ShopWindow (ShopHost host)
        : DocumentWindow (fr ("Boutique de modules"), theme().window, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new ShopContent (std::move (host)), false);
        setResizable (true, true);
        setResizeLimits (680, 420, 1500, 1300);
        centreWithSize (860, 660);
    }

    void closeButtonPressed() override { setVisible (false); }
    ShopContent& content() { return *dynamic_cast<ShopContent*> (getContentComponent()); }

    void showWindow()
    {
        setVisible (true);
        toFront (true);
        content().opened();
    }

    void refreshTheme()
    {
        setBackgroundColour (theme().window);
        sendLookAndFeelChange();
        content().refreshTheme();
    }
};
} // namespace pb

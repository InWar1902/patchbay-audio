#pragma once

#include "Catalogue.h"
#include "Look.h"
#include "ModuleIcons.h"
#include "PluginHost.h"
#include "ModuleFile.h"

// Menus d'ajout de modules : un dossier par categorie, ouvert en passant la souris dessus et referme en sortant.

namespace pb
{
// Petit dessin a gauche d'une ligne de menu.
inline std::unique_ptr<juce::Drawable> menuIcon (const std::function<void (juce::Graphics&, juce::Rectangle<float>)>& paint)
{
    juce::Image img (juce::Image::ARGB, 54, 54, true, juce::SoftwareImageType());      // 3 fois la taille affichee : net sur tous les ecrans
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (3.0f));
        paint (g, { 0.0f, 0.0f, 18.0f, 18.0f });
    }
    return std::make_unique<juce::DrawableImage> (img);
}

inline std::unique_ptr<juce::Drawable> folderIcon (Family f)
{
    return menuIcon ([f] (juce::Graphics& g, juce::Rectangle<float>)
    {
        g.setColour (familyColour (f).withAlpha (0.9f));
        g.fillRoundedRectangle (1.0f, 5.0f, 16.0f, 10.0f, 2.5f);
        g.fillRoundedRectangle (1.0f, 2.8f, 7.0f, 5.0f, 1.8f);
    });
}

inline std::unique_ptr<juce::Drawable> moduleMenuIcon (const juce::String& kind, Family f, juce::Colour custom = {})
{
    return menuIcon ([&] (juce::Graphics& g, juce::Rectangle<float> r) { drawModuleChip (g, kind, f, r, custom); });
}

inline void addFolder (juce::PopupMenu& parent, const juce::String& name, const juce::PopupMenu& content, Family f)
{
    parent.addSubMenu (name, content, true, folderIcon (f));
}

// Remplit un menu "ajouter un module". Identifiants : base + position dans le catalogue, les modules crees, les plugins.
inline void fillAddMenu (juce::PopupMenu& menu, int moduleBase, int createdBase, int pluginBase)
{
    for (int cat = 0; cat < numCategories; ++cat)
    {
        juce::PopupMenu folder;
        auto family = Family::tools;
        const auto ids = modulesInCategory (cat);
        for (int i : ids)
        {
            const auto& info = catalogue()[(size_t) i];
            folder.addItem (moduleBase + i, fr (info.name), true, false, moduleMenuIcon (info.id, info.family));
        }
        if (! ids.empty())
            family = catalogue()[(size_t) ids.front()].family;
        addFolder (menu, fr (categoryNames()[cat]), folder, family);
    }
    menu.addSeparator();

    const auto& made = PbLibrary::get().entries();
    for (bool shared : { false, true })
    {
        juce::PopupMenu folder;
        for (int i = 0; i < (int) made.size(); ++i)
            if (made[(size_t) i].shared == shared)
                folder.addItem (createdBase + i, made[(size_t) i].module.name, true, false,
                                moduleMenuIcon (made[(size_t) i].module.icon, Family::fx, made[(size_t) i].module.colour));
        if (folder.getNumItems() > 0)
            addFolder (menu, shared ? fr ("Boutique et partagés") : fr ("Mes modules"), folder, shared ? Family::tools : Family::fx);
    }

    // plugins : un dossier, avec un dossier par categorie dedans
    const auto& plugins = PluginHost::get().plugins();
    juce::PopupMenu all, sub;
    juce::String current;
    auto flush = [&]
    {
        if (current.isNotEmpty())
            addFolder (all, current, sub, Family::plugin);
        sub = juce::PopupMenu();
    };
    for (int i = 0; i < (int) plugins.size(); ++i)
    {
        const auto cat = fr (pluginCategoryKey (plugins[(size_t) i]).toRawUTF8());
        if (cat != current)
        {
            flush();
            current = cat;
        }
        sub.addItem (pluginBase + i, plugins[(size_t) i].name);
    }
    flush();
    if (plugins.empty())
        all.addItem (-1, fr ("Aucun plugin pour l'instant : menu Audio > Plugins VST3…"), false);
    addFolder (menu, "Plugins", all, Family::plugin);
}

//==============================================================================
// Un dossier de menu reste normalement ouvert quand la souris quitte le menu. Ici il se referme apres un court instant ;
// le menu principal, lui, reste a l'ecran (un clic ailleurs le ferme).
class MenuAutoClose : private juce::Timer
{
public:
    static constexpr juce::uint32 delayMs = 300;             // le temps de passer en biais d'un menu a l'autre

    void start() { startTimer (40); }

    // Les menus ouverts, du dernier dossier au menu principal.
    static std::vector<juce::Component*> openMenus()
    {
        std::vector<juce::Component*> v;
        for (int i = 0; i < juce::Component::getNumCurrentlyModalComponents(); ++i)
            if (auto* c = juce::Component::getCurrentlyModalComponent (i))
                if (c->getName() == "menu")                  // nom donne par JUCE a ses fenetres de menu
                    v.push_back (c);
        return v;
    }

    void step (bool mouseOver, juce::uint32 now)
    {
        auto menus = openMenus();
        if (menus.size() < 2)
        {
            wasOver = mouseOver && ! menus.empty();
            leftAt = now;
            return;
        }
        if (mouseOver)
        {
            wasOver = true;
            leftAt = now;
        }
        else if (wasOver && now - leftAt >= delayMs)         // wasOver : un dossier ouvert au clavier n'est jamais ferme par surprise
        {
            wasOver = false;
            for (size_t n = menus.size(); n > 1; --n)        // fleche gauche = refermer un dossier, sans toucher au menu principal
            {
                const auto open = openMenus();
                if (open.size() < 2)
                    break;
                open.front()->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
            }
        }
    }

private:
    void timerCallback() override
    {
        if (juce::Component::getNumCurrentlyModalComponents() == 0)
        {
            wasOver = false;
            return;
        }
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition();
        bool over = false;
        for (auto* m : openMenus())
            over = over || (m->isVisible() && m->getLocalBounds().toFloat().expanded (4.0f).contains (m->getLocalPoint (nullptr, mouse)));
        step (over, juce::Time::getMillisecondCounter());
    }

    bool wasOver = false;
    juce::uint32 leftAt = 0;
};

} // namespace pb

#pragma once

#include "Circuit.h"
#include "Look.h"
#include "ModuleIcons.h"
#include "Cables.h"
#include <map>
#include <set>
#include "PresetIO.h"
#include "MenuFolders.h"
#include <optional>

// Editeur visuel du circuit : modules (boites), prises, cables, zoom, deplacement, mini-carte.
//
// Coordonnees : "monde" = coordonnees stockees dans le circuit. Le composant "content" contient les boites ;
// il est transforme (zoom + decalage) et son origine locale est decalee de kOrigin pour autoriser les
// coordonnees negatives.

namespace pb
{
inline constexpr int kOrigin = 10000;

inline int snap8 (int v) { return (int) std::lround (v / 8.0) * 8; }

// Niveau du son a la sortie de chaque module. Un traitement eteint (ou le bypass general) laisse passer le son sans le mesurer :
// on reprend alors le niveau de ce qui y entre.
inline std::map<juce::uint32, float> cableLevels (const Graph& graph, const std::function<float (Graph::NodeID)>& measured)
{
    std::map<juce::uint32, float> levels;
    const auto connections = graph.getConnections();

    std::function<float (Graph::NodeID)> levelOf = [&] (Graph::NodeID id) -> float
    {
        if (const auto it = levels.find (id.uid); it != levels.end())
            return it->second;
        levels[id.uid] = 0.0f;

        float v = 0.0f;
        if (auto n = graph.getNodeForId (id))
        {
            auto* m = dynamic_cast<ModuleBase*> (n->getProcessor());
            if (! n->isBypassed())
                v = measured (id);
            else if (m != nullptr && m->getRole() == Role::effect)
                for (auto& c : connections)
                    if (c.destination.nodeID == id)
                        v = juce::jmax (v, levelOf (c.source.nodeID));
        }
        return levels[id.uid] = v;
    };

    for (auto* n : graph.getNodes())
        levelOf (n->nodeID);
    return levels;
}

struct MapView
{
    float scale = 1.0f;
    juce::Point<float> origin;
    juce::Point<float> toMap (juce::Point<float> w) const { return origin + w * scale; }
    juce::Point<float> toWorld (juce::Point<float> m) const { return (m - origin) / scale; }
};

class GraphCanvas;

//==============================================================================
class NodeComponent : public juce::Component
{
public:
    NodeComponent (GraphCanvas& c, Graph::Node::Ptr n);

    void refreshLayout();
    void tick();
    void setSelected (bool s) { if (selected != s) { selected = s; repaint(); } }
    void showPresetMenu();
    void updateBypassLook();
    float getSelectionAmount() const { return selAmt; }
    juce::Rectangle<float> bodyRect() const { return getBounds().toFloat().reduced ((float) pad, 0.0f); }
    bool hitPort (juce::Point<float> p, bool& isOutput, int& channel) const;
    juce::Point<float> portPos (bool isOutput, int channel) const;
    juce::Rectangle<float> worldRect() const;
    Family getFamily() const { return family; }
    juce::Colour getColour() const { return colour.isTransparent() ? familyColour (family) : colour; }
    float getShownPeak() const { return shownPeak; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    ModulePanel* getPanel() const { return controls.get(); }

    Graph::Node::Ptr node;

private:
    void showCommunityMenu();

    enum class Mode { none, moving, connecting, panning, resizing };
    static constexpr int pad = 14; // marge pour que les prises ne soient pas coupees

    juce::Rectangle<int> powerZone() const { return { pad + bodyW - 106, 0, 26, metrics().headerH }; }
    juce::Rectangle<int> chevronZone() const { return { pad + bodyW - 28, 0, 28, metrics().headerH }; }
    juce::Rectangle<int> menuZone() const { return { pad + bodyW - 80, 0, 26, metrics().headerH }; }
    juce::Rectangle<int> helpZone() const { return { pad + bodyW - 54, 0, 26, metrics().headerH }; }
    juce::Rectangle<int> resizeZone() const { return { pad + bodyW - 18, getHeight() - 18, 18, 18 }; }
    juce::Point<float> inContent (const juce::MouseEvent& e) const { return e.getEventRelativeTo (getParentComponent()).position; }

    GraphCanvas& canvas;
    ModuleBase* module = nullptr;
    juce::String title;
    Family family = Family::tools;
    juce::Colour colour;                     // couleur choisie par le createur du module (sinon transparent)
    std::unique_ptr<ModulePanel> controls;
    juce::ComponentDragger dragger;
    Mode mode = Mode::none;
    juce::Point<int> dragLast;
    int bodyW = 230, ctrlY = 0, numIn = 0, numOut = 0, resizeStartW = 0;
    float resizeStartX = 0.0f, shownPeak = 0.0f, hoverAmt = 0.0f, selAmt = 0.0f, appearAmt = 1.0f;
    bool shownOff = false;
    bool collapsed = false, selected = false;
};

//==============================================================================
class CanvasContent : public juce::Component
{
public:
    explicit CanvasContent (GraphCanvas& c) : canvas (c) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    GraphCanvas& canvas;
    bool panning = false;
};

//==============================================================================
class MiniMap : public juce::Component
{
public:
    explicit MiniMap (GraphCanvas& c) : canvas (c) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (8.0f); }

    GraphCanvas& canvas;
    MapView dragMap;
};

//==============================================================================
class GraphCanvas : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
{
public:
    explicit GraphCanvas (Graph& g) : graph (g), content (*this), minimap (*this)
    {
        setWantsKeyboardFocus (true);
        content.setBounds (0, 0, 2 * kOrigin, 2 * kOrigin);
        addAndMakeVisible (content);
        addAndMakeVisible (minimap);
        offset = { 80.0f, 80.0f };
        applyView();
        startTimerHz (30);
    }

    ~GraphCanvas() override { stopTimer(); }

    std::function<void()> onViewChanged;
    std::function<void (const juce::String&)> onHelp;   // ouvre le guide sur un module

    enum class ModuleAction { edit, exportFile, explode, addPreset, info };
    std::function<void (Graph::NodeID, ModuleAction)> onModuleAction;                 // menu d'un module cree
    std::function<void (const std::vector<Graph::NodeID>&)> onCreateModule;           // "Creer un module avec ces boites..."

    // --- Contenu -----------------------------------------------------------------
    // Synchronise les boites avec le contenu du graphe audio.
    void rebuild()
    {
        for (int i = nodeComps.size(); --i >= 0;)
            if (graph.getNodeForId (nodeComps[i]->node->nodeID) == nullptr)
                nodeComps.remove (i);

        for (int i = 0; i < graph.getNumNodes(); ++i)
        {
            auto n = graph.getNode (i);
            if (findComp (n->nodeID) == nullptr)
            {
                auto* c = nodeComps.add (new NodeComponent (*this, n));
                content.addAndMakeVisible (c);
                c->setTopLeftPosition (kOrigin + (int) n->properties.getWithDefault ("x", 0),
                                       kOrigin + (int) n->properties.getWithDefault ("y", 0));
            }
        }

        for (auto* c : nodeComps)
            c->refreshLayout();

        if (selectedUid >= 0 && findCompByUid (selectedUid) == nullptr)
            selectedUid = -1;
        for (auto it = selection.begin(); it != selection.end();)
            it = findCompByUid (*it) == nullptr ? selection.erase (it) : std::next (it);
        syncSelection();

        lastSignature = computeSignature();
        content.repaint();
        minimap.repaint();
    }

    void refreshSystemVolume()                       // pour les images de demonstration
    {
        for (auto* c : nodeComps)
            if (auto* p = dynamic_cast<SystemVolumePanel*> (c->getPanel()))
                p->refresh();
    }

    // Apres un changement de theme ou de taille des boites.
    void refreshLayouts()
    {
        for (auto* c : nodeComps)
            c->refreshLayout();
        repaint();
        content.repaint();
        minimap.repaint();
    }

    // Apres un "annuler / refaire" qui n'a change que des reglages ou des positions : replace et redessine les boites.
    void syncFromGraph()
    {
        for (auto* c : nodeComps)
        {
            c->setTopLeftPosition (kOrigin + (int) c->node->properties.getWithDefault ("x", 0),
                                   kOrigin + (int) c->node->properties.getWithDefault ("y", 0));
            c->refreshLayout();
        }
        lastSignature = computeSignature();
        repaint();
        content.repaint();
        minimap.repaint();
    }

    void resetCustomWidths()
    {
        for (int i = 0; i < graph.getNumNodes(); ++i)
            graph.getNode (i)->properties.remove ("w");
        refreshLayouts();
    }

    // Apres un changement d'interrupteur on / off ou du bypass general : applique et redessine les boites.
    void applyBypassAndRefresh()
    {
        applyBypass (graph);
        for (auto* c : nodeComps)
            c->updateBypassLook();
    }

    void addModule (int catalogueIndex, juce::Point<float> world)
    {
        std::unique_ptr<ModuleBase> proc;
        if (catalogueIndex >= communityIndexBase)                  // un module cree
        {
            const auto& mine = PbLibrary::get().entries();
            const int k = catalogueIndex - communityIndexBase;
            if (k >= (int) mine.size())
                return;
            proc = CommunityModule::fromText (mine[(size_t) k].text);
        }
        else if (catalogueIndex >= pluginIndexBase)                // un plugin VST3 de la liste
        {
            const auto& plugins = PluginHost::get().plugins();
            const int k = catalogueIndex - pluginIndexBase;
            if (k < 0 || k >= (int) plugins.size())
                return;
            proc = makePluginModule (plugins[(size_t) k]);
        }
        else
        {
            if (catalogueIndex < 0 || catalogueIndex >= (int) catalogue().size())
                return;
            proc = catalogue()[(size_t) catalogueIndex].create();
        }
        addProcessor (std::move (proc), world);
    }

    Graph::NodeID addProcessor (std::unique_ptr<ModuleBase> proc, juce::Point<float> world)
    {
        auto node = graph.addNode (std::move (proc));
        if (node.get() == nullptr)
            return {};

        node->properties.set ("x", snap8 ((int) world.x));
        node->properties.set ("y", snap8 ((int) world.y));
        rebuild();
        selectNode ((int) node->nodeID.uid);
        return node->nodeID;
    }

    void addModuleAtCentre (int catalogueIndex) { addModule (catalogueIndex, nextCentre()); }
    Graph::NodeID addProcessorAtCentre (std::unique_ptr<ModuleBase> proc) { return addProcessor (std::move (proc), nextCentre()); }

    juce::Point<float> nextCentre()
    {
        const auto centre = screenToWorld (getLocalBounds().toFloat().getCentre());
        const float shift = 24.0f * (float) (addCounter++ % 6);
        return centre + juce::Point<float> (-100.0f + shift, -50.0f + shift);
    }

    void removeNode (Graph::NodeID id)
    {
        graph.removeNode (id);
        rebuild();
    }

    void deleteSelected()
    {
        const auto all = selection;
        for (int uid : all)
            graph.removeNode (Graph::NodeID ((juce::uint32) uid));
        if (! all.empty())
            rebuild();
    }

    void selectNode (int uid)
    {
        selection.clear();
        selectedUid = uid;
        if (uid >= 0)
            selection.insert (uid);
        syncSelection();
    }

    // Ctrl + clic : ajoute ou retire une boite de la selection.
    void toggleSelected (int uid)
    {
        if (selection.erase (uid) > 0)
            selectedUid = selection.empty() ? -1 : *selection.begin();
        else
        {
            selection.insert (uid);
            selectedUid = uid;
        }
        syncSelection();
    }

    bool isSelected (int uid) const { return selection.count (uid) > 0; }
    int getNumSelected() const { return (int) selection.size(); }

    std::vector<Graph::NodeID> getSelectedNodes() const
    {
        std::vector<Graph::NodeID> v;
        for (int uid : selection)
            v.push_back (Graph::NodeID ((juce::uint32) uid));
        return v;
    }

    // Tous les effets relies a cette boite.
    std::vector<Graph::NodeID> chainOf (Graph::NodeID id) const
    {
        std::vector<Graph::NodeID> all;
        for (int i = 0; i < graph.getNumNodes(); ++i)
            all.push_back (graph.getNode (i)->nodeID);
        for (auto& chain : effectChains (graph, all))
            if (std::find (chain.begin(), chain.end(), id) != chain.end())
                return chain;
        return {};
    }

    // Deplacement de toutes les boites choisies en meme temps.
    void moveOthers (const NodeComponent& moved, juce::Point<int> delta)
    {
        for (auto* c : nodeComps)
            if (c != &moved && isSelected ((int) c->node->nodeID.uid))
                c->setTopLeftPosition (c->getPosition() + delta);
    }

    void storePositions()
    {
        for (auto* c : nodeComps)
            if (isSelected ((int) c->node->nodeID.uid))
            {
                const int x = snap8 (c->getX() - kOrigin), y = snap8 (c->getY() - kOrigin);
                c->setTopLeftPosition (kOrigin + x, kOrigin + y);
                c->node->properties.set ("x", x);
                c->node->properties.set ("y", y);
            }
    }

    void showAddMenu (juce::Point<float> world, juce::PopupMenu::Options options = {})
    {
        juce::PopupMenu m;
        fillAddMenu (m, 1, communityIndexBase + 1, pluginIndexBase + 1);

        m.showMenuAsync (options,
                         [safe = juce::Component::SafePointer<GraphCanvas> (this), world] (int r)
                         {
                             if (r > 0 && safe.getComponent() != nullptr)
                                 safe->addModule (r - 1, world);
                         });
    }

    void showAddMenuAtCentre() { showAddMenu (screenToWorld (getLocalBounds().toFloat().getCentre())); }

    // Clic droit sur le fond : menu d'ajout, ou suppression d'un cable.
    void backgroundRightClick (juce::Point<float> contentPos)
    {
        if (auto conn = cableAt (contentPos))
        {
            juce::PopupMenu m;
            m.addItem (1, fr ("Supprimer ce câble"));
            m.showMenuAsync (juce::PopupMenu::Options(),
                             [safe = juce::Component::SafePointer<GraphCanvas> (this), c = *conn] (int r)
                             {
                                 if (r == 1 && safe.getComponent() != nullptr)
                                 {
                                     safe->graph.removeConnection (c);
                                     safe->content.repaint();
                                 }
                             });
        }
        else
        {
            showAddMenu (contentPos - juce::Point<float> ((float) kOrigin, (float) kOrigin));
        }
    }

    // --- Vue (zoom / deplacement) -------------------------------------------------------
    float getZoom() const { return zoom; }
    juce::Point<float> screenToWorld (juce::Point<float> s) const { return (s - offset) / zoom; }

    void zoomAt (juce::Point<float> screenPos, float factor)
    {
        const float newZoom = juce::jlimit (0.2f, 3.0f, zoom * factor);
        offset = screenPos - (screenPos - offset) * (newZoom / zoom);
        zoom = newZoom;
        applyView();
    }

    void zoomIn()    { zoomAt (getLocalBounds().toFloat().getCentre(), 1.2f); }
    void zoomOut()   { zoomAt (getLocalBounds().toFloat().getCentre(), 1.0f / 1.2f); }
    void zoomReset() { zoomAt (getLocalBounds().toFloat().getCentre(), 1.0f / zoom); }

    void fitView()
    {
        if (nodeComps.isEmpty() || getWidth() <= 0 || getHeight() <= 0)
        {
            zoom = 1.0f;
            offset = getLocalBounds().toFloat().getCentre();
            applyView();
            return;
        }

        auto r = nodeComps[0]->worldRect();
        for (auto* c : nodeComps)
            r = r.getUnion (c->worldRect());
        r = r.expanded (50.0f);

        // On laisse la place de la mini-carte (en bas a droite) pour qu'elle ne cache pas le circuit.
        const float reserveW = minimap.isVisible() ? 230.0f : 0.0f;
        const float availW = juce::jmax (100.0f, (float) getWidth() - reserveW);
        const float availH = (float) getHeight();
        zoom = juce::jlimit (0.2f, 1.5f, juce::jmin (availW / r.getWidth(), availH / r.getHeight()));
        offset = juce::Point<float> (availW * 0.5f, availH * 0.5f) - r.getCentre() * zoom;
        applyView();
    }

    void requestFit()
    {
        fitPending = true;
        if (getWidth() > 0 && getHeight() > 0)
        {
            fitPending = false;
            fitView();
        }
    }

    void centreViewOn (juce::Point<float> world)
    {
        offset = getLocalBounds().toFloat().getCentre() - world * zoom;
        applyView();
    }

    ViewState getViewState() const { return { zoom, offset.x, offset.y, true }; }

    void setViewState (const ViewState& v)
    {
        if (! v.valid)
        {
            requestFit();
            return;
        }
        fitPending = false;
        zoom = juce::jlimit (0.2f, 3.0f, v.zoom);
        offset = { v.ox, v.oy };
        applyView();
    }

    void beginPan (const juce::MouseEvent& e)
    {
        panStartMouse = e.source.getScreenPosition();
        panStartOffset = offset;
    }

    void updatePan (const juce::MouseEvent& e)
    {
        offset = panStartOffset + (e.source.getScreenPosition() - panStartMouse);
        applyView();
    }

    void setMiniMapVisible (bool v) { minimap.setVisible (v); }
    bool isMiniMapVisible() const { return minimap.isVisible(); }

    juce::Rectangle<float> getViewportWorld() const
    {
        return juce::Rectangle<float> (screenToWorld ({ 0.0f, 0.0f }),
                                       screenToWorld ({ (float) getWidth(), (float) getHeight() }));
    }

    MapView minimapMapping (juce::Rectangle<float> area) const
    {
        auto w = getViewportWorld();
        for (auto* c : nodeComps)
            w = w.getUnion (c->worldRect());
        w = w.expanded (60.0f);

        MapView m;
        m.scale = juce::jmin (area.getWidth() / w.getWidth(), area.getHeight() / w.getHeight());
        m.origin = area.getCentre() - w.getCentre() * m.scale;
        return m;
    }

    const juce::OwnedArray<NodeComponent>& getNodeComps() const { return nodeComps; }

    // --- Creation d'un cable par glisser-deposer ----------------------------------------
    void beginConnection (NodeComponent& from, bool fromOutput, int channel)
    {
        drag.active = true;
        drag.node = from.node->nodeID;
        drag.fromOutput = fromOutput;
        drag.channel = channel;
        drag.start = from.getPosition().toFloat() + from.portPos (fromOutput, channel);
        drag.current = drag.start;
        content.repaint();
    }

    void updateConnection (juce::Point<float> contentPos)
    {
        drag.current = contentPos;
        content.repaint();
    }

    void endConnection (juce::Point<float> contentPos)
    {
        if (! drag.active)
            return;
        drag.active = false;

        for (auto* c : nodeComps)
        {
            bool isOut = false;
            int ch = 0;
            if (c->hitPort (contentPos - c->getPosition().toFloat(), isOut, ch)
                && isOut != drag.fromOutput && c->node->nodeID != drag.node)
            {
                const Graph::NodeAndChannel src { drag.fromOutput ? drag.node : c->node->nodeID, drag.fromOutput ? drag.channel : ch };
                const Graph::NodeAndChannel dst { drag.fromOutput ? c->node->nodeID : drag.node, drag.fromOutput ? ch : drag.channel };
                graph.addConnection ({ src, dst });
                break;
            }
        }
        content.repaint();
    }

    void repaintCables() { content.repaint(); }

    // Apres un changement dans la fenetre Parametres.
    void optionsChanged()
    {
        paintedAmounts.clear();
        repaint();
        content.repaint();
        for (auto* c : nodeComps)
            c->repaint();
    }

    // Cable sous la souris : il s'eclaire (clic droit = supprimer).
    void hoverCableAt (std::optional<juce::Point<float>> p)
    {
        auto h = p ? cableAt (*p) : std::nullopt;
        if (h != hovered)
        {
            hovered = h;
            content.repaint();
        }
    }

    // Pour --snapshot : fait comme si du son passait dans tous les cables.
    void setDemoSound (float peak) { demoPeak = peak; flowPhase = 40.0f; updateLevels(); content.repaint(); }

    // Appele par CanvasContent : dessine les cables (coordonnees locales du contenu).
    void paintCables (juce::Graphics& g)
    {
        const auto& t = theme();

        auto colourOf = [&] (Graph::NodeID id)
        {
            if (auto* c = findComp (id))
                return c->getColour().brighter (0.35f).interpolatedWith (t.cable, 0.35f);
            return t.cable;
        };

        const auto clip = g.getClipBounds().toFloat();
        for (auto& c : graph.getConnections())
        {
            const auto shape = shapeOf (c);
            if (! shape || ! shape->path.getBounds().expanded (cableMargin() + 6.0f).intersects (clip))
                continue;

            const bool hot = isSelected ((int) c.source.nodeID.uid) || isSelected ((int) c.destination.nodeID.uid);
            CableLook look;
            look.from = colourOf (c.source.nodeID);
            look.to = colourOf (c.destination.nodeID);
            look.peak = levelFor (c.source.nodeID);
            look.highlight = hovered && *hovered == c ? 1.0f : (hot ? 0.8f : 0.0f);
            look.phase = flowPhase;
            drawCable (g, *shape, look);
        }

        if (drag.active)
        {
            const auto a = drag.fromOutput ? drag.start : drag.current, b = drag.fromOutput ? drag.current : drag.start;
            CableLook look;
            look.from = t.cableDrag;
            look.to = t.cableDrag.brighter (0.3f);
            look.highlight = 0.6f;
            look.ownColours = true;
            drawCable (g, makeCable (a, b, uiOptions().cableShape, drag.channel), look);
            g.setColour (t.cableDrag.withAlpha (0.35f));
            g.fillEllipse (drag.current.x - 7.0f, drag.current.y - 7.0f, 14.0f, 14.0f);
        }
    }

    // --- Composant -----------------------------------------------------------------------
    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const float w = (float) getWidth(), h = (float) getHeight();
        if (t.canvas == juce::Colours::black)       // theme en noir profond : aucun halo
        {
            g.fillAll (t.canvas);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (t.canvas.brighter (0.05f), w * 0.5f, h * 0.35f,
                                                     t.canvas.darker (0.25f), w * 0.5f, h * 1.15f, true));
            g.fillAll();
        }

        float step = 24.0f * zoom;
        while (step < 14.0f)
            step *= 2.0f;

        float sx = std::fmod (offset.x, step);
        float sy = std::fmod (offset.y, step);
        if (sx < 0.0f) sx += step;
        if (sy < 0.0f) sy += step;

        g.setColour (t.dots);
        const float d = juce::jlimit (1.4f, 2.4f, step * 0.07f);
        for (float x = sx; x < w && uiOptions().grid; x += step)
            for (float y = sy; y < h; y += step)
                g.fillEllipse (x - d * 0.5f, y - d * 0.5f, d, d);

        // vignette tres legere sur les bords
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, w * 0.5f, h * 0.5f,
                                                 juce::Colours::black.withAlpha (t.dark ? 0.28f : 0.07f), 0.0f, 0.0f, true));
        g.fillAll();
    }

    void resized() override
    {
        minimap.setBounds (getWidth() - 212, getHeight() - 142, 200, 130);
        if (fitPending && getWidth() > 0 && getHeight() > 0)
        {
            fitPending = false;
            fitView();
        }
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }

        const auto ch = k.getTextCharacter();
        if (ch == '+' || ch == '=') { zoomIn();    return true; }
        if (ch == '-')              { zoomOut();   return true; }
        if (ch == '0')              { zoomReset(); return true; }
        if (ch == 'f' || ch == 'F') { fitView();   return true; }
        return false;
    }

    // --- Glisser-deposer depuis le panneau de modules ----------------------------------
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.isInt(); }

    void itemDropped (const SourceDetails& d) override
    {
        addModule ((int) d.description, screenToWorld (d.localPosition.toFloat()) - juce::Point<float> (110.0f, 20.0f));
    }

private:
    friend class NodeComponent;

    void applyView()
    {
        const float t = -zoom * (float) kOrigin;
        content.setTransform (juce::AffineTransform::scale (zoom).translated (offset.x + t, offset.y + t));
        repaint();
        if (onViewChanged)
            onViewChanged();
    }

    NodeComponent* findComp (Graph::NodeID id) const
    {
        for (auto* c : nodeComps)
            if (c->node->nodeID == id)
                return c;
        return nullptr;
    }

    NodeComponent* findCompByUid (int uid) const
    {
        for (auto* c : nodeComps)
            if ((int) c->node->nodeID.uid == uid)
                return c;
        return nullptr;
    }

    void syncSelection()
    {
        for (auto* c : nodeComps)
            c->setSelected (isSelected ((int) c->node->nodeID.uid));
    }

    std::optional<juce::Point<float>> portPoint (Graph::NodeID id, bool isOutput, int channel) const
    {
        if (auto* c = findComp (id))
            return c->getPosition().toFloat() + c->portPos (isOutput, channel);
        return std::nullopt;
    }

    std::optional<Graph::Connection> cableAt (juce::Point<float> p) const
    {
        const float threshold = juce::jmax (5.0f, 8.0f / zoom);
        std::optional<Graph::Connection> best;
        float bestDistance = threshold;
        for (auto& c : graph.getConnections())
            if (const auto shape = shapeOf (c))
                if (const float d = shape->distanceTo (p); d < bestDistance)
                {
                    bestDistance = d;
                    best = c;
                }
        return best;
    }

    std::optional<CableShape> shapeOf (const Graph::Connection& c) const
    {
        const auto a = portPoint (c.source.nodeID, true, c.source.channelIndex);
        const auto b = portPoint (c.destination.nodeID, false, c.destination.channelIndex);
        if (! a || ! b)
            return std::nullopt;
        return makeCable (*a, *b, uiOptions().cableShape, c.source.channelIndex);
    }

    float levelFor (Graph::NodeID id) const
    {
        const auto it = levels.find (id.uid);
        return it != levels.end() ? it->second : 0.0f;
    }

    void updateLevels()
    {
        levels = cableLevels (graph, [this] (Graph::NodeID id)
        {
            if (demoPeak > 0.0f)
                return demoPeak;
            auto* c = findComp (id);
            return c != nullptr ? c->getShownPeak() : 0.0f;
        });
    }

    // Redessine seulement les cables ou du son passe (ou dont le niveau vient de changer), et seulement ce qui est a l'ecran.
    void animateCables()
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.0, 0.1, (now - lastFrame) * 0.001);
        lastFrame = now;

        const bool flow = uiOptions().flowOn();
        if (! flow && uiOptions().cableColour != 2)
            return;
        flowPhase = std::fmod (flowPhase + dt * flowPixelsPerSecond(), 58000.0f);

        const auto view = getViewportWorld().translated ((float) kOrigin, (float) kOrigin);
        std::map<juce::uint32, float> painted;
        for (auto& c : graph.getConnections())
        {
            const auto uid = c.source.nodeID.uid;
            const float amount = cableAmount (levelFor (c.source.nodeID));
            const auto before = paintedAmounts.find (uid);
            const float old = before != paintedAmounts.end() ? before->second : 0.0f;
            const bool moved = std::abs (amount - old) > 0.01f || (amount <= 0.0f && old > 0.0f);
            painted[uid] = moved ? amount : old;

            if (! moved && ! (flow && amount > 0.02f))
                continue;
            if (const auto shape = shapeOf (c))
                shape->forEachArea (cableMargin(), [&] (juce::Rectangle<float> r)
                {
                    if (r.intersects (view))
                        content.repaint (r.getSmallestIntegerContainer());
                });
        }
        paintedAmounts = std::move (painted);
    }

    // Change des qu'un module, un cable ou un nombre de canaux change.
    int computeSignature() const
    {
        int s = graph.getNumNodes();
        for (int i = 0; i < graph.getNumNodes(); ++i)
        {
            auto n = graph.getNode (i);
            auto* p = n->getProcessor();
            s = s * 31 + (int) n->nodeID.uid + p->getTotalNumInputChannels() * 7 + p->getTotalNumOutputChannels() * 13;
        }
        for (auto& c : graph.getConnections())
            s = s * 31 + (int) c.source.nodeID.uid * 3 + c.source.channelIndex + (int) c.destination.nodeID.uid * 5 + c.destination.channelIndex * 11;
        return s;
    }

    void timerCallback() override
    {
        const int hz = uiOptions().animations && uiOptions().smoothness == 1 ? 60 : 30;
        if (getTimerInterval() != 1000 / hz)
            startTimerHz (hz);

        // les boites et les vu-metres restent a 30 images/s ; seuls les cables profitent des 60
        halfFrame = hz == 60 && ! halfFrame;
        if (halfFrame)
        {
            animateCables();
            return;
        }

        if (computeSignature() != lastSignature)
        {
            hovered.reset();
            rebuild();
        }

        for (auto* c : nodeComps)
            c->tick();

        updateLevels();
        animateCables();

        if (++tickCount % 3 == 0 && minimap.isVisible())
            minimap.repaint();
    }

    struct Drag
    {
        bool active = false;
        Graph::NodeID node;
        bool fromOutput = true;
        int channel = 0;
        juce::Point<float> start, current;
    };

    Graph& graph;
    CanvasContent content;
    MiniMap minimap;
    juce::OwnedArray<NodeComponent> nodeComps;
    Drag drag;
    float zoom = 1.0f;
    juce::Point<float> offset; // position, dans ce composant, de l'origine du monde
    juce::Point<float> panStartMouse, panStartOffset;
    std::set<int> selection;                                  // boites choisies ; selectedUid = la derniere
    int lastSignature = 0, selectedUid = -1, addCounter = 0, tickCount = 0;
    bool fitPending = false, halfFrame = false;

    std::map<juce::uint32, float> levels, paintedAmounts;     // niveau a la sortie de chaque module
    std::optional<Graph::Connection> hovered;
    double lastFrame = juce::Time::getMillisecondCounterHiRes();
    float flowPhase = 0.0f, demoPeak = 0.0f;
};

//==============================================================================
inline NodeComponent::NodeComponent (GraphCanvas& c, Graph::Node::Ptr n) : node (n), canvas (c)
{
    auto* proc = node->getProcessor();
    module = dynamic_cast<ModuleBase*> (proc);

    if (module != nullptr)
    {
        title = module->getName();
        family = module->getFamily();
        colour = module->customColour();
        controls = module->createPanel();
        controls->onHeightChanged = [this] { refreshLayout(); canvas.repaintCables(); };
        addAndMakeVisible (*controls);
    }
    else
    {
        title = proc->getName();
    }

    refreshLayout();

    if (! testMode() && uiOptions().fadesOn())     // apparition en fondu
    {
        appearAmt = 0.0f;
        setAlpha (0.0f);
    }
}

inline void NodeComponent::refreshLayout()
{
    const auto& m = metrics();
    auto* proc = node->getProcessor();
    numIn = proc->getTotalNumInputChannels();
    numOut = proc->getTotalNumOutputChannels();

    const int custom = (int) node->properties.getWithDefault ("w", 0);
    const int normalW = module != nullptr ? module->preferredBodyWidth (m.bodyW) : m.bodyW;
    bodyW = custom > 0 ? juce::jlimit (150, 1000, custom) : normalW;
    collapsed = (int) node->properties.getWithDefault ("c", 0) != 0;

    const bool tool = module != nullptr && module->getRole() == Role::tool;      // pas de prise : pas de ligne pour elles
    const int rows = tool ? 0 : juce::jmax (1, juce::jmax (numIn, numOut));
    ctrlY = m.portsTop + rows * m.portStep + 4;
    int h = ctrlY + 8;

    if (controls != nullptr)
    {
        controls->setMetrics (m.rowH, m.font);
        controls->setVisible (! collapsed);
        const int ch = controls->heightForWidth (bodyW - 16);
        controls->setBounds (pad + 8, ctrlY, bodyW - 16, ch);
        h = ctrlY + (collapsed ? 0 : ch) + 18;
    }

    setSize (bodyW + 2 * pad, h);
    repaint();
}

inline juce::Point<float> NodeComponent::portPos (bool isOutput, int channel) const
{
    const auto& m = metrics();
    return { (float) (isOutput ? pad + bodyW : pad), (float) (m.portsTop + channel * m.portStep + m.portStep / 2) };
}

inline bool NodeComponent::hitPort (juce::Point<float> p, bool& isOutput, int& channel) const
{
    for (int i = 0; i < numIn; ++i)
        if (p.getDistanceFrom (portPos (false, i)) < 10.0f) { isOutput = false; channel = i; return true; }

    for (int i = 0; i < numOut; ++i)
        if (p.getDistanceFrom (portPos (true, i)) < 10.0f) { isOutput = true; channel = i; return true; }

    return false;
}

inline juce::Rectangle<float> NodeComponent::worldRect() const
{
    return getBounds().toFloat().translated (-(float) kOrigin, -(float) kOrigin).reduced ((float) pad, 0.0f);
}

inline void NodeComponent::tick()
{
    // animations douces : survol et selection
    const float hTarget = isMouseOver (true) ? 1.0f : 0.0f;
    const float sTarget = selected ? 1.0f : 0.0f;
    const float h0 = hoverAmt, s0 = selAmt;
    const float speed = uiOptions().fadesOn() ? 0.35f : 1.0f;
    hoverAmt += (hTarget - hoverAmt) * speed;
    selAmt += (sTarget - selAmt) * speed;
    if (std::abs (hoverAmt - hTarget) < 0.02f) hoverAmt = hTarget;
    if (std::abs (selAmt - sTarget) < 0.02f) selAmt = sTarget;
    if (hoverAmt != h0 || selAmt != s0)
        repaint();

    if (appearAmt < 1.0f)
    {
        appearAmt = uiOptions().fadesOn() ? juce::jmin (1.0f, appearAmt + 0.12f) : 1.0f;
        setAlpha (appearAmt * appearAmt * (3.0f - 2.0f * appearAmt));
    }

    if (module == nullptr)
        return;

    if (node->isBypassed() != shownOff)
        updateBypassLook();

    const float p = module->peak.exchange (0.0f);
    const float before = shownPeak;
    shownPeak = juce::jmax (p, shownPeak * 0.9f);
    if (shownPeak < 1.0e-4f)
        shownPeak = 0.0f;

    if (shownPeak != before)
        repaint (0, getHeight() - 16, getWidth(), 16);
}

inline void NodeComponent::paint (juce::Graphics& g)
{
    const auto& t = theme();
    const auto& m = metrics();
    const auto body = juce::Rectangle<float> ((float) pad, 2.0f, (float) bodyW, (float) getHeight() - 4.0f).reduced (0.5f);
    const float radius = 11.0f;
    const auto fam = getColour();

    // ombre douce (plus marquee quand la boite est survolee ou selectionnee) + lueur de selection
    drawSoftShadow (g, body, radius, 9.0f, 0.55f + 0.2f * hoverAmt, juce::Colours::black, 4.0f);
    if (selAmt > 0.01f)
        drawSoftShadow (g, body, radius, 7.0f, 0.55f * selAmt, t.selection, 0.0f);

    // corps : degrade vertical discret
    g.setGradientFill (juce::ColourGradient::vertical (t.node.brighter (0.07f), body.getY(), t.node.darker (0.08f), body.getBottom()));
    g.fillRoundedRectangle (body, radius);

    // en-tete teinte par la famille
    const float hh = (float) m.headerH;
    juce::Path header;
    header.addRoundedRectangle (body.getX(), body.getY(), body.getWidth(), hh, radius, radius, true, true, false, false);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (header);
        g.setGradientFill (juce::ColourGradient (fam.brighter (0.18f), body.getX(), 0.0f, fam.darker (0.35f), body.getRight(), 0.0f, false));
        g.fillRect (body.withHeight (hh));
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.16f), body.getY(),
                                                           juce::Colours::transparentWhite, body.getY() + hh));
        g.fillRect (body.withHeight (hh));
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRect (body.getX(), body.getY() + hh - 1.0f, body.getWidth(), 1.0f);
    }

    // icone + titre
    const float iconSize = juce::jmin (hh - 8.0f, 20.0f);
    drawModuleIcon (g, module != nullptr ? module->iconKind() : juce::String(), family, { body.getX() + 8.0f, body.getY() + (hh - iconSize) * 0.5f, iconSize, iconSize },
                    t.headerText.withAlpha (0.95f), 1.5f);
    g.setColour (t.headerText);
    g.setFont (juce::Font (juce::FontOptions (m.font, juce::Font::bold)));
    const bool off = node->isBypassed();
    g.setColour (off ? t.headerText.withAlpha (0.55f) : t.headerText);
    const bool tool = module != nullptr && module->getRole() == Role::tool;                // pas d'interrupteur : le titre a plus de place
    g.drawText (title, pad + 14 + (int) iconSize, 2, bodyW - (tool ? 100 : 132) - (int) iconSize, m.headerH, juce::Justification::centredLeft, true);

    if (controls != nullptr)
    {
        const float cx = (float) (pad + bodyW - 15), cy = body.getY() + hh * 0.5f;
        juce::Path chevron;
        if (collapsed) { chevron.startNewSubPath (cx - 2.5f, cy - 4.5f); chevron.lineTo (cx + 2.5f, cy); chevron.lineTo (cx - 2.5f, cy + 4.5f); }
        else           { chevron.startNewSubPath (cx - 4.5f, cy - 2.5f); chevron.lineTo (cx, cy + 2.5f); chevron.lineTo (cx + 4.5f, cy - 2.5f); }
        g.setColour (t.headerText.withAlpha (0.55f + 0.4f * hoverAmt));
        g.strokePath (chevron, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // interrupteur on / off, bouton des prereglages "..." et bouton d'aide "?"
    if (module != nullptr)
    {
        if (module->getRole() != Role::tool)
        {
            const auto pz = powerZone().toFloat();
            const float cx = pz.getCentreX(), cy = body.getY() + hh * 0.5f, rr = juce::jmin (5.5f, hh * 0.25f);
            if (off)
            {
                g.setColour (juce::Colours::black.withAlpha (0.30f));
                g.fillEllipse (cx - rr - 3.5f, cy - rr - 3.5f, 2.0f * (rr + 3.5f), 2.0f * (rr + 3.5f));
            }
            juce::Path pw;
            pw.addCentredArc (cx, cy + 0.5f, rr, rr, 0.0f, 0.62f, juce::MathConstants<float>::twoPi - 0.62f, true);
            pw.startNewSubPath (cx, cy - rr - 0.8f);
            pw.lineTo (cx, cy - 0.5f);
            g.setColour (off ? t.meterHot.brighter (0.25f) : t.headerText.withAlpha (0.80f + 0.18f * hoverAmt));
            g.strokePath (pw, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const auto mz = menuZone().toFloat();
        g.setColour (t.headerText.withAlpha (0.55f + 0.4f * hoverAmt));
        for (int i = -1; i <= 1; ++i)
            g.fillEllipse (mz.getCentreX() + (float) i * 5.0f - 1.6f, body.getY() + hh * 0.5f - 1.6f, 3.2f, 3.2f);

        const auto hz = helpZone().toFloat();
        const float d = juce::jmin (16.0f, hh - 8.0f);
        const juce::Rectangle<float> q (hz.getCentreX() - d * 0.5f, body.getY() + (hh - d) * 0.5f, d, d);
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.fillEllipse (q);
        g.setColour (t.headerText.withAlpha (0.45f + 0.45f * hoverAmt));
        g.drawEllipse (q.reduced (0.5f), 1.2f);
        g.setFont (juce::Font (juce::FontOptions (d * 0.75f, juce::Font::bold)));
        g.drawText ("?", q, juce::Justification::centred);
    }

    // bordure
    g.setColour (juce::Colours::white.withAlpha (0.07f + 0.07f * hoverAmt));
    g.drawRoundedRectangle (body, radius, 1.0f);
    if (selAmt > 0.01f)
    {
        g.setColour (t.selection.withAlpha (0.9f * selAmt));
        g.drawRoundedRectangle (body.expanded (0.5f), radius + 0.5f, 1.8f);
    }

    // prises : halo de la couleur de la famille, puis disque et anneau
    g.setFont (11.0f);
    auto drawPorts = [&] (bool isOut, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const auto p = portPos (isOut, i);
            g.setColour (fam.withAlpha (0.20f + 0.1f * hoverAmt));
            g.fillEllipse (p.x - 8.0f, p.y - 8.0f, 16.0f, 16.0f);
            g.setColour (t.node.darker (0.4f));
            g.fillEllipse (p.x - 5.5f, p.y - 5.5f, 11.0f, 11.0f);
            g.setColour (t.port);
            g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
            g.setColour (t.portRing);
            g.drawEllipse (p.x - 5.5f, p.y - 5.5f, 11.0f, 11.0f, 1.4f);

            juce::String label;
            if (i == 0) label = "L"; else if (i == 1) label = "R"; else label = juce::String (i + 1);

            g.setColour (t.textDim);
            if (isOut)
                g.drawText (label, (int) p.x - 32, (int) p.y - 8, 20, 16, juce::Justification::centredRight);
            else
                g.drawText (label, (int) p.x + 12, (int) p.y - 8, 20, 16, juce::Justification::centredLeft);
        }
    };
    drawPorts (false, numIn);
    drawPorts (true, numOut);

    if (module != nullptr)
    {
        // vu-metre : piste creusee + remplissage en degrade (un outil n'en a pas : aucun son ne le traverse)
        if (! tool)
        {
            const juce::Rectangle<float> r ((float) pad + 10.0f, body.getBottom() - 12.0f, (float) bodyW - 34.0f, 5.0f);
            g.setColour (t.canvas.darker (0.2f));
            g.fillRoundedRectangle (r, 2.5f);
            g.setColour (juce::Colours::black.withAlpha (0.3f));
            g.drawRoundedRectangle (r, 2.5f, 0.8f);

            const float db = juce::Decibels::gainToDecibels (shownPeak, -60.0f);
            const float f = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f));
            if (f > 0.005f)
            {
                const auto fill = r.withWidth (juce::jmax (5.0f, r.getWidth() * f));
                g.setGradientFill (juce::ColourGradient (t.meterOk.darker (0.2f), r.getX(), 0.0f,
                                                         db > -1.0f ? t.meterHot : t.meterOk.brighter (0.2f), r.getRight(), 0.0f, false));
                g.fillRoundedRectangle (fill, 2.5f);
            }
        }

        // poignee de redimensionnement (coin bas droit)
        const float hx = (float) (pad + bodyW) - 7.0f, hy = body.getBottom() - 6.0f;
        g.setColour (t.textDim.withAlpha (0.55f + 0.3f * hoverAmt));
        g.drawLine (hx - 7.0f, hy, hx, hy - 7.0f, 1.2f);
        g.drawLine (hx - 3.5f, hy, hx, hy - 3.5f, 1.2f);
    }
}

inline void NodeComponent::mouseMove (const juce::MouseEvent& e)
{
    bool isOut = false;
    int ch = 0;
    if (hitPort (e.position, isOut, ch))
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    else if (module != nullptr && resizeZone().contains (e.getPosition()))
        setMouseCursor (juce::MouseCursor::BottomRightCornerResizeCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

inline void NodeComponent::updateBypassLook()
{
    shownOff = node->isBypassed();
    if (controls != nullptr)
        controls->setAlpha (shownOff ? 0.38f : 1.0f);
    repaint();
}

inline void NodeComponent::showPresetMenu()
{
    auto* mb = dynamic_cast<ModuleBase*> (node->getProcessor());
    if (mb == nullptr)
        return;

    const juce::String kind (mb->kindId());

    if (auto* pm = dynamic_cast<PluginModule*> (mb))      // plugin VST3 : ses reglages et ses presets vivent dans sa propre fenetre
    {
        juce::PopupMenu pmenu;
        pmenu.addItem (1, pm->isLoaded() ? fr ("Ouvrir le plugin") : fr ("Réessayer"));
        if (pm->isLoaded())
            pmenu.addItem (3, fr ("Recharger le plugin"));
        pmenu.addSeparator();
        pmenu.addItem (2, fr ("Aide sur ce module"));
        pmenu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (menuZone())).withMinimumWidth (200),
                             [safe = juce::Component::SafePointer<GraphCanvas> (&canvas), n = node] (int r)
                             {
                                 auto* mod = dynamic_cast<PluginModule*> (n->getProcessor());
                                 if (r == 0 || mod == nullptr || safe.getComponent() == nullptr)
                                     return;
                                 if (r == 1)      { if (mod->isLoaded()) mod->openEditor(); else mod->reload(); }
                                 else if (r == 3) mod->reload();
                                 else if (r == 2 && safe->onHelp) safe->onHelp ("plugin");
                             });
        return;
    }

    if (mb->getRole() == Role::tool)                      // rien a enregistrer ni a partager
    {
        juce::PopupMenu tmenu;
        tmenu.addItem (1, fr ("Aide sur ce module"));
        tmenu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (menuZone())).withMinimumWidth (200),
                             [safe = juce::Component::SafePointer<GraphCanvas> (&canvas), kind] (int r)
                             {
                                 if (r == 1 && safe.getComponent() != nullptr && safe->onHelp)
                                     safe->onHelp (kind);
                             });
        return;
    }

    if (kind == "pbmodule")
    {
        showCommunityMenu();
        return;
    }

    const auto& presets = presetsFor (kind);
    const auto mine = userPresetList (kind);

    juce::PopupMenu m;
    if (! presets.empty())
    {
        m.addSectionHeader (fr ("Préréglages"));
        for (size_t i = 0; i < presets.size(); ++i)
            m.addItem (100 + (int) i, fr (presets[i].name), true, presetMatches (*mb, presets[i]));
    }

    if (! mine.empty())
    {
        m.addSeparator();
        m.addSectionHeader (fr ("Mes préréglages"));
        for (size_t i = 0; i < mine.size(); ++i)
        {
            const auto pf = parsePresetText (mine[i].file.loadFileAsString(), kind);
            bool ticked = false;
            if (pf.ok)
            {
                ticked = true;
                for (auto& [id, value] : pf.values)
                    for (auto* prm : mb->getParameters())
                        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                            if (r->paramID == id && presetKeepsParam (*r)
                                && std::abs (r->convertFrom0to1 (r->getValue()) - (float) value) > 0.06f + 0.01f * (float) std::abs (value))
                                ticked = false;
            }
            m.addItem (1000 + (int) i, mine[i].name, true, ticked);
        }
    }

    m.addSeparator();
    m.addItem (7, fr ("Enregistrer comme mon préréglage…"));
    if (! mine.empty())
    {
        juce::PopupMenu del;
        for (size_t i = 0; i < mine.size(); ++i)
            del.addItem (2000 + (int) i, mine[i].name);
        m.addSubMenu (fr ("Supprimer un de mes préréglages"), del);
    }

    juce::PopupMenu share;
    share.addItem (3, fr ("Copier les réglages (texte)"));
    share.addItem (4, fr ("Coller les réglages"));
    share.addItem (5, fr ("Exporter dans un fichier…"));
    share.addItem (6, fr ("Importer depuis un fichier…"));
    m.addSeparator();
    m.addSubMenu (fr ("Partager"), share);

    m.addSeparator();
    m.addItem (1, fr ("Réinitialiser"));
    m.addItem (2, fr ("Aide sur ce module"));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (menuZone())).withMinimumWidth (220),
                     [safe = juce::Component::SafePointer<GraphCanvas> (&canvas), n = node, kind, mine] (int r)
                     {
                         auto* module = dynamic_cast<ModuleBase*> (n->getProcessor());
                         if (r == 0 || module == nullptr || safe.getComponent() == nullptr)
                             return;

                         auto warn = [] (const juce::String& message)
                         {
                             juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Préréglage impossible"), message);
                         };
                         auto tryImport = [n, warn] (const juce::String& text)
                         {
                             auto* mod = dynamic_cast<ModuleBase*> (n->getProcessor());
                             juce::String error;
                             if (mod != nullptr && ! importPresetText (*mod, text, error))
                                 warn (error);
                         };

                         const auto& list = presetsFor (kind);
                         if (r == 1)
                         {
                             applyPreset (*module, nullptr);
                         }
                         else if (r == 2)
                         {
                             if (safe->onHelp)
                                 safe->onHelp (kind);
                         }
                         else if (r == 3)
                         {
                             juce::SystemClipboard::copyTextToClipboard (presetToText (*module, {}));
                         }
                         else if (r == 4)
                         {
                             tryImport (juce::SystemClipboard::getTextFromClipboard());
                         }
                         else if (r == 5)
                         {
                             auto chooser = std::make_shared<juce::FileChooser> (fr ("Exporter les réglages"),
                                 juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (kind + ".pbpreset"), "*.pbpreset");
                             chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                                       | juce::FileBrowserComponent::warnAboutOverwriting,
                                                   [chooser, n, warn] (const juce::FileChooser& fc)
                                                   {
                                                       auto f = fc.getResult();
                                                       auto* mod = dynamic_cast<ModuleBase*> (n->getProcessor());
                                                       if (f == juce::File() || mod == nullptr)
                                                           return;
                                                       if (! f.withFileExtension ("pbpreset").replaceWithText (presetToText (*mod, f.getFileNameWithoutExtension())))
                                                           warn (fr ("Le fichier n'a pas pu être écrit."));
                                                   });
                         }
                         else if (r == 6)
                         {
                             auto chooser = std::make_shared<juce::FileChooser> (fr ("Importer des réglages"),
                                 juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.pbpreset;*.json;*.txt");
                             chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                                   [chooser, tryImport] (const juce::FileChooser& fc)
                                                   {
                                                       const auto f = fc.getResult();
                                                       if (f.existsAsFile())
                                                           tryImport (f.loadFileAsString());
                                                   });
                         }
                         else if (r == 7)
                         {
                             auto* aw = new juce::AlertWindow (fr ("Enregistrer comme mon préréglage"),
                                                               fr ("Donne un nom à ces réglages :"), juce::MessageBoxIconType::NoIcon);
                             aw->addTextEditor ("name", {}, {});
                             aw->addButton (fr ("Enregistrer"), 1, juce::KeyPress (juce::KeyPress::returnKey));
                             aw->addButton (fr ("Annuler"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
                             aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, n, warn] (int result)
                             {
                                 auto* mod = dynamic_cast<ModuleBase*> (n->getProcessor());
                                 const auto name = aw->getTextEditorContents ("name").trim();
                                 if (result == 1 && mod != nullptr && name.isNotEmpty() && ! saveUserPreset (*mod, name))
                                     warn (fr ("Le fichier n'a pas pu être écrit."));
                             }), true);
                         }
                         else if (r >= 1000 && r < 2000 && r - 1000 < (int) mine.size())
                         {
                             tryImport (mine[(size_t) (r - 1000)].file.loadFileAsString());
                         }
                         else if (r >= 2000 && r - 2000 < (int) mine.size())
                         {
                             mine[(size_t) (r - 2000)].file.deleteFile();
                         }
                         else if (r >= 100 && r - 100 < (int) list.size())
                         {
                             applyPreset (*module, &list[(size_t) (r - 100)]);
                         }
                     });
}

// Menu d'un module cree : ses prereglages, puis de quoi le modifier, le partager ou le demonter.
inline void NodeComponent::showCommunityMenu()
{
    auto* cm = dynamic_cast<CommunityModule*> (node->getProcessor());
    if (cm == nullptr)
        return;

    const auto& d = cm->definition();
    juce::PopupMenu m;
    if (! d.presets.empty())
    {
        m.addSectionHeader (fr ("Préréglages"));
        for (size_t i = 0; i < d.presets.size(); ++i)
            m.addItem (100 + (int) i, d.presets[i].name);
        m.addSeparator();
    }
    if (cm->isValid())
    {
        m.addItem (6, fr ("Ajouter ces réglages aux préréglages…"), ! d.controls.empty() && (int) d.presets.size() < pbm::maxPresets);
        m.addItem (5, fr ("Réinitialiser"), ! d.controls.empty());
        m.addSeparator();
        m.addItem (1, fr ("Modifier ce module…"));
        m.addItem (3, fr ("Ouvrir en boîtes séparées"), ! asSingleBlock (*cm).has_value());
        m.addItem (4, fr ("Exporter pour partager…"));
        m.addSeparator();
    }
    m.addItem (7, fr ("Fiche de ce module"));
    m.addItem (2, fr ("Aide sur les modules créés"));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (menuZone())).withMinimumWidth (220),
                     [safe = juce::Component::SafePointer<GraphCanvas> (&canvas), n = node] (int r)
                     {
                         auto* mod = dynamic_cast<CommunityModule*> (n->getProcessor());
                         if (r == 0 || mod == nullptr || safe.getComponent() == nullptr)
                             return;
                         using Action = GraphCanvas::ModuleAction;
                         auto act = [&] (Action a) { if (safe->onModuleAction) safe->onModuleAction (n->nodeID, a); };
                         if (r >= 100)    mod->applyPreset (r - 100);
                         else if (r == 1) act (Action::edit);
                         else if (r == 2) { if (safe->onHelp) safe->onHelp ("pbmodule"); }
                         else if (r == 3) act (Action::explode);
                         else if (r == 4) act (Action::exportFile);
                         else if (r == 5) mod->resetControls();
                         else if (r == 6) act (Action::addPreset);
                         else if (r == 7) act (Action::info);
                     });
}

inline void NodeComponent::mouseDown (const juce::MouseEvent& e)
{
    canvas.grabKeyboardFocus();

    if (e.mods.isPopupMenu())
    {
        if (module != nullptr)
        {
            if (! canvas.isSelected ((int) node->nodeID.uid))
                canvas.selectNode ((int) node->nodeID.uid);
            const bool several = canvas.getNumSelected() > 1;

            juce::PopupMenu m;
            if (several || (module->getRole() == Role::effect && isAllowedBlock (module->kindId())))
            {
                if (! several && canvas.chainOf (node->nodeID).size() > 1)
                    m.addItem (6, fr ("Créer un module avec toute sa chaîne…"));
                m.addItem (5, several ? fr ("Créer un module avec ces boîtes…") : fr ("Créer un module avec cette boîte…"));
                m.addSeparator();
            }
            m.addItem (1, several ? fr ("Supprimer ces modules") : fr ("Supprimer ce module"));
            m.addItem (2, fr ("Largeur par défaut"));
            m.addItem (3, collapsed ? fr ("Déplier") : fr ("Replier"));
            m.addSeparator();
            m.addItem (4, fr ("Aide sur ce module"));
            m.showMenuAsync (juce::PopupMenu::Options(),
                             [safe = juce::Component::SafePointer<GraphCanvas> (&canvas), n = node, kind = juce::String (module->kindId())] (int r)
                             {
                                 if (safe.getComponent() == nullptr)
                                     return;
                                 if (r == 4)
                                 {
                                     if (safe->onHelp)
                                         safe->onHelp (kind);
                                 }
                                 else if (r == 1)
                                 {
                                     safe->deleteSelected();
                                 }
                                 else if (r == 6)
                                 {
                                     if (safe->onCreateModule)
                                         safe->onCreateModule (safe->chainOf (n->nodeID));
                                 }
                                 else if (r == 5)
                                 {
                                     if (safe->onCreateModule)
                                         safe->onCreateModule (safe->getSelectedNodes());
                                 }
                                 else if (r == 2)
                                 {
                                     n->properties.remove ("w");
                                     safe->refreshLayouts();
                                 }
                                 else if (r == 3)
                                 {
                                     const int c = (int) n->properties.getWithDefault ("c", 0);
                                     n->properties.set ("c", c != 0 ? 0 : 1);
                                     safe->refreshLayouts();
                                 }
                             });
        }
        return;
    }

    const int uid = (int) node->nodeID.uid;
    if (e.mods.isCommandDown() && e.mods.isLeftButtonDown())      // Ctrl + clic : choisir plusieurs boites
    {
        canvas.toggleSelected (uid);
        return;
    }
    if (! canvas.isSelected (uid))
        canvas.selectNode (uid);

    if (e.mods.isMiddleButtonDown())
    {
        mode = Mode::panning;
        canvas.beginPan (e);
        return;
    }

    bool isOut = false;
    int ch = 0;
    if (hitPort (e.position, isOut, ch))
    {
        mode = Mode::connecting;
        canvas.beginConnection (*this, isOut, ch);
        return;
    }

    if (module != nullptr && module->getRole() != Role::tool && powerZone().contains (e.getPosition()))
    {
        node->properties.set ("off", moduleIsOff (*node) ? 0 : 1);
        canvas.applyBypassAndRefresh();
        return;
    }

    if (module != nullptr && menuZone().contains (e.getPosition()))
    {
        showPresetMenu();
        return;
    }

    if (module != nullptr && helpZone().contains (e.getPosition()))
    {
        if (dynamic_cast<CommunityModule*> (module) != nullptr)
        {
            if (canvas.onModuleAction)
                canvas.onModuleAction (node->nodeID, GraphCanvas::ModuleAction::info);
        }
        else if (canvas.onHelp)
            canvas.onHelp (module->kindId());
        return;
    }

    if (controls != nullptr && chevronZone().contains (e.getPosition()))
    {
        node->properties.set ("c", collapsed ? 0 : 1);
        refreshLayout();
        canvas.repaintCables();
        return;
    }

    if (module != nullptr && resizeZone().contains (e.getPosition()))
    {
        mode = Mode::resizing;
        resizeStartW = bodyW;
        resizeStartX = inContent (e).x;
        return;
    }

    mode = Mode::moving;
    toFront (false);
    dragLast = getPosition();
    dragger.startDraggingComponent (this, e);
}

inline void NodeComponent::mouseDrag (const juce::MouseEvent& e)
{
    switch (mode)
    {
        case Mode::panning:
            canvas.updatePan (e);
            break;

        case Mode::connecting:
            canvas.updateConnection (inContent (e));
            break;

        case Mode::resizing:
        {
            const int w = resizeStartW + juce::roundToInt (inContent (e).x - resizeStartX);
            node->properties.set ("w", juce::jlimit (150, 1000, w));
            refreshLayout();
            canvas.repaintCables();
            break;
        }

        case Mode::moving:
            dragger.dragComponent (this, e, nullptr);
            canvas.moveOthers (*this, getPosition() - dragLast);
            dragLast = getPosition();
            canvas.repaintCables();
            break;

        case Mode::none:
            break;
    }
}

inline void NodeComponent::mouseUp (const juce::MouseEvent& e)
{
    const auto finished = mode;
    mode = Mode::none;

    if (finished == Mode::connecting)
    {
        canvas.endConnection (inContent (e));
    }
    else if (finished == Mode::moving)
    {
        if (! e.mouseWasDraggedSinceMouseDown())
            canvas.selectNode ((int) node->nodeID.uid);          // simple clic : cette boite seulement
        canvas.storePositions();
        canvas.repaintCables();
    }
}

//==============================================================================
inline void CanvasContent::paint (juce::Graphics& g)
{
    canvas.paintCables (g);
}

inline void CanvasContent::mouseDown (const juce::MouseEvent& e)
{
    canvas.grabKeyboardFocus();

    if (e.mods.isPopupMenu())
    {
        canvas.backgroundRightClick (e.position);
        return;
    }

    canvas.selectNode (-1);
    panning = true;
    canvas.beginPan (e);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

inline void CanvasContent::mouseDrag (const juce::MouseEvent& e)
{
    if (panning)
        canvas.updatePan (e);
}

inline void CanvasContent::mouseUp (const juce::MouseEvent&)
{
    panning = false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

inline void CanvasContent::mouseMove (const juce::MouseEvent& e) { canvas.hoverCableAt (e.position); }
inline void CanvasContent::mouseExit (const juce::MouseEvent&) { canvas.hoverCableAt (std::nullopt); }

inline void CanvasContent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const float d = juce::jlimit (-0.22f, 0.22f, wheel.deltaY * 0.4f);
    if (d != 0.0f)
        canvas.zoomAt (e.getEventRelativeTo (&canvas).position, std::exp (d));
}

//==============================================================================
inline void MiniMap::paint (juce::Graphics& g)
{
    const auto& t = theme();
    const auto b = getLocalBounds().toFloat().reduced (2.0f);

    drawSoftShadow (g, b, 10.0f, 4.0f, 0.5f, juce::Colours::black, 2.0f);
    g.setGradientFill (juce::ColourGradient::vertical (t.panel.brighter (0.08f).withAlpha (0.94f), b.getY(),
                                                       t.panel.withAlpha (0.94f), b.getBottom()));
    g.fillRoundedRectangle (b, 10.0f);

    const auto m = canvas.minimapMapping (area());
    for (auto* c : canvas.getNodeComps())
    {
        const auto r = c->worldRect();
        const auto fc = c->getColour();
        const juce::Rectangle<float> mr (m.toMap (r.getTopLeft()), m.toMap (r.getBottomRight()));
        g.setColour (fc.withAlpha (0.85f));
        g.fillRoundedRectangle (mr, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawRoundedRectangle (mr, 2.5f, 0.8f);
    }

    const auto vp = canvas.getViewportWorld();
    const juce::Rectangle<float> vr (m.toMap (vp.getTopLeft()), m.toMap (vp.getBottomRight()));
    g.setColour (t.accent.withAlpha (0.13f));
    g.fillRoundedRectangle (vr, 3.0f);
    g.setColour (t.accent.withAlpha (0.9f));
    g.drawRoundedRectangle (vr, 3.0f, 1.4f);

    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.0f);
}

inline void MiniMap::mouseDown (const juce::MouseEvent& e)
{
    dragMap = canvas.minimapMapping (area());
    canvas.centreViewOn (dragMap.toWorld (e.position));
}

inline void MiniMap::mouseDrag (const juce::MouseEvent& e)
{
    canvas.centreViewOn (dragMap.toWorld (e.position));
}

} // namespace pb

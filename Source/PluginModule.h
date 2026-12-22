#pragma once

#include "Modules.h"
#include "PluginHost.h"

// Module "Plugin" : enveloppe un plugin VST3 dans le circuit.
//
// - Dans le circuit, le module est une PETITE boite : un bouton "Ouvrir le plugin" (icone engrenage) et une ligne d'information.
//   L'interface du plugin s'ouvre dans sa propre fenetre.
// - Entree et sortie sont toujours en stereo (les entrees secondaires / sidechain des plugins sont desactivees).
// - Si le plugin est introuvable (desinstalle, autre PC...) ou ne se charge pas, le module reste dans le circuit : le son le traverse
//   sans changement, les cables sont conserves, et son etat enregistre n'est pas perdu. Un bouton "Reessayer" le recharge.

namespace pb
{
class PluginModule;

inline juce::Path gearPath (float cx, float cy, float r)
{
    juce::Path p;
    constexpr int teeth = 8;
    for (int i = 0; i < teeth; ++i)
    {
        juce::Path tooth;
        tooth.addRoundedRectangle (-r * 0.17f, -r, r * 0.34f, r * 0.42f, r * 0.06f);
        p.addPath (tooth, juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi * (float) i / (float) teeth));
    }
    p.addEllipse (-r * 0.78f, -r * 0.78f, r * 1.56f, r * 1.56f);
    p.setUsingNonZeroWinding (true);
    p.applyTransform (juce::AffineTransform::translation (cx, cy));
    return p;
}

//==============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (PluginModule& o, std::unique_ptr<juce::AudioProcessorEditor> editor, const juce::String& title);
    void closeButtonPressed() override;

private:
    PluginModule& owner;
};

//==============================================================================
class PluginModule : public ModuleBase
{
public:
    PluginModule() : ModuleBase ("Plugin", Role::effect, Family::plugin) {}      // l'interrupteur on / off est dans l'en-tete de la boite

    ~PluginModule() override { window.reset(); }

    const char* kindId() const override { return "plugin"; }
    const juce::String getName() const override { return haveDesc ? desc.name : juce::String ("Plugin"); }
    double getTailLengthSeconds() const override { return inner != nullptr ? inner->getTailLengthSeconds() : 0.0; }

    bool isLoaded() const { return inner != nullptr; }
    bool hasDescription() const { return haveDesc; }
    const juce::PluginDescription& description() const { return desc; }
    const juce::String& error() const { return status; }
    juce::AudioPluginInstance* instance() const { return inner.get(); }

    //------------------------------------------------------------------------------
    // Charge un plugin (thread de l'interface). Renvoie false si le chargement echoue (le module garde alors son etat et une explication).
    bool load (const juce::PluginDescription& d, const juce::MemoryBlock* state)
    {
        window.reset();
        desc = d;
        haveDesc = true;
        if (state != nullptr)
            pendingState = *state;

        juce::String err;
        std::unique_ptr<juce::AudioPluginInstance> inst = PluginHost::get().instantiate (d, sampleRate, blockSize, err);
        if (inst == nullptr)
        {
            status = fr ("Plugin introuvable ou impossible à charger");
            swapInstance (nullptr);
            return false;
        }

        // stereo en entree et en sortie ; les autres entrees (sidechain) sont coupees
        auto layout = inst->getBusesLayout();
        for (int i = 0; i < layout.inputBuses.size(); ++i)
            layout.inputBuses.getReference (i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
        for (int i = 0; i < layout.outputBuses.size(); ++i)
            layout.outputBuses.getReference (i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();

        if (! inst->setBusesLayout (layout) || inst->getMainBusNumInputChannels() != 2 || inst->getMainBusNumOutputChannels() != 2)
        {
            status = fr ("Ce plugin ne fonctionne pas en stéréo : impossible de l'utiliser ici");
            swapInstance (nullptr);
            return false;
        }

        if (state != nullptr && state->getSize() > 0)
            inst->setStateInformation (state->getData(), (int) state->getSize());
        pendingState = {};

        inst->setRateAndBufferSizeDetails (sampleRate, blockSize);
        inst->prepareToPlay (sampleRate, blockSize);
        status = {};
        swapInstance (std::move (inst));
        setLatencySamples (inner->getLatencySamples());
        return true;
    }

    // Recharge le plugin avec son etat actuel (bouton "Reessayer").
    bool reload()
    {
        if (! haveDesc)
            return false;

        juce::MemoryBlock state = pendingState;
        if (inner != nullptr)
            inner->getStateInformation (state);

        auto d = desc;
        if (auto* known = PluginHost::get().findMatching (d))   // le fichier a peut-etre change de place
            d = *known;
        return load (d, &state);
    }

    // Etat interne du plugin (ou, s'il n'est pas charge, celui qui est garde pour plus tard).
    juce::MemoryBlock getStateBlock() const
    {
        juce::MemoryBlock mb;
        if (inner != nullptr)
            inner->getStateInformation (mb);
        else
            mb = pendingState;
        return mb;
    }

    void applyStateBlock (const juce::MemoryBlock& mb)
    {
        if (inner != nullptr)
        {
            if (mb.getSize() > 0)
                inner->setStateInformation (mb.getData(), (int) mb.getSize());
        }
        else
        {
            pendingState = mb;
        }
    }

    //------------------------------------------------------------------------------
    // Fenetre du plugin.
    void openEditor()
    {
        if (window != nullptr)
        {
            window->toFront (true);
            return;
        }
        if (inner == nullptr)
            return;

        std::unique_ptr<juce::AudioProcessorEditor> editor;
        if (inner->hasEditor())
            editor.reset (inner->createEditor());
        if (editor == nullptr)
            editor = std::make_unique<juce::GenericAudioProcessorEditor> (*inner);

        const auto title = desc.name + (desc.manufacturerName.isNotEmpty() ? " — " + desc.manufacturerName : juce::String());
        window = std::make_unique<PluginWindow> (*this, std::move (editor), title);
    }

    bool isEditorOpen() const { return window != nullptr; }

    void closeEditorLater()
    {
        juce::MessageManager::callAsync ([weak = juce::WeakReference<PluginModule> (this)]
        {
            if (auto* self = weak.get())
                self->window.reset();
        });
    }

    //------------------------------------------------------------------------------
    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        blockSize = juce::jmax (1, block);
        if (inner != nullptr)
        {
            inner->setRateAndBufferSizeDetails (sr, blockSize);
            inner->prepareToPlay (sr, blockSize);
            setLatencySamples (inner->getLatencySamples());
        }
    }

    void releaseResources() override
    {
        if (inner != nullptr)
            inner->releaseResources();
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();

        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (sl.isLocked() && inner != nullptr)
        {
            juce::MidiBuffer midi;
            inner->processBlock (buffer, midi);
        }
        // sinon (plugin absent ou en cours de remplacement) : le son passe sans changement

        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    //------------------------------------------------------------------------------
    // Enregistrement dans le circuit : identite du plugin + (si demande) son etat interne.
    void saveExtra (juce::XmlElement& e, bool withState) override
    {
        if (! haveDesc)
            return;

        e.addChildElement (desc.createXml().release());
        if (withState)
        {
            juce::MemoryBlock mb;
            if (inner != nullptr)
                inner->getStateInformation (mb);
            else
                mb = pendingState;
            if (mb.getSize() > 0)
                e.setAttribute ("state", mb.toBase64Encoding());
        }
    }

    void loadExtra (const juce::XmlElement& e) override
    {
        auto* pe = e.getChildByName ("PLUGIN");
        juce::PluginDescription d;
        if (pe == nullptr || ! d.loadFromXml (*pe))
        {
            status = fr ("Plugin introuvable ou impossible à charger");
            return;
        }

        juce::MemoryBlock state;
        if (e.hasAttribute ("state"))
            state.fromBase64Encoding (e.getStringAttribute ("state"));

        if (auto* known = PluginHost::get().findMatching (d))
            d = *known;

        desc = d;
        haveDesc = true;
        load (d, &state);
    }

    std::unique_ptr<ModulePanel> createPanel() override;

private:
    friend class PluginWindow;

    void swapInstance (std::unique_ptr<juce::AudioPluginInstance> next)
    {
        window.reset();
        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            old = std::move (inner);
            inner = std::move (next);
        }
        old.reset();   // detruit hors du verrou
    }

    juce::PluginDescription desc;
    bool haveDesc = false;
    std::unique_ptr<juce::AudioPluginInstance> inner;
    juce::MemoryBlock pendingState;        // etat garde tant que le plugin n'est pas charge
    juce::String status;
    juce::SpinLock lock;
    double sampleRate = 48000.0;
    int blockSize = 512;
    std::unique_ptr<PluginWindow> window;

    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginModule)
};

inline PluginWindow::PluginWindow (PluginModule& o, std::unique_ptr<juce::AudioProcessorEditor> editor, const juce::String& title)
    : juce::DocumentWindow (title, theme().window, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton), owner (o)
{
    setUsingNativeTitleBar (true);
    const bool resizable = editor->isResizable();
    setContentOwned (editor.release(), true);
    setResizable (resizable, false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

inline void PluginWindow::closeButtonPressed() { owner.closeEditorLater(); }

// Cree un module pour un plugin de la liste.
inline std::unique_ptr<ModuleBase> makePluginModule (const juce::PluginDescription& d)
{
    auto m = std::make_unique<PluginModule>();
    m->load (d, nullptr);
    return m;
}

//==============================================================================
// Boite compacte : [ engrenage  Ouvrir le plugin ] / Fabricant — categorie (ou message d'erreur). L'interrupteur on / off est dans l'en-tete.
class PluginPanel : public ModulePanel, private juce::Timer
{
public:
    explicit PluginPanel (PluginModule& m) : module (m)
    {
        addAndMakeVisible (openButton);
        addAndMakeVisible (info);
        info.setMinimumHorizontalScale (0.7f);
        info.setJustificationType (juce::Justification::centredLeft);
        info.setInterceptsMouseClicks (false, false);

        openButton.onClick = [this]
        {
            if (module.isLoaded())
                module.openEditor();
            else
                module.reload();
            refresh();
        };
        refresh();
        setMetrics (22, 12.0f);
        startTimer (500);
    }

    int heightForWidth (int) const override { return 2 * rowH + 4; }

    void setMetrics (int rowHeight, float fontSize) override
    {
        rowH = rowHeight;
        font = fontSize;
        info.setFont (juce::Font (juce::FontOptions (fontSize - 1.0f)));
        refresh();
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        openButton.setBounds (b.removeFromTop (rowH + 4).reduced (0, 1));
        info.setBounds (b.removeFromTop (rowH));
    }

private:
    class OpenButton : public juce::Button
    {
    public:
        OpenButton() : juce::Button ({}) {}
        juce::String caption;
        bool warn = false;

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto& t = theme();
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            const auto base = warn ? t.meterHot : t.accent;
            g.setGradientFill (juce::ColourGradient::vertical (base.withAlpha (down ? 0.38f : over ? 0.30f : 0.20f), r.getY(),
                                                               base.withAlpha (down ? 0.28f : over ? 0.20f : 0.10f), r.getBottom()));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (base.withAlpha (over ? 0.75f : 0.45f));
            g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);

            const float gr = juce::jmin (9.0f, r.getHeight() * 0.36f);
            g.setColour (t.text);
            g.fillPath (gearPath (r.getX() + 14.0f, r.getCentreY(), gr));
            g.setColour (t.node);                                                   // trou central
            g.fillEllipse (r.getX() + 14.0f - gr * 0.3f, r.getCentreY() - gr * 0.3f, gr * 0.6f, gr * 0.6f);
            g.setColour (t.text);
            g.setFont (juce::Font (juce::FontOptions (juce::jmax (11.0f, r.getHeight() * 0.5f), juce::Font::bold)));
            g.drawText (caption, r.withTrimmedLeft (28.0f), juce::Justification::centredLeft, true);
        }
    };

    void refresh()
    {
        const bool ok = module.isLoaded();
        openButton.caption = ok ? fr ("Ouvrir le plugin") : fr ("Réessayer");
        openButton.warn = ! ok;
        openButton.repaint();

        juce::String text;
        if (! ok)
            text = module.error().isNotEmpty() ? module.error() : fr ("Plugin introuvable ou impossible à charger");
        else
            text = module.description().manufacturerName + (module.description().manufacturerName.isNotEmpty() ? " — " : "")
                   + fr (pluginCategoryKey (module.description()).toRawUTF8());

        info.setText (text, juce::dontSendNotification);
        info.setColour (juce::Label::textColourId, ok ? theme().textDim : theme().meterHot);
        info.setTooltip (text);
        openButton.setTooltip (paramTipByName ("plugin", fr ("Ouvrir le plugin")));
    }

    void timerCallback() override { refresh(); }

    PluginModule& module;
    OpenButton openButton;
    juce::Label info;
    int rowH = 22;
    float font = 12.0f;
};

inline std::unique_ptr<ModulePanel> PluginModule::createPanel() { return std::make_unique<PluginPanel> (*this); }

} // namespace pb

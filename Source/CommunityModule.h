#pragma once

#include "ModuleFile.h"
#include "PluginModule.h"
#include "Look.h"
#include <array>
#include <optional>

// Joue un .pbmodule dans le circuit : les blocs decrits par le fichier sont de vrais modules maison, relies dans un petit circuit interne
// (le meme moteur que le circuit principal, qui aligne aussi les retards entre branches).
//
// Protections : sortie limitee a +6 dB, arret automatique si le son devient invalide ou si le module prend trop de temps au processeur
// (le son traverse alors le module sans changement).

namespace pb
{
// Photos "annuler / refaire" : elles ne gardent que l'empreinte du module, le texte complet est retrouve ici.
inline std::map<juce::String, juce::String>& pbModuleTexts()
{
    static std::map<juce::String, juce::String> m;
    return m;
}

inline juce::String pbModuleKey (const juce::String& text) { return juce::String::toHexString (text.hashCode64()) + "-" + juce::String (text.length()); }

class CommunityModule : public ModuleBase
{
public:
    enum class Halt { none = 0, badSound, tooSlow };

    explicit CommunityModule (const PbModule& m) : CommunityModule (m, writeModuleText (m), true, {}) {}

    // Depuis un texte (circuit enregistre). Un texte illisible donne un module "vide" : le son le traverse, les cables sont gardes.
    static std::unique_ptr<CommunityModule> fromText (const juce::String& text)
    {
        auto r = readModuleText (text);
        if (r.ok)
            return std::unique_ptr<CommunityModule> (new CommunityModule (r.module, text, true, {}));      // le texte est garde tel quel : meme empreinte
        PbModule broken;
        broken.name = fr ("Module illisible");
        broken.icon = "pbmodule";
        return std::unique_ptr<CommunityModule> (new CommunityModule (broken, text.substring (0, pbm::maxFileBytes), false, r.error));
    }

    // Apercu de la fenetre de creation : refait a chaque changement, donc jamais garde pour "annuler". L'ecran montre un son d'exemple.
    static std::unique_ptr<CommunityModule> forPreview (const PbModule& m)
    {
        auto p = std::unique_ptr<CommunityModule> (new CommunityModule (m, "-", true, {}, false));
        p->demoScreen = true;
        return p;
    }
    bool demoScreen = false;

    static std::unique_ptr<CommunityModule> fromXml (const juce::XmlElement& e)
    {
        auto* d = e.getChildByName ("PBMODULE");
        juce::String text;
        if (d != nullptr)
        {
            text = d->getAllSubText();
            if (text.isEmpty())
                if (const auto it = pbModuleTexts().find (d->getStringAttribute ("key")); it != pbModuleTexts().end())
                    text = it->second;
        }
        return fromText (text);
    }

    // Dernier son sorti, pour l'ecran du module (ecrit par le thread audio, lu par l'interface).
    static constexpr int scopeSize = 2048;
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<int> scopePos { 0 };
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };

    const char* kindId() const override { return "pbmodule"; }
    juce::String iconKind() const override { return def.icon; }
    juce::Colour customColour() const override { return def.colour; }

    const PbModule& definition() const { return def; }
    const juce::String& definitionText() const { return text; }
    bool isValid() const { return valid; }
    const juce::String& error() const { return problem; }
    Halt haltReason() const { return (Halt) halted.load(); }
    double getTailLengthSeconds() const override { return 2.0; }

    juce::RangedAudioParameter* controlParam (int i) const { return i < (int) links.size() ? links[(size_t) i].param : nullptr; }

    void saveExtra (juce::XmlElement& e, bool withState) override
    {
        auto* d = e.createNewChildElement ("PBMODULE");
        d->setAttribute ("key", key);
        if (withState)
            d->addTextElement (text);
    }

    //------------------------------------------------------------------------------
    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        blockSize = juce::jmax (1, block);
        halted = 0;
        load = 0.0;
        if (inner == nullptr)
            return;
        pushControls (true);
        inner->setPlayConfigDetails (2, 2, sr, blockSize);
        inner->prepareToPlay (sr, blockSize);
        setLatencySamples (inner->getLatencySamples());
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

        if (sl.isLocked() && halted.load() == 0 && inner != nullptr && buffer.getNumChannels() >= 2 && n > 0)
        {
            const auto start = juce::Time::getHighResolutionTicks();
            pushControls (false);
            juce::MidiBuffer midi;
            inner->processBlock (buffer, midi);

            constexpr float ceiling = 2.0f;                       // +6 dB : jamais plus fort, quoi que demande le fichier
            bool bad = false;
            for (int c = 0; c < 2; ++c)
            {
                auto* d = buffer.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    bad = bad || ! std::isfinite (d[i]);
                    d[i] = juce::jlimit (-ceiling, ceiling, d[i]);
                }
            }
            if (bad)
            {
                buffer.clear();
                halted = (int) Halt::badSound;
            }

            if (def.screen != 0)
            {
                const auto *l = buffer.getReadPointer (0), *r = buffer.getReadPointer (1);
                int p = scopePos.load (std::memory_order_relaxed);
                for (int i = 0; i < n; ++i)
                {
                    scope[(size_t) p].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed);
                    p = (p + 1) % scopeSize;
                }
                scopePos.store (p, std::memory_order_release);
                raisePeak (peakL, buffer.getMagnitude (0, 0, n));
                raisePeak (peakR, buffer.getMagnitude (1, 0, n));
            }

            const double spent = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
            const double length = n / juce::jmax (8000.0, sampleRate);
            load += (juce::jmin (2.0, spent / length) - load) * juce::jmin (1.0, length / 0.5);      // moyenne sur une demi-seconde
            if (load > 0.8 && ! isNonRealtime() && ! testMode())
                halted = (int) Halt::tooSlow;
        }

        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    // Relance un module arrete par une protection (thread de l'interface).
    void restart()
    {
        if (! valid || halted.load() == 0)
            return;
        const juce::SpinLock::ScopedLockType sl (lock);      // module arrete : le son le traverse, sans jamais attendre ce verrou
        inner = buildInner();
        pushControls (true);
        inner->setPlayConfigDetails (2, 2, sampleRate, blockSize);
        inner->prepareToPlay (sampleRate, blockSize);
        load = 0.0;
        halted = 0;
    }

    // Reglages actuels de tous les blocs (pour "ouvrir en boites separees").
    std::vector<PbBlock> currentBlocks()
    {
        auto out = def.blocks;
        for (auto& l : links)
            for (size_t t = 0; t < l.targets.size(); ++t)
            {
                const auto& tg = l.targets[t];
                if (auto* p = findParam (*blockProcs[(size_t) tg.block], tg.param))
                    out[(size_t) tg.block].params[tg.param] = p->convertFrom0to1 (l.a[t] + (l.b[t] - l.a[t]) * position (l));
            }
        return out;
    }

    // Position 0..1 d'un bouton.
    float getControlPosition (int i) const { return position (links[(size_t) i]); }
    void setControlPosition (int i, float pos)
    {
        auto& l = links[(size_t) i];
        l.param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, pos));
    }

    void applyPreset (int i)
    {
        if (i < 0 || i >= (int) def.presets.size())
            return;
        for (int c = 0; c < (int) links.size(); ++c)
            if (const auto it = def.presets[(size_t) i].values.find (def.controls[(size_t) c].id); it != def.presets[(size_t) i].values.end())
                setControlPosition (c, it->second);
    }

    void resetControls()
    {
        for (auto& l : links)
            l.param->setValueNotifyingHost (l.param->getDefaultValue());
    }

    std::unique_ptr<ModulePanel> createPanel() override;
    int preferredBodyWidth (int metricsWidth) const override;

private:
    CommunityModule (const PbModule& m, juce::String t, bool ok, juce::String err, bool remember = true)
        : ModuleBase (m.name, Role::effect, Family::fx), def (m), text (std::move (t)), key (pbModuleKey (text)), problem (std::move (err)), valid (ok)
    {
        if (remember)
            pbModuleTexts()[key] = text;
        if (! valid)
            return;

        inner = buildInner();
        for (auto& c : def.controls)
        {
            Link l;
            l.targets = c.targets;
            for (auto& tg : c.targets)
            {
                auto* p = findParam (*blockProcs[(size_t) tg.block], tg.param);
                l.a.push_back (p->convertTo0to1 (tg.from));
                l.b.push_back (p->convertTo0to1 (tg.to));
            }

            auto* first = findParam (*blockProcs[(size_t) c.targets.front().block], c.targets.front().param);
            const juce::ParameterID id { c.id, 1 };
            if (c.percent)
            {
                l.param = new juce::AudioParameterFloat (id, c.name, juce::NormalisableRange<float> (0.0f, 100.0f), c.value * 100.0f,
                                                         juce::AudioParameterFloatAttributes().withLabel ("%"));
            }
            else if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (first))
            {
                l.param = new juce::AudioParameterChoice (id, c.name, choice->choices, juce::roundToInt (c.value * (float) (choice->choices.size() - 1)));
            }
            else if (dynamic_cast<juce::AudioParameterBool*> (first) != nullptr)
            {
                l.param = new juce::AudioParameterChoice (id, c.name, { fr ("Non"), fr ("Oui") }, c.value >= 0.5f ? 1 : 0);
            }
            else
            {
                // meme graduation que le reglage d'origine, mais limitee a la plage choisie par le createur
                const auto range = first->getNormalisableRange();
                const float a = l.a.front(), b = l.b.front();
                juce::NormalisableRange<float> own (c.targets.front().from, c.targets.front().to,
                    [range, a, b] (float, float, float v) { return range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, a + (b - a) * v)); },
                    [range, a, b] (float lo, float hi, float v) { return juce::jlimit (0.0f, 1.0f, (range.convertTo0to1 (juce::jlimit (lo, hi, v)) - a) / (b - a)); },
                    [range] (float lo, float hi, float v) { return juce::jlimit (lo, hi, range.snapToLegalValue (v)); });
                const float start = own.convertFrom0to1 (c.value);
                l.param = new juce::AudioParameterFloat (id, c.name, own, start, juce::AudioParameterFloatAttributes().withLabel (first->getLabel()));
            }
            addParameter (l.param);
            links.push_back (std::move (l));
        }
        pushControls (true);
    }

    struct Link
    {
        juce::RangedAudioParameter* param = nullptr;
        std::vector<PbTarget> targets;
        std::vector<float> a, b;                              // positions 0..1 du reglage vise quand le bouton est a 0 / a 1
        float last = -1.0f;
    };

    static float position (const Link& l) { return static_cast<const juce::AudioProcessorParameter*> (l.param)->getValue(); }

    void pushControls (bool all)
    {
        for (auto& l : links)
        {
            const float v = position (l);
            if (! all && v == l.last)
                continue;
            l.last = v;
            for (size_t t = 0; t < l.targets.size(); ++t)
                if (auto* p = findParam (*blockProcs[(size_t) l.targets[t].block], l.targets[t].param))
                    static_cast<juce::AudioProcessorParameter*> (p)->setValue (l.a[t] + (l.b[t] - l.a[t]) * v);
        }
    }

    std::unique_ptr<Graph> buildInner()
    {
        using IO = Graph::AudioGraphIOProcessor;
        auto g = std::make_unique<Graph>();
        g->setPlayConfigDetails (2, 2, sampleRate, blockSize);
        auto in = g->addNode (std::make_unique<IO> (IO::audioInputNode));
        auto out = g->addNode (std::make_unique<IO> (IO::audioOutputNode));

        blockProcs.clear();
        std::vector<Graph::NodeID> ids;
        for (auto& b : def.blocks)
        {
            auto proc = makeBlock (b);
            for (auto& [id, value] : b.params)
                if (auto* p = findParam (*proc, id))
                    p->setValueNotifyingHost (p->convertTo0to1 (value));
            blockProcs.push_back (proc.get());
            auto node = g->addNode (std::move (proc));
            node->setBypassed (b.off);
            ids.push_back (node->nodeID);
        }
        for (auto& c : def.cables)
            g->addConnection ({ { c.src < 0 ? in->nodeID : ids[(size_t) c.src], c.srcCh }, { c.dst < 0 ? out->nodeID : ids[(size_t) c.dst], c.dstCh } });
        return g;
    }

    PbModule def;
    juce::String text, key, problem;
    bool valid = false;
    std::vector<ModuleBase*> blockProcs;                      // appartiennent a "inner"
    std::vector<Link> links;
    std::unique_ptr<Graph> inner;
    juce::SpinLock lock;
    std::atomic<int> halted { 0 };
    double load = 0.0, sampleRate = 48000.0;
    int blockSize = 512;
};

//==============================================================================
// Petit ecran d'un module cree : onde, niveau ou spectre du son qui en sort.
class ModuleScreen : public juce::Component, private juce::Timer
{
public:
    explicit ModuleScreen (CommunityModule& m) : module (m)
    {
        setInterceptsMouseClicks (false, false);
        if (module.demoScreen)
        {
            for (int i = 0; i < (int) wave.size(); ++i)
                wave[(size_t) i] = 0.45f * std::sin ((float) i * 0.021f) + 0.16f * std::sin ((float) i * 0.063f + 0.6f);
            for (int i = 0; i < (int) bands.size(); ++i)
                bands[(size_t) i] = 0.12f + 0.75f * std::abs (std::sin ((float) i * 0.37f + 0.7f)) * (1.0f - (float) i / 48.0f);
            level[0] = 0.35f;
            level[1] = 0.22f;
        }
        else
            startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& d = module.definition();
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (theme().canvas.darker (0.35f));
        g.fillRoundedRectangle (r, 6.0f);
        const auto in = r.reduced (6.0f, 5.0f);
        const auto col = d.colour.brighter (0.35f);

        if (d.screen == 2)                                            // niveau, gauche et droite
        {
            const float h = juce::jmin (12.0f, in.getHeight() * 0.36f);
            for (int c = 0; c < 2; ++c)
            {
                const auto bar = juce::Rectangle<float> (in.getX(), in.getCentreY() + (c == 0 ? -h - 2.0f : 2.0f), in.getWidth(), h);
                g.setColour (col.withAlpha (0.14f));
                g.fillRoundedRectangle (bar, 2.5f);
                const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (level[c], -60.0f) + 60.0f) / 63.0f);
                g.setColour (level[c] > 1.0f ? theme().meterHot : col);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * v), 2.5f);
            }
        }
        else if (d.screen == 3)                                       // spectre
        {
            const int n = (int) bands.size();
            const float w = in.getWidth() / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float h = juce::jmax (1.0f, bands[(size_t) i] * in.getHeight());
                g.setColour (col.withAlpha (0.45f + 0.55f * bands[(size_t) i]));
                g.fillRect (in.getX() + (float) i * w, in.getBottom() - h, juce::jmax (1.0f, w - 1.5f), h);
            }
        }
        else                                                          // onde, calee sur un passage par zero pour rester stable
        {
            juce::Path p;
            const int n = juce::jmax (2, (int) in.getWidth());
            int start = 0;
            for (int i = 1; i < 700; ++i)
                if (wave[(size_t) i - 1] < 0.0f && wave[(size_t) i] >= 0.0f) { start = i; break; }
            for (int i = 0; i < n; ++i)
            {
                const float v = juce::jlimit (-1.0f, 1.0f, wave[(size_t) (start + i * 1200 / n)] * 1.4f);
                const float x = in.getX() + (float) i, y = in.getCentreY() - v * in.getHeight() * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (col.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (4.0f));
            g.setColour (col);
            g.strokePath (p, juce::PathStrokeType (1.6f));
        }
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }

private:
    void timerCallback() override
    {
        if (! isShowing())
            return;
        const int pos = module.scopePos.load (std::memory_order_acquire);
        float loudest = 0.0f;
        for (int i = 0; i < CommunityModule::scopeSize; ++i)
        {
            wave[(size_t) i] = module.scope[(size_t) ((pos + i) % CommunityModule::scopeSize)].load (std::memory_order_relaxed);
            loudest = juce::jmax (loudest, std::abs (wave[(size_t) i]));
        }
        const bool still = pos == lastPos;                            // rien de neuf : son arrete ou module eteint
        lastPos = pos;
        if (still)
            wave.fill (0.0f);

        float moving = 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            const float now = (c == 0 ? module.peakL : module.peakR).exchange (0.0f);
            level[c] = juce::jmax (now, level[c] * 0.86f);
            if (level[c] < 0.0005f) level[c] = 0.0f;
            moving += level[c];
        }
        if (module.definition().screen == 3)
        {
            std::array<float, 2 * CommunityModule::scopeSize> data {};
            for (int i = 0; i < CommunityModule::scopeSize; ++i)
                data[(size_t) i] = wave[(size_t) i];
            window.multiplyWithWindowingTable (data.data(), (size_t) CommunityModule::scopeSize);
            fft.performFrequencyOnlyForwardTransform (data.data(), true);
            const float top = (float) CommunityModule::scopeSize * 0.5f;
            for (int i = 0; i < (int) bands.size(); ++i)
            {
                const auto edge = [&] (int k) { return 2.0f * std::pow (top / 2.5f, (float) k / (float) bands.size()); };
                float m = 0.0f;
                for (int k = (int) edge (i); k <= juce::jmax ((int) edge (i), (int) edge (i + 1) - 1); ++k)
                    m = juce::jmax (m, data[(size_t) k]);
                const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (m / (top * 0.5f), -72.0f) + 72.0f) / 72.0f);
                bands[(size_t) i] = juce::jmax (v, bands[(size_t) i] * 0.84f);
                if (bands[(size_t) i] < 0.004f) bands[(size_t) i] = 0.0f;
                moving += bands[(size_t) i];
            }
        }
        const bool alive = loudest > 0.0f && ! still;
        if (alive || moving > 0.0f || wasAlive)
            repaint();
        wasAlive = alive || moving > 0.0f;
    }

    CommunityModule& module;
    std::array<float, CommunityModule::scopeSize> wave {};
    std::array<float, 36> bands {};
    float level[2] { 0.0f, 0.0f };
    juce::dsp::FFT fft { 11 };
    juce::dsp::WindowingFunction<float> window { (size_t) CommunityModule::scopeSize, juce::dsp::WindowingFunction<float>::hann };
    int lastPos = -1;
    bool wasAlive = false;
};

//==============================================================================
// Contenu de la boite : les boutons choisis par le createur (ronds, en lignes ou verticaux), sur plusieurs colonnes, sous un ecran facultatif.
class CommunityPanel : public ModulePanel, private juce::Timer
{
public:
    explicit CommunityPanel (CommunityModule& m) : module (m)
    {
        const auto& d = module.definition();
        for (int i = 0; i < (int) d.controls.size(); ++i)
            if (auto* p = module.controlParam (i))
                addCell (*p, d.controls[(size_t) i].name);

        if (d.screen != 0)
            addAndMakeVisible (*(screen = std::make_unique<ModuleScreen> (module)));
        addChildComponent (warning);
        warning.onClick = [this] { module.restart(); timerCallback(); };
        timerCallback();
        startTimer (400);
    }

    int numRows() const { return ((int) cells.size() + columns() - 1) / columns(); }

    int heightForWidth (int) const override
    {
        const int body = numRows() * cellHeight();
        return (cells.empty() ? 4 : body + 4) + screenHeight() + (warning.isVisible() ? rowH + 6 : 0);
    }

    void setMetrics (int rowHeight, float fontSize) override
    {
        rowH = rowHeight;
        font = fontSize;
        for (auto& c : cells)
        {
            c->label.setFont (juce::Font (juce::FontOptions (font)));
            c->label.setColour (juce::Label::textColourId, theme().textDim);
            if (c->slider != nullptr)
            {
                c->slider->setColour (juce::Slider::rotarySliderFillColourId, module.definition().colour);
                if (! rows())
                    c->slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, juce::roundToInt (font * 1.5f));
                else
                    c->slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, juce::roundToInt (font * 5.6f), rowH - 4);
            }
        }
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        if (warning.isVisible())
            warning.setBounds (b.removeFromBottom (rowH + 6).reduced (0, 2));
        if (screen != nullptr)
            screen->setBounds (b.removeFromTop (screenHeight()).withTrimmedBottom (6));
        const int cols = columns(), w = b.getWidth() / cols, h = cellHeight();
        for (int i = 0; i < (int) cells.size(); ++i)
        {
            auto& c = *cells[(size_t) i];
            auto r = juce::Rectangle<int> (b.getX() + (i % cols) * w, b.getY() + (i / cols) * h, w, h).reduced (rows() ? 2 : 3, 1);
            if (! rows())
            {
                c.label.setBounds (r.removeFromTop (juce::roundToInt (font * 1.5f)));
                if (c.slider != nullptr) c.slider->setBounds (r);
                if (c.combo != nullptr)  c.combo->setBounds (r.withSizeKeepingCentre (r.getWidth(), rowH));
            }
            else
            {
                c.label.setBounds (r.removeFromLeft (juce::roundToInt (font * 5.8f)));
                if (c.slider != nullptr) c.slider->setBounds (r);
                if (c.combo != nullptr)  c.combo->setBounds (r.reduced (0, 1));
            }
        }
    }

private:
    struct Cell
    {
        juce::Label label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::SliderParameterAttachment> sliderAttachment;
        std::unique_ptr<juce::ComboBoxParameterAttachment> comboAttachment;
    };

    bool rows() const { return module.definition().style == 1; }       // sinon : boutons ronds ou curseurs verticaux
    int screenHeight() const { return screen == nullptr ? 0 : juce::roundToInt ((float) rowH * (module.definition().screen == 2 ? 1.8f : 3.2f)); }
    int columns() const { return juce::jlimit (1, juce::jmax (1, (int) cells.size()), module.definition().columns); }
    int cellHeight() const
    {
        static const float knob[] = { 1.5f, 2.0f, 3.0f }, fader[] = { 3.4f, 5.0f, 7.0f };
        const auto& d = module.definition();
        return rows() ? rowH : juce::roundToInt (font * 3.0f + (float) rowH * (d.style == 2 ? fader : knob)[d.size]) + 6;
    }

    void addCell (juce::RangedAudioParameter& p, const juce::String& name)
    {
        const auto& d = module.definition();
        auto c = std::make_unique<Cell>();
        c->label.setText (name, juce::dontSendNotification);
        c->label.setJustificationType (rows() ? juce::Justification::centredLeft : juce::Justification::centred);
        c->label.setMinimumHorizontalScale (0.7f);
        c->label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (c->label);

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&p))
        {
            c->combo = std::make_unique<juce::ComboBox>();
            c->combo->addItemList (choice->choices, 1);
            c->comboAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (p, *c->combo);
            c->combo->setTitle (name);
            addAndMakeVisible (*c->combo);
        }
        else
        {
            static const juce::Slider::SliderStyle shapes[] = { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::LinearHorizontal, juce::Slider::LinearVertical };
            c->slider = std::make_unique<juce::Slider> (shapes[d.style], rows() ? juce::Slider::TextBoxRight : juce::Slider::TextBoxBelow);
            auto& s = *c->slider;
            s.getProperties().set ("face", d.face);
            c->sliderAttachment = std::make_unique<juce::SliderParameterAttachment> (p, s);
            s.setScrollWheelEnabled (false);
            s.setDoubleClickReturnValue (true, (double) p.convertFrom0to1 (p.getDefaultValue()));
            const auto unit = p.getLabel();
            const auto span = s.getMaximum() - s.getMinimum();
            s.textFromValueFunction = [unit, span] (double v)
            {
                const int decimals = unit == "Hz" || unit == "%" ? 0 : (span <= 3.0 ? 2 : 1);
                return (decimals == 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, decimals)) + " " + unit;
            };
            s.valueFromTextFunction = [] (const juce::String& t) { return t.replaceCharacter (',', '.').getDoubleValue(); };
            s.updateText();
            s.setTitle (name);
            addAndMakeVisible (s);
        }
        cells.push_back (std::move (c));
    }

    void timerCallback() override
    {
        juce::String t;
        if (! module.isValid())                                              t = module.error();
        else if (module.haltReason() == CommunityModule::Halt::badSound)     t = fr ("Arrêté : son instable. Cliquer pour relancer");
        else if (module.haltReason() == CommunityModule::Halt::tooSlow)      t = fr ("Arrêté : trop lourd pour ce PC. Cliquer pour relancer");

        warning.setButtonText (t);
        warning.setTooltip (t);
        warning.setEnabled (module.isValid());
        if (warning.isVisible() != t.isNotEmpty())
        {
            warning.setVisible (t.isNotEmpty());
            if (onHeightChanged)
                onHeightChanged();
        }
    }

    CommunityModule& module;
    std::unique_ptr<ModuleScreen> screen;
    std::vector<std::unique_ptr<Cell>> cells;
    juce::TextButton warning;
    int rowH = 22;
    float font = 12.0f;
};

inline std::unique_ptr<ModulePanel> CommunityModule::createPanel() { return std::make_unique<CommunityPanel> (*this); }

inline int CommunityModule::preferredBodyWidth (int metricsWidth) const
{
    const int cols = juce::jlimit (1, juce::jmax (1, (int) def.controls.size()), def.columns);
    static const float knob[] = { 0.34f, 0.42f, 0.54f };
    const int w = def.style == 1 ? cols * metricsWidth : cols * juce::roundToInt ((float) metricsWidth * (def.style == 2 ? 0.34f : knob[def.size])) + 16;
    return juce::jlimit (metricsWidth, 1000, w);
}

//==============================================================================
// Une brique seule dans le circuit : un petit module qui ne contient qu'elle, avec tous ses reglages visibles.
inline PbModule wrapBlock (const PbBlock& block)
{
    PbModule m;
    m.name = blockName (block.kind, block.code);
    m.blocks.push_back (block);
    m.blocks.front().x = m.blocks.front().y = 0;
    m.blocks.front().off = false;
    m.cables = chainCables (1);
    m.style = 1;
    m.columns = 1;
    m.icon = "code";
    if (auto* b = findBrick (block.kind))
    {
        m.icon = b->icon;
        m.colour = brickColour (b->group);
    }
    const auto proto = makeBlock (block);
    for (auto* p : proto->getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            PbControl c;
            c.id = "c" + juce::String ((int) m.controls.size() + 1);
            c.name = pbm::cleanText (r->getName (32), 24);
            const auto it = block.params.find (r->paramID);
            c.value = it != block.params.end() ? r->convertTo0to1 (it->second) : r->getDefaultValue();
            c.targets.push_back ({ 0, r->paramID, r->convertFrom0to1 (0.0f), r->convertFrom0to1 (1.0f) });
            m.controls.push_back (std::move (c));
        }
    return m;
}

// L'inverse : le bloc d'un module qui n'est qu'une brique (ou qu'un code). nullopt pour tout autre module.
inline std::optional<PbBlock> asSingleBlock (CommunityModule& m)
{
    const auto& d = m.definition();
    if (! m.isValid() || d.blocks.size() != 1 || ! isScriptBlock (d.blocks.front().kind) || ! isChain (d))
        return std::nullopt;
    return m.currentBlocks().front();
}

//==============================================================================
// Circuit -> module : decrit les boites choisies. Echoue (avec une explication) si une seule boite ne pourrait pas les remplacer.
struct PbExtraction
{
    bool ok = false;
    juce::String error;
    PbModule module;
    std::vector<Graph::NodeID> nodes;                                 // les boites, dans l'ordre des blocs
};

inline PbExtraction extractModule (Graph& g, const std::vector<Graph::NodeID>& chosen)
{
    PbExtraction x;
    auto fail = [&x] (const char* message) { x.ok = false; x.error = fr (message); return x; };

    int cost = 0;
    for (auto id : chosen)
    {
        auto n = g.getNodeForId (id);
        auto* m = n != nullptr ? dynamic_cast<ModuleBase*> (n->getProcessor()) : nullptr;
        if (m == nullptr || m->getRole() != Role::effect)
            continue;                                                 // les entrees et les sorties restent dans le circuit
        if (dynamic_cast<PluginModule*> (m) != nullptr)
            return fail ("Un plugin VST3 ne peut pas être mis dans un module : il ne marcherait pas chez les autres. Choisis d'autres boîtes.");
        auto* made = dynamic_cast<CommunityModule*> (m);
        if (made != nullptr && ! asSingleBlock (*made).has_value())
            return fail ("Une de ces boîtes est déjà un module créé. Ouvre-la d'abord en boîtes séparées (menu ••• de la boîte).");
        if (made == nullptr && ! isAllowedBlock (m->kindId()))
            continue;
        cost += made != nullptr ? costOf (*makeBlock (made->definition().blocks.front())) : blockCost (m->kindId());
        x.nodes.push_back (id);
    }
    if (x.nodes.empty())
        return fail ("Ajoute d'abord des effets dans le circuit, puis choisis ceux qui formeront ton module (Ctrl + clic).");
    if ((int) x.nodes.size() > pbm::maxBlocks || cost > pbm::maxCost)
        return fail ("Il y a trop de boîtes pour un seul module.");

    auto xOf = [&g] (Graph::NodeID id) { return (int) g.getNodeForId (id)->properties.getWithDefault ("x", 0); };
    std::stable_sort (x.nodes.begin(), x.nodes.end(), [&] (auto a, auto b) { return xOf (a) < xOf (b); });

    std::map<juce::uint32, int> index;
    int minX = 1 << 20, minY = 1 << 20;
    for (auto id : x.nodes)
    {
        index[id.uid] = (int) index.size();
        auto n = g.getNodeForId (id);
        minX = juce::jmin (minX, xOf (id));
        minY = juce::jmin (minY, (int) n->properties.getWithDefault ("y", 0));
    }

    for (auto id : x.nodes)
    {
        auto n = g.getNodeForId (id);
        auto* m = dynamic_cast<ModuleBase*> (n->getProcessor());
        auto* made = dynamic_cast<CommunityModule*> (m);
        PbBlock b;
        if (made != nullptr) b = *asSingleBlock (*made);
        else                 b.kind = m->kindId();
        b.x = xOf (id) - minX;
        b.y = (int) n->properties.getWithDefault ("y", 0) - minY;
        b.off = moduleIsOff (*n);
        for (auto* p : m->getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p); r != nullptr && made == nullptr)
                b.params[r->paramID] = r->convertFrom0to1 (r->getValue());
        x.module.blocks.push_back (std::move (b));
    }

    // Cables : ceux de l'interieur tels quels ; ceux qui traversent la frontiere passent par l'entree / la sortie du module.
    using Port = std::pair<juce::uint32, int>;
    std::map<Port, std::set<Port>> entering, leaving;                 // prise interieure -> sources ; prise exterieure -> boites
    std::set<Port> hasInput, hasOutput;
    for (auto& c : g.getConnections())
    {
        const auto s = index.find (c.source.nodeID.uid), d = index.find (c.destination.nodeID.uid);
        const Port sp { c.source.nodeID.uid, c.source.channelIndex }, dp { c.destination.nodeID.uid, c.destination.channelIndex };
        if (s != index.end())  hasOutput.insert (sp);
        if (d != index.end())  hasInput.insert (dp);
        if (s != index.end() && d != index.end())   x.module.cables.push_back ({ s->second, sp.second, d->second, dp.second });
        else if (d != index.end())                  entering[dp].insert (sp);
        else if (s != index.end())                  leaving[dp].insert (sp);
    }

    std::map<int, std::set<Port>> fromChannel, toChannel;             // canal du module -> tout ce qui y arrive / tout ce qui en sort
    for (auto& [port, sources] : entering)
        for (auto& s : sources)
            fromChannel[s.second & 1].insert (s);
    for (auto& [port, boxes] : leaving)
        toChannel[port.second & 1].insert (boxes.begin(), boxes.end());

    for (auto& [port, sources] : entering)
        for (int ch = 0; ch < 2; ++ch)
        {
            size_t used = 0;
            for (auto& s : sources)
                used += (s.second & 1) == ch ? 1u : 0u;
            if (used == 0)
                continue;
            if (used != fromChannel[ch].size())
                return fail ("Ces boîtes reçoivent des sons différents : un module n'a qu'une seule entrée. Choisis des boîtes qui se suivent.");
            x.module.cables.push_back ({ pbm::ioEnd, ch, index[port.first], port.second });
        }
    for (auto& [port, boxes] : leaving)
        if (boxes != toChannel[port.second & 1])
            return fail ("Ces boîtes envoient des sons différents : un module n'a qu'une seule sortie. Choisis des boîtes qui se suivent.");
    for (auto& [ch, boxes] : toChannel)
        for (auto& b : boxes)
            x.module.cables.push_back ({ index[b.first], b.second, pbm::ioEnd, ch });

    // une boite non choisie, placee entre deux boites choisies, recevrait le son du module et le lui renverrait
    {
        std::set<juce::uint32> after;
        for (auto& [port, boxes] : leaving)
            after.insert (port.first);
        for (bool grew = true; grew;)
        {
            grew = false;
            for (auto& c : g.getConnections())
                if (after.count (c.source.nodeID.uid) > 0 && index.count (c.destination.nodeID.uid) == 0)
                    grew = after.insert (c.destination.nodeID.uid).second || grew;
        }
        for (auto& [port, sources] : entering)
            for (auto& s : sources)
                if (after.count (s.first) > 0)
                    return fail ("Une autre boîte se trouve entre celles que tu as choisies. Choisis-la aussi.");
    }

    // boites pas encore branchees : le debut et la fin de la chaine servent d'entree et de sortie
    for (auto id : x.nodes)
        for (int ch = 0; ch < 2; ++ch)
        {
            if (entering.empty() && hasInput.count ({ id.uid, ch }) == 0)
                x.module.cables.push_back ({ pbm::ioEnd, ch, index[id.uid], ch });
            if (leaving.empty() && hasOutput.count ({ id.uid, ch }) == 0)
                x.module.cables.push_back ({ index[id.uid], ch, pbm::ioEnd, ch });
        }

    bool loop = false;
    if ((int) x.module.cables.size() > pbm::maxCables || ! pbm::cablesAreSound ((int) x.nodes.size(), x.module.cables, loop))
        return fail (loop ? "Les câbles de ce module forment une boucle." : "Aucun son ne peut sortir de ce module.");

    x.ok = true;
    return x;
}

// Groupes d'effets relies entre eux, parmi les boites donnees (micro d'un cote, musique de l'autre...), de haut en bas ; chacun de gauche a droite.
inline std::vector<std::vector<Graph::NodeID>> effectChains (Graph& g, const std::vector<Graph::NodeID>& among)
{
    std::map<juce::uint32, int> group;
    for (auto id : among)
        if (auto n = g.getNodeForId (id))
            if (auto* m = dynamic_cast<ModuleBase*> (n->getProcessor()))
                if (m->getRole() == Role::effect)
                    group.emplace (id.uid, (int) group.size());

    for (bool changed = true; changed;)
    {
        changed = false;
        for (auto& c : g.getConnections())
        {
            const auto a = group.find (c.source.nodeID.uid), b = group.find (c.destination.nodeID.uid);
            if (a == group.end() || b == group.end() || a->second == b->second)
                continue;
            a->second = b->second = juce::jmin (a->second, b->second);
            changed = true;
        }
    }

    std::map<int, std::vector<Graph::NodeID>> byGroup;
    for (auto& [uid, k] : group)
        byGroup[k].push_back (Graph::NodeID (uid));

    auto place = [&g] (Graph::NodeID id, const char* axis) { return (int) g.getNodeForId (id)->properties.getWithDefault (axis, 0); };
    std::vector<std::vector<Graph::NodeID>> chains;
    for (auto& [k, ids] : byGroup)
    {
        std::stable_sort (ids.begin(), ids.end(), [&] (auto a, auto b) { return place (a, "x") < place (b, "x"); });
        chains.push_back (ids);
    }
    std::stable_sort (chains.begin(), chains.end(), [&] (auto& a, auto& b) { return place (a.front(), "y") < place (b.front(), "y"); });
    return chains;
}

// Remplace des boites du circuit par un module, avec les memes branchements vers l'exterieur.
inline Graph::Node::Ptr replaceWithModule (Graph& g, const std::vector<Graph::NodeID>& nodes, std::unique_ptr<CommunityModule> module)
{
    std::set<juce::uint32> inside;
    int x = 1 << 20, y = 1 << 20;
    for (auto id : nodes)
        if (auto n = g.getNodeForId (id))
        {
            inside.insert (id.uid);
            x = juce::jmin (x, (int) n->properties.getWithDefault ("x", 0));
            y = juce::jmin (y, (int) n->properties.getWithDefault ("y", 0));
        }

    std::set<std::pair<int, std::pair<juce::uint32, int>>> sources, dests;
    for (auto& c : g.getConnections())
    {
        const bool s = inside.count (c.source.nodeID.uid) > 0, d = inside.count (c.destination.nodeID.uid) > 0;
        if (d && ! s) sources.insert ({ c.source.channelIndex & 1, { c.source.nodeID.uid, c.source.channelIndex } });
        if (s && ! d) dests.insert ({ c.destination.channelIndex & 1, { c.destination.nodeID.uid, c.destination.channelIndex } });
    }

    auto node = g.addNode (std::move (module));
    if (node == nullptr)
        return nullptr;
    node->properties.set ("x", inside.empty() ? 0 : x);
    node->properties.set ("y", inside.empty() ? 0 : y);
    for (auto id : nodes)
        g.removeNode (id);
    for (auto& [ch, p] : sources) g.addConnection ({ { Graph::NodeID (p.first), p.second }, { node->nodeID, ch } });
    for (auto& [ch, p] : dests)   g.addConnection ({ { node->nodeID, ch }, { Graph::NodeID (p.first), p.second } });
    return node;
}

// Remplace un module cree par une autre version de lui-meme : position, cables et interrupteur sont gardes.
inline Graph::Node::Ptr swapModule (Graph& g, Graph::NodeID oldId, std::unique_ptr<CommunityModule> module, bool keepPositions)
{
    auto old = g.getNodeForId (oldId);
    if (old == nullptr)
        return nullptr;
    if (keepPositions)
        if (auto* before = dynamic_cast<CommunityModule*> (old->getProcessor()))
            for (int i = 0; i < (int) before->definition().controls.size(); ++i)
                if (auto* p = findParam (*module, before->definition().controls[(size_t) i].id))
                    p->setValueNotifyingHost (before->getControlPosition (i));

    const auto connections = g.getConnections();
    const auto props = old->properties;
    auto node = g.addNode (std::move (module));
    if (node == nullptr)
        return nullptr;
    for (auto& nv : props)
        if (nv.name != juce::Identifier ("w"))
            node->properties.set (nv.name, nv.value);
    g.removeNode (oldId);
    for (auto c : connections)
    {
        if (c.source.nodeID == oldId)           c.source.nodeID = node->nodeID;
        else if (c.destination.nodeID == oldId) c.destination.nodeID = node->nodeID;
        else continue;
        g.addConnection (c);
    }
    return node;
}

// Module -> circuit : remet les boites separees, avec les reglages actuels.
inline bool explodeModule (Graph& g, Graph::NodeID id)
{
    auto n = g.getNodeForId (id);
    auto* m = n != nullptr ? dynamic_cast<CommunityModule*> (n->getProcessor()) : nullptr;
    if (m == nullptr || ! m->isValid() || asSingleBlock (*m).has_value())       // une brique seule est deja ouverte
        return false;

    const auto blocks = m->currentBlocks();
    const auto cables = m->definition().cables;
    const int x = (int) n->properties.getWithDefault ("x", 0), y = (int) n->properties.getWithDefault ("y", 0);
    std::vector<Graph::NodeAndChannel> sources[2], dests[2];
    for (auto& c : g.getConnections())
    {
        if (c.destination.nodeID == id) sources[c.destination.channelIndex & 1].push_back (c.source);
        if (c.source.nodeID == id)      dests[c.source.channelIndex & 1].push_back (c.destination);
    }

    std::vector<Graph::NodeID> ids;
    for (auto& b : blocks)
    {
        std::unique_ptr<ModuleBase> proc;
        if (isScriptBlock (b.kind))
            proc = std::make_unique<CommunityModule> (wrapBlock (b));
        else
        {
            proc = makeBlock (b);
            for (auto& [param, value] : b.params)
                if (auto* p = findParam (*proc, param))
                    p->setValueNotifyingHost (p->convertTo0to1 (value));
        }
        auto node = g.addNode (std::move (proc));
        node->properties.set ("x", x + b.x);
        node->properties.set ("y", y + b.y);
        node->properties.set ("off", b.off ? 1 : 0);
        ids.push_back (node->nodeID);
    }
    g.removeNode (id);

    for (auto& c : cables)
    {
        const auto from = c.src < 0 ? sources[c.srcCh] : std::vector<Graph::NodeAndChannel> { { ids[(size_t) c.src], c.srcCh } };
        const auto to = c.dst < 0 ? dests[c.dstCh] : std::vector<Graph::NodeAndChannel> { { ids[(size_t) c.dst], c.dstCh } };
        for (auto& s : from)
            for (auto& d : to)
                g.addConnection ({ s, d });
    }
    applyBypass (g);
    return true;
}

} // namespace pb

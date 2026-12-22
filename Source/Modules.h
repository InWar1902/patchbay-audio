#pragma once

#include "Theme.h"
#include "Hub.h"
#include "Help.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <cmath>
#include <cstring>

// Modules audio du logiciel : tous les modules passent par ModuleBase.
// Pour ajouter un module : creer une classe derivee de ModuleBase (kindId unique),
// puis l'ajouter dans catalogue() en bas de ce fichier.

namespace pb
{
using Graph = juce::AudioProcessorGraph;

inline void raisePeak (std::atomic<float>& target, float value) noexcept
{
    float current = target.load (std::memory_order_relaxed);
    while (value > current && ! target.compare_exchange_weak (current, value, std::memory_order_relaxed)) {}
}

//==============================================================================
// Contenu d'une boite (curseurs automatiques, ou ecran special comme celui de l'EQ).
class ModulePanel : public juce::Component
{
public:
    virtual int heightForWidth (int width) const = 0;
    virtual void setMetrics (int rowHeight, float fontSize) = 0;
};

class IoModule;

//==============================================================================
// Panneau de curseurs genere automatiquement a partir des parametres d'un module.
class ParameterPanel : public ModulePanel
{
public:
    explicit ParameterPanel (juce::AudioProcessor& proc);

    int heightForWidth (int) const override { return (rows.size() + (deviceCombo != nullptr ? 1 : 0)) * rowH; }

    void setMetrics (int rowHeight, float fontSize) override
    {
        rowH = rowHeight;
        font = fontSize;

        deviceLabel.setFont (juce::Font (juce::FontOptions (font)));
        deviceLabel.setColour (juce::Label::textColourId, theme().textDim);

        for (auto* r : rows)
        {
            r->label.setFont (juce::Font (juce::FontOptions (font)));
            r->label.setColour (juce::Label::textColourId, theme().textDim);
            if (r->slider != nullptr)
                r->slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, juce::roundToInt (font * 5.6f), rowH - 4);
        }
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        const int labelW = juce::roundToInt (font * 5.8f);

        if (deviceCombo != nullptr)
        {
            auto line = b.removeFromTop (rowH).reduced (0, 1);
            deviceLabel.setBounds (line.removeFromLeft (labelW));
            deviceCombo->setBounds (line.reduced (0, 1));
        }

        for (auto* r : rows)
        {
            auto line = b.removeFromTop (rowH).reduced (0, 1);
            r->label.setBounds (line.removeFromLeft (labelW));
            if (r->slider != nullptr) r->slider->setBounds (line);
            if (r->combo != nullptr)  r->combo->setBounds (line.reduced (0, 1));
        }
    }

private:
    struct Row
    {
        explicit Row (juce::RangedAudioParameter& p) : label ({}, p.getName (32))
        {
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&p))
            {
                combo = std::make_unique<juce::ComboBox>();
                combo->addItemList (choice->choices, 1);
                comboAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (p, *combo);
            }
            else
            {
                slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                sliderAttachment = std::make_unique<juce::SliderParameterAttachment> (p, *slider);
                slider->setScrollWheelEnabled (false); // la molette sert au zoom du circuit
                slider->setDoubleClickReturnValue (true, (double) p.convertFrom0to1 (p.getDefaultValue()));

                const auto unit = p.getLabel();
                slider->textFromValueFunction = [unit] (double v)
                {
                    return (unit == "Hz" ? juce::String (juce::roundToInt (v)) : juce::String (v, 1)) + " " + unit;
                };
                slider->valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
                slider->updateText();
            }
        }

        juce::Label label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::SliderParameterAttachment> sliderAttachment;
        std::unique_ptr<juce::ComboBoxParameterAttachment> comboAttachment;
    };

    juce::OwnedArray<Row> rows;
    juce::Label deviceLabel;
    std::unique_ptr<juce::ComboBox> deviceCombo;
    int rowH = 22;
    float font = 12.0f;
};

//==============================================================================
enum class Role { source, effect, sink };

class ModuleBase : public juce::AudioProcessor
{
public:
    ModuleBase (juce::String moduleName, Role r, Family f)
        : AudioProcessor (layoutFor (r)), name (std::move (moduleName)), role (r), family (f)
    {
    }

    virtual const char* kindId() const = 0;

    // Donnees supplementaires a ecrire / lire dans le fichier de circuit (utile pour les plugins : identite + etat interne).
    virtual void saveExtra (juce::XmlElement&, bool /*withState*/) {}
    virtual void loadExtra (const juce::XmlElement&) {}

    // Contenu de la boite dans le circuit (par defaut : un curseur par parametre).
    virtual std::unique_ptr<ModulePanel> createPanel() { return std::make_unique<ParameterPanel> (*this); }
    // Largeur de boite souhaitee ; metricsWidth = largeur standard du reglage "Boites".
    virtual int preferredBodyWidth (int metricsWidth) const { return metricsWidth; }

    Role getRole() const { return role; }
    Family getFamily() const { return family; }

    // Niveau de sortie (lu par l'interface pour le petit vumetre du module).
    std::atomic<float> peak { 0.0f };

    const juce::String getName() const override { return name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto stereo = juce::AudioChannelSet::stereo();
        const bool inOk = (role == Role::source) ? l.getMainInputChannelSet().isDisabled()
                                                 : l.getMainInputChannelSet() == stereo;
        const bool outOk = (role == Role::sink) ? l.getMainOutputChannelSet().isDisabled()
                                                : l.getMainOutputChannelSet() == stereo;
        return inOk && outOk;
    }

private:
    static BusesProperties layoutFor (Role r)
    {
        BusesProperties p;
        if (r != Role::source) p = p.withInput ("Entree", juce::AudioChannelSet::stereo(), true);
        if (r != Role::sink)   p = p.withOutput ("Sortie", juce::AudioChannelSet::stereo(), true);
        return p;
    }

    juce::String name;
    Role role;
    Family family;
};

//==============================================================================
// Gain lisse (evite les craquements quand on bouge le curseur).
struct GainStage
{
    static float dbToGain (float db) { return db <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (db); }

    void prepare (double sampleRate, float target)
    {
        smooth.reset (sampleRate, 0.03);
        smooth.setCurrentAndTargetValue (target);
    }

    void apply (juce::AudioBuffer<float>& buffer, float target)
    {
        smooth.setTargetValue (target);
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        float* ch[2] = { nullptr, nullptr };
        for (int c = 0; c < nc; ++c)
            ch[c] = buffer.getWritePointer (c);

        for (int i = 0; i < n; ++i)
        {
            const float g = smooth.getNextValue();
            for (int c = 0; c < nc; ++c)
                ch[c][i] *= g;
        }
    }

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smooth;
};

inline juce::StringArray channelPairNames()
{
    juce::StringArray s;
    for (int i = 0; i < 8; ++i)
        s.add (juce::String (i * 2 + 1) + "-" + juce::String (i * 2 + 2));
    return s;
}

inline juce::AudioParameterFloat* makeGainParam()
{
    return new juce::AudioParameterFloat (juce::ParameterID { "gain", 1 }, "Gain",
                                          juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f,
                                          juce::AudioParameterFloatAttributes().withLabel ("dB"));
}

//==============================================================================
// Base des modules Entree / Sortie : un appareil Windows au choix + une paire de canaux.
// deviceName vide = "appareil principal" (celui de Reglages audio).
class IoModule : public ModuleBase
{
public:
    IoModule (juce::String name, Role r, Family f, bool input) : ModuleBase (std::move (name), r, f), isInputModule (input)
    {
        addParameter (pair = new juce::AudioParameterChoice (juce::ParameterID { "pair", 1 }, fr ("Canaux"), channelPairNames(), 0));
        addParameter (gainDb = makeGainParam());
    }

    void prepareToPlay (double sampleRate, int) override { stage.prepare (sampleRate, GainStage::dbToGain (gainDb->get())); }

    const bool isInputModule;
    juce::String deviceName;                    // modifie par l'interface, lu par syncDevices()
    std::atomic<Endpoint*> endpoint { nullptr }; // resolu par syncDevices() ; null = appareil principal
    juce::AudioParameterChoice* pair = nullptr;
    juce::AudioParameterFloat* gainDb = nullptr;

protected:
    Endpoint& resolved() const
    {
        if (auto* e = endpoint.load (std::memory_order_acquire))
            return *e;
        return isInputModule ? Hub::get().masterIn : Hub::get().masterOut;
    }

    GainStage stage;
};

//==============================================================================
// Entree : capte une paire de canaux d'un appareil.
class InputModule : public IoModule
{
public:
    InputModule() : IoModule (fr ("Entrée"), Role::source, Family::input, true) {}

    const char* kindId() const override { return "input"; }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto& e = resolved();
        const int n = buffer.getNumSamples();
        const int c0 = pair->getIndex() * 2;
        const int avail = e.numCh.load();

        for (int c = 0; c < 2 && c < buffer.getNumChannels(); ++c)
        {
            if (c0 + c < avail && c0 + c < e.block.getNumChannels() && n <= e.block.getNumSamples())
                buffer.copyFrom (c, 0, e.block, c0 + c, 0, n);
            else
                buffer.clear (c, 0, n);
        }

        stage.apply (buffer, GainStage::dbToGain (gainDb->get()));
        raisePeak (peak, buffer.getMagnitude (0, n));
    }
};

//==============================================================================
// Sortie : envoie le son vers une paire de canaux d'un appareil (plusieurs sorties sur la meme paire s'additionnent).
class OutputModule : public IoModule
{
public:
    OutputModule() : IoModule (fr ("Sortie"), Role::sink, Family::output, false) {}

    const char* kindId() const override { return "output"; }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto& e = resolved();
        const int n = buffer.getNumSamples();
        const int c0 = pair->getIndex() * 2;
        const int avail = e.numCh.load();

        stage.apply (buffer, GainStage::dbToGain (gainDb->get()));

        for (int c = 0; c < 2 && c < buffer.getNumChannels(); ++c)
            if (c0 + c < avail && c0 + c < e.block.getNumChannels() && n <= e.block.getNumSamples())
                e.block.addFrom (c0 + c, 0, buffer, c, 0, n);

        raisePeak (peak, buffer.getMagnitude (0, n));
    }
};

//==============================================================================
inline ParameterPanel::ParameterPanel (juce::AudioProcessor& proc)
{
    juce::String kind;
    if (auto* mb = dynamic_cast<ModuleBase*> (&proc))
        kind = mb->kindId();

    if (auto* io = dynamic_cast<IoModule*> (&proc))
    {
        deviceLabel.setText (fr ("Appareil"), juce::dontSendNotification);
        addAndMakeVisible (deviceLabel);

        deviceCombo = std::make_unique<juce::ComboBox>();
        const auto& names = io->isInputModule ? Hub::get().inputNames : Hub::get().outputNames;
        deviceCombo->addItem (fr ("Par défaut (Windows)"), 1);
        for (int i = 0; i < names.size(); ++i)
            deviceCombo->addItem (names[i], i + 2);

        if (io->deviceName.isEmpty())
        {
            deviceCombo->setSelectedId (1, juce::dontSendNotification);
        }
        else
        {
            if (! names.contains (io->deviceName))
                deviceCombo->addItem (io->deviceName + fr (" (absent)"), 1000);
            const int idx = names.indexOf (io->deviceName);
            deviceCombo->setSelectedId (idx >= 0 ? idx + 2 : 1000, juce::dontSendNotification);
        }

        deviceCombo->onChange = [this, io]
        {
            const int id = deviceCombo->getSelectedId();
            const auto& list = io->isInputModule ? Hub::get().inputNames : Hub::get().outputNames;
            if (id == 1)
                io->deviceName = {};
            else if (id >= 2 && id - 2 < list.size())
                io->deviceName = list[id - 2];
        };
        addAndMakeVisible (*deviceCombo);
        deviceCombo->setTooltip (paramTipByName (kind, fr ("Appareil")));
        deviceLabel.setTooltip (paramTipByName (kind, fr ("Appareil")));
    }

    for (auto* p : proc.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            auto* r = rows.add (new Row (*ranged));
            addAndMakeVisible (r->label);
            if (r->slider != nullptr) addAndMakeVisible (*r->slider);
            if (r->combo != nullptr)  addAndMakeVisible (*r->combo);

            const auto tip = paramTip (kind, ranged->paramID);
            if (tip.isNotEmpty())
            {
                r->label.setTooltip (tip);
                if (r->slider != nullptr) r->slider->setTooltip (tip);
                if (r->combo != nullptr)  r->combo->setTooltip (tip);
            }
        }
    }
    setMetrics (22, 12.0f);
}

//==============================================================================
class GainModule : public ModuleBase
{
public:
    GainModule() : ModuleBase ("Gain", Role::effect, Family::tools)
    {
        addParameter (gainDb = makeGainParam());
    }

    const char* kindId() const override { return "gain"; }

    void prepareToPlay (double sampleRate, int) override { stage.prepare (sampleRate, GainStage::dbToGain (gainDb->get())); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        stage.apply (buffer, GainStage::dbToGain (gainDb->get()));
        raisePeak (peak, buffer.getMagnitude (0, buffer.getNumSamples()));
    }

    juce::AudioParameterFloat* gainDb = nullptr;

private:
    GainStage stage;
};

//==============================================================================
// Filtre biquad (formules RBJ), sans allocation : sur dans le thread audio.
struct Biquad
{
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    void setLowShelf (double fs, double f0, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
        const double cw = std::cos (w0);
        const double alpha = std::sin (w0) / 2.0 * std::sqrt (2.0);
        const double sA = 2.0 * std::sqrt (A) * alpha;
        set (A * ((A + 1) - (A - 1) * cw + sA),
             2.0 * A * ((A - 1) - (A + 1) * cw),
             A * ((A + 1) - (A - 1) * cw - sA),
             (A + 1) + (A - 1) * cw + sA,
             -2.0 * ((A - 1) + (A + 1) * cw),
             (A + 1) + (A - 1) * cw - sA);
    }

    void setHighShelf (double fs, double f0, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
        const double cw = std::cos (w0);
        const double alpha = std::sin (w0) / 2.0 * std::sqrt (2.0);
        const double sA = 2.0 * std::sqrt (A) * alpha;
        set (A * ((A + 1) + (A - 1) * cw + sA),
             -2.0 * A * ((A - 1) + (A + 1) * cw),
             A * ((A + 1) + (A - 1) * cw - sA),
             (A + 1) - (A - 1) * cw + sA,
             2.0 * ((A - 1) - (A + 1) * cw),
             (A + 1) - (A - 1) * cw - sA);
    }

    void setPeak (double fs, double f0, double dB, double q)
    {
        const double A = std::pow (10.0, dB / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
        const double cw = std::cos (w0);
        const double alpha = std::sin (w0) / (2.0 * q);
        set (1.0 + alpha * A, -2.0 * cw, 1.0 - alpha * A,
             1.0 + alpha / A, -2.0 * cw, 1.0 - alpha / A);
    }

    float process (float x, int ch) noexcept
    {
        const double in = (double) x;
        const double y = b0 * in + z1[ch];
        z1[ch] = b1 * in - a1 * y + z2[ch];
        z2[ch] = b2 * in - a2 * y;
        return (float) y;
    }

private:
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0;
        a1 = na1 / a0; a2 = na2 / a0;
    }

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1[2] { 0.0, 0.0 }, z2[2] { 0.0, 0.0 };
};

class EqModule : public ModuleBase
{
public:
    EqModule() : ModuleBase (fr ("EQ 3 bandes"), Role::effect, Family::eq)
    {
        const auto db = juce::AudioParameterFloatAttributes().withLabel ("dB");
        addParameter (low = new juce::AudioParameterFloat (juce::ParameterID { "low", 1 }, fr ("Graves"),
                                                           juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
        addParameter (mid = new juce::AudioParameterFloat (juce::ParameterID { "mid", 1 }, fr ("Médiums"),
                                                           juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
        addParameter (midFreq = new juce::AudioParameterFloat (juce::ParameterID { "midf", 1 }, fr ("Fréq. méd."),
                                                               juce::NormalisableRange<float> (200.0f, 5000.0f, 1.0f, 0.4f), 1000.0f,
                                                               juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        addParameter (high = new juce::AudioParameterFloat (juce::ParameterID { "high", 1 }, fr ("Aigus"),
                                                            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    }

    const char* kindId() const override { return "eq3"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        lowShelf.reset(); midPeak.reset(); highShelf.reset();
        dirty = true;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        updateCoefficients();

        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        for (int c = 0; c < nc; ++c)
        {
            auto* d = buffer.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                float x = d[i];
                x = lowShelf.process (x, c);
                x = midPeak.process (x, c);
                x = highShelf.process (x, c);
                d[i] = x;
            }
        }

        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    juce::AudioParameterFloat* low = nullptr;
    juce::AudioParameterFloat* mid = nullptr;
    juce::AudioParameterFloat* midFreq = nullptr;
    juce::AudioParameterFloat* high = nullptr;

private:
    void updateCoefficients()
    {
        const float l = low->get(), m = mid->get(), f = midFreq->get(), h = high->get();
        if (! dirty && l == cLow && m == cMid && f == cFreq && h == cHigh)
            return;

        cLow = l; cMid = m; cFreq = f; cHigh = h;
        dirty = false;

        const double fmax = 0.45 * fs;
        lowShelf.setLowShelf (fs, juce::jmin (120.0, fmax), (double) l);
        midPeak.setPeak (fs, juce::jmin ((double) f, fmax), (double) m, 0.9);
        highShelf.setHighShelf (fs, juce::jmin (6000.0, fmax), (double) h);
    }

    Biquad lowShelf, midPeak, highShelf;
    double fs = 48000.0;
    bool dirty = true;
    float cLow = 0.0f, cMid = 0.0f, cFreq = 0.0f, cHigh = 0.0f;
};

//==============================================================================
// Interrupteur on/off de chaque module (en-tete de la boite) et bypass general (barre d'outils).
//  - "off" d'un module = propriete "off" du noeud (enregistree dans le circuit, annulable).
//  - Un module "off" est contourne : un effet laisse passer le son tel quel, une Entree devient silencieuse, une Sortie n'envoie plus rien.
//  - Le bypass general contourne tous les modules de traitement (effets) d'un coup, sans toucher a leur "off" ; il n'est pas enregistre.
inline std::atomic<bool>& globalBypass()
{
    static std::atomic<bool> b { false };
    return b;
}

inline bool moduleIsOff (const Graph::Node& n) { return (int) n.properties.getWithDefault ("off", 0) != 0; }

inline void applyBypass (Graph& graph)
{
    const bool all = globalBypass().load();
    for (int i = 0; i < graph.getNumNodes(); ++i)
    {
        auto n = graph.getNode (i);
        auto* m = dynamic_cast<ModuleBase*> (n->getProcessor());
        if (m == nullptr)
            continue;

        const bool want = moduleIsOff (*n) || (all && m->getRole() == Role::effect);
        if (n->isBypassed() != want)
            n->setBypassed (want);
    }
}

//==============================================================================
// Relie les modules Entree / Sortie du circuit a leurs appareils (ouvre ceux qui servent, ferme les autres).
// A appeler depuis le thread de l'interface, regulierement et a chaque Marche / Arret.
inline void syncDevices (Graph& graph, juce::AudioDeviceManager& dm, bool engineRunning)
{
    auto& hub = Hub::get();
    hub.masterInName = dm.getAudioDeviceSetup().inputDeviceName;
    hub.masterOutName = dm.getAudioDeviceSetup().outputDeviceName;

    std::vector<Endpoint*> wanted;
    for (int i = 0; i < graph.getNumNodes(); ++i)
    {
        auto* io = dynamic_cast<IoModule*> (graph.getNode (i)->getProcessor());
        if (io == nullptr)
            continue;

        // vide = appareil par defaut de Windows
        const auto name = io->deviceName.isNotEmpty() ? io->deviceName
                                                      : (io->isInputModule ? hub.defaultInName : hub.defaultOutName);
        const auto& masterName = io->isInputModule ? hub.masterInName : hub.masterOutName;
        Endpoint* target = nullptr;
        if (name.isNotEmpty() && name != masterName)
        {
            target = hub.acquire (name, io->isInputModule);
            if (target != nullptr)
                wanted.push_back (target);
        }
        io->endpoint.store (target, std::memory_order_release);
    }

    bool triedOpen = false;
    for (int i = 0; i < hub.getNumExtras(); ++i)
    {
        auto* e = hub.getExtra (i);
        const bool needed = std::find (wanted.begin(), wanted.end(), e) != wanted.end();
        if (needed && engineRunning)
        {
            if (e->running.load())
                continue;
            if (triedOpen)                      // un seul appareil a ouvrir par passage : l'interface reste fluide
                continue;
            triedOpen = true;
            hub.open (*e, dm);
        }
        else
            hub.close (*e);
    }
}

} // namespace pb

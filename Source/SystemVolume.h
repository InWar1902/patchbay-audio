#pragma once

#include "Modules.h"

// Module "Volume systeme" : affiche et regle le volume de Windows (le meme que celui de la barre des taches).
// Aucun son ne passe dedans, il n'a donc pas de prise. Tout appel a Windows se fait dans un fil a part :
// si le service audio de Windows bloque, l'interface continue de repondre.
// Le volume n'est jamais enregistre dans le circuit : ouvrir un circuit ne change pas le volume du PC.

namespace pb
{
struct VolumeState
{
    float volume = 0.0f;                     // 0..1, comme dans Windows
    bool muted = false;
    float level[2] { 0.0f, 0.0f };           // ce que l'appareil joue en ce moment, gauche et droite
};

// Acces au volume d'un appareil. La vraie version est dans WindowsVolume.h ; les controles en utilisent une fausse.
struct VolumeBackend
{
    virtual ~VolumeBackend() = default;
    virtual bool open (const juce::String& device) = 0;      // vide = appareil par defaut de Windows
    virtual bool read (VolumeState&) = 0;                    // false = appareil debranche
    virtual void setVolume (float) = 0;
    virtual void setMuted (bool) = 0;
    virtual bool defaultChanged() { return false; }
};

// Reste vide pendant les controles automatiques : le volume du PC n'est alors jamais touche.
inline std::function<std::unique_ptr<VolumeBackend>()>& volumeBackendFactory()
{
    static std::function<std::unique_ptr<VolumeBackend>()> f;
    return f;
}

//==============================================================================
class SystemVolumeModule : public ModuleBase, private juce::Thread
{
public:
    SystemVolumeModule() : ModuleBase (fr ("Volume système"), Role::tool, Family::output), Thread ("Volume systeme") {}
    ~SystemVolumeModule() override { stopThread (5000); }

    const char* kindId() const override { return "sysvol"; }
    void prepareToPlay (double, int) override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}

    std::unique_ptr<ModulePanel> createPanel() override;

    void saveExtra (juce::XmlElement& e, bool) override
    {
        if (getDevice().isNotEmpty())
            e.setAttribute ("volDevice", getDevice());
    }
    void loadExtra (const juce::XmlElement& e) override { setDevice (e.getStringAttribute ("volDevice")); }

    juce::String getDevice() const { const juce::ScopedLock sl (lock); return device; }
    void setDevice (const juce::String& d)
    {
        {
            const juce::ScopedLock sl (lock);
            device = d;
        }
        reopen = true;
        notify();
    }

    void watch()                                              // appele par la boite quand elle s'affiche
    {
        if (volumeBackendFactory() && ! isThreadRunning())
            startThread();
    }

    void changeVolume (float v)
    {
        volume = juce::jlimit (0.0f, 1.0f, v);
        wantedVolume = volume.load();
        notify();
    }
    void changeMuted (bool m)
    {
        muted = m;
        wantedMute = m ? 1 : 0;
        notify();
    }
    bool isBusy() const { return wantedVolume.load() >= 0.0f || wantedMute.load() >= 0; }      // demande pas encore appliquee

    std::atomic<bool> present { false }, muted { false };
    std::atomic<float> volume { 0.0f }, level[2] { { 0.0f }, { 0.0f } };                       // niveaux : remis a zero par la boite qui les lit

private:
    void run() override
    {
        const auto backend = volumeBackendFactory()();
        bool opened = false;
        for (int turn = 0; ! threadShouldExit(); ++turn)
        {
            if (reopen.exchange (false) || ! opened || (turn % 30 == 29 && getDevice().isEmpty() && backend->defaultChanged()))
                opened = backend->open (getDevice());

            if (opened)
            {
                if (const float v = wantedVolume.exchange (-1.0f); v >= 0.0f)
                    backend->setVolume (v);
                if (const int m = wantedMute.exchange (-1); m >= 0)
                    backend->setMuted (m == 1);

                VolumeState s;
                opened = backend->read (s);
                if (opened && ! isBusy())
                {
                    volume = s.volume;
                    muted = s.muted;
                }
                for (int c = 0; opened && c < 2; ++c)
                    raisePeak (level[c], s.level[c]);
            }
            else
            {
                wantedVolume = -1.0f;                         // pas d'appareil : rien ne sera applique plus tard par surprise
                wantedMute = -1;
            }
            present = opened;
            wait (opened ? 33 : 1000);
        }
    }

    juce::CriticalSection lock;
    juce::String device;                                      // vide = par defaut (Windows)
    std::atomic<bool> reopen { false };
    std::atomic<float> wantedVolume { -1.0f };
    std::atomic<int> wantedMute { -1 };
};

//==============================================================================
// Appareil et bouton "couper" a gauche, volume a droite, niveau en dessous.
class SystemVolumePanel : public ModulePanel, private juce::Timer
{
public:
    explicit SystemVolumePanel (SystemVolumeModule& m) : mod (m)
    {
        deviceLabel.setText (fr ("Appareil"), juce::dontSendNotification);
        const auto& names = Hub::get().outputNames;
        const auto current = mod.getDevice();
        device.addItem (fr ("Par défaut (Windows)"), 1);
        for (int i = 0; i < names.size(); ++i)
            device.addItem (names[i], i + 2);
        if (current.isNotEmpty() && ! names.contains (current))
            device.addItem (current + fr (" (absent)"), 1000);
        device.setSelectedId (current.isEmpty() ? 1 : (names.contains (current) ? names.indexOf (current) + 2 : 1000), juce::dontSendNotification);
        device.onChange = [this]
        {
            const int id = device.getSelectedId();
            const auto& list = Hub::get().outputNames;
            if (id == 1)                                 mod.setDevice ({});
            else if (id >= 2 && id - 2 < list.size())    mod.setDevice (list[id - 2]);
        };
        device.setTooltip (paramTipByName ("sysvol", fr ("Appareil")));

        knobLabel.setText (fr ("Volume"), juce::dontSendNotification);
        knobLabel.setJustificationType (juce::Justification::centred);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setRange (0.0, 100.0, 1.0);
        knob.setScrollWheelEnabled (false);
        knob.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
        knob.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        knob.setTooltip (paramTipByName ("sysvol", fr ("Volume")));
        knob.setTitle (fr ("Volume système"));
        knob.onValueChange = [this]
        {
            lastTouch = juce::Time::getMillisecondCounter();
            mod.changeVolume ((float) knob.getValue() * 0.01f);
        };

        mute.setTooltip (paramTipByName ("sysvol", fr ("Couper le son")));
        mute.onClick = [this]
        {
            lastTouch = juce::Time::getMillisecondCounter();
            mod.changeMuted (! mod.muted.load());
            sync();
        };

        for (juce::Component* c : { (juce::Component*) &deviceLabel, (juce::Component*) &device, (juce::Component*) &knobLabel, (juce::Component*) &knob, (juce::Component*) &mute })
            addAndMakeVisible (c);

        mod.watch();
        setMetrics (22, 12.0f);
        lastTouch = juce::Time::getMillisecondCounter() - 1000;
        timerCallback();
        startTimerHz (30);
    }

    ~SystemVolumePanel() override { stopTimer(); }

    int heightForWidth (int) const override { return 3 * rowH + meterH(); }

    void setMetrics (int rowHeight, float fontSize) override
    {
        rowH = rowHeight;
        font = fontSize;
        for (auto* l : { &deviceLabel, &knobLabel })
        {
            l->setFont (juce::Font (juce::FontOptions (font)));
            l->setColour (juce::Label::textColourId, theme().textDim);
        }
        styleKnob (knob, familyColour (Family::output), font);
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        meter = b.removeFromBottom (meterH()).withTrimmedTop (6);
        layoutSideKnob (b, knobLabel, knob, font);
        deviceLabel.setBounds (b.removeFromTop (rowH));
        device.setBounds (b.removeFromTop (rowH).reduced (0, 2));
        mute.setBounds (b.removeFromTop (rowH).reduced (0, 1));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        auto r = meter.toFloat();
        const auto text = r.removeFromRight (font * 4.4f);
        r.removeFromRight (4.0f);
        const float h = juce::jmax (3.0f, (r.getHeight() - 3.0f) * 0.5f);
        for (int c = 0; c < 2; ++c)
        {
            const auto bar = r.withHeight (h).translated (0.0f, (float) c * (h + 3.0f));
            g.setColour (t.canvas.darker (0.15f));
            g.fillRoundedRectangle (bar, h * 0.5f);
            const float f = position (shown[c]);
            if (f > 0.0f)
            {
                g.setColour (shown[c] >= 0.98f ? t.meterHot : t.meterOk);
                g.fillRoundedRectangle (bar.withWidth (juce::jmax (h, bar.getWidth() * f)), h * 0.5f);
            }
        }
        const float top = juce::jmax (shown[0], shown[1]);
        g.setColour (t.textDim);
        g.setFont (juce::Font (juce::FontOptions (font - 0.5f)));
        g.drawText (top > 0.001f ? juce::String (juce::Decibels::gainToDecibels (top), 1) + " dB" : fr ("silence"), text, juce::Justification::centredRight);
    }

    juce::Slider knob;                                        // publics : controles automatiques
    juce::TextButton mute;
    juce::ComboBox device;
    void refresh() { timerCallback(); }

private:
    static float position (float gain) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (gain, -60.0f) + 60.0f) / 60.0f); }
    int meterH() const { return juce::roundToInt (font * 1.4f) + 6; }

    void sync()
    {
        const bool there = mod.present.load(), off = mod.muted.load();
        knob.setEnabled (there);
        mute.setEnabled (there);
        knob.setAlpha (! there ? 0.4f : (off ? 0.55f : 1.0f));
        mute.setAlpha (there ? 1.0f : 0.6f);
        mute.setToggleState (there && off, juce::dontSendNotification);
        mute.setButtonText (! there ? fr ("Aucun appareil") : (off ? fr ("Son coupé") : fr ("Couper le son")));
    }

    void timerCallback() override
    {
        // le bouton suit Windows (touches du clavier, barre des taches), sauf pendant qu'on le tourne
        if (mod.present.load() && ! knob.isMouseButtonDown() && ! mod.isBusy() && juce::Time::getMillisecondCounter() - lastTouch > 200)
            knob.setValue (juce::roundToInt (mod.volume.load() * 100.0f), juce::dontSendNotification);
        sync();

        bool moved = false;
        for (int c = 0; c < 2; ++c)
        {
            const float before = shown[c];
            shown[c] = juce::jmax (mod.level[c].exchange (0.0f), before * 0.88f);
            if (shown[c] < 0.001f) shown[c] = 0.0f;
            moved = moved || shown[c] != before;
        }
        if (moved)
            repaint (meter);
    }

    SystemVolumeModule& mod;
    juce::Label deviceLabel, knobLabel;
    juce::Rectangle<int> meter;
    float shown[2] { 0.0f, 0.0f };
    juce::uint32 lastTouch = 0;
    int rowH = 22;
    float font = 12.0f;
};

inline std::unique_ptr<ModulePanel> SystemVolumeModule::createPanel() { return std::make_unique<SystemVolumePanel> (*this); }

//==============================================================================
// Faux appareil pour les controles automatiques et les images de demonstration.
struct FakeVolume : VolumeBackend
{
    struct Pc { std::atomic<float> volume { 0.45f }; std::atomic<bool> muted { false }, plugged { true }; std::atomic<int> writes { 0 }; };
    static Pc& pc() { static Pc p; return p; }

    bool open (const juce::String& d) override { return pc().plugged && d != "absent"; }
    bool read (VolumeState& s) override
    {
        s.volume = pc().volume;
        s.muted = pc().muted;
        s.level[0] = 0.35f;
        s.level[1] = 0.22f;
        return pc().plugged;
    }
    void setVolume (float v) override { pc().volume = v; ++pc().writes; }
    void setMuted (bool m) override { pc().muted = m; ++pc().writes; }
};

} // namespace pb

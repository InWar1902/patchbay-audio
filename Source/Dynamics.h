#pragma once

#include "Modules.h"
#include "Look.h"
#include "Help.h"
#include <array>
#include <vector>

// Modules de dynamique : Compresseur, Limiteur, Gate.
// Chaque module expose sa "courbe de transfert" (niveau d'entree -> niveau de sortie, en dB) :
// elle sert a la fois au traitement et au dessin de l'ecran, donc l'ecran montre toujours la verite.

namespace pb
{
namespace dynmath
{
inline float toDb (float lin) noexcept { return 20.0f * std::log10 (juce::jmax (lin, 1.0e-6f)); }
inline float toLin (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

// Compresseur : niveau de sortie (dB) pour un niveau d'entree (dB), avec coude progressif.
inline float compOutDb (float x, float thr, float ratio, float knee) noexcept
{
    const float over = x - thr;
    if (knee <= 0.01f)
        return over <= 0.0f ? x : thr + over / ratio;
    if (2.0f * over < -knee)
        return x;
    if (2.0f * std::abs (over) <= knee)
    {
        const float t = over + knee * 0.5f;
        return x + (1.0f / ratio - 1.0f) * t * t / (2.0f * knee);
    }
    return thr + over / ratio;
}

// Gate : sous le seuil, le son est baisse de "range" dB.
inline float gateOutDb (float x, float thr, float range) noexcept { return x < thr ? x - range : x; }

// Limiteur : le son (apres gain d'entree) ne depasse jamais le plafond.
inline float limiterOutDb (float x, float inGain, float ceiling) noexcept { return juce::jmin (x + inGain, ceiling); }

// Coefficient d'un lissage a une constante de temps (ms).
inline float coef (float ms, double fs) noexcept
{
    return ms <= 0.0f ? 0.0f : std::exp (-1.0f / (0.001f * ms * (float) fs));
}
} // namespace dynmath

//==============================================================================
// Filtre passe-haut simple (detection seulement) : evite que les graves fassent "pomper" le module.
struct DetectorHpf
{
    void reset() { x1 = y1 = 0.0f; }
    void setFreq (float hz, double fs)
    {
        active = hz > 20.5f;
        a = std::exp (-2.0f * juce::MathConstants<float>::pi * hz / (float) fs);
    }
    float process (float x) noexcept
    {
        if (! active) return x;
        const float y = a * (y1 + x - x1);
        x1 = x; y1 = y;
        return y;
    }
    bool active = false;
    float a = 0.0f, x1 = 0.0f, y1 = 0.0f;
};

//==============================================================================
class DynamicsBase : public ModuleBase
{
public:
    DynamicsBase (juce::String name) : ModuleBase (std::move (name), Role::effect, Family::dynamics) {}

    // Lus par l'ecran (dessin) : courbe entree -> sortie, repere (seuil / plafond), etendue de la barre de reduction.
    virtual float transferDb (float inDb) const = 0;
    virtual float markerDb() const = 0;
    virtual float markerInDb() const { return markerDb(); }   // position du repere sur l'axe horizontal
    virtual float grRangeDb() const { return 18.0f; }
    virtual const char* grLabel() const { return "Réduction"; }
    virtual bool isGate() const { return false; }

    // Ecrits par le thread audio, lus par l'ecran.
    std::atomic<float> meterIn { -100.0f };    // niveau d'entree (dB, crete du bloc)
    std::atomic<float> meterGr { 0.0f };       // reduction de gain (dB, positive)
    std::atomic<float> gateOpen { 1.0f };      // gate : 1 = ouvert

    std::unique_ptr<ModulePanel> createPanel() override;
    int preferredBodyWidth (int w) const override { return juce::roundToInt ((float) w * 1.3f); }

protected:
    static juce::AudioParameterFloat* fparam (const char* id, const char* name, float lo, float hi, float step, float def,
                                              const char* unit, float skew = 1.0f)
    {
        return new juce::AudioParameterFloat (juce::ParameterID { id, 1 }, fr (name),
                                              juce::NormalisableRange<float> (lo, hi, step, skew), def,
                                              juce::AudioParameterFloatAttributes().withLabel (unit));
    }

    void publish (float inDb, float grDb) noexcept
    {
        float cur = meterIn.load (std::memory_order_relaxed);
        meterIn.store (juce::jmax (inDb, cur - 1.5f), std::memory_order_relaxed);     // retombe doucement
        float g = meterGr.load (std::memory_order_relaxed);
        meterGr.store (juce::jmax (grDb, g - 1.0f), std::memory_order_relaxed);
    }
};

//==============================================================================
class CompressorModule : public DynamicsBase
{
public:
    CompressorModule() : DynamicsBase (fr ("Compresseur"))
    {
        addParameter (thr    = fparam ("thr",    "Seuil",       -60.0f, 0.0f, 0.1f, -18.0f, "dB"));
        addParameter (ratio  = fparam ("ratio",  "Ratio",       1.0f, 20.0f, 0.1f, 4.0f, ":1", 0.5f));
        addParameter (attack = fparam ("atk",    "Attaque",     0.1f, 200.0f, 0.1f, 10.0f, "ms", 0.35f));
        addParameter (release = fparam ("rel",   "Relâche",     5.0f, 2000.0f, 1.0f, 120.0f, "ms", 0.35f));
        addParameter (knee   = fparam ("knee",   "Coude",       0.0f, 24.0f, 0.1f, 6.0f, "dB"));
        addParameter (makeup = fparam ("makeup", "Gain sortie", 0.0f, 24.0f, 0.1f, 0.0f, "dB"));
        addParameter (mix    = fparam ("mix",    "Mélange",     0.0f, 100.0f, 1.0f, 100.0f, "%"));
        addParameter (hpf    = fparam ("hpf",    "Filtre dét.", 20.0f, 400.0f, 1.0f, 20.0f, "Hz", 0.5f));
    }

    const char* kindId() const override { return "comp"; }

    float transferDb (float x) const override { return dynmath::compOutDb (x, thr->get(), ratio->get(), knee->get()) + makeup->get(); }
    float markerDb() const override { return thr->get(); }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        grState = 0.0f;
        for (auto& f : det) f.reset();
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        const float T = thr->get(), R = juce::jmax (1.0f, ratio->get()), K = knee->get();
        const float aAtk = dynmath::coef (attack->get(), fs), aRel = dynmath::coef (release->get(), fs);
        const float makeDb = makeup->get();
        const float wet = mix->get() * 0.01f;
        for (auto& f : det) f.setFreq (hpf->get(), fs);

        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };
        float inMax = 0.0f, grMax = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float lvl = std::abs (det[0].process (ch[0][i]));
            if (ch[1] != nullptr)
                lvl = juce::jmax (lvl, std::abs (det[1].process (ch[1][i])));   // detection liee gauche / droite

            const float xDb = dynmath::toDb (lvl);
            const float target = juce::jmax (0.0f, xDb - dynmath::compOutDb (xDb, T, R, K));   // reduction voulue (dB)

            grState = target > grState ? aAtk * grState + (1.0f - aAtk) * target
                                       : aRel * grState + (1.0f - aRel) * target;

            const float g = dynmath::toLin (makeDb - grState);
            for (int c = 0; c < nc; ++c)
            {
                const float dry = ch[c][i];
                ch[c][i] = dry * (1.0f - wet) + dry * g * wet;
            }

            inMax = juce::jmax (inMax, lvl);
            grMax = juce::jmax (grMax, grState);
        }

        publish (dynmath::toDb (inMax), grMax);
        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    juce::AudioParameterFloat *thr = nullptr, *ratio = nullptr, *attack = nullptr, *release = nullptr,
                              *knee = nullptr, *makeup = nullptr, *mix = nullptr, *hpf = nullptr;

private:
    double fs = 48000.0;
    float grState = 0.0f;
    DetectorHpf det[2];
};

//==============================================================================
// Limiteur "brick-wall" avec anticipation de 2 ms : le son retarde est baisse AVANT la pointe, sans distorsion.
// Le gain voulu est le minimum sur la fenetre d'anticipation, puis lisse (moyenne glissante) : il arrive
// en pente douce au niveau exact requis pour la pointe. Un ecretage final garantit le plafond.
class LimiterModule : public DynamicsBase
{
public:
    static constexpr float lookaheadMs = 2.0f;

    LimiterModule() : DynamicsBase (fr ("Limiteur"))
    {
        addParameter (inGain = fparam ("gain", "Gain entrée", 0.0f, 24.0f, 0.1f, 0.0f, "dB"));
        addParameter (ceiling = fparam ("ceil", "Plafond",    -12.0f, 0.0f, 0.1f, -1.0f, "dB"));
        addParameter (release = fparam ("rel",  "Relâche",    10.0f, 1000.0f, 1.0f, 100.0f, "ms", 0.4f));
    }

    const char* kindId() const override { return "limiter"; }

    float transferDb (float x) const override { return dynmath::limiterOutDb (x, inGain->get(), ceiling->get()); }
    float markerDb() const override { return ceiling->get(); }
    float markerInDb() const override { return ceiling->get() - inGain->get(); }
    float grRangeDb() const override { return 12.0f; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        look = juce::jmax (1, juce::roundToInt (lookaheadMs * 0.001 * sampleRate));
        setLatencySamples (look);

        delay.assign ((size_t) look + 1u, { 0.0f, 0.0f });
        want.assign ((size_t) look + 1u, 1.0f);
        mins.assign ((size_t) look + 1u, 1.0f);
        pos = 0;
        relState = 1.0f;
        smoothGr = 0.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0 || delay.empty())
            return;

        const float ceil = dynmath::toLin (ceiling->get());
        const float pre = dynmath::toLin (inGain->get());
        const float aRel = dynmath::coef (release->get(), fs);
        const size_t len = (size_t) look + 1u;
        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };
        float inMax = 0.0f, grMax = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const float l = ch[0][i] * pre, r = ch[1] != nullptr ? ch[1][i] * pre : l;
            const float lvl = juce::jmax (std::abs (l), std::abs (r));
            inMax = juce::jmax (inMax, lvl / pre);

            // gain necessaire pour cet echantillon
            want[pos] = lvl > ceil ? ceil / lvl : 1.0f;

            // minimum sur la fenetre d'anticipation (les "look + 1" derniers echantillons)
            float m = 1.0f;
            for (size_t k = 0; k < len; ++k)
                m = juce::jmin (m, want[k]);
            mins[pos] = m;

            // moyenne des minima : arrive en pente douce, reste <= au gain requis pour l'echantillon sortant
            float sum = 0.0f;
            for (size_t k = 0; k < len; ++k)
                sum += mins[k];
            const float boxed = sum / (float) len;

            // relache : on descend tout de suite, on remonte doucement
            relState = boxed < relState ? boxed : aRel * relState + (1.0f - aRel) * boxed;
            const float g = juce::jmin (relState, boxed);

            // echantillon retarde (le plus ancien de la file) et son application
            const size_t oldest = (pos + 1u) % len;
            const auto d = delay[oldest];
            delay[pos] = { l, r };

            float yl = d[0] * g, yr = d[1] * g;
            yl = juce::jlimit (-ceil, ceil, yl);
            yr = juce::jlimit (-ceil, ceil, yr);
            ch[0][i] = yl;
            if (ch[1] != nullptr) ch[1][i] = yr;

            pos = (pos + 1u) % len;
            grMax = juce::jmax (grMax, -dynmath::toDb (g));
        }

        publish (dynmath::toDb (inMax), grMax);
        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    juce::AudioParameterFloat *inGain = nullptr, *ceiling = nullptr, *release = nullptr;

private:
    double fs = 48000.0;
    int look = 96;
    size_t pos = 0;
    float relState = 1.0f, smoothGr = 0.0f;
    std::vector<std::array<float, 2>> delay;
    std::vector<float> want, mins;
};

//==============================================================================
class GateModule : public DynamicsBase
{
public:
    GateModule() : DynamicsBase ("Gate")
    {
        addParameter (thr   = fparam ("thr",   "Seuil",       -90.0f, 0.0f, 0.1f, -50.0f, "dB"));
        addParameter (range = fparam ("range", "Plancher",    0.0f, 80.0f, 0.5f, 60.0f, "dB"));
        addParameter (attack = fparam ("atk",  "Attaque",     0.1f, 100.0f, 0.1f, 1.0f, "ms", 0.35f));
        addParameter (hold  = fparam ("hold",  "Maintien",    0.0f, 500.0f, 1.0f, 50.0f, "ms", 0.5f));
        addParameter (release = fparam ("rel", "Relâche",     5.0f, 2000.0f, 1.0f, 200.0f, "ms", 0.35f));
        addParameter (hyst  = fparam ("hyst",  "Hystérésis",  0.0f, 12.0f, 0.1f, 4.0f, "dB"));
        addParameter (hpf   = fparam ("hpf",   "Filtre dét.", 20.0f, 400.0f, 1.0f, 20.0f, "Hz", 0.5f));
    }

    const char* kindId() const override { return "gate"; }

    float transferDb (float x) const override { return dynmath::gateOutDb (x, thr->get(), range->get()); }
    float markerDb() const override { return thr->get(); }
    float grRangeDb() const override { return juce::jmax (12.0f, range->get()); }
    const char* grLabel() const override { return "Atténuation"; }
    bool isGate() const override { return true; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        env = 0.0f;
        gain = 1.0f;
        open = true;       // demarre ouvert : pas de coupure surprise a la mise en marche
        holdLeft = 0;
        for (auto& f : det) f.reset();
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        const float openDb = thr->get(), closeDb = openDb - hyst->get();
        const float floorLin = dynmath::toLin (-range->get());
        const float aAtk = dynmath::coef (attack->get(), fs), aRel = dynmath::coef (release->get(), fs);
        const int holdSamples = juce::roundToInt (hold->get() * 0.001 * fs);
        const float envDecay = dynmath::coef (5.0f, fs);
        for (auto& f : det) f.setFreq (hpf->get(), fs);

        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };
        float inMax = 0.0f, grMax = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float lvl = std::abs (det[0].process (ch[0][i]));
            if (ch[1] != nullptr)
                lvl = juce::jmax (lvl, std::abs (det[1].process (ch[1][i])));

            env = juce::jmax (lvl, env * envDecay);          // suiveur de crete : monte tout de suite, retombe en ~5 ms
            const float envDb = dynmath::toDb (env);

            if (envDb >= openDb)
            {
                open = true;
                holdLeft = holdSamples;
            }
            else if (open && envDb < closeDb)
            {
                if (holdLeft > 0) --holdLeft;
                else open = false;
            }
            else if (open)
            {
                holdLeft = holdSamples;        // entre les deux seuils : on reste ouvert
            }

            const float target = open ? 1.0f : floorLin;
            const float a = target > gain ? aAtk : aRel;     // ouverture = attaque, fermeture = relache
            gain = a * gain + (1.0f - a) * target;

            for (int c = 0; c < nc; ++c)
                ch[c][i] *= gain;

            inMax = juce::jmax (inMax, lvl);
            grMax = juce::jmax (grMax, -dynmath::toDb (gain));
        }

        publish (dynmath::toDb (inMax), grMax);
        gateOpen.store (open ? 1.0f : 0.0f, std::memory_order_relaxed);
        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    juce::AudioParameterFloat *thr = nullptr, *range = nullptr, *attack = nullptr, *hold = nullptr,
                              *release = nullptr, *hyst = nullptr, *hpf = nullptr;

private:
    double fs = 48000.0;
    float env = 0.0f, gain = 1.0f;
    bool open = true;
    int holdLeft = 0;
    DetectorHpf det[2];
};

//==============================================================================
// Ecran commun : courbe de transfert + point en direct + barre de reduction, puis les curseurs.
class DynamicsPanel : public ModulePanel, private juce::Timer
{
public:
    explicit DynamicsPanel (DynamicsBase& m) : mod (m), params (m, false)
    {
        addAndMakeVisible (params);
        setMetrics (22, 12.0f);

        if (testMode())      // images de demonstration : on simule un signal
        {
            mod.meterIn.store (-16.0f);
            mod.meterGr.store (mod.isGate() ? 0.0f : 6.0f);
            mod.gateOpen.store (1.0f);
        }
        startTimerHz (30);
    }

    ~DynamicsPanel() override { stopTimer(); }

    int heightForWidth (int w) const override { return screenH() + 6 + params.heightForWidth (w); }

    void setMetrics (int rowHeight, float fontSize) override
    {
        rowH = rowHeight;
        font = fontSize;
        params.setMetrics (rowHeight, fontSize);
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        screen = b.removeFromTop (screenH()).toFloat();
        b.removeFromTop (6);
        params.setBounds (b);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const bool dark = t.dark;
        const auto bg = dark ? t.canvas.darker (0.3f) : juce::Colour (0xfff6f7fa);
        const auto ink = dark ? juce::Colours::white : juce::Colours::black;

        g.setGradientFill (juce::ColourGradient::vertical (bg.brighter (dark ? 0.05f : 0.0f), screen.getY(), bg.darker (dark ? 0.2f : 0.04f), screen.getBottom()));
        g.fillRoundedRectangle (screen, 10.0f);
        g.setColour (ink.withAlpha (0.08f));
        g.drawRoundedRectangle (screen.reduced (0.5f), 10.0f, 1.0f);

        // zones : courbe a gauche, barre de reduction a droite
        auto inner = screen.reduced (10.0f, 8.0f);
        auto meter = inner.removeFromRight (30.0f);
        inner.removeFromRight (8.0f);
        plot = inner.withTrimmedLeft (22.0f).withTrimmedBottom (14.0f);

        const bool limiter = juce::String (mod.kindId()) == "limiter";
        const float lo = -60.0f, hi = limiter ? 6.0f : 0.0f;       // etendue affichee (dB)
        auto X = [&] (float db) { return plot.getX() + plot.getWidth() * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };
        auto Y = [&] (float db) { return plot.getBottom() - plot.getHeight() * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };

        // grille
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (9.0f, font - 3.0f))));
        for (float db = -48.0f; db <= hi; db += 12.0f)
        {
            g.setColour (ink.withAlpha (db == 0.0f ? 0.20f : 0.06f));
            g.drawHorizontalLine (juce::roundToInt (Y (db)), plot.getX(), plot.getRight());
            g.drawVerticalLine (juce::roundToInt (X (db)), plot.getY(), plot.getBottom());
            g.setColour (t.textDim.withAlpha (0.85f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (plot.getX() - 24.0f, Y (db) - 6.0f, 21.0f, 12.0f), juce::Justification::centredRight);
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (X (db) - 12.0f, plot.getBottom() + 1.0f, 24.0f, 12.0f), juce::Justification::centred);
        }

        // diagonale "sans effet"
        g.setColour (ink.withAlpha (0.16f));
        const float dash[] = { 3.0f, 3.0f };
        g.drawDashedLine ({ X (lo), Y (lo), X (hi), Y (hi) }, dash, 2, 1.0f);

        // repere : seuil / plafond
        g.setColour (t.accent.withAlpha (0.35f));
        g.drawVerticalLine (juce::roundToInt (X (mod.markerInDb())), plot.getY(), plot.getBottom());

        // courbe de transfert
        juce::Path curve;
        const int steps = juce::jmax (16, (int) plot.getWidth());
        for (int i = 0; i <= steps; ++i)
        {
            const float x = lo + (hi - lo) * (float) i / (float) steps;
            const float px = X (x), py = Y (mod.transferDb (x));
            if (i == 0) curve.startNewSubPath (px, py); else curve.lineTo (px, py);
        }
        juce::Path fill (curve);
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (t.accent.withAlpha (0.28f), 0.0f, plot.getY(), t.accent.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (plot.toNearestInt());
            g.fillPath (fill);
            g.setColour (t.accent.withAlpha (0.16f));
            g.strokePath (curve, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (t.accent);
            g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // point en direct : niveau d'entree, et ce qu'il devient
        const float inDb = shownIn;
        if (inDb > lo)
        {
            const juce::Point<float> p (X (inDb), Y (mod.transferDb (inDb)));
            g.setColour (t.meterOk.withAlpha (0.25f));
            g.fillEllipse (p.x - 8.0f, p.y - 8.0f, 16.0f, 16.0f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
            g.setColour (ink.withAlpha (0.10f));
            g.drawVerticalLine (juce::roundToInt (p.x), p.y, plot.getBottom());
        }

        // voyant du gate
        if (mod.isGate())
        {
            const bool on = mod.gateOpen.load() > 0.5f;
            const juce::Rectangle<float> led (plot.getX() + 8.0f, plot.getY() + 7.0f, 8.0f, 8.0f);
            g.setColour ((on ? t.meterOk : t.textDim).withAlpha (on ? 0.9f : 0.5f));
            g.fillEllipse (led);
            g.setColour (t.textDim);
            g.setFont (juce::Font (juce::FontOptions (juce::jmax (9.5f, font - 2.0f))));
            g.drawText (on ? fr ("Ouvert") : fr ("Fermé"), led.translated (13.0f, -3.0f).withWidth (60.0f).withHeight (14.0f), juce::Justification::centredLeft);
        }

        // barre de reduction (de haut en bas)
        const float range = mod.grRangeDb();
        g.setColour (t.textDim);
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (8.5f, font - 3.5f))));
        g.drawText (fr (mod.grLabel()), meter.withHeight (12.0f).expanded (14.0f, 0.0f), juce::Justification::centred);
        const auto track = meter.withTrimmedTop (16.0f).withTrimmedBottom (14.0f).withSizeKeepingCentre (10.0f, meter.getHeight() - 30.0f);
        g.setColour (juce::Colours::black.withAlpha (dark ? 0.35f : 0.10f));
        g.fillRoundedRectangle (track, 5.0f);
        const float f = juce::jlimit (0.0f, 1.0f, shownGr / range);
        if (f > 0.003f)
        {
            const auto bar = track.withHeight (juce::jmax (4.0f, track.getHeight() * f));
            g.setGradientFill (juce::ColourGradient::vertical (t.accent.brighter (0.2f), bar.getY(), t.cableDrag.interpolatedWith (t.meterHot, f), bar.getBottom()));
            g.fillRoundedRectangle (bar, 5.0f);
        }
        g.setColour (ink.withAlpha (0.10f));
        g.drawRoundedRectangle (track, 5.0f, 1.0f);
        g.setColour (t.text);
        g.drawText ((shownGr > 0.05f ? "-" : "") + juce::String (shownGr, 1), meter.withTop (meter.getBottom() - 13.0f).expanded (8.0f, 0.0f), juce::Justification::centred);
    }

private:
    int screenH() const { return juce::jmax (96, rowH * 5); }

    void timerCallback() override
    {
        const float in = mod.meterIn.load(), gr = mod.meterGr.load();
        const float gate = mod.gateOpen.load();
        const float ni = shownIn + (in - shownIn) * 0.5f, ng = shownGr + (gr - shownGr) * 0.5f;
        if (std::abs (ni - shownIn) > 0.05f || std::abs (ng - shownGr) > 0.03f || gate != lastGate)
        {
            shownIn = ni; shownGr = ng; lastGate = gate;
            repaint (screen.toNearestInt());
        }
    }

    DynamicsBase& mod;
    ParameterPanel params;
    juce::Rectangle<float> screen, plot;
    int rowH = 22;
    float font = 12.0f, shownIn = -100.0f, shownGr = 0.0f, lastGate = 1.0f;
};

inline std::unique_ptr<ModulePanel> DynamicsBase::createPanel() { return std::make_unique<DynamicsPanel> (*this); }

} // namespace pb

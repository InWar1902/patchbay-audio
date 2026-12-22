#pragma once

#include "Modules.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>

// EQ parametrique a 8 bandes (facon Ozone) : cloche, shelf grave / aigu, passe-haut / passe-bas (12 a 48 dB/oct),
// notch et tilt. Ecran avec courbe de reponse, spectre en direct et poignees a deplacer a la souris.

namespace pb
{
//==============================================================================
enum BandType { btBell = 0, btLowShelf, btHighShelf, btHighPass, btLowPass, btNotch, btTilt, numBandTypes };

inline juce::StringArray bandTypeNames()
{
    return { fr ("Cloche"), fr ("Shelf grave"), fr ("Shelf aigu"), fr ("Passe-haut"), fr ("Passe-bas"), "Notch", "Tilt" };
}

inline bool typeHasGain (int t) { return t == btBell || t == btLowShelf || t == btHighShelf || t == btTilt; }
inline bool typeIsPass (int t) { return t == btHighPass || t == btLowPass; }

namespace eqmath
{
struct Coefs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

inline Coefs norm (double b0, double b1, double b2, double a0, double a1, double a2)
{
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

inline Coefs peak (double fs, double f0, double dB, double q)
{
    const double A = std::pow (10.0, dB / 40.0);
    const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    return norm (1.0 + alpha * A, -2.0 * cw, 1.0 - alpha * A, 1.0 + alpha / A, -2.0 * cw, 1.0 - alpha / A);
}

inline Coefs lowShelf (double fs, double f0, double dB, double q)
{
    const double A = std::pow (10.0, dB / 40.0);
    const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), sA = 2.0 * std::sqrt (A) * alpha;
    return norm (A * ((A + 1) - (A - 1) * cw + sA), 2.0 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sA),
                 (A + 1) + (A - 1) * cw + sA, -2.0 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sA);
}

inline Coefs highShelf (double fs, double f0, double dB, double q)
{
    const double A = std::pow (10.0, dB / 40.0);
    const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), sA = 2.0 * std::sqrt (A) * alpha;
    return norm (A * ((A + 1) + (A - 1) * cw + sA), -2.0 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sA),
                 (A + 1) - (A - 1) * cw + sA, 2.0 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sA);
}

inline Coefs highPass (double fs, double f0, double q)
{
    const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    return norm ((1.0 + cw) / 2.0, -(1.0 + cw), (1.0 + cw) / 2.0, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);
}

inline Coefs lowPass (double fs, double f0, double q)
{
    const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    return norm ((1.0 - cw) / 2.0, 1.0 - cw, (1.0 - cw) / 2.0, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);
}

inline Coefs notch (double fs, double f0, double q)
{
    const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / fs;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    return norm (1.0, -2.0 * cw, 1.0, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);
}

// Une bande = jusqu'a 4 filtres du second ordre en serie.
struct BandDesign
{
    int n = 0;
    Coefs c[4];
};

// slopeIdx : 0 = 12 dB/oct, 1 = 24, 2 = 36, 3 = 48 (passe-haut / passe-bas, filtres de Butterworth).
inline BandDesign designBand (int type, double fs, double f, double gainDb, double q, int slopeIdx)
{
    BandDesign d;
    f = juce::jlimit (10.0, 0.49 * fs, f);
    q = juce::jlimit (0.1, 18.0, q);

    switch (type)
    {
        case btBell:      d.n = 1; d.c[0] = peak (fs, f, gainDb, q); break;
        case btLowShelf:  d.n = 1; d.c[0] = lowShelf (fs, f, gainDb, q); break;
        case btHighShelf: d.n = 1; d.c[0] = highShelf (fs, f, gainDb, q); break;
        case btNotch:     d.n = 1; d.c[0] = notch (fs, f, q); break;
        case btTilt:
            d.n = 2;
            d.c[0] = lowShelf (fs, f, -gainDb * 0.5, 0.7071);
            d.c[1] = highShelf (fs, f, gainDb * 0.5, 0.7071);
            break;
        case btHighPass:
        case btLowPass:
        {
            const int order = 2 * (juce::jlimit (0, 3, slopeIdx) + 1) + 0;   // 2, 4, 6, 8
            d.n = order / 2;
            for (int k = 1; k <= d.n; ++k)
            {
                const double qk = 1.0 / (2.0 * std::cos ((2.0 * k - 1.0) * juce::MathConstants<double>::pi / (2.0 * order)));
                d.c[k - 1] = (type == btHighPass) ? highPass (fs, f, qk) : lowPass (fs, f, qk);
            }
            break;
        }
        default: break;
    }
    return d;
}

inline double magnitudeSq (const Coefs& c, double w)
{
    const double cw = std::cos (w), c2 = std::cos (2.0 * w);
    const double num = c.b0 * c.b0 + c.b1 * c.b1 + c.b2 * c.b2 + 2.0 * (c.b0 * c.b1 + c.b1 * c.b2) * cw + 2.0 * c.b0 * c.b2 * c2;
    const double den = 1.0 + c.a1 * c.a1 + c.a2 * c.a2 + 2.0 * (c.a1 + c.a1 * c.a2) * cw + 2.0 * c.a2 * c2;
    return num / juce::jmax (1.0e-30, den);
}

inline double responseDb (const BandDesign& d, double fs, double freq)
{
    const double w = 2.0 * juce::MathConstants<double>::pi * freq / fs;
    double m = 1.0;
    for (int i = 0; i < d.n; ++i)
        m *= magnitudeSq (d.c[i], w);
    return 10.0 * std::log10 (juce::jmax (1.0e-30, m));
}
} // namespace eqmath

//==============================================================================
inline juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return juce::NormalisableRange<float> (lo, hi,
        [] (float s, float e, float v) { return s * std::pow (e / s, v); },
        [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
        [] (float s, float e, float v) { return juce::jlimit (s, e, v); });
}

class Eq8Module : public ModuleBase
{
public:
    static constexpr int numBands = 8;

    struct Band
    {
        juce::AudioParameterBool* on = nullptr;
        juce::AudioParameterChoice* type = nullptr;
        juce::AudioParameterFloat *freq = nullptr, *gain = nullptr, *q = nullptr;
        juce::AudioParameterChoice* slope = nullptr;
    };

    Eq8Module() : ModuleBase (fr ("EQ 8 bandes"), Role::effect, Family::eq)
    {
        static const int defType[numBands] = { btHighPass, btLowShelf, btBell, btBell, btBell, btBell, btHighShelf, btLowPass };
        static const float defFreq[numBands] = { 30.0f, 110.0f, 300.0f, 900.0f, 2500.0f, 6000.0f, 10000.0f, 18000.0f };
        static const bool defOn[numBands] = { false, true, true, true, true, true, true, false };

        for (int i = 0; i < numBands; ++i)
        {
            const auto pre = "b" + juce::String (i + 1) + "_";
            const auto nm = fr ("Bande ") + juce::String (i + 1) + " ";
            auto& b = bands[(size_t) i];
            addParameter (b.on = new juce::AudioParameterBool (juce::ParameterID { pre + "on", 1 }, nm + fr ("actif"), defOn[i]));
            addParameter (b.type = new juce::AudioParameterChoice (juce::ParameterID { pre + "type", 1 }, nm + fr ("type"), bandTypeNames(), defType[i]));
            addParameter (b.freq = new juce::AudioParameterFloat (juce::ParameterID { pre + "freq", 1 }, nm + fr ("fréquence"),
                                                                  logRange (20.0f, 20000.0f), defFreq[i],
                                                                  juce::AudioParameterFloatAttributes().withLabel ("Hz")));
            addParameter (b.gain = new juce::AudioParameterFloat (juce::ParameterID { pre + "gain", 1 }, nm + "gain",
                                                                  juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("dB")));
            addParameter (b.q = new juce::AudioParameterFloat (juce::ParameterID { pre + "q", 1 }, nm + "Q",
                                                               logRange (0.1f, 18.0f), (defType[i] == btBell || defType[i] == btNotch) ? 1.0f : 0.71f));
            addParameter (b.slope = new juce::AudioParameterChoice (juce::ParameterID { pre + "slope", 1 }, nm + fr ("pente"),
                                                                    juce::StringArray { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 1));
        }

        addParameter (outGain = new juce::AudioParameterFloat (juce::ParameterID { "out", 1 }, fr ("Sortie"),
                                                               juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f,
                                                               juce::AudioParameterFloatAttributes().withLabel ("dB")));
    }

    const char* kindId() const override { return "eq8"; }
    int preferredBodyWidth (int metricsWidth) const override { return juce::roundToInt ((float) metricsWidth * 2.5f); }
    std::unique_ptr<ModulePanel> createPanel() override;

    void prepareToPlay (double sampleRate, int) override
    {
        fs.store (sampleRate);
        for (auto& s : sections)
            s = {};
        for (auto& a : active)
            a = false;
        snapshotValid = false;
        outStage.prepare (sampleRate, GainStage::dbToGain (outGain->get()));
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        updateDesigns();

        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());

        for (int slot = 0; slot < numBands * 4; ++slot)
        {
            if (! active[(size_t) slot])
                continue;

            auto& s = sections[(size_t) slot];
            for (int c = 0; c < nc; ++c)
            {
                float* d = buffer.getWritePointer (c);
                double z1 = s.z1[c], z2 = s.z2[c];
                const double b0 = s.c.b0, b1 = s.c.b1, b2 = s.c.b2, a1 = s.c.a1, a2 = s.c.a2;
                for (int i = 0; i < n; ++i)
                {
                    const double x = (double) d[i];
                    const double y = b0 * x + z1;
                    z1 = b1 * x - a1 * y + z2;
                    z2 = b2 * x - a2 * y;
                    d[i] = (float) y;
                }
                s.z1[c] = z1;
                s.z2[c] = z2;
            }
        }

        outStage.apply (buffer, GainStage::dbToGain (outGain->get()));

        // Spectre : on garde les derniers echantillons (somme mono) pour l'affichage.
        int pos = fifoPos.load (std::memory_order_relaxed);
        const float* l = buffer.getReadPointer (0);
        const float* r = buffer.getReadPointer (nc > 1 ? 1 : 0);
        for (int i = 0; i < n; ++i)
        {
            fifo[(size_t) (pos & (fifoSize - 1))] = 0.5f * (l[i] + r[i]);
            ++pos;
        }
        fifoPos.store (pos, std::memory_order_release);

        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    // Reponse totale / par bande (pour l'affichage).
    eqmath::BandDesign designOf (int i) const
    {
        const auto& b = bands[(size_t) i];
        return eqmath::designBand (b.type->getIndex(), fs.load(), (double) b.freq->get(),
                                   typeHasGain (b.type->getIndex()) ? (double) b.gain->get() : 0.0,
                                   (double) b.q->get(), b.slope->getIndex());
    }

    double getSampleRate() const { return fs.load(); }

    // Derniers echantillons (les plus recents a la fin), pour l'analyseur de spectre.
    void copyRecent (float* dest, int count) const
    {
        const int end = fifoPos.load (std::memory_order_acquire);
        for (int i = 0; i < count; ++i)
            dest[i] = fifo[(size_t) ((end - count + i) & (fifoSize - 1))];
    }

    std::array<Band, numBands> bands;
    juce::AudioParameterFloat* outGain = nullptr;

private:
    struct Section
    {
        eqmath::Coefs c;
        double z1[2] { 0.0, 0.0 }, z2[2] { 0.0, 0.0 };
    };

    struct Snapshot
    {
        std::array<float, numBands * 6> v {};
        bool operator== (const Snapshot& o) const { return v == o.v; }
    };

    void updateDesigns()
    {
        Snapshot s;
        for (int i = 0; i < numBands; ++i)
        {
            const auto& b = bands[(size_t) i];
            s.v[(size_t) (i * 6 + 0)] = b.on->get() ? 1.0f : 0.0f;
            s.v[(size_t) (i * 6 + 1)] = (float) b.type->getIndex();
            s.v[(size_t) (i * 6 + 2)] = b.freq->get();
            s.v[(size_t) (i * 6 + 3)] = b.gain->get();
            s.v[(size_t) (i * 6 + 4)] = b.q->get();
            s.v[(size_t) (i * 6 + 5)] = (float) b.slope->getIndex();
        }

        if (snapshotValid && s == snapshot)
            return;
        snapshot = s;
        snapshotValid = true;

        for (int i = 0; i < numBands; ++i)
        {
            const bool on = bands[(size_t) i].on->get();
            const auto d = on ? designOf (i) : eqmath::BandDesign {};
            for (int k = 0; k < 4; ++k)
            {
                const auto slot = (size_t) (i * 4 + k);
                if (k < d.n)
                {
                    sections[slot].c = d.c[k];
                    active[slot] = true;
                }
                else
                {
                    active[slot] = false;
                    sections[slot].z1[0] = sections[slot].z1[1] = sections[slot].z2[0] = sections[slot].z2[1] = 0.0;
                }
            }
        }
    }

    static constexpr int fifoSize = 8192;
    std::array<Section, numBands * 4> sections;
    std::array<bool, numBands * 4> active {};
    Snapshot snapshot;
    bool snapshotValid = false;
    std::atomic<double> fs { 48000.0 };
    GainStage outStage;
    std::array<float, fifoSize> fifo {};
    std::atomic<int> fifoPos { 0 };
};

//==============================================================================
// Ecran de l'EQ : grille, spectre, courbes par bande, poignees, et reglages de la bande choisie.
class Eq8Panel : public ModulePanel, private juce::Timer
{
public:
    explicit Eq8Panel (Eq8Module& m) : eq (m), fft (fftOrder), window ((size_t) fftSize, juce::dsp::WindowingFunction<float>::hann)
    {
        for (auto* c : { &freqBar, &gainBar, &qBar })
        {
            c->setSliderStyle (juce::Slider::LinearBar);
            c->setScrollWheelEnabled (false);
            c->setTextBoxIsEditable (false);
            addAndMakeVisible (*c);
        }

        freqBar.textFromValueFunction = [] (double v) { return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
        gainBar.textFromValueFunction = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; };
        qBar.textFromValueFunction = [] (double v) { return "Q " + juce::String (v, 2); };

        addAndMakeVisible (typeBox);
        typeBox.addItemList (bandTypeNames(), 1);
        addAndMakeVisible (slopeBox);
        slopeBox.addItemList (juce::StringArray { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 1);
        addAndMakeVisible (onButton);
        onButton.setButtonText (fr ("Actif"));

        specDb.assign (1024, -200.0f);
        bindSelected();
        if (testMode())
            fillFakeSpectrum();
        startTimerHz (30);
    }

    ~Eq8Panel() override { stopTimer(); }

    int heightForWidth (int w) const override { return plotHeightFor (w) + hudH; }
    void setMetrics (int, float f) override { fontSize = f; bindSelected(); resized(); }

    //--------------------------------------------------------------------------------
    void resized() override
    {
        const int w = getWidth();
        plot = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) plotHeightFor (w));

        auto hud = getLocalBounds().withTop (plotHeightFor (w) + 8);
        auto rowA = hud.removeFromTop (24);
        hud.removeFromTop (6);
        auto rowB = hud.removeFromTop (24);

        rowA.removeFromLeft (numBandsPills * (pillD + pillGap) + 12);
        onButton.setBounds (rowA.removeFromLeft (76));
        rowA.removeFromLeft (8);
        typeBox.setBounds (rowA.removeFromLeft (juce::jmin (140, rowA.getWidth() / 2)));
        rowA.removeFromLeft (8);
        slopeBox.setBounds (rowA.removeFromLeft (juce::jmin (120, rowA.getWidth())));

        const int third = (rowB.getWidth() - 16) / 3;
        freqBar.setBounds (rowB.removeFromLeft (third));
        rowB.removeFromLeft (8);
        gainBar.setBounds (rowB.removeFromLeft (third));
        rowB.removeFromLeft (8);
        qBar.setBounds (rowB);

        rebuildSpecSize();
    }

    //--------------------------------------------------------------------------------
    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const bool dark = t.dark;
        const auto bg = dark ? t.canvas.darker (0.35f) : juce::Colour (0xfff8f9fb);
        const auto gridCol = dark ? juce::Colours::white : juce::Colours::black;

        g.setGradientFill (juce::ColourGradient::vertical (bg.brighter (dark ? 0.06f : 0.0f), plot.getY(),
                                                           bg.darker (dark ? 0.22f : 0.04f), plot.getBottom()));
        g.fillRoundedRectangle (plot, 10.0f);

        juce::Graphics::ScopedSaveState clipState (g);
        juce::Path clip;
        clip.addRoundedRectangle (plot, 10.0f);
        g.reduceClipRegion (clip);

        // --- grille -------------------------------------------------------------------
        static const float minorHz[] = { 30, 40, 50, 60, 70, 80, 90, 200, 300, 400, 500, 600, 700, 800, 900,
                                         2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000 };
        static const float majorHz[] = { 100, 1000, 10000 };
        g.setColour (gridCol.withAlpha (0.05f));
        for (auto f : minorHz)
            g.drawVerticalLine (juce::roundToInt (freqToX (f)), plot.getY(), plot.getBottom());
        g.setColour (gridCol.withAlpha (0.12f));
        for (auto f : majorHz)
            g.drawVerticalLine (juce::roundToInt (freqToX (f)), plot.getY(), plot.getBottom());

        for (int db = -18; db <= 18; db += 6)
        {
            g.setColour (gridCol.withAlpha (db == 0 ? 0.28f : 0.07f));
            g.drawHorizontalLine (juce::roundToInt (dbToY ((float) db)), plot.getX(), plot.getRight());
        }

        // --- spectre ------------------------------------------------------------------
        if (specDb.size() >= 2)
        {
            juce::Path sp;
            const float base = plot.getBottom();
            sp.startNewSubPath (plot.getX(), base);
            const int cols = (int) specDb.size();
            for (int i = 0; i < cols; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (float) i / (float) (cols - 1);
                const float lvl = juce::jlimit (0.0f, 1.0f, (specDb[(size_t) i] + 100.0f) / 90.0f);
                sp.lineTo (x, base - lvl * plot.getHeight() * 0.92f);
            }
            sp.lineTo (plot.getRight(), base);
            sp.closeSubPath();

            juce::ColourGradient grad (t.accent.withAlpha (dark ? 0.30f : 0.28f), 0.0f, plot.getY(),
                                       t.accent.withAlpha (0.02f), 0.0f, plot.getBottom(), false);
            g.setGradientFill (grad);
            g.fillPath (sp);
            g.setColour (t.accent.withAlpha (0.60f));
            g.strokePath (sp, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // --- courbes par bande + courbe totale ----------------------------------------
        const double fs = eq.getSampleRate();
        const int steps = juce::jmax (8, (int) (plot.getWidth() / 2.0f));
        std::vector<double> total ((size_t) steps + 1, 0.0);
        const float yZero = dbToY (0.0f);

        for (int b = 0; b < Eq8Module::numBands; ++b)
        {
            if (! eq.bands[(size_t) b].on->get())
                continue;

            const auto d = eq.designOf (b);
            juce::Path fill;
            fill.startNewSubPath (plot.getX(), yZero);
            for (int i = 0; i <= steps; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (float) i / (float) steps;
                const double r = eqmath::responseDb (d, fs, (double) xToFreq (x));
                total[(size_t) i] += r;
                fill.lineTo (x, dbToY (juce::jlimit (-24.0f, 24.0f, (float) r)));
            }
            fill.lineTo (plot.getRight(), yZero);
            fill.closeSubPath();

            g.setColour (bandColour (b).withAlpha (b == selected ? 0.30f : 0.15f));
            g.fillPath (fill);
        }

        juce::Path curve;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) steps;
            const float y = dbToY (juce::jlimit (-24.0f, 24.0f, (float) total[(size_t) i]));
            if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
        }
        g.setColour ((dark ? juce::Colours::white : juce::Colour (0xff20242b)).withAlpha (0.14f));
        g.strokePath (curve, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (dark ? juce::Colours::white : juce::Colour (0xff20242b));
        g.strokePath (curve, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // --- etiquettes -----------------------------------------------------------------
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (9.0f, fontSize - 2.0f))));
        g.setColour (t.textDim.withAlpha (0.9f));
        static const struct { float hz; const char* s; } labels[] = { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                                                       { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } };
        for (auto& l : labels)
        {
            const float x = juce::jlimit (plot.getX() + 18.0f, plot.getRight() - 18.0f, freqToX (l.hz));
            g.drawText (l.s, juce::Rectangle<float> (x - 18.0f, plot.getBottom() - 15.0f, 36.0f, 13.0f), juce::Justification::centred);
        }
        for (int db = -12; db <= 12; db += 6)
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (plot.getRight() - 30.0f, dbToY ((float) db) - 7.0f, 26.0f, 13.0f),
                        juce::Justification::centredRight);

        // --- poignees ---------------------------------------------------------------------
        for (int b = 0; b < Eq8Module::numBands; ++b)
        {
            if (! eq.bands[(size_t) b].on->get())
                continue;

            const auto p = nodePos (b);
            const float r = (b == selected || b == hover) ? 9.5f : 8.0f;
            const auto col = bandColour (b);

            if (b == selected)
            {
                g.setColour (col.withAlpha (0.28f));
                g.fillEllipse (p.x - r - 6.0f, p.y - r - 6.0f, 2.0f * (r + 6.0f), 2.0f * (r + 6.0f));
            }
            else
            {
                g.setColour (col.withAlpha (b == hover ? 0.24f : 0.12f));
                g.fillEllipse (p.x - r - 4.0f, p.y - r - 4.0f, 2.0f * (r + 4.0f), 2.0f * (r + 4.0f));
            }
            g.setGradientFill (juce::ColourGradient::vertical (col.brighter (0.35f), p.y - r, col.darker (0.15f), p.y + r));
            g.fillEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r);
            g.setColour ((dark ? juce::Colours::black : juce::Colours::white).withAlpha (0.55f));
            g.drawEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r, 1.5f);

            g.setColour (juce::Colour (0xff10131a));
            g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
            g.drawText (juce::String (b + 1), juce::Rectangle<float> (p.x - r, p.y - r, 2.0f * r, 2.0f * r), juce::Justification::centred);
        }

        if (dragging && selected >= 0)
        {
            const auto& bd = eq.bands[(size_t) selected];
            juce::String s = freqBar.getTextFromValue ((double) bd.freq->get());
            if (typeHasGain (bd.type->getIndex()))
                s << "   " << gainBar.getTextFromValue ((double) bd.gain->get());
            const auto p = nodePos (selected);
            juce::Rectangle<float> tip (p.x + 14.0f, p.y - 30.0f, 128.0f, 20.0f);
            tip = tip.constrainedWithin (plot.reduced (4.0f));
            g.setColour (juce::Colour (0xe8101319));
            g.fillRoundedRectangle (tip, 8.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawRoundedRectangle (tip.reduced (0.5f), 8.0f, 1.0f);
            g.setColour (juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (11.5f)));
            g.drawText (s, tip, juce::Justification::centred);
        }
    }

    // Les pastilles (choix de la bande) sont dessinees par-dessus les composants du bas.
    void paintOverChildren (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.setColour (juce::Colours::white.withAlpha (t.dark ? 0.08f : 0.0f));
        g.drawRoundedRectangle (plot.reduced (0.5f), 10.0f, 1.0f);
        if (! t.dark)
        {
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.drawRoundedRectangle (plot.reduced (0.5f), 10.0f, 1.0f);
        }

        for (int b = 0; b < Eq8Module::numBands; ++b)
        {
            const auto r = pillRect (b);
            const bool on = eq.bands[(size_t) b].on->get();
            const auto col = bandColour (b);

            if (on)
                g.setGradientFill (juce::ColourGradient::vertical (col.brighter (0.3f), r.getY(), col.darker (0.15f), r.getBottom()));
            else
                g.setColour (t.control);
            g.fillEllipse (r);
            if (b == selected)
            {
                g.setColour (t.text);
                g.drawEllipse (r.expanded (2.5f), 1.6f);
            }
            g.setColour (on ? juce::Colour (0xff10131a) : t.textDim);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText (juce::String (b + 1), r, juce::Justification::centred);
        }
    }

    //--------------------------------------------------------------------------------
    bool hitTest (int x, int y) override
    {
        // le haut (ecran) et le bas (reglages) captent la souris
        juce::ignoreUnused (x, y);
        return true;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = plot.contains (e.position) ? hitBand (e.position) : -1;
        if (h != hover)
        {
            hover = h;
            setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint (plot.toNearestInt());
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // pastilles
        for (int b = 0; b < Eq8Module::numBands; ++b)
            if (pillRect (b).expanded (3.0f).contains (e.position))
            {
                if (e.mods.isPopupMenu())
                    toggleBand (b);
                else
                    select (b);
                return;
            }

        if (! plot.contains (e.position))
            return;

        const int b = hitBand (e.position);
        if (b < 0)
            return;

        select (b);
        if (e.mods.isPopupMenu())
        {
            showBandMenu (b);
            return;
        }
        dragging = true;
        repaint (plot.toNearestInt());
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging || selected < 0)
            return;

        auto& bd = eq.bands[(size_t) selected];
        setParam (*bd.freq, xToFreq (juce::jlimit (plot.getX(), plot.getRight(), e.position.x)));
        if (typeHasGain (bd.type->getIndex()))
            setParam (*bd.gain, yToDb (juce::jlimit (plot.getY(), plot.getBottom(), e.position.y)));
        repaint (plot.toNearestInt());
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging)
        {
            dragging = false;
            repaint (plot.toNearestInt());
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! plot.contains (e.position))
            return;

        const int b = hitBand (e.position);
        if (b >= 0)
        {
            setBool (*eq.bands[(size_t) b].on, false);   // double-clic sur une poignee : on la retire
            return;
        }

        // double-clic dans le vide : on active la premiere bande libre a cet endroit
        for (int i = 0; i < Eq8Module::numBands; ++i)
        {
            auto& bd = eq.bands[(size_t) i];
            if (! bd.on->get())
            {
                setChoice (*bd.type, btBell);
                setParam (*bd.freq, xToFreq (e.position.x));
                setParam (*bd.gain, yToDb (e.position.y));
                setParam (*bd.q, 1.0f);
                setBool (*bd.on, true);
                select (i);
                return;
            }
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int b = plot.contains (e.position) ? hitBand (e.position) : -1;
        if (b < 0)
        {
            juce::Component::mouseWheelMove (e, w);   // sinon : zoom du circuit
            return;
        }

        auto& bd = eq.bands[(size_t) b];
        setParam (*bd.q, bd.q->get() * std::exp (juce::jlimit (-0.3f, 0.3f, w.deltaY * 0.8f)));
        select (b);
        repaint (plot.toNearestInt());
    }

private:
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hudH = 70, pillD = 22, pillGap = 5, numBandsPills = 8;

    static int plotHeightFor (int w) { return juce::jlimit (170, 430, juce::roundToInt ((float) w * 0.42f)); }

    static juce::Colour bandColour (int b)
    {
        static const juce::uint32 cols[] = { 0xffec7a4e, 0xfff2b84b, 0xffa8d85c, 0xff4fcf9d, 0xff4fb6ea, 0xff7f90f5, 0xffc783f2, 0xfff27aa8 };
        return juce::Colour (cols[b % 8]);
    }

    float freqToX (float f) const { return plot.getX() + plot.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    float xToFreq (float x) const { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / plot.getWidth())); }
    float dbToY (float db) const { return plot.getY() + plot.getHeight() * (0.5f - db / 40.0f); }
    float yToDb (float y) const { return juce::jlimit (-18.0f, 18.0f, (0.5f - (y - plot.getY()) / plot.getHeight()) * 40.0f); }

    juce::Rectangle<float> pillRect (int b) const
    {
        const float y = (float) plotHeightFor (getWidth()) + 8.0f + 1.0f;
        return { (float) (b * (pillD + pillGap)), y, (float) pillD, (float) pillD };
    }

    juce::Point<float> nodePos (int b) const
    {
        const auto& bd = eq.bands[(size_t) b];
        const float db = typeHasGain (bd.type->getIndex()) ? bd.gain->get() : 0.0f;
        return { freqToX (bd.freq->get()), dbToY (db) };
    }

    int hitBand (juce::Point<float> p) const
    {
        int best = -1;
        float bestD = 12.0f;
        for (int b = 0; b < Eq8Module::numBands; ++b)
        {
            if (! eq.bands[(size_t) b].on->get())
                continue;
            const float d = nodePos (b).getDistanceFrom (p);
            if (d <= bestD)
            {
                bestD = d;
                best = b;
            }
        }
        return best;
    }

    static void setParam (juce::RangedAudioParameter& p, float value)
    {
        p.setValueNotifyingHost (p.convertTo0to1 (value));
    }
    static void setBool (juce::AudioParameterBool& p, bool v) { p.setValueNotifyingHost (v ? 1.0f : 0.0f); }
    static void setChoice (juce::AudioParameterChoice& p, int idx) { p.setValueNotifyingHost (p.convertTo0to1 ((float) idx)); }

    void toggleBand (int b)
    {
        auto& on = *eq.bands[(size_t) b].on;
        setBool (on, ! on.get());
        repaint();
    }

    void select (int b)
    {
        if (b == selected)
            return;
        selected = b;
        bindSelected();
        repaint();
    }

    void showBandMenu (int b)
    {
        juce::PopupMenu m;
        const auto names = bandTypeNames();
        const int cur = eq.bands[(size_t) b].type->getIndex();
        for (int i = 0; i < names.size(); ++i)
            m.addItem (100 + i, names[i], true, i == cur);
        m.addSeparator();
        m.addItem (1, fr ("Remettre le gain à 0 dB"));
        m.addItem (2, fr ("Retirer la bande"));

        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<Eq8Panel> (this), b] (int r)
        {
            auto* self = safe.getComponent();
            if (self == nullptr || r == 0)
                return;
            auto& bd = self->eq.bands[(size_t) b];
            if (r == 1)      setParam (*bd.gain, 0.0f);
            else if (r == 2) setBool (*bd.on, false);
            else if (r >= 100) setChoice (*bd.type, r - 100);
            self->bindSelected();
            self->repaint();
        });
    }

    // Branche les reglages du bas sur la bande selectionnee.
    void bindSelected()
    {
        freqAtt.reset(); gainAtt.reset(); qAtt.reset(); typeAtt.reset(); slopeAtt.reset(); onAtt.reset();

        const int b = juce::jlimit (0, Eq8Module::numBands - 1, selected);
        auto& bd = eq.bands[(size_t) b];
        const auto col = bandColour (b);

        for (auto* s : { &freqBar, &gainBar, &qBar })
        {
            s->setColour (juce::Slider::trackColourId, col.withAlpha (0.55f));
            s->setColour (juce::Slider::backgroundColourId, theme().control);
            s->setColour (juce::Slider::textBoxTextColourId, theme().text);
            s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        }

        freqAtt = std::make_unique<juce::SliderParameterAttachment> (*bd.freq, freqBar);
        gainAtt = std::make_unique<juce::SliderParameterAttachment> (*bd.gain, gainBar);
        qAtt = std::make_unique<juce::SliderParameterAttachment> (*bd.q, qBar);
        typeAtt = std::make_unique<juce::ComboBoxParameterAttachment> (*bd.type, typeBox);
        slopeAtt = std::make_unique<juce::ComboBoxParameterAttachment> (*bd.slope, slopeBox);
        onAtt = std::make_unique<juce::ButtonParameterAttachment> (*bd.on, onButton);

        // (les attachements remplacent les fonctions de texte des curseurs : on remet les notres)
        freqBar.textFromValueFunction = [] (double v) { return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
        gainBar.textFromValueFunction = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; };
        qBar.textFromValueFunction = [] (double v) { return "Q " + juce::String (v, 2); };
        for (auto* s : { &freqBar, &gainBar, &qBar })
            s->updateText();

        typeBox.onChange = [this] { refreshEnabledControls(); };
        refreshEnabledControls();
    }

    void refreshEnabledControls()
    {
        const int t = eq.bands[(size_t) juce::jlimit (0, Eq8Module::numBands - 1, selected)].type->getIndex();
        gainBar.setEnabled (typeHasGain (t));
        gainBar.setAlpha (typeHasGain (t) ? 1.0f : 0.4f);
        qBar.setEnabled (! typeIsPass (t));
        qBar.setAlpha (typeIsPass (t) ? 0.4f : 1.0f);
        slopeBox.setVisible (typeIsPass (t));
        repaint();
    }

    //--- spectre ---------------------------------------------------------------------
    void rebuildSpecSize()
    {
        const int cols = juce::jmax (64, juce::roundToInt (plot.getWidth() / 2.0f));
        if ((int) specDb.size() != cols)
        {
            specDb.assign ((size_t) cols, -200.0f);
            if (testMode())
                fillFakeSpectrum();
        }
    }

    // Uniquement pour les captures d'ecran de test (--snapshot) : un spectre de musique plausible.
    void fillFakeSpectrum()
    {
        const int cols = (int) specDb.size();
        for (int i = 0; i < cols; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, (float) i / (float) (cols - 1));
            const float tilt = -34.0f - 7.5f * std::log2 (f / 100.0f);
            const float bump = 9.0f * std::exp (-std::pow (std::log2 (f / 180.0f), 2.0f)) + 5.0f * std::exp (-std::pow (std::log2 (f / 2500.0f) * 1.4f, 2.0f));
            const float ripple = 3.0f * std::sin ((float) i * 0.37f) + 2.0f * std::sin ((float) i * 1.31f);
            specDb[(size_t) i] = tilt + bump + ripple + (f < 40.0f ? -12.0f : 0.0f);
        }
    }

    void timerCallback() override
    {
        if (! isShowing())
            return;

        std::array<float, fftSize> in {};
        eq.copyRecent (in.data(), fftSize);
        std::array<float, 2 * fftSize> data {};
        std::copy (in.begin(), in.end(), data.begin());
        window.multiplyWithWindowingTable (data.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (data.data());

        const double fs = eq.getSampleRate();
        const int cols = (int) specDb.size();
        const float norm = 4.0f / (float) fftSize;    // une sinusoide pleine echelle = 0 dB

        for (int i = 0; i < cols; ++i)
        {
            const float f0 = 20.0f * std::pow (1000.0f, (float) (i - 1) / (float) (cols - 1));
            const float f1 = 20.0f * std::pow (1000.0f, (float) (i + 1) / (float) (cols - 1));
            const int b0 = juce::jlimit (1, fftSize / 2 - 1, (int) std::floor (f0 * fftSize / fs));
            const int b1 = juce::jlimit (b0, fftSize / 2 - 1, (int) std::ceil (f1 * fftSize / fs));
            float m = 0.0f;
            for (int k = b0; k <= b1; ++k)
                m = juce::jmax (m, data[(size_t) k]);

            const float db = juce::Decibels::gainToDecibels (m * norm, -120.0f);
            auto& s = specDb[(size_t) i];
            s = db > s ? s + 0.5f * (db - s) : s + 0.12f * (db - s);   // montee rapide, descente douce
        }

        repaint (plot.toNearestInt());
    }

    //--------------------------------------------------------------------------------
    Eq8Module& eq;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::vector<float> specDb;

    juce::Rectangle<float> plot;
    juce::Slider freqBar, gainBar, qBar;
    juce::ComboBox typeBox, slopeBox;
    juce::ToggleButton onButton;
    std::unique_ptr<juce::SliderParameterAttachment> freqAtt, gainAtt, qAtt;
    std::unique_ptr<juce::ComboBoxParameterAttachment> typeAtt, slopeAtt;
    std::unique_ptr<juce::ButtonParameterAttachment> onAtt;

    int selected = 2, hover = -1;
    bool dragging = false;
    float fontSize = 12.0f;
};

inline std::unique_ptr<ModulePanel> Eq8Module::createPanel() { return std::make_unique<Eq8Panel> (*this); }

} // namespace pb

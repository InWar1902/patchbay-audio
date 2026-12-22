#pragma once

#include "Effects.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>

// Controle des basses : travaille uniquement sous une frequence de coupure (filtre de croisement Linkwitz-Riley).
//  - Punch    : renforce ou adoucit le debut de chaque coup de basse (l'attaque, le « toc » d'une grosse caisse)
//  - Sustain  : allonge ou raccourcit la fin de la note (la queue)
//  - Pics     : limite les pics de basses a un plafond
//  - Delta    : n'ecoute que ce que le module a change
// Principe du punch / sustain : on compare un detecteur de niveau rapide et un lent. Rapide > lent = debut de note ; rapide < lent = fin de note.
// L'ecran montre la forme d'onde des basses qui defile (gris : avant, couleur : apres) et le plafond des pics.

namespace pb
{
class BassControlModule : public EffectBase
{
public:
    static constexpr int cols = 256;

    BassControlModule() : EffectBase (fr ("Contrôle des basses"), Family::dynamics)
    {
        addParameter (freq    = fparam ("freq",    "Coupure",  40.0f, 300.0f, 1.0f, 120.0f, "Hz", 0.6f));
        addParameter (punch   = fparam ("punch",   "Punch",    -12.0f, 12.0f, 0.1f, 0.0f, "dB"));
        addParameter (sustain = fparam ("sustain", "Sustain",  -12.0f, 12.0f, 0.1f, 0.0f, "dB"));
        addParameter (peak_   = fparam ("peak",    "Pics",     -24.0f, 0.0f, 0.1f, 0.0f, "dB"));
        addParameter (delta   = toggleParam ("delta", "Delta", false));
        addParameter (zoom    = fparam ("zoom",    "Zoom",     100.0f, 1000.0f, 10.0f, 300.0f, "%", 0.6f));      // agrandit seulement le dessin, pas le son
        for (auto& v : envIn)  v.store (0.0f);
        for (auto& v : envOut) v.store (0.0f);
    }

    const char* kindId() const override { return "bassctl"; }

    void prepareToPlay (double sampleRate, int block) override
    {
        fs = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, block), 2 };
        lr.prepare (spec);
        lr.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        lr.reset();
        lastFreq = -1.0f;
        fast = slow = 0.0f;
        gainDbS = 0.0f;
        limGain = 1.0f;
        sliceLen = juce::jmax (64, (int) (fs * 0.0085));
        sliceCount = 0;
        sliceIn = sliceOut = 0.0f;
        aFA = dynmath::coef (1.0f, fs);   aFR = dynmath::coef (30.0f, fs);
        aSA = dynmath::coef (25.0f, fs);  aSR = dynmath::coef (250.0f, fs);
        aG = dynmath::coef (4.0f, fs);    aLim = dynmath::coef (80.0f, fs);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        const float f = freq->get();
        if (f != lastFreq)
        {
            lr.setCutoffFrequency (f);
            lastFreq = f;
        }

        const float pDb = punch->get(), sDb = sustain->get();
        const float ceil = dynmath::toLin (peak_->get());
        const bool onlyDelta = delta->getIndex() == 1;
        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };

        for (int i = 0; i < n; ++i)
        {
            float low[2] = { 0.0f, 0.0f }, high[2] = { 0.0f, 0.0f };
            float lvl = 0.0f;
            for (int c = 0; c < nc; ++c)
            {
                lr.processSample (c, ch[c][i], low[c], high[c]);
                lvl = juce::jmax (lvl, std::abs (low[c]));
            }

            // punch / sustain : rapide contre lent
            fast = lvl > fast ? aFA * fast + (1.0f - aFA) * lvl : aFR * fast + (1.0f - aFR) * lvl;
            slow = lvl > slow ? aSA * slow + (1.0f - aSA) * lvl : aSR * slow + (1.0f - aSR) * lvl;
            const float diff = 20.0f * std::log10 ((fast + 1.0e-5f) / (slow + 1.0e-5f));       // dB
            const float onset = juce::jlimit (0.0f, 1.0f, diff / 6.0f), tail = juce::jlimit (0.0f, 1.0f, -diff / 6.0f);
            const float target = (lvl > 1.0e-4f) ? pDb * onset + sDb * tail : 0.0f;
            gainDbS = aG * gainDbS + (1.0f - aG) * target;
            const float g = dynmath::toLin (gainDbS);

            // controle des pics : jamais au-dessus du plafond
            float peakNow = 0.0f;
            for (int c = 0; c < nc; ++c)
                peakNow = juce::jmax (peakNow, std::abs (low[c] * g));
            const float need = peakNow > ceil ? ceil / peakNow : 1.0f;
            limGain = need < limGain ? need : 1.0f - aLim * (1.0f - limGain);
            if (limGain > need) limGain = need;

            float outLow[2] = { 0.0f, 0.0f };
            for (int c = 0; c < nc; ++c)
            {
                outLow[c] = low[c] * g * limGain;
                ch[c][i] = onlyDelta ? outLow[c] - low[c] : outLow[c] + high[c];
            }

            // donnees pour l'ecran : une colonne toutes les ~8,5 ms
            sliceIn = juce::jmax (sliceIn, lvl);
            sliceOut = juce::jmax (sliceOut, juce::jmax (std::abs (outLow[0]), std::abs (outLow[nc - 1])));
            if (++sliceCount >= sliceLen)
            {
                const int h = head.load (std::memory_order_relaxed);
                envIn[(size_t) h].store (sliceIn, std::memory_order_relaxed);
                envOut[(size_t) h].store (sliceOut, std::memory_order_relaxed);
                head.store ((h + 1) % cols, std::memory_order_release);
                sliceCount = 0;
                sliceIn = sliceOut = 0.0f;
            }
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    std::unique_ptr<ModulePanel> createPanel() override;
    int preferredBodyWidth (int w) const override { return juce::roundToInt ((float) w * 1.3f); }

    juce::AudioParameterFloat *freq = nullptr, *punch = nullptr, *sustain = nullptr, *peak_ = nullptr;
    juce::AudioParameterFloat* zoom = nullptr;
    juce::AudioParameterChoice* delta = nullptr;

    // lus par l'ecran
    std::array<std::atomic<float>, cols> envIn, envOut;
    std::atomic<int> head { 0 };

private:
    double fs = 48000.0;
    juce::dsp::LinkwitzRileyFilter<float> lr;
    float lastFreq = -1.0f, fast = 0.0f, slow = 0.0f, gainDbS = 0.0f, limGain = 1.0f;
    float aFA = 0.0f, aFR = 0.0f, aSA = 0.0f, aSR = 0.0f, aG = 0.0f, aLim = 0.0f;
    int sliceLen = 408, sliceCount = 0;
    float sliceIn = 0.0f, sliceOut = 0.0f;
};

//==============================================================================
class BassControlPanel : public ModulePanel, private juce::Timer
{
public:
    explicit BassControlPanel (BassControlModule& m) : mod (m), params (m, false)
    {
        addAndMakeVisible (params);
        setMetrics (22, 12.0f);
        if (testMode())      // images de demonstration : coups de basse simules
        {
            for (int i = 0; i < BassControlModule::cols; ++i)
            {
                const int k = i % 64;
                const float env = k < 40 ? std::exp (-(float) k / 14.0f) : 0.0f;
                const float wob = 0.85f + 0.15f * std::sin ((float) i * 2.1f);
                mod.envIn[(size_t) i].store (0.55f * env * wob);
                mod.envOut[(size_t) i].store (0.75f * std::pow (env, 1.15f) * wob);
            }
            mod.head.store (0);
        }
        startTimerHz (30);
    }

    ~BassControlPanel() override { stopTimer(); }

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

        const auto plot = screen.reduced (10.0f, 8.0f);
        const float midY = plot.getCentreY(), halfH = plot.getHeight() * 0.5f;
        const float zoomK = mod.zoom->get() * 0.01f;       // agrandit le dessin seulement
        auto Y = [&] (float a) { return halfH * juce::jlimit (0.0f, 1.0f, a * zoomK); };

        g.setColour (ink.withAlpha (0.14f));
        g.drawHorizontalLine (juce::roundToInt (midY), plot.getX(), plot.getRight());

        // plafond des pics
        const float ceil = dynmath::toLin (mod.peak_->get());
        const float dash[] = { 4.0f, 3.0f };
        g.setColour (t.meterHot.withAlpha (0.75f));
        for (float s : { -1.0f, 1.0f })
            g.drawDashedLine ({ plot.getX(), midY - s * Y (ceil), plot.getRight(), midY - s * Y (ceil) }, dash, 2, 1.0f);

        // formes d'onde (la plus recente a droite)
        const int head = mod.head.load (std::memory_order_acquire);
        const int n = BassControlModule::cols;
        const float colW = plot.getWidth() / (float) n;
        auto draw = [&] (const std::array<std::atomic<float>, BassControlModule::cols>& e, juce::Colour c, bool outline)
        {
            juce::Path p;
            for (int i = 0; i < n; ++i)
            {
                const float a = e[(size_t) ((head + i) % n)].load (std::memory_order_relaxed);
                const float x = plot.getX() + (float) i * colW, h = Y (a);
                p.addRectangle (x, midY - h, juce::jmax (1.0f, colW), juce::jmax (1.0f, 2.0f * h));
            }
            g.setColour (c);
            if (outline) g.strokePath (p, juce::PathStrokeType (1.0f)); else g.fillPath (p);
        };
        draw (mod.envIn, ink.withAlpha (0.22f), false);
        draw (mod.envOut, t.accent.withAlpha (0.85f), false);

        g.setColour (t.textDim);
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (9.5f, font - 2.0f))));
        g.drawText (juce::String (juce::roundToInt (mod.freq->get())) + " Hz · " + juce::String (juce::roundToInt (mod.zoom->get())) + " %", juce::Rectangle<float> (plot.getX() + 4.0f, plot.getY(), 120.0f, 14.0f), juce::Justification::centredLeft);
        if (mod.delta->getIndex() == 1)
            g.drawText ("Delta", juce::Rectangle<float> (plot.getRight() - 64.0f, plot.getY(), 60.0f, 14.0f), juce::Justification::centredRight);
    }

private:
    int screenH() const { return juce::jmax (120, rowH * 6); }

    void timerCallback() override
    {
        const int h = mod.head.load (std::memory_order_acquire);
        if (h != lastHead)
        {
            lastHead = h;
            repaint (screen.toNearestInt());
        }
    }

    BassControlModule& mod;
    ParameterPanel params;
    juce::Rectangle<float> screen;
    int rowH = 22, lastHead = -1;
    float font = 12.0f;
};

inline std::unique_ptr<ModulePanel> BassControlModule::createPanel() { return std::make_unique<BassControlPanel> (*this); }

} // namespace pb

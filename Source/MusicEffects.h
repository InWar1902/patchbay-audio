#pragma once

#include "Effects.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>

// Modules pour le micro et pour la musique :
//   Reduction de bruit (denoiser), Multibande, Chorus, Phaser, Brillance (exciter), Casque (crossfeed).
// Tous passent par ModuleBase (deux canaux L / R) avec le panneau de curseurs automatique.
// Les noms (modules, reglages, choix) sont ecrits en francais et traduits par fr() (voir I18n.h).

namespace pb
{
// Filtre passe-bas a un pole (6 dB / octave) ; le passe-haut s'obtient par x - lp(x).
struct OnePole
{
    void reset() { z = 0.0f; }
    void set (double fs, double f) { a = 1.0f - (float) std::exp (-2.0 * juce::MathConstants<double>::pi * juce::jmin (f, 0.45 * fs) / fs); }
    float lp (float x) noexcept { z += a * (x - z); return z; }
    float a = 0.1f, z = 0.0f;
};

//==============================================================================
// Reduction de bruit : retire le souffle, le ventilateur et les bruits de fond constants, MEME quand tu parles.
// Principe : analyse du son par tranches de 21 ms (FFT), estimation du bruit de fond (le plus bas niveau vu sur la derniere seconde,
// frequence par frequence), puis baisse de chaque frequence qui n'est pas bien au-dessus de ce bruit.
// Ajoute un retard de 1024 echantillons (~21 ms), compense automatiquement par le circuit.
class DenoiserModule : public EffectBase
{
public:
    static constexpr int order = 10;
    static constexpr int N = 1 << order;
    static constexpr int hop = N / 4;
    static constexpr int bins = N / 2 + 1;
    static constexpr int windowFrames = 150;          // ~0.8 s : fenetre de recherche du bruit de fond

    DenoiserModule() : EffectBase (fr ("Réduction de bruit"), Family::dynamics), fft (order)
    {
        addParameter (force  = fparam ("force",  "Force",    0.0f, 100.0f, 1.0f, 50.0f, "%"));
        addParameter (red    = fparam ("red",    "Réd. max", 0.0f, 40.0f, 0.5f, 18.0f, "dB"));
        addParameter (smooth = fparam ("smooth", "Douceur",  0.0f, 100.0f, 1.0f, 50.0f, "%"));
        addParameter (listen = toggleParam ("listen", "Écoute", false));

        window.resize (N);
        for (int i = 0; i < N; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);

        // echelle de la FFT (selon le moteur, l'inverse est divisee par N ou non) : mesuree une fois avec une impulsion
        std::vector<float> d ((size_t) (2 * N), 0.0f);
        d[0] = 1.0f;
        fft.performRealOnlyForwardTransform (d.data());
        fft.performRealOnlyInverseTransform (d.data());
        fftScale = std::abs (d[0]) > 1.0e-9f ? 1.0f / d[0] : 1.0f;

        for (int c = 0; c < 2; ++c)
        {
            inBuf[c].assign ((size_t) N, 0.0f);
            acc[c].assign ((size_t) N, 0.0f);
            fftBuf[c].assign ((size_t) (2 * N), 0.0f);
        }
        for (auto* v : { &noiseMin, &noisePrev, &noiseCur, &smoothP, &gSm, &gRaw })
            v->assign ((size_t) bins, 0.0f);
    }

    const char* kindId() const override { return "denoise"; }

    void prepareToPlay (double, int) override
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (inBuf[c].begin(), inBuf[c].end(), 0.0f);
            std::fill (acc[c].begin(), acc[c].end(), 0.0f);
        }
        for (auto* v : { &noiseMin, &noisePrev, &noiseCur, &smoothP })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (gSm.begin(), gSm.end(), 1.0f);
        w = r = hopCount = frames = 0;
        setLatencySamples (N);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        const float s = force->get() * 0.01f;
        over = 1.0f + 2.0f * s;
        mixAmt = juce::jmin (1.0f, 4.0f * s);        // de 0 a 25 % la force fait entrer l'effet en douceur ; ensuite elle regle seulement la chasse au bruit
        floorPow = std::pow (10.0f, -red->get() * 0.1f);
        aDown = 0.7f + (0.15f - 0.7f) * smooth->get() * 0.01f;
        solo = listen->getIndex() == 1;

        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };
        constexpr int mask = N - 1;

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nc; ++c)
                inBuf[c][(size_t) w] = ch[c][i];

            for (int c = 0; c < nc; ++c)
            {
                ch[c][i] = acc[c][(size_t) r];
                acc[c][(size_t) r] = 0.0f;
            }
            w = (w + 1) & mask;
            r = (r + 1) & mask;

            if (++hopCount >= hop)
            {
                hopCount = 0;
                processFrame();
            }
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *force = nullptr, *red = nullptr, *smooth = nullptr;
    juce::AudioParameterChoice* listen = nullptr;

private:
    void processFrame()
    {
        constexpr int mask = N - 1;
        for (int c = 0; c < nc; ++c)
        {
            auto& f = fftBuf[c];
            for (int i = 0; i < N; ++i)
                f[(size_t) i] = inBuf[c][(size_t) ((w + i) & mask)] * window[(size_t) i];
            std::fill (f.begin() + N, f.end(), 0.0f);
            fft.performRealOnlyForwardTransform (f.data());
        }

        const bool first = frames == 0;
        for (int k = 0; k < bins; ++k)
        {
            float p = 0.0f;
            for (int c = 0; c < nc; ++c)
            {
                const float re = fftBuf[c][(size_t) (2 * k)], im = fftBuf[c][(size_t) (2 * k + 1)];
                p += re * re + im * im;
            }
            p /= (float) nc;

            auto& sp = smoothP[(size_t) k];
            sp = first ? p : 0.65f * sp + 0.35f * p;

            // bruit de fond = plus bas niveau vu sur les deux dernieres fenetres de ~0.8 s (x5 : le minimum sous-estime la moyenne)
            if (first)
                noiseCur[(size_t) k] = noisePrev[(size_t) k] = sp;
            else
                noiseCur[(size_t) k] = juce::jmin (noiseCur[(size_t) k], sp);
            const float noise = 5.0f * juce::jmin (noiseCur[(size_t) k], noisePrev[(size_t) k]);

            const float raw = 1.0f - over * noise / (sp + 1.0e-12f);
            float g = std::sqrt (juce::jlimit (floorPow, 1.0f, raw));
            g = 1.0f + mixAmt * (g - 1.0f);

            auto& gs = gSm[(size_t) k];
            gs += (g - gs) * (g > gs ? 0.6f : aDown);
            gRaw[(size_t) k] = gs;
        }

        if (++frames % windowFrames == 0)
        {
            noisePrev = noiseCur;
            noiseCur = smoothP;
        }

        for (int c = 0; c < nc; ++c)
        {
            auto& f = fftBuf[c];
            for (int k = 0; k < N; ++k)
            {
                const int kk = k <= N / 2 ? k : N - k;
                const float a = gRaw[(size_t) juce::jmax (0, kk - 1)], b = gRaw[(size_t) kk], d = gRaw[(size_t) juce::jmin (bins - 1, kk + 1)];
                const float g = 0.25f * a + 0.5f * b + 0.25f * d;
                const float m = solo ? 1.0f - g : g;
                f[(size_t) (2 * k)] *= m;
                f[(size_t) (2 * k + 1)] *= m;
            }
            fft.performRealOnlyInverseTransform (f.data());

            constexpr float olaScale = 1.0f / 1.5f;      // somme des fenetres de Hann au carre, avec 75 % de recouvrement
            for (int i = 0; i < N; ++i)
                acc[c][(size_t) ((r + i) & mask)] += f[(size_t) i] * window[(size_t) i] * fftScale * olaScale;
        }
    }

    juce::dsp::FFT fft;
    std::vector<float> window, noiseMin, noisePrev, noiseCur, smoothP, gSm, gRaw;
    std::vector<float> inBuf[2], acc[2], fftBuf[2];
    float fftScale = 1.0f;
    float over = 1.0f, mixAmt = 0.0f, floorPow = 0.1f, aDown = 0.4f;
    bool solo = false;
    int nc = 2, w = 0, r = 0, hopCount = 0, frames = 0;
};

//==============================================================================
// Multibande : trois compresseurs (graves / mediums / aigus), avec filtres de croisement Linkwitz-Riley.
class MultibandModule : public EffectBase
{
public:
    MultibandModule() : EffectBase (fr ("Multibande"), Family::dynamics)
    {
        addParameter (xo1 = fparam ("xo1", "Coupure 1", 40.0f, 1000.0f, 1.0f, 150.0f, "Hz", 0.5f));
        addParameter (xo2 = fparam ("xo2", "Coupure 2", 1000.0f, 12000.0f, 10.0f, 3500.0f, "Hz", 0.5f));
        addParameter (thr[0] = fparam ("thrL", "Seuil bas",  -60.0f, 0.0f, 0.1f, -24.0f, "dB"));
        addParameter (thr[1] = fparam ("thrM", "Seuil méd.", -60.0f, 0.0f, 0.1f, -24.0f, "dB"));
        addParameter (thr[2] = fparam ("thrH", "Seuil haut", -60.0f, 0.0f, 0.1f, -24.0f, "dB"));
        addParameter (ratio[0] = fparam ("ratL", "Ratio bas",  1.0f, 10.0f, 0.1f, 3.0f, ":1", 0.6f));
        addParameter (ratio[1] = fparam ("ratM", "Ratio méd.", 1.0f, 10.0f, 0.1f, 3.0f, ":1", 0.6f));
        addParameter (ratio[2] = fparam ("ratH", "Ratio haut", 1.0f, 10.0f, 0.1f, 3.0f, ":1", 0.6f));
        addParameter (gain[0] = fparam ("gainL", "Gain bas",  -12.0f, 12.0f, 0.1f, 0.0f, "dB"));
        addParameter (gain[1] = fparam ("gainM", "Gain méd.", -12.0f, 12.0f, 0.1f, 0.0f, "dB"));
        addParameter (gain[2] = fparam ("gainH", "Gain haut", -12.0f, 12.0f, 0.1f, 0.0f, "dB"));
        addParameter (atk = fparam ("atk", "Attaque", 1.0f, 100.0f, 0.1f, 20.0f, "ms", 0.5f));
        addParameter (rel = fparam ("rel", "Relâche", 20.0f, 1000.0f, 1.0f, 200.0f, "ms", 0.5f));
    }

    const char* kindId() const override { return "mbcomp"; }

    void prepareToPlay (double sampleRate, int block) override
    {
        fs = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, block), 2 };
        for (auto* f : { &lr1, &lr2 })
        {
            f->prepare (spec);
            f->setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
            f->reset();
        }
        lastF1 = lastF2 = -1.0f;
        for (auto& e : env) e = 0.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        const float f1 = xo1->get(), f2 = juce::jmax (xo2->get(), 1.4f * f1);
        if (f1 != lastF1) { lr1.setCutoffFrequency (f1); lastF1 = f1; }
        if (f2 != lastF2) { lr2.setCutoffFrequency (juce::jmin (f2, (float) (0.45 * fs))); lastF2 = f2; }

        const float aA = dynmath::coef (atk->get(), fs), aR = dynmath::coef (rel->get(), fs);
        float T[3], slope[3], G[3];
        for (int b = 0; b < 3; ++b)
        {
            T[b] = thr[b]->get();
            slope[b] = 1.0f - 1.0f / juce::jmax (1.0f, ratio[b]->get());
            G[b] = dynmath::toLin (gain[b]->get());
        }

        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };
        float grMax[3] = { 0.0f, 0.0f, 0.0f };

        for (int i = 0; i < n; ++i)
        {
            float band[3][2] = {};
            for (int c = 0; c < nc; ++c)
            {
                float low, rest, mid, high;
                lr1.processSample (c, ch[c][i], low, rest);
                lr2.processSample (c, rest, mid, high);
                band[0][c] = low;
                band[1][c] = mid;
                band[2][c] = high;
            }

            float out[2] = { 0.0f, 0.0f };
            for (int b = 0; b < 3; ++b)
            {
                const float lvl = juce::jmax (std::abs (band[b][0]), std::abs (band[b][1]));
                env[b] = lvl > env[b] ? aA * env[b] + (1.0f - aA) * lvl : aR * env[b] + (1.0f - aR) * lvl;
                const float over = dynmath::toDb (env[b]) - T[b];
                const float gr = over > 0.0f ? over * slope[b] : 0.0f;
                grMax[b] = juce::jmax (grMax[b], gr);
                const float g = dynmath::toLin (-gr) * G[b];
                for (int c = 0; c < nc; ++c)
                    out[c] += band[b][c] * g;
            }
            for (int c = 0; c < nc; ++c)
                ch[c][i] = out[c];
        }

        for (int b = 0; b < 3; ++b)
            reduction[b].store (grMax[b], std::memory_order_relaxed);
        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    std::atomic<float> reduction[3] { 0.0f, 0.0f, 0.0f };      // dB, pour les tests
    juce::AudioParameterFloat *xo1 = nullptr, *xo2 = nullptr, *atk = nullptr, *rel = nullptr;
    juce::AudioParameterFloat *thr[3] {}, *ratio[3] {}, *gain[3] {};

private:
    double fs = 48000.0;
    juce::dsp::LinkwitzRileyFilter<float> lr1, lr2;
    float lastF1 = -1.0f, lastF2 = -1.0f;
    float env[3] { 0.0f, 0.0f, 0.0f };
};

//==============================================================================
// Chorus / flanger : copie legerement retardee dont le retard oscille doucement (le son devient plus large et plus epais).
class ChorusModule : public EffectBase
{
public:
    ChorusModule() : EffectBase (fr ("Chorus"), Family::fx)
    {
        addParameter (rate  = fparam ("rate",  "Vitesse",     0.05f, 8.0f, 0.01f, 0.8f, "Hz", 0.5f));
        addParameter (depth = fparam ("depth", "Profondeur",  0.0f, 100.0f, 1.0f, 50.0f, "%"));
        addParameter (delay = fparam ("delay", "Délai",       1.0f, 40.0f, 0.1f, 12.0f, "ms", 0.6f));
        addParameter (fb    = fparam ("fb",    "Réinjection", 0.0f, 85.0f, 1.0f, 0.0f, "%"));
        addParameter (width = fparam ("width", "Largeur",     0.0f, 100.0f, 1.0f, 100.0f, "%"));
        addParameter (mix   = fparam ("mix",   "Mélange",     0.0f, 100.0f, 1.0f, 50.0f, "%"));
    }

    const char* kindId() const override { return "chorus"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        size = (int) (0.07 * fs) + 4;
        for (auto& b : buf)
            b.assign ((size_t) size, 0.0f);
        pos = 0;
        phase = 0.0;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0 || size == 0)
            return;

        const double inc = (double) rate->get() / fs;
        const float centre = delay->get();
        const float amp = depth->get() * 0.01f * juce::jmin (centre - 0.5f, 10.0f);      // ms
        const float feedback = fb->get() * 0.01f, m = mix->get() * 0.01f;
        const double offset = (double) width->get() * 0.01 * 0.5;                         // dephasage G / D (en tours)
        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nc; ++c)
            {
                const double ph = phase + (c == 1 ? offset : 0.0);
                const float dMs = centre + amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * ph);
                const float d = juce::jlimit (1.0f, (float) (size - 3), dMs * (float) fs * 0.001f);

                float rp = (float) pos - d;
                while (rp < 0.0f) rp += (float) size;
                const int i0 = (int) rp, i1 = (i0 + 1) % size;
                const float fr0 = rp - (float) i0;
                const float wet = buf[c][(size_t) i0] * (1.0f - fr0) + buf[c][(size_t) i1] * fr0;

                const float x = ch[c][i];
                buf[c][(size_t) pos] = x + feedback * wet;
                ch[c][i] = x * (1.0f - m) + wet * m;
            }
            pos = (pos + 1) % size;
            phase += inc;
            if (phase >= 1.0)
                phase -= 1.0;
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *rate = nullptr, *depth = nullptr, *delay = nullptr, *fb = nullptr, *width = nullptr, *mix = nullptr;

private:
    double fs = 48000.0, phase = 0.0;
    int size = 0, pos = 0;
    std::vector<float> buf[2];
};

//==============================================================================
// Phaser : une chaine de filtres "passe-tout" dont la frequence balaie, ce qui creuse des creux qui se deplacent dans le son.
class PhaserModule : public EffectBase
{
public:
    PhaserModule() : EffectBase (fr ("Phaser"), Family::fx)
    {
        addParameter (rate   = fparam ("rate",   "Vitesse",     0.05f, 5.0f, 0.01f, 0.5f, "Hz", 0.5f));
        addParameter (depth  = fparam ("depth",  "Profondeur",  0.0f, 100.0f, 1.0f, 80.0f, "%"));
        addParameter (centre = fparam ("centre", "Fréq. centre", 200.0f, 4000.0f, 1.0f, 1000.0f, "Hz", 0.5f));
        addParameter (stages = choiceParam ("stages", "Étages", { "2", "4", "6", "8" }, 1));
        addParameter (fb     = fparam ("fb",     "Résonance",   0.0f, 90.0f, 1.0f, 40.0f, "%"));
        addParameter (mix    = fparam ("mix",    "Mélange",     0.0f, 100.0f, 1.0f, 50.0f, "%"));
    }

    const char* kindId() const override { return "phaser"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            for (auto& z : st[c]) z = 0.0f;
            last[c] = 0.0f;
        }
        phase = 0.0;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        const double inc = (double) rate->get() / fs;
        const int numStages = 2 + 2 * stages->getIndex();
        const float feedback = fb->get() * 0.01f, m = mix->get() * 0.01f, dp = depth->get() * 0.01f, f0 = centre->get();
        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };

        for (int i = 0; i < n; ++i)
        {
            if ((i & 7) == 0)                                   // les coefficients sont recalcules tous les 8 echantillons
                for (int c = 0; c < nc; ++c)
                {
                    const double ph = phase + (c == 1 ? 0.25 : 0.0);
                    const float lfo = (float) std::sin (2.0 * juce::MathConstants<double>::pi * ph);
                    const float f = juce::jlimit (30.0f, (float) (0.45 * fs), f0 * std::pow (2.0f, 2.0f * dp * lfo));
                    const float t = std::tan (juce::MathConstants<float>::pi * f / (float) fs);
                    coef[c] = (t - 1.0f) / (t + 1.0f);
                }

            for (int c = 0; c < nc; ++c)
            {
                const float x = ch[c][i];
                float y = x + feedback * last[c];
                for (int s = 0; s < numStages; ++s)
                {
                    const float o = coef[c] * y + st[c][s];
                    st[c][s] = y - coef[c] * o;
                    y = o;
                }
                last[c] = y;
                ch[c][i] = x * (1.0f - m) + y * m;
            }
            phase += inc;
            if (phase >= 1.0)
                phase -= 1.0;
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *rate = nullptr, *depth = nullptr, *centre = nullptr, *fb = nullptr, *mix = nullptr;
    juce::AudioParameterChoice* stages = nullptr;

private:
    double fs = 48000.0, phase = 0.0;
    float st[2][8] {}, last[2] { 0.0f, 0.0f }, coef[2] { 0.0f, 0.0f };
};

//==============================================================================
// Brillance (exciter) : ajoute des harmoniques dans les aigus pour plus de clarte et d'air.
class ExciterModule : public EffectBase
{
public:
    ExciterModule() : EffectBase (fr ("Brillance"), Family::fx)
    {
        addParameter (freq   = fparam ("freq",   "Fréquence",  1500.0f, 12000.0f, 10.0f, 4000.0f, "Hz", 0.5f));
        addParameter (amount = fparam ("amount", "Quantité",   0.0f, 100.0f, 1.0f, 30.0f, "%"));
        addParameter (drive  = fparam ("drive",  "Intensité",  0.0f, 24.0f, 0.1f, 12.0f, "dB"));
    }

    const char* kindId() const override { return "exciter"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        for (int c = 0; c < 2; ++c)
            for (auto* f : { &a1[c], &a2[c], &b1[c], &b2[c] }) f->reset();
        lastFreq = -1.0f;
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
            for (int c = 0; c < 2; ++c)
            {
                a1[c].set (fs, f);  a2[c].set (fs, f);
                b1[c].set (fs, 1.7 * f);  b2[c].set (fs, 1.7 * f);
            }
            lastFreq = f;
        }

        const float g = dynmath::toLin (drive->get()), amt = amount->get() * 0.01f * 0.6f;
        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };

        for (int i = 0; i < n; ++i)
            for (int c = 0; c < nc; ++c)
            {
                const float x = ch[c][i];
                float hp = x - a1[c].lp (x);
                hp = hp - a2[c].lp (hp);
                float h = std::tanh (g * hp);
                h = h - b1[c].lp (h);
                h = h - b2[c].lp (h);
                ch[c][i] = x + amt * h;
            }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *freq = nullptr, *amount = nullptr, *drive = nullptr;

private:
    double fs = 48000.0;
    OnePole a1[2], a2[2], b1[2], b2[2];
    float lastFreq = -1.0f;
};

//==============================================================================
// Casque (crossfeed) : dans un casque, chaque oreille n'entend qu'un seul canal, ce qui fatigue. Ce module renvoie un peu de chaque
// canal vers l'autre (adouci et legerement retarde), comme des enceintes : le son est plus naturel et moins fatigant.
class CrossfeedModule : public EffectBase
{
public:
    CrossfeedModule() : EffectBase (fr ("Casque"), Family::fx)
    {
        addParameter (amount = fparam ("amount", "Quantité", 0.0f, 100.0f, 1.0f, 50.0f, "%"));
        addParameter (freq   = fparam ("freq",   "Fréquence", 300.0f, 2000.0f, 1.0f, 700.0f, "Hz", 0.6f));
        addParameter (delay  = fparam ("delay",  "Délai",     0.0f, 0.6f, 0.01f, 0.3f, "ms"));
    }

    const char* kindId() const override { return "xfeed"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        for (auto& b : buf)
            b.assign (256, 0.0f);
        pos = 0;
        lp[0].reset();
        lp[1].reset();
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2 || n == 0)
            return;

        const float g = 0.7f * amount->get() * 0.01f, norm = 1.0f / (1.0f + g);
        const float d = juce::jlimit (0.0f, 200.0f, delay->get() * (float) fs * 0.001f);
        lp[0].set (fs, freq->get());
        lp[1].set (fs, freq->get());

        float* l = buffer.getWritePointer (0);
        float* r = buffer.getWritePointer (1);
        constexpr int size = 256;

        for (int i = 0; i < n; ++i)
        {
            buf[0][(size_t) pos] = l[i];
            buf[1][(size_t) pos] = r[i];

            float rp = (float) pos - d;
            if (rp < 0.0f) rp += (float) size;
            const int i0 = (int) rp, i1 = (i0 + 1) % size;
            const float fr0 = rp - (float) i0;
            const float dl = buf[0][(size_t) i0] * (1.0f - fr0) + buf[0][(size_t) i1] * fr0;
            const float dr = buf[1][(size_t) i0] * (1.0f - fr0) + buf[1][(size_t) i1] * fr0;

            const float fromR = lp[1].lp (dr), fromL = lp[0].lp (dl);
            l[i] = (l[i] + g * fromR) * norm;
            r[i] = (r[i] + g * fromL) * norm;
            pos = (pos + 1) % size;
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *amount = nullptr, *freq = nullptr, *delay = nullptr;

private:
    double fs = 48000.0;
    std::vector<float> buf[2];
    OnePole lp[2];
    int pos = 0;
};

} // namespace pb

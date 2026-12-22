#pragma once

#include "Modules.h"
#include "Dynamics.h"
#include <vector>

// Modules d'effets : De-esser, Saturation, Delay, Reverberation, Stereo.
// Tous passent par ModuleBase (deux canaux L / R) et utilisent le panneau de curseurs automatique.
// Les noms (modules, reglages, choix) sont ecrits en francais et traduits par fr() (voir I18n.h).

namespace pb
{
//==============================================================================
class EffectBase : public ModuleBase
{
public:
    EffectBase (juce::String name, Family f) : ModuleBase (std::move (name), Role::effect, f) {}

protected:
    static juce::AudioParameterFloat* fparam (const char* id, const char* name, float lo, float hi, float step, float def,
                                              const char* unit, float skew = 1.0f)
    {
        return new juce::AudioParameterFloat (juce::ParameterID { id, 1 }, fr (name),
                                              juce::NormalisableRange<float> (lo, hi, step, skew), def,
                                              juce::AudioParameterFloatAttributes().withLabel (unit));
    }

    // Interrupteur : une liste "Desactive / Active" (valeur 0 ou 1).
    static juce::AudioParameterChoice* toggleParam (const char* id, const char* name, bool def)
    {
        return new juce::AudioParameterChoice (juce::ParameterID { id, 1 }, fr (name),
                                               juce::StringArray { fr ("Désactivé"), fr ("Activé") }, def ? 1 : 0);
    }

    static juce::AudioParameterChoice* choiceParam (const char* id, const char* name, std::initializer_list<const char*> items, int def)
    {
        juce::StringArray list;
        for (auto* i : items)
            list.add (fr (i));
        return new juce::AudioParameterChoice (juce::ParameterID { id, 1 }, fr (name), list, def);
    }
};

//==============================================================================
// Filtre passe-bande (RBJ, gain 0 dB au centre) : isole la zone des sifflantes.
struct BandPass
{
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    void set (double fs, double f0, double q)
    {
        const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jmin (f0, 0.45 * fs) / fs;
        const double alpha = std::sin (w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = alpha / a0;
        b2 = -alpha / a0;
        a1 = -2.0 * std::cos (w0) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    float process (float x, int ch) noexcept
    {
        const double in = (double) x;
        const double y = b0 * in + z1[ch];
        z1[ch] = -a1 * y + z2[ch];          // b1 = 0
        z2[ch] = b2 * in - a2 * y;
        return (float) y;
    }

    double b0 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1[2] { 0.0, 0.0 }, z2[2] { 0.0, 0.0 };
};

//==============================================================================
// De-esser : baisse seulement la zone des "s" quand elle devient trop forte (le reste du son n'est pas touche).
class DeEsserModule : public EffectBase
{
public:
    DeEsserModule() : EffectBase (fr ("De-esser"), Family::dynamics)
    {
        addParameter (freq   = fparam ("freq",   "Fréquence", 2000.0f, 12000.0f, 10.0f, 6500.0f, "Hz", 0.6f));
        addParameter (width  = fparam ("width",  "Largeur",   0.5f, 4.0f, 0.1f, 1.5f, "Q"));
        addParameter (thr    = fparam ("thr",    "Seuil",     -60.0f, 0.0f, 0.1f, -30.0f, "dB"));
        addParameter (ratio  = fparam ("ratio",  "Ratio",     1.0f, 20.0f, 0.1f, 4.0f, ":1", 0.5f));
        addParameter (maxCut = fparam ("max",    "Réd. max",  0.0f, 24.0f, 0.1f, 12.0f, "dB"));
        addParameter (listen = toggleParam ("listen", "Écoute", false));
    }

    const char* kindId() const override { return "deess"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        for (auto& b : band) b.reset();
        env = 0.0f;
        grState = 0.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0)
            return;

        for (auto& b : band) b.set (fs, (double) freq->get(), (double) width->get());

        const float T = thr->get(), R = juce::jmax (1.0f, ratio->get()), maxDb = maxCut->get();
        const bool solo = listen->getIndex() == 1;
        const float aEnvAtk = dynmath::coef (0.3f, fs), aEnvRel = dynmath::coef (25.0f, fs);
        const float aGrAtk = dynmath::coef (0.6f, fs), aGrRel = dynmath::coef (40.0f, fs);

        float* ch[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };
        float grMax = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float s[2] = { band[0].process (ch[0][i], 0), 0.0f };
            if (nc > 1)
                s[1] = band[1].process (ch[1][i], 1);

            const float lvl = juce::jmax (std::abs (s[0]), std::abs (s[1]));      // detection liee gauche / droite
            env = lvl > env ? aEnvAtk * env + (1.0f - aEnvAtk) * lvl : aEnvRel * env + (1.0f - aEnvRel) * lvl;

            const float over = dynmath::toDb (env) - T;
            const float target = over > 0.0f ? juce::jmin (maxDb, over * (1.0f - 1.0f / R)) : 0.0f;
            grState = target > grState ? aGrAtk * grState + (1.0f - aGrAtk) * target : aGrRel * grState + (1.0f - aGrRel) * target;
            const float g = dynmath::toLin (-grState);

            for (int c = 0; c < nc; ++c)
            {
                const float x = ch[c][i];
                ch[c][i] = solo ? s[c] : (x - s[c]) + s[c] * g;
            }
            grMax = juce::jmax (grMax, grState);
        }

        gainReduction.store (grMax, std::memory_order_relaxed);
        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    std::atomic<float> gainReduction { 0.0f };    // dB, pour les tests
    juce::AudioParameterFloat *freq = nullptr, *width = nullptr, *thr = nullptr, *ratio = nullptr, *maxCut = nullptr;
    juce::AudioParameterChoice* listen = nullptr;

private:
    double fs = 48000.0;
    BandPass band[2];
    float env = 0.0f, grState = 0.0f;
};

//==============================================================================
// Saturation : arrondit les pointes (distorsion douce) pour donner de la chaleur ou du mordant.
// Anti-repliement (ADAA, 1er ordre) : pas de "bruit metallique" meme en forte saturation, et aucun retard ajoute.
class SaturationModule : public EffectBase
{
public:
    enum Type { soft = 0, warm, hard };

    SaturationModule() : EffectBase (fr ("Saturation"), Family::fx)
    {
        addParameter (drive = fparam ("drive", "Drive",       0.0f, 30.0f, 0.1f, 6.0f, "dB"));
        addParameter (type  = choiceParam ("type", "Type", { "Doux", "Chaud", "Dur" }, 0));
        addParameter (tone  = fparam ("tone",  "Coupe aigus", 1000.0f, 20000.0f, 10.0f, 20000.0f, "Hz", 0.4f));
        addParameter (mix   = fparam ("mix",   "Mélange",     0.0f, 100.0f, 1.0f, 100.0f, "%"));
        addParameter (out   = fparam ("out",   "Gain sortie", -24.0f, 12.0f, 0.1f, 0.0f, "dB"));
    }

    const char* kindId() const override { return "sat"; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        for (int c = 0; c < 2; ++c)
            x1[c] = lp[c] = dcX[c] = dcY[c] = 0.0;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());

        const double driveGain = std::pow (10.0, (double) drive->get() / 20.0);
        const double outGain = std::pow (10.0, (double) out->get() / 20.0);
        const double wet = (double) mix->get() * 0.01;
        const int t = type->getIndex();
        const double cut = (double) tone->get();
        const bool toneOn = cut < 19990.0;
        const double lpA = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cut / fs);
        const double dcR = 1.0 - 2.0 * juce::MathConstants<double>::pi * 8.0 / fs;

        for (int c = 0; c < nc; ++c)
        {
            auto* d = buffer.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const double dry = (double) d[i];
                const double x = dry * driveGain;

                double y = adaa (t, x, x1[c]);
                if (toneOn)
                {
                    lp[c] += lpA * (y - lp[c]);
                    y = lp[c];
                }

                // supprime la composante continue creee par le type "Chaud" (asymetrique) ; les autres types n'en ont pas
                double yb = y;
                if (t == warm)
                {
                    yb = y - dcX[c] + dcR * dcY[c];
                    dcX[c] = y;
                    dcY[c] = yb;
                }

                d[i] = (float) (dry * (1.0 - wet) + yb * outGain * wet);
            }
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *drive = nullptr, *tone = nullptr, *mix = nullptr, *out = nullptr;
    juce::AudioParameterChoice* type = nullptr;

private:
    static constexpr double warmBias = 0.35;

    static double lnCosh (double x) noexcept
    {
        const double a = std::abs (x);
        return a - 0.6931471805599453 + std::log1p (std::exp (-2.0 * a));
    }

    // fonction de saturation f(x) et sa primitive F(x)
    static double f (int t, double x) noexcept
    {
        switch (t)
        {
            case warm: return (std::tanh (x + warmBias) - std::tanh (warmBias)) * warmNorm();
            case hard: return juce::jlimit (-1.0, 1.0, x);
            default:   return std::tanh (x);
        }
    }

    static double F (int t, double x) noexcept
    {
        switch (t)
        {
            case warm: return (lnCosh (x + warmBias) - x * std::tanh (warmBias)) * warmNorm();
            case hard:
                if (x <= -1.0) return -x - 0.5;
                if (x >= 1.0)  return x - 0.5;
                return 0.5 * x * x;
            default: return lnCosh (x);
        }
    }

    static double warmNorm() noexcept { const double th = std::tanh (warmBias); return 1.0 / (1.0 - th * th); }   // gain 1 pour les petits signaux

    static double adaa (int t, double x, double& prev) noexcept
    {
        const double d = x - prev;
        const double y = std::abs (d) < 1.0e-5 ? f (t, 0.5 * (x + prev)) : (F (t, x) - F (t, prev)) / d;
        prev = x;
        return y;
    }

    double fs = 48000.0;
    double x1[2] { 0.0, 0.0 }, lp[2] { 0.0, 0.0 }, dcX[2] { 0.0, 0.0 }, dcY[2] { 0.0, 0.0 };
};

//==============================================================================
// Delay (echo) stereo, avec adoucissement des repetitions et mode "ping-pong".
class DelayModule : public EffectBase
{
public:
    static constexpr float maxTimeMs = 2000.0f;

    DelayModule() : EffectBase (fr ("Delay"), Family::fx)
    {
        addParameter (time     = fparam ("time",  "Temps",       1.0f, maxTimeMs, 1.0f, 350.0f, "ms", 0.45f));
        addParameter (feedback = fparam ("fb",    "Répétitions", 0.0f, 95.0f, 1.0f, 35.0f, "%"));
        addParameter (damp     = fparam ("damp",  "Amorti",      500.0f, 20000.0f, 10.0f, 6000.0f, "Hz", 0.4f));
        addParameter (pingPong = toggleParam ("pp", "Ping-pong", false));
        addParameter (mix      = fparam ("mix",   "Mélange",     0.0f, 100.0f, 1.0f, 30.0f, "%"));
    }

    const char* kindId() const override { return "delay"; }
    double getTailLengthSeconds() const override { return (double) time->get() * 0.001 * 6.0; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        size = (int) (maxTimeMs * 0.001 * fs) + 8;
        for (auto& b : buf)
            b.assign ((size_t) size, 0.0f);
        writePos = 0;
        lp[0] = lp[1] = 0.0f;
        snap = true;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || n == 0 || size == 0)
            return;

        const float target = juce::jlimit (2.0f, (float) (size - 4), time->get() * 0.001f * (float) fs);
        if (snap) { cur = target; snap = false; }
        const float follow = 0.002f;                         // glissement doux quand on change le temps (pas de clic)

        const float fb = feedback->get() * 0.01f, wet = mix->get() * 0.01f;
        const bool pp = pingPong->getIndex() == 1;
        const float cut = damp->get();
        const bool dampOn = cut < 19990.0f;
        const float lpA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * cut / (float) fs);

        float* d[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };

        for (int i = 0; i < n; ++i)
        {
            cur += (target - cur) * follow;

            float rp = (float) writePos - cur;
            if (rp < 0.0f) rp += (float) size;
            const int i0 = (int) rp;
            const float frac = rp - (float) i0;
            const int i1 = i0 + 1 >= size ? 0 : i0 + 1;

            float echo[2], fed[2];
            for (int c = 0; c < 2; ++c)
            {
                echo[c] = buf[(size_t) c][(size_t) i0] + (buf[(size_t) c][(size_t) i1] - buf[(size_t) c][(size_t) i0]) * frac;
                if (dampOn)
                {
                    lp[c] += lpA * (echo[c] - lp[c]);
                    fed[c] = lp[c];
                }
                else
                {
                    fed[c] = echo[c];
                }
            }

            const float inL = d[0][i], inR = nc > 1 ? d[1][i] : inL;
            if (pp)
            {
                const float mono = 0.5f * (inL + inR);
                buf[0][(size_t) writePos] = mono + fb * fed[1];
                buf[1][(size_t) writePos] = fb * fed[0];
            }
            else
            {
                buf[0][(size_t) writePos] = inL + fb * fed[0];
                buf[1][(size_t) writePos] = inR + fb * fed[1];
            }

            d[0][i] = inL + wet * echo[0];
            if (nc > 1)
                d[1][i] = inR + wet * echo[1];

            if (++writePos >= size)
                writePos = 0;
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *time = nullptr, *feedback = nullptr, *damp = nullptr, *mix = nullptr;
    juce::AudioParameterChoice* pingPong = nullptr;

private:
    double fs = 48000.0;
    std::vector<float> buf[2];
    int size = 0, writePos = 0;
    float cur = 0.0f, lp[2] { 0.0f, 0.0f };
    bool snap = true;
};

//==============================================================================
// Reverberation (Freeverb) avec pre-delai.
class ReverbModule : public EffectBase
{
public:
    static constexpr int chunk = 512;

    ReverbModule() : EffectBase (fr ("Réverbération"), Family::fx)
    {
        addParameter (size  = fparam ("size",  "Taille",    0.0f, 100.0f, 1.0f, 50.0f, "%"));
        addParameter (damp  = fparam ("damp",  "Amorti",    0.0f, 100.0f, 1.0f, 50.0f, "%"));
        addParameter (width = fparam ("width", "Largeur",   0.0f, 100.0f, 1.0f, 100.0f, "%"));
        addParameter (pre   = fparam ("pre",   "Pré-délai", 0.0f, 200.0f, 1.0f, 10.0f, "ms"));
        addParameter (mix   = fparam ("mix",   "Mélange",   0.0f, 100.0f, 1.0f, 25.0f, "%"));
    }

    const char* kindId() const override { return "reverb"; }
    double getTailLengthSeconds() const override { return 6.0; }

    void prepareToPlay (double sampleRate, int) override
    {
        fs = sampleRate;
        reverb.setSampleRate (sampleRate);
        reverb.reset();
        preSize = (int) (0.25 * sampleRate) + 4;
        for (auto& b : preBuf)
            b.assign ((size_t) preSize, 0.0f);
        preWrite = 0;
        wetBuf.setSize (2, chunk, false, true, false);
        lastParams = { -1.0f, -1.0f, -1.0f };
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        const int nc = juce::jmin (2, buffer.getNumChannels());
        if (nc == 0 || total == 0 || preSize == 0)
            return;

        const std::array<float, 3> now { size->get(), damp->get(), width->get() };
        if (now != lastParams)
        {
            lastParams = now;
            juce::Reverb::Parameters p;
            p.roomSize = now[0] * 0.01f;
            p.damping = now[1] * 0.01f;
            p.width = now[2] * 0.01f;
            p.wetLevel = wetScale;       // sortie 100 % reverberee (le melange est fait ici)
            p.dryLevel = 0.0f;
            p.freezeMode = 0.0f;
            reverb.setParameters (p);
        }

        const int delay = juce::jlimit (0, preSize - 2, juce::roundToInt (pre->get() * 0.001f * (float) fs));
        const float wetMix = mix->get() * 0.01f;

        float* d[2] = { buffer.getWritePointer (0), nc > 1 ? buffer.getWritePointer (1) : nullptr };

        for (int start = 0; start < total; start += chunk)
        {
            const int n = juce::jmin (chunk, total - start);
            float* wl = wetBuf.getWritePointer (0);
            float* wr = wetBuf.getWritePointer (1);

            for (int i = 0; i < n; ++i)
            {
                const float inL = d[0][start + i], inR = d[1] != nullptr ? d[1][start + i] : inL;
                preBuf[0][(size_t) preWrite] = inL;
                preBuf[1][(size_t) preWrite] = inR;
                int rp = preWrite - delay;
                if (rp < 0) rp += preSize;
                wl[i] = preBuf[0][(size_t) rp];
                wr[i] = preBuf[1][(size_t) rp];
                if (++preWrite >= preSize)
                    preWrite = 0;
            }

            reverb.processStereo (wl, wr, n);

            for (int i = 0; i < n; ++i)
            {
                d[0][start + i] = d[0][start + i] * (1.0f - wetMix) + wl[i] * wetMix * wetBoost;
                if (d[1] != nullptr)
                    d[1][start + i] = d[1][start + i] * (1.0f - wetMix) + wr[i] * wetMix * wetBoost;
            }
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, total));
    }

    juce::AudioParameterFloat *size = nullptr, *damp = nullptr, *width = nullptr, *pre = nullptr, *mix = nullptr;

    static constexpr float wetScale = 0.33f;
    static constexpr float wetBoost = 2.5f;      // Freeverb est tres doux : on remonte la reverberation pour qu'a 100 % elle soit au niveau du son d'origine

private:
    double fs = 48000.0;
    juce::Reverb reverb;
    juce::AudioBuffer<float> wetBuf;
    std::vector<float> preBuf[2];
    int preSize = 0, preWrite = 0;
    std::array<float, 3> lastParams { -1.0f, -1.0f, -1.0f };
};

//==============================================================================
// Stereo : largeur, equilibre gauche / droite, passage en mono, echange des canaux.
class StereoModule : public EffectBase
{
public:
    StereoModule() : EffectBase (fr ("Stéréo"), Family::fx)
    {
        addParameter (width   = fparam ("width", "Largeur", 0.0f, 200.0f, 1.0f, 100.0f, "%"));
        addParameter (balance = fparam ("bal",   "Balance", -100.0f, 100.0f, 1.0f, 0.0f, "%"));
        addParameter (mono    = toggleParam ("mono", "Mono", false));
        addParameter (swap    = toggleParam ("swap", "Échanger G/D", false));
    }

    const char* kindId() const override { return "stereo"; }

    void prepareToPlay (double sampleRate, int) override
    {
        widthS.reset (sampleRate, 0.03);
        balS.reset (sampleRate, 0.03);
        widthS.setCurrentAndTargetValue (width->get() * 0.01f);
        balS.setCurrentAndTargetValue (balance->get() * 0.01f);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2 || n == 0)
            return;

        widthS.setTargetValue (width->get() * 0.01f);
        balS.setTargetValue (balance->get() * 0.01f);
        const bool toMono = mono->getIndex() == 1, doSwap = swap->getIndex() == 1;

        float* L = buffer.getWritePointer (0);
        float* R = buffer.getWritePointer (1);

        for (int i = 0; i < n; ++i)
        {
            const float w = widthS.getNextValue(), b = balS.getNextValue();
            float l = L[i], r = R[i];
            if (doSwap)
                std::swap (l, r);

            const float m = 0.5f * (l + r);
            if (toMono)
            {
                l = r = m;
            }
            else
            {
                const float s = 0.5f * (l - r) * w;
                l = m + s;
                r = m - s;
            }

            L[i] = l * (b > 0.0f ? 1.0f - b : 1.0f);
            R[i] = r * (b < 0.0f ? 1.0f + b : 1.0f);
        }

        raisePeak (peak, buffer.getMagnitude (0, 0, n));
    }

    juce::AudioParameterFloat *width = nullptr, *balance = nullptr;
    juce::AudioParameterChoice *mono = nullptr, *swap = nullptr;

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> widthS, balS;
};

} // namespace pb

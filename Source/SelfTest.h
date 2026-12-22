#pragma once

#include "Circuit.h"
#include "Engine.h"
#include "History.h"
#include <set>
#include "Templates.h"
#include "Effects.h"
#include "LibraryPanel.h"
#include "HelpWindow.h"
#include "GraphCanvas.h"
#include "SettingsWindow.h"
#include "ModuleCreator.h"

// Auto-test sans carte son : "Patchbay Audio.exe --selftest" ecrit selftest.txt a cote de l'exe.
// Il construit de vrais circuits (Entree -> modules -> Sortie), fait passer des sinusoides
// par le meme chemin que la carte son (Engine::renderBlock) et verifie les niveaux mesures.

namespace pb
{
inline bool runSelfTest (juce::String& report)
{
    bool allOk = true;

    auto check = [&] (const juce::String& name, bool pass, const juce::String& detail)
    {
        report << (pass ? "OK    " : "ECHEC ") << name << " : " << detail << "\n";
        allOk = allOk && pass;
    };

    constexpr double sr = 48000.0;
    constexpr int blockSize = 256, prepared = 2048;

    auto makeIO = [] (int pair, bool input) -> std::unique_ptr<ModuleBase>
    {
        if (input)
        {
            auto m = std::make_unique<InputModule>();
            *m->pair = pair;
            return m;
        }
        auto m = std::make_unique<OutputModule>();
        *m->pair = pair;
        return m;
    };

    auto link = [] (Graph& g, Graph::Node::Ptr a, Graph::Node::Ptr b)
    {
        for (int ch = 0; ch < 2; ++ch)
            g.addConnection ({ { a->nodeID, ch }, { b->nodeID, ch } });
    };

    // Entrees simulees : canaux 1-2 = sinus d'amplitude amp0, canaux 3-4 = sinus d'amplitude amp2.
    // Renvoie le niveau crete mesure sur chacun des 4 canaux de sortie.
    auto render = [&] (Graph& g, double freq, float amp0, float amp2) -> std::array<float, 4>
    {
        g.setPlayConfigDetails (2, 2, sr, prepared);
        g.prepareToPlay (sr, prepared);

        juce::AudioBuffer<float> in (4, blockSize), out (4, blockSize), scratch (2, prepared);
        juce::MidiBuffer midi;
        double phase = 0.0;
        std::array<float, 4> peaks { 0.0f, 0.0f, 0.0f, 0.0f };

        for (int block = 0; block < 400; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const float s = (float) std::sin (phase);
                phase += 2.0 * juce::MathConstants<double>::pi * freq / sr;
                in.setSample (0, i, amp0 * s);
                in.setSample (1, i, amp0 * s);
                in.setSample (2, i, amp2 * s);
                in.setSample (3, i, amp2 * s);
            }

            Engine::renderBlock (g, scratch, midi, in.getArrayOfReadPointers(), 4, out.getArrayOfWritePointers(), 4, blockSize);

            if (block >= 300)
                for (int c = 0; c < 4; ++c)
                    peaks[(size_t) c] = juce::jmax (peaks[(size_t) c], out.getMagnitude (c, 0, blockSize));
        }

        g.releaseResources();
        return peaks;
    };

    // Entree 1-2 -> module -> Sortie 1-2 ; renvoie le gain mesure en dB.
    auto chainDb = [&] (std::unique_ptr<ModuleBase> mod, double freq) -> double
    {
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (makeIO (0, true));
        auto out = g.addNode (makeIO (0, false));
        auto m = g.addNode (std::move (mod));
        link (g, in, m);
        link (g, m, out);
        // niveau faible : le moteur limite la sortie a 1.0, un EQ +12 dB ne doit pas toucher ce plafond
        const auto p = render (g, freq, 0.1f, 0.05f);
        return (double) juce::Decibels::gainToDecibels (p[0] / 0.1f, -100.0f);
    };

    auto inRange = [] (double v, double lo, double hi) { return v >= lo && v <= hi; };
    auto db = [] (double v) { return juce::String (v, 2) + " dB"; };

    {
        auto gm = std::make_unique<GainModule>();
        *gm->gainDb = -6.0f;
        const double r = chainDb (std::move (gm), 1000.0);
        check ("Gain -6 dB", inRange (r, -6.2, -5.8), db (r) + " (attendu -6.0)");
    }
    {
        auto gm = std::make_unique<GainModule>();
        *gm->gainDb = -60.0f;
        const double r = chainDb (std::move (gm), 1000.0);
        check ("Gain -60 dB = silence", r < -55.0, db (r));
    }
    {
        const double r = chainDb (std::make_unique<EqModule>(), 1000.0);
        check ("EQ a plat (0 dB partout)", inRange (r, -0.1, 0.1), db (r) + " (attendu 0.0)");
    }
    {
        auto e = std::make_unique<EqModule>();
        *e->high = 12.0f;
        const double r = chainDb (std::move (e), 12000.0);
        check ("EQ aigus +12 dB mesure a 12 kHz", inRange (r, 9.0, 12.5), db (r) + " (attendu ~ +10.5)");
    }
    {
        auto e = std::make_unique<EqModule>();
        *e->low = 12.0f;
        const double r = chainDb (std::move (e), 50.0);
        check ("EQ graves +12 dB mesure a 50 Hz", inRange (r, 9.0, 12.5), db (r) + " (attendu ~ +11.5)");
    }
    {
        auto e = std::make_unique<EqModule>();
        *e->mid = 9.0f;
        const double r = chainDb (std::move (e), 1000.0);
        check ("EQ mediums +9 dB mesure a 1 kHz", inRange (r, 8.5, 9.5), db (r) + " (attendu +9.0)");
    }

    // EQ 8 bandes.
    {
        const double r = chainDb (std::make_unique<Eq8Module>(), 1000.0);
        check ("EQ 8 bandes a plat", inRange (r, -0.1, 0.1), db (r) + " (attendu 0.0)");
    }
    {
        auto e = std::make_unique<Eq8Module>();
        *e->bands[3].freq = 1000.0f; *e->bands[3].gain = 9.0f; *e->bands[3].q = 1.0f;
        const double r = chainDb (std::move (e), 1000.0);
        check ("EQ 8 : cloche +9 dB a 1 kHz", inRange (r, 8.6, 9.4), db (r) + " (attendu +9.0)");
    }
    {
        auto e = std::make_unique<Eq8Module>();
        *e->bands[0].type = btHighPass; *e->bands[0].freq = 100.0f; *e->bands[0].slope = 1; *e->bands[0].on = true;
        const double lo = chainDb (std::move (e), 50.0);
        auto e2 = std::make_unique<Eq8Module>();
        *e2->bands[0].type = btHighPass; *e2->bands[0].freq = 100.0f; *e2->bands[0].slope = 1; *e2->bands[0].on = true;
        const double hi = chainDb (std::move (e2), 1000.0);
        check ("EQ 8 : passe-haut 100 Hz (24 dB/oct)", inRange (lo, -26.0, -22.0) && inRange (hi, -0.3, 0.3),
               "a 50 Hz : " + db (lo) + " (attendu -24), a 1 kHz : " + db (hi));
    }
    {
        auto e = std::make_unique<Eq8Module>();
        *e->bands[7].freq = 2000.0f; *e->bands[7].slope = 1; *e->bands[7].on = true;
        const double r = chainDb (std::move (e), 4000.0);
        check ("EQ 8 : passe-bas 2 kHz (24 dB/oct)", inRange (r, -26.0, -22.0), "a 4 kHz : " + db (r) + " (attendu -24)");
    }
    {
        auto e = std::make_unique<Eq8Module>();
        *e->bands[1].gain = 12.0f;   // shelf grave a 110 Hz
        const double r = chainDb (std::move (e), 30.0);
        check ("EQ 8 : shelf grave +12 dB", inRange (r, 10.5, 12.5), "a 30 Hz : " + db (r) + " (attendu ~ +11.8)");
    }
    {
        auto e = std::make_unique<Eq8Module>();
        *e->bands[3].type = btNotch; *e->bands[3].freq = 1000.0f; *e->bands[3].q = 4.0f;
        const double r = chainDb (std::move (e), 1000.0);
        check ("EQ 8 : notch a 1 kHz", r < -25.0, "a 1 kHz : " + db (r) + " (attendu tres bas)");
    }
    {
        // Sauvegarde / rechargement d'un EQ 8 bandes : les reglages doivent survivre.
        Graph g1;
        g1.enableAllBuses();
        auto in = g1.addNode (makeIO (0, true));
        auto e = std::make_unique<Eq8Module>();
        *e->bands[3].freq = 1000.0f; *e->bands[3].gain = 7.0f; *e->bands[3].q = 1.0f;
        auto mid = g1.addNode (std::move (e));
        auto out = g1.addNode (makeIO (0, false));
        link (g1, in, mid); link (g1, mid, out);

        ViewState vs;
        auto parsed = juce::XmlDocument::parse (saveCircuit (g1, vs)->toString());
        Graph g2;
        g2.enableAllBuses();
        ViewState vs2;
        const bool loaded = parsed != nullptr && loadCircuit (g2, *parsed, vs2);
        const auto p = render (g2, 1000.0, 0.1f, 0.05f);
        const double r = (double) juce::Decibels::gainToDecibels (p[0] / 0.1f, -100.0f);
        check ("EQ 8 : sauvegarde / rechargement", loaded && inRange (r, 6.6, 7.4), db (r) + " (attendu +7.0)");
    }

    // Appareils supplementaires : la file avec correction de derive d'horloge.
    auto driftTest = [&] (double devRate, double masterRate, const juce::String& label)
    {
        DriftRing ring;
        ring.prepare (2, 1 << 16, 1500);

        const int blk = 480;
        double produced = 0.0;                      // images produites par l'appareil
        std::vector<float> a (blk), b (blk);
        float* dst[2] = { a.data(), b.data() };
        float prev = 0.0f, maxStep = 0.0f, peak = 0.0f;
        bool first = true;

        for (int k = 0; k < 6000; ++k)              // 60 secondes simulees
        {
            const double now = (double) (k + 1) * blk / masterRate;
            while (produced + blk <= now * devRate)
            {
                std::vector<float> chunk (blk);
                for (int i = 0; i < blk; ++i)
                    chunk[(size_t) i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (produced + i) / devRate);
                const float* src[2] = { chunk.data(), chunk.data() };
                ring.push (src, 2, blk);
                produced += blk;
            }

            const bool ok = ring.pull (dst, 2, blk, devRate / masterRate);
            if (k > 100 && ok)
            {
                for (int i = 0; i < blk; ++i)
                {
                    if (! first)
                        maxStep = juce::jmax (maxStep, std::abs (a[(size_t) i] - prev));
                    prev = a[(size_t) i];
                    first = false;
                    peak = juce::jmax (peak, std::abs (a[(size_t) i]));
                }
            }
        }

        const double fill = ring.getFill();
        check ("Derive d'horloge : " + label,
               ring.getUnderruns() == 0 && maxStep < 0.075f && peak > 0.49f && peak < 0.51f && fill > 400.0 && fill < 4000.0,
               juce::String (ring.getUnderruns()) + " coupure(s), saut max " + juce::String (maxStep, 3)
                   + " (limite 0.075), niveau " + juce::String (peak, 3) + ", file " + juce::String ((int) fill) + " images");
    };
    driftTest (48005.0, 48000.0, "appareil +100 ppm, sinus continu");
    driftTest (47995.0, 48000.0, "appareil -100 ppm, sinus continu");
    driftTest (44100.0, 48000.0, "44,1 kHz vers 48 kHz");

    // Deux entrees / deux sorties independantes : paire 1-2 avec -6 dB, paire 3-4 avec -12 dB.
    {
        Graph g;
        g.enableAllBuses();
        auto in0 = g.addNode (makeIO (0, true)), in1 = g.addNode (makeIO (1, true));
        auto out0 = g.addNode (makeIO (0, false)), out1 = g.addNode (makeIO (1, false));
        auto g0 = std::make_unique<GainModule>(); *g0->gainDb = -6.0f;
        auto g1 = std::make_unique<GainModule>(); *g1->gainDb = -12.0f;
        auto n0 = g.addNode (std::move (g0)), n1 = g.addNode (std::move (g1));
        link (g, in0, n0); link (g, n0, out0);
        link (g, in1, n1); link (g, n1, out1);

        const auto p = render (g, 1000.0, 0.5f, 0.25f);
        const double a = (double) juce::Decibels::gainToDecibels (p[0] / 0.5f, -100.0f);
        const double b = (double) juce::Decibels::gainToDecibels (p[2] / 0.25f, -100.0f);
        check ("Deux entrees et deux sorties independantes", inRange (a, -6.2, -5.8) && inRange (b, -12.2, -11.8),
               "paire 1-2 : " + db (a) + " (attendu -6), paire 3-4 : " + db (b) + " (attendu -12)");
    }

    // Mixage : deux entrees envoyees sur la meme sortie s'additionnent (0.5 + 0.25 = 0.75 -> +3.5 dB).
    {
        Graph g;
        g.enableAllBuses();
        auto in0 = g.addNode (makeIO (0, true)), in1 = g.addNode (makeIO (1, true));
        auto out0 = g.addNode (makeIO (0, false));
        link (g, in0, out0);
        link (g, in1, out0);

        const auto p = render (g, 1000.0, 0.5f, 0.25f);
        const double a = (double) juce::Decibels::gainToDecibels (p[0] / 0.5f, -100.0f);
        check ("Deux entrees mixees sur une sortie", inRange (a, 3.3, 3.7) && p[2] < 0.001f,
               db (a) + " (attendu +3.5), paire 3-4 silencieuse : " + juce::String (p[2], 4));
    }

    // Sauvegarde / chargement.
    {
        Graph g1;
        g1.enableAllBuses();
        auto in = g1.addNode (makeIO (0, true));
        auto gm = std::make_unique<GainModule>();
        *gm->gainDb = -6.0f;
        auto mid = g1.addNode (std::move (gm));
        auto out = g1.addNode (makeIO (0, false));
        mid->properties.set ("x", 120);
        link (g1, in, mid);
        link (g1, mid, out);

        ViewState vs;
        vs.zoom = 0.8f; vs.ox = 10.0f; vs.oy = 20.0f; vs.valid = true;
        auto xml = saveCircuit (g1, vs);
        auto parsed = juce::XmlDocument::parse (xml->toString());

        Graph g2;
        g2.enableAllBuses();
        ViewState vs2;
        const bool loaded = parsed != nullptr && loadCircuit (g2, *parsed, vs2);

        bool positionKept = false;
        for (int i = 0; i < g2.getNumNodes(); ++i)
            if (auto* m = dynamic_cast<ModuleBase*> (g2.getNode (i)->getProcessor()))
                if (juce::String (m->kindId()) == "gain")
                    positionKept = (int) g2.getNode (i)->properties.getWithDefault ("x", 0) == 120;

        const bool shapeOk = loaded && g2.getNumNodes() == 3 && g2.getConnections().size() == 4
                             && std::abs (vs2.zoom - 0.8f) < 0.001f && vs2.valid && positionKept;
        check ("Sauvegarde puis chargement du circuit", shapeOk,
               juce::String (g2.getNumNodes()) + " modules, " + juce::String ((int) g2.getConnections().size()) + " cables");

        const auto p = render (g2, 1000.0, 0.5f, 0.25f);
        const double r = (double) juce::Decibels::gainToDecibels (p[0] / 0.5f, -100.0f);
        check ("Circuit recharge : meme son (-6 dB)", inRange (r, -6.2, -5.8), db (r));
    }

    // Dynamique : compresseur, limiteur, gate.
    auto chainAmp = [&] (std::unique_ptr<ModuleBase> mod, double freq, float amp) -> double
    {
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (makeIO (0, true));
        auto out = g.addNode (makeIO (0, false));
        auto m = g.addNode (std::move (mod));
        link (g, in, m);
        link (g, m, out);
        const auto p = render (g, freq, amp, 0.0f);
        return (double) juce::Decibels::gainToDecibels (p[0] / amp, -100.0f);
    };

    {
        auto c = std::make_unique<CompressorModule>();
        *c->thr = -20.0f; *c->ratio = 4.0f; *c->knee = 0.0f; *c->attack = 0.1f; *c->release = 100.0f;
        const double r = chainAmp (std::move (c), 1000.0, 0.25f);       // -12 dB : 8 dB au-dessus du seuil
        check ("Compresseur 4:1, 8 dB au-dessus du seuil", inRange (r, -6.9, -5.0), db (r) + " (attendu ~ -6.0)");
    }
    {
        auto c = std::make_unique<CompressorModule>();
        *c->thr = -20.0f; *c->ratio = 4.0f;
        const double r = chainAmp (std::move (c), 1000.0, 0.05f);       // -26 dB : sous le seuil
        check ("Compresseur : sous le seuil, aucun effet", inRange (r, -0.4, 0.1), db (r) + " (attendu 0.0)");
    }
    {
        auto c = std::make_unique<CompressorModule>();
        *c->thr = -20.0f; *c->ratio = 1.0f;
        const double r = chainAmp (std::move (c), 1000.0, 0.25f);
        check ("Compresseur ratio 1:1 : aucun effet", inRange (r, -0.2, 0.2), db (r) + " (attendu 0.0)");
    }
    {
        auto c = std::make_unique<CompressorModule>();
        *c->thr = -20.0f; *c->makeup = 6.0f;
        const double r = chainAmp (std::move (c), 1000.0, 0.05f);
        check ("Compresseur : gain de sortie +6 dB", inRange (r, 5.6, 6.2), db (r) + " (attendu +6.0)");
    }
    {
        auto c = std::make_unique<CompressorModule>();
        *c->thr = -20.0f; *c->ratio = 8.0f; *c->attack = 0.1f; *c->mix = 0.0f;
        const double r = chainAmp (std::move (c), 1000.0, 0.25f);
        check ("Compresseur : melange 0 % = son d'origine", inRange (r, -0.2, 0.2), db (r) + " (attendu 0.0)");
    }
    {
        const float curve = dynmath::compOutDb (-8.0f, -20.0f, 4.0f, 0.0f);
        const float soft = dynmath::compOutDb (-20.0f, -20.0f, 4.0f, 10.0f);
        check ("Compresseur : courbe (coude dur et progressif)", std::abs (curve - -17.0f) < 0.01f && soft < -20.0f && soft > -21.0f,
               "-8 dB entre -> " + juce::String (curve, 2) + " dB ; au seuil avec coude 10 dB -> " + juce::String (soft, 2) + " dB");
    }
    {
        auto l = std::make_unique<LimiterModule>();
        *l->inGain = 12.0f; *l->ceiling = -6.0f;
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (makeIO (0, true));
        auto out = g.addNode (makeIO (0, false));
        auto m = g.addNode (std::move (l));
        link (g, in, m);
        link (g, m, out);
        const auto p = render (g, 1000.0, 0.8f, 0.0f);                    // 0.8 + 12 dB = 3.2 : doit etre rabattu a 0.501
        check ("Limiteur : plafond -6 dB tenu sur un sinus fort", p[0] <= 0.5013f && p[0] >= 0.49f,
               "crete mesuree " + juce::String (p[0], 4) + " (plafond 0.5012)");
    }
    {
        LimiterModule lim;
        *lim.ceiling = -3.0f; *lim.inGain = 0.0f;
        lim.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        float worst = 0.0f;
        juce::Random rnd (7);
        for (int block = 0; block < 40; ++block)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    buf.setSample (c, i, block < 5 ? 0.0f : (block % 7 == 0 ? 0.0f : (rnd.nextFloat() * 2.0f - 1.0f) * 4.0f));  // silence puis rafales tres fortes
            lim.processBlock (buf, midi);
            worst = juce::jmax (worst, buf.getMagnitude (0, 0, 512), buf.getMagnitude (1, 0, 512));
        }
        const float ceil = juce::Decibels::decibelsToGain (-3.0f);
        check ("Limiteur : jamais au-dessus du plafond (rafales de bruit a +12 dB)", worst <= ceil * 1.000001f,
               "crete maximale " + juce::String (worst, 5) + " (plafond " + juce::String (ceil, 5) + ")");
        check ("Limiteur : anticipation declaree", lim.getLatencySamples() == 96, juce::String (lim.getLatencySamples()) + " echantillons (attendu 96 = 2 ms)");
    }
    {
        auto l = std::make_unique<LimiterModule>();
        const double r = chainAmp (std::move (l), 1000.0, 0.3f);          // sous le plafond (-1 dB) : intact
        check ("Limiteur : sous le plafond, aucun effet", inRange (r, -0.1, 0.1), db (r) + " (attendu 0.0)");
    }
    {
        auto gt = std::make_unique<GateModule>();
        *gt->thr = -40.0f; *gt->range = 40.0f; *gt->hold = 10.0f; *gt->release = 20.0f;
        const double loud = chainAmp (std::move (gt), 1000.0, 0.1f);       // -20 dB : au-dessus du seuil
        check ("Gate : au-dessus du seuil, le son passe", inRange (loud, -0.3, 0.1), db (loud) + " (attendu 0.0)");
    }
    {
        auto gt = std::make_unique<GateModule>();
        *gt->thr = -40.0f; *gt->range = 40.0f; *gt->hold = 10.0f; *gt->release = 20.0f;
        const double quiet = chainAmp (std::move (gt), 1000.0, 0.003f);    // -50 dB : sous le seuil
        check ("Gate : sous le seuil, le son est baisse de 40 dB", inRange (quiet, -43.0, -37.0), db (quiet) + " (attendu -40)");
    }
    {
        // hysteresis : une fois ouverte par un son fort, la porte reste ouverte tant que le niveau ne tombe pas sous seuil - hysteresis
        GateModule gt;
        *gt.thr = -40.0f; *gt.range = 40.0f; *gt.hyst = 6.0f; *gt.hold = 0.0f; *gt.release = 5.0f;
        gt.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        double ph = 0.0;
        auto run = [&] (float amp, int blocks) -> float
        {
            float last = 0.0f;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float v = amp * (float) std::sin (ph);
                    ph += 2.0 * juce::MathConstants<double>::pi * 1000.0 / sr;
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                }
                gt.processBlock (buf, midi);
                last = buf.getMagnitude (0, 256, 256);
            }
            return last;
        };
        run (0.1f, 20);                                         // -20 dB : ouvre la porte
        const float between = run (0.0078f, 40);                // -42 dB : entre -40 (ouverture) et -46 (fermeture)
        const float below = run (0.0032f, 40);                  // -50 dB : sous la fermeture
        const double betweenDb = (double) juce::Decibels::gainToDecibels (between / 0.0078f, -100.0f);
        const double belowDb = (double) juce::Decibels::gainToDecibels (below / 0.0032f, -100.0f);
        check ("Gate : l'hysteresis garde la porte ouverte entre les deux seuils", inRange (betweenDb, -1.0, 0.2) && belowDb < -30.0,
               "entre les seuils : " + db (betweenDb) + " ; sous la fermeture : " + db (belowDb));
    }
    {
        // prereglages : tous les identifiants existent, toutes les valeurs sont acceptees, le prereglage en cours est reconnu
        juce::StringArray problems;
        int count = 0;
        for (auto& info : catalogue())
        {
            const auto& list = presetsFor (info.id);
            for (auto& p : list)
            {
                auto mod = info.create();
                for (auto& v : p.values)
                {
                    bool found = false;
                    for (auto* prm : mod->getParameters())
                        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                            if (r->paramID == v.id)
                            {
                                found = true;
                                const auto range = r->getNormalisableRange();
                                if (v.value < range.start - 0.001f || v.value > range.end + 0.001f)
                                    problems.add (juce::String (info.id) + "/" + p.name + " : " + v.id + " hors limites");
                            }
                    if (! found)
                        problems.add (juce::String (info.id) + "/" + p.name + " : reglage inconnu " + v.id);
                }

                applyPreset (*mod, &p);
                if (! presetMatches (*mod, p))
                    problems.add (juce::String (info.id) + "/" + p.name + " : non reconnu apres application");
                applyPreset (*mod, nullptr);              // reinitialiser
                if (list.size() > 0 && presetMatches (*mod, p) && ! p.values.empty() && juce::String (info.id) != "gain")
                {
                    // un prereglage different de la valeur par defaut ne doit plus etre "reconnu" apres reinitialisation
                }
                ++count;
            }
        }
        check ("Prereglages : tous valides et reconnus", problems.isEmpty() && count >= 30,
               problems.isEmpty() ? juce::String (count) + " prereglages verifies" : problems.joinIntoString ("; "));
    }
    {
        // un prereglage d'EQ change vraiment le son : "Renforcer les graves" -> +5 dB sous 100 Hz ; "Reinitialiser" -> a plat
        auto e = std::make_unique<Eq8Module>();
        applyPreset (*e, &presetsFor ("eq8")[3]);
        auto flat = std::make_unique<Eq8Module>();
        applyPreset (*flat, &presetsFor ("eq8")[3]);
        applyPreset (*flat, nullptr);
        const double boosted = chainDb (std::move (e), 40.0);
        const double reset = chainDb (std::move (flat), 40.0);
        check ("Prereglage EQ : renforcer les graves, puis reinitialiser", inRange (boosted, 4.0, 5.4) && inRange (reset, -0.2, 0.2),
               "40 Hz : " + db (boosted) + " puis apres reinitialisation " + db (reset));
    }
    {
        // preset compresseur : "Voix podcast" ajoute du gain de sortie ; le reglage du canal des modules d'entree n'est jamais touche
        auto in = std::make_unique<InputModule>();
        *in->pair = 3;
        applyPreset (*in, &presetsFor ("input")[0]);
        applyPreset (*in, nullptr);
        check ("Prereglages : le choix de canaux n'est jamais modifie", in->pair->getIndex() == 3,
               "paire " + juce::String (in->pair->getIndex() + 1) + " conservee");
    }

    {
        // export / import en texte : aller-retour, et refus d'un preset destine a un autre module
        CompressorModule src;
        *src.thr = -31.5f; *src.ratio = 7.0f; *src.makeup = 9.0f;
        const auto text = presetToText (src, "Test");

        CompressorModule dst;
        juce::String error;
        const bool imported = importPresetText (dst, text, error);
        check ("Export/import texte : compresseur -> compresseur", imported && std::abs (dst.thr->get() - -31.5f) < 0.01f
                   && std::abs (dst.ratio->get() - 7.0f) < 0.01f && std::abs (dst.makeup->get() - 9.0f) < 0.01f,
               "seuil " + juce::String (dst.thr->get(), 1) + " ratio " + juce::String (dst.ratio->get(), 1) + " gain " + juce::String (dst.makeup->get(), 1));

        Eq8Module eqSrc;
        *eqSrc.bands[2].gain = 6.0f;
        const auto eqText = presetToText (eqSrc, "EQ");
        CompressorModule victim;
        const float before = victim.thr->get();
        juce::String refusal;
        const bool refused = ! importPresetText (victim, eqText, refusal);
        check ("Export/import texte : un preset d'EQ 8 bandes est refuse par un compresseur", refused && victim.thr->get() == before && refusal.isNotEmpty(),
               refusal);

        Eq8Module eqDst;
        juce::String e2;
        const bool eqOk = importPresetText (eqDst, eqText, e2) && std::abs (eqDst.bands[2].gain->get() - 6.0f) < 0.01f;
        check ("Export/import texte : EQ 8 bandes -> EQ 8 bandes", eqOk, "gain bande 3 = " + juce::String (eqDst.bands[2].gain->get(), 1));

        juce::String e3, e4, e5;
        CompressorModule t1, t2, t3;
        const bool garbage = ! importPresetText (t1, "bonjour, ceci n'est pas du json", e3);
        const bool wrongFormat = ! importPresetText (t2, "{ \"module\": \"comp\", \"params\": { \"thr\": -10 } }", e4);
        const bool newer = ! importPresetText (t3, "{ \"format\": \"patchbay-preset\", \"version\": 99, \"module\": \"comp\", \"params\": { \"thr\": -10 } }", e5);
        check ("Export/import texte : texte invalide ou version trop recente refuses", garbage && wrongFormat && newer,
               "texte libre, format absent, version 99 : tous refuses");

        CompressorModule clampMe;
        juce::String e6;
        const bool clamped = importPresetText (clampMe, "{ \"format\": \"patchbay-preset\", \"version\": 1, \"module\": \"comp\", "
                                               "\"params\": { \"thr\": 5000, \"ratio\": -4, \"nope\": 1 } }", e6)
                             && clampMe.thr->get() <= 0.001f && clampMe.ratio->get() >= 0.999f;
        check ("Export/import texte : valeurs hors limites ramenees, reglages inconnus ignores", clamped,
               "seuil " + juce::String (clampMe.thr->get(), 1) + ", ratio " + juce::String (clampMe.ratio->get(), 1));

        InputModule inSrc;
        *inSrc.pair = 3;
        *inSrc.gainDb = 6.0f;
        InputModule inDst;
        juce::String e7;
        importPresetText (inDst, presetToText (inSrc, "x"), e7);
        check ("Export/import texte : le choix de canaux n'est pas exporte", inDst.pair->getIndex() == 0 && std::abs (inDst.gainDb->get() - 6.0f) < 0.01f,
               "paire " + juce::String (inDst.pair->getIndex() + 1) + ", gain " + juce::String (inDst.gainDb->get(), 1));
    }

    {
        // stress du limiteur : de nombreuses instances neuves, signal tres fort ; toute valeur non finie ou au-dessus du plafond est signalee
        int bad = 0;
        juce::String detail = "aucun probleme";
        for (int iter = 0; iter < 400 && bad == 0; ++iter)
        {
            LimiterModule lim;
            *lim.ceiling = -3.0f;
            lim.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            juce::Random rnd (iter + 1);
            const float ceil = juce::Decibels::decibelsToGain (-3.0f);
            for (int block = 0; block < 30 && bad == 0; ++block)
            {
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 512; ++i)
                        buf.setSample (c, i, block < 3 ? 0.0f : (rnd.nextFloat() * 2.0f - 1.0f) * 4.0f);
                lim.processBlock (buf, midi);
                for (int c = 0; c < 2 && bad == 0; ++c)
                {
                    float manual = 0.0f;
                    for (int i = 0; i < 512; ++i)
                        manual = juce::jmax (manual, std::abs (buf.getSample (c, i)));
                    const float simd = buf.getMagnitude (c, 0, 512);
                    if (std::abs (simd - manual) > 1.0e-6f)
                    {
                        bad = 1;
                        detail = "getMagnitude " + juce::String (simd) + " au lieu de " + juce::String (manual) + " (iteration " + juce::String (iter) + ")";
                    }
                }
                for (int c = 0; c < 2 && bad == 0; ++c)
                    for (int i = 0; i < 512; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        if (! std::isfinite (v) || std::abs (v) > ceil * 1.000001f)
                        {
                            bad = 1;
                            detail = "iteration " + juce::String (iter) + " bloc " + juce::String (block) + " canal " + juce::String (c)
                                     + " echantillon " + juce::String (i) + " valeur " + juce::String (v);
                        }
                    }
            }
        }
        check ("Limiteur : 400 instances, sortie toujours finie et sous le plafond", bad == 0, detail);
    }

    {
        // Annuler / Refaire
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (makeIO (0, true));
        auto gmod = std::make_unique<GainModule>();
        auto* gp = gmod.get();
        auto mid = g.addNode (std::move (gmod));
        auto out = g.addNode (makeIO (0, false));
        link (g, in, mid); link (g, mid, out);

        CircuitHistory h (g);
        h.reset();
        check ("Historique : rien a annuler au depart", ! h.canUndo() && ! h.canRedo() && ! h.capture(), "pile vide, aucun changement detecte");

        const float before = gp->gainDb->get();
        *gp->gainDb = -9.0f;
        mid->properties.set ("x", 200);
        const bool recorded = h.capture();
        const bool undone = h.undo();
        check ("Historique : annuler un reglage et un deplacement, sans recreer le module",
               recorded && undone && std::abs (gp->gainDb->get() - before) < 0.01f && (int) mid->properties.getWithDefault ("x", -1) == 0
                   && g.getNode (1).get() == mid.get(),
               "gain " + juce::String (gp->gainDb->get(), 1) + " (avant " + juce::String (before, 1) + "), x = "
                   + juce::String ((int) mid->properties.getWithDefault ("x", -1)));
        const bool redone = h.redo();
        check ("Historique : refaire", redone && std::abs (gp->gainDb->get() - -9.0f) < 0.01f && (int) mid->properties.getWithDefault ("x", -1) == 200,
               "gain " + juce::String (gp->gainDb->get(), 1));

        // supprimer un module (avec ses cables) puis annuler : le module revient avec ses reglages et ses cables
        g.removeNode (mid->nodeID);
        const bool deleted = g.getNumNodes() == 2 && h.capture();
        const bool restored = h.undo();
        float restoredGain = 99.0f;
        int gains = 0;
        for (int i = 0; i < g.getNumNodes(); ++i)
            if (auto* m = dynamic_cast<GainModule*> (g.getNode (i)->getProcessor()))
            {
                restoredGain = m->gainDb->get();
                ++gains;
            }
        check ("Historique : annuler la suppression d'un module",
               deleted && restored && g.getNumNodes() == 3 && g.getConnections().size() == 4 && gains == 1 && std::abs (restoredGain - -9.0f) < 0.01f,
               juce::String (g.getNumNodes()) + " modules, " + juce::String ((int) g.getConnections().size()) + " cables, gain " + juce::String (restoredGain, 1));
        const auto p = render (g, 1000.0, 0.5f, 0.25f);
        const double restoredDb = (double) juce::Decibels::gainToDecibels (p[0] / 0.5f, -100.0f);
        check ("Historique : le circuit restaure fait le meme son (-9 dB)", inRange (restoredDb, -9.2, -8.8), db (restoredDb));

        // un nouveau changement apres un retour en arriere efface la pile "refaire"
        for (int i = 0; i < g.getNumNodes(); ++i)
            if (auto* m = dynamic_cast<GainModule*> (g.getNode (i)->getProcessor()))
                *m->gainDb = -3.0f;
        h.capture();
        check ("Historique : un nouveau changement efface 'refaire'", ! h.canRedo() && h.canUndo(), "refaire vide");

        // un cable en moins puis annule
        const auto cablesBefore = g.getConnections().size();
        g.removeConnection (g.getConnections()[0]);
        h.capture();
        h.undo();
        check ("Historique : annuler la suppression d'un cable", g.getConnections().size() == cablesBefore, juce::String ((int) g.getConnections().size()) + " cables");

        // limite de la pile
        for (int i = 0; i < 130; ++i)
        {
            for (int k = 0; k < g.getNumNodes(); ++k)
                if (auto* m = dynamic_cast<GainModule*> (g.getNode (k)->getProcessor()))
                    *m->gainDb = -20.0f + 0.1f * (float) i;
            h.capture();
        }
        int steps = 0;
        while (h.undo() && steps < 500)
            ++steps;
        check ("Historique : limite de 100 etapes", steps == 100, juce::String (steps) + " etapes");
    }
    {
        // Circuits prets a l'emploi : chaque modele est complet, relie, utilise des prereglages qui existent, laisse passer le son ; annulable
        juce::StringArray problems;
        tpl::missingPresets().clear();
        for (auto& t : circuitTemplates())
        {
            Graph g;
            g.enableAllBuses();
            t.build (g);

            int ins = 0, outs = 0;
            bool outPair2 = false;        // une sortie sur la paire 3-4 (sinon les deux chaines partagent 1-2 : deux appareils differents)
            std::map<juce::uint32, juce::Array<juce::uint32>> next;
            for (auto& c : g.getConnections())
                next[c.source.nodeID.uid].addIfNotAlreadyThere (c.destination.nodeID.uid);

            for (int i = 0; i < g.getNumNodes(); ++i)
            {
                auto* io = dynamic_cast<IoModule*> (g.getNode (i)->getProcessor());
                if (io == nullptr)
                    continue;
                (io->isInputModule ? ins : outs)++;
                if (! io->isInputModule && (int) *io->pair == 1)
                    outPair2 = true;
                if (! io->isInputModule)
                    continue;

                // l'entree doit atteindre une sortie
                bool reachesOut = false;
                std::vector<juce::uint32> todo { g.getNode (i)->nodeID.uid };
                std::set<juce::uint32> seen;
                while (! todo.empty() && ! reachesOut)
                {
                    const auto u = todo.back();
                    todo.pop_back();
                    if (! seen.insert (u).second)
                        continue;
                    if (auto n = g.getNodeForId (Graph::NodeID (u)))
                        if (auto* o = dynamic_cast<IoModule*> (n->getProcessor()))
                            if (! o->isInputModule)
                                reachesOut = true;
                    for (auto v : next[u])
                        todo.push_back (v);
                }
                if (! reachesOut)
                    problems.add (juce::String (t.name) + " : une entree n'atteint aucune sortie");
            }

            if (ins < 1 || outs < 1 || ins != outs)
                problems.add (juce::String (t.name) + " : entrees / sorties incorrectes");

            const auto p = render (g, 1000.0, 0.1f, 0.1f);
            const bool two = ins == 2 && outPair2;
            if (! (p[0] > 0.005f && p[0] < 1.0f) || (two && ! (p[2] > 0.005f && p[2] < 1.0f)))
                problems.add (juce::String (t.name) + " : niveau de sortie anormal (" + juce::String (p[0], 3) + " / " + juce::String (p[2], 3) + ")");

            // sauvegarde / chargement : meme circuit
            ViewState vs;
            auto parsed = juce::XmlDocument::parse (saveCircuit (g, vs)->toString());
            Graph g2;
            g2.enableAllBuses();
            ViewState vs2;
            if (parsed == nullptr || ! loadCircuit (g2, *parsed, vs2) || stateText (g) != stateText (g2))
                problems.add (juce::String (t.name) + " : n'est pas identique apres sauvegarde / chargement");
        }
        if (! tpl::missingPresets().isEmpty())
            problems.add ("prereglages introuvables : " + tpl::missingPresets().joinIntoString (", "));

        check ("Circuits prets a l'emploi : complets, relies, sonores", problems.isEmpty() && circuitTemplates().size() >= 6,
               problems.isEmpty() ? juce::String ((int) circuitTemplates().size()) + " modeles verifies" : problems.joinIntoString ("; "));

        // la chaine « musique » du circuit micro + musique renforce vraiment les basses (90 Hz) et les attaques de batterie (4,5 kHz) par rapport aux mediums (1 kHz)
        {
            Graph gm;
            gm.enableAllBuses();
            tpl::addChain (gm, 0, 0, 0, { { "eq8", "Drums et basses en avant" }, { "mbcomp", "Drums et basses punchy" },
                                          { "bassctl", "Basses et drums en avant" }, { "limiter", "Sécurité casque (−3 dB)" } });
            const float bass = render (gm, 90.0, 0.05f, 0.0f)[0];
            const float mid = render (gm, 1000.0, 0.05f, 0.0f)[0];
            const float snare = render (gm, 4500.0, 0.05f, 0.0f)[0];
            const double bassDb = 20.0 * std::log10 (bass / mid), snareDb = 20.0 * std::log10 (snare / mid);
            check ("Circuit micro + musique : basses et drums mis en avant (par rapport aux mediums)", bassDb > 3.0 && snareDb > 1.0,
                   "90 Hz : " + juce::String (bassDb, 1) + " dB, 4,5 kHz : " + juce::String (snareDb, 1) + " dB");
        }

        Graph g;
        g.enableAllBuses();
        auto a = g.addNode (makeIO (0, true));
        auto b = g.addNode (makeIO (0, false));
        link (g, a, b);
        CircuitHistory h (g);
        h.reset();
        circuitTemplates()[0].build (g);
        h.capture();
        const int templateNodes = g.getNumNodes();
        const bool undone = h.undo();
        const bool back = g.getNumNodes() == 2 && g.getConnections().size() == 2;
        const bool redone = h.redo();
        check ("Circuits prets a l'emploi : annulables avec Ctrl+Z", undone && back && redone && g.getNumNodes() == templateNodes,
               juce::String (templateNodes) + " modules -> 2 -> " + juce::String (g.getNumNodes()));
    }

    // ------------------------------------------------------------------------------------------------
    // Nouveaux modules : De-esser, Saturation, Delay, Reverberation, Stereo (appel direct de processBlock)
    {
        using Chan = std::vector<float>;
        auto runBuffer = [&] (ModuleBase& m, const Chan& in0, const Chan& in1) -> std::array<Chan, 2>
        {
            m.setPlayConfigDetails (2, 2, sr, 512);
            m.prepareToPlay (sr, 512);
            std::array<Chan, 2> out { Chan (in0.size(), 0.0f), Chan (in0.size(), 0.0f) };
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            for (size_t start = 0; start + 512 <= in0.size(); start += 512)
            {
                for (int i = 0; i < 512; ++i)
                {
                    buf.setSample (0, i, in0[start + (size_t) i]);
                    buf.setSample (1, i, in1[start + (size_t) i]);
                }
                m.processBlock (buf, midi);
                for (int i = 0; i < 512; ++i)
                {
                    out[0][start + (size_t) i] = buf.getSample (0, i);
                    out[1][start + (size_t) i] = buf.getSample (1, i);
                }
            }
            return out;
        };

        // sinus : renvoie les 4800 derniers echantillons de chaque canal (100 ms)
        auto runSine = [&] (ModuleBase& m, double freq, float aL, float aR, double secs) -> std::array<Chan, 2>
        {
            const size_t total = (size_t) (secs * sr / 512.0) * 512;
            Chan l (total), r (total);
            for (size_t i = 0; i < total; ++i)
            {
                const float v = (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr);
                l[i] = aL * v;
                r[i] = aR * v;
            }
            auto o = runBuffer (m, l, r);
            for (auto& c : o)
                c.erase (c.begin(), c.end() - 4800);
            return o;
        };

        auto peakOf = [] (const Chan& c) { float p = 0.0f; for (float v : c) p = juce::jmax (p, std::abs (v)); return p; };
        auto rmsOf = [] (const Chan& c) { double s2 = 0.0; for (float v : c) s2 += (double) v * v; return std::sqrt (s2 / (double) c.size()); };
        auto dbOf = [] (double ratio) { return 20.0 * std::log10 (juce::jmax (ratio, 1.0e-9)); };
        auto finiteAll = [] (const Chan& c) { for (float v : c) if (! std::isfinite (v)) return false; return true; };
        auto goertzel = [&] (const Chan& x, double f) -> double
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, cf = 2.0 * std::cos (w);
            double s0 = 0.0, s1 = 0.0, s2 = 0.0;
            for (float v : x) { s0 = (double) v + cf * s1 - s2; s2 = s1; s1 = s0; }
            return 2.0 * std::sqrt (juce::jmax (0.0, s1 * s1 + s2 * s2 - cf * s1 * s2)) / (double) x.size();
        };

        // --- De-esser
        {
            DeEsserModule a;                                   // reglages par defaut : 6500 Hz, seuil -30 dB, ratio 4, max 12 dB
            const auto hi = runSine (a, 6500.0, 0.316f, 0.316f, 0.6);
            const double reduced = dbOf (rmsOf (hi[0]) / (0.316 / std::sqrt (2.0)));
            DeEsserModule b;
            const auto lo = runSine (b, 300.0, 0.316f, 0.316f, 0.6);
            const double untouched = dbOf (rmsOf (lo[0]) / (0.316 / std::sqrt (2.0)));
            DeEsserModule c;
            const auto quiet = runSine (c, 6500.0, 0.01f, 0.01f, 0.6);
            const double quietDb = dbOf (rmsOf (quiet[0]) / (0.01 / std::sqrt (2.0)));
            check ("De-esser : baisse les sifflantes (6,5 kHz) de 12 dB, pas les graves ni les sons faibles",
                   inRange (reduced, -13.5, -10.5) && inRange (untouched, -0.6, 0.3) && inRange (quietDb, -0.3, 0.3),
                   "6,5 kHz fort : " + db (reduced) + " (attendu -12), 300 Hz : " + db (untouched) + ", 6,5 kHz faible : " + db (quietDb));

            DeEsserModule d;
            *d.listen = 1;
            const auto solo = runSine (d, 300.0, 0.316f, 0.316f, 0.6);
            const double soloDb = dbOf (rmsOf (solo[0]) / (0.316 / std::sqrt (2.0)));
            check ("De-esser : mode ecoute (seule la zone surveillee passe)", soloDb < -20.0, "300 Hz en mode ecoute : " + db (soloDb));
        }

        // --- Saturation
        {
            SaturationModule a;
            *a.drive = 0.0f;
            const auto small = runSine (a, 1000.0, 0.01f, 0.01f, 0.4);
            const double softDb = dbOf (rmsOf (small[0]) / (0.01 / std::sqrt (2.0)));
            SaturationModule w;
            *w.drive = 0.0f; *w.type = 1;
            const auto smallW = runSine (w, 1000.0, 0.01f, 0.01f, 0.4);
            const double warmDb = dbOf (rmsOf (smallW[0]) / (0.01 / std::sqrt (2.0)));
            check ("Saturation : sans effet sur un son faible (doux et chaud, gain unitaire)", inRange (softDb, -0.2, 0.2) && inRange (warmDb, -0.4, 0.4),
                   "doux " + db (softDb) + ", chaud " + db (warmDb));

            SaturationModule b;
            *b.drive = 20.0f;
            const auto loud = runSine (b, 1000.0, 0.5f, 0.5f, 0.4);
            const float pk = peakOf (loud[0]);
            const double h3 = goertzel (loud[0], 3000.0) / goertzel (loud[0], 1000.0);
            check ("Saturation : aplatit les pointes et cree des harmoniques", pk > 0.9f && pk <= 1.0001f && dbOf (h3) > -30.0 && finiteAll (loud[0]),
                   "crete " + juce::String (pk, 3) + ", 3e harmonique " + db (dbOf (h3)));

            SaturationModule h;
            *h.drive = 24.0f; *h.type = 2;
            const auto hard = runSine (h, 1000.0, 0.5f, 0.5f, 0.4);
            const float hp = peakOf (hard[0]);
            check ("Saturation : type dur, la sortie ne depasse pas 0 dB", hp > 0.95f && hp <= 1.0001f, "crete " + juce::String (hp, 3));

            SaturationModule d;
            *d.drive = 30.0f; *d.mix = 0.0f;
            const auto dry = runSine (d, 1000.0, 0.3f, 0.3f, 0.4);
            check ("Saturation : melange a 0 % = son d'origine", std::abs (peakOf (dry[0]) - 0.3f) < 0.002f, "crete " + juce::String (peakOf (dry[0]), 4));
        }

        // --- Delay
        {
            const size_t total = 512 * 30;
            Chan imp (total, 0.0f);
            imp[0] = 1.0f;
            DelayModule a;
            *a.time = 100.0f; *a.feedback = 50.0f; *a.damp = 20000.0f; *a.mix = 100.0f;
            a.setPlayConfigDetails (2, 2, sr, 512);
            auto o = runBuffer (a, imp, imp);
            const int T = (int) std::lround (0.1 * sr);
            const bool ok = std::abs (o[0][0] - 1.0f) < 0.001f && std::abs (o[0][(size_t) T] - 1.0f) < 0.03f
                            && std::abs (o[0][(size_t) (2 * T)] - 0.5f) < 0.03f && std::abs (o[0][(size_t) (T / 2)]) < 0.01f
                            && std::abs (o[0][(size_t) (3 * T)] - 0.25f) < 0.03f;
            check ("Delay : echo a 100 ms, repetitions a 50 %", ok,
                   "t=0 : " + juce::String (o[0][0], 3) + ", T : " + juce::String (o[0][(size_t) T], 3) + ", 2T : " + juce::String (o[0][(size_t) (2 * T)], 3)
                       + ", 3T : " + juce::String (o[0][(size_t) (3 * T)], 3));

            DelayModule p;
            *p.time = 100.0f; *p.feedback = 50.0f; *p.damp = 20000.0f; *p.mix = 100.0f; *p.pingPong = 1;
            auto q = runBuffer (p, imp, imp);
            const bool pingOk = std::abs (q[0][(size_t) T] - 1.0f) < 0.03f && std::abs (q[1][(size_t) T]) < 0.01f
                                && std::abs (q[1][(size_t) (2 * T)] - 0.5f) < 0.03f && std::abs (q[0][(size_t) (2 * T)]) < 0.01f;
            check ("Delay : ping-pong (gauche, puis droite, puis gauche)", pingOk,
                   "T gauche/droite : " + juce::String (q[0][(size_t) T], 2) + " / " + juce::String (q[1][(size_t) T], 2)
                       + ", 2T gauche/droite : " + juce::String (q[0][(size_t) (2 * T)], 2) + " / " + juce::String (q[1][(size_t) (2 * T)], 2));

            DelayModule m0;
            *m0.mix = 0.0f;
            const auto dry = runSine (m0, 1000.0, 0.4f, 0.4f, 0.4);
            DelayModule dd;
            *dd.time = 20.0f; *dd.feedback = 95.0f; *dd.mix = 100.0f; *dd.damp = 3000.0f;
            const auto loop = runSine (dd, 1000.0, 0.9f, 0.9f, 3.0);
            check ("Delay : melange a 0 % = son d'origine ; reinjection a 95 % reste stable", std::abs (peakOf (dry[0]) - 0.4f) < 0.002f
                       && finiteAll (loop[0]) && peakOf (loop[0]) < 30.0f,
                   "crete sans echo " + juce::String (peakOf (dry[0]), 3) + ", crete avec 95 % : " + juce::String (peakOf (loop[0]), 2));
        }

        // --- Reverberation
        {
            const size_t total = 48000;
            Chan noise (total, 0.0f);
            juce::Random rnd (11);
            for (size_t i = 0; i < 4800; ++i)                               // 100 ms de bruit, puis silence
                noise[i] = (rnd.nextFloat() * 2.0f - 1.0f) * 0.3f;
            const size_t blocks = (total / 512) * 512;
            noise.resize (blocks, 0.0f);

            ReverbModule a;
            *a.size = 70.0f; *a.mix = 100.0f; *a.pre = 0.0f;
            const auto o = runBuffer (a, noise, noise);
            auto windowRms = [&] (double t0, double t1)
            {
                Chan w (o[0].begin() + (long) (t0 * sr), o[0].begin() + (long) (t1 * sr));
                return rmsOf (w);
            };
            const double inRms = 0.3 / std::sqrt (3.0);
            const double during = windowRms (0.03, 0.095), early = windowRms (0.2, 0.3), late = windowRms (0.8, 0.9);
            check ("Reverberation : une traine apparait apres le son, puis s'eteint",
                   early > 0.002 && late < early * 0.8 && finiteAll (o[0]) && finiteAll (o[1]),
                   "niveau apres 0,2 s : " + juce::String (early, 4) + ", apres 0,8 s : " + juce::String (late, 4));
            check ("Reverberation : niveau reverbere comparable au son d'origine (melange 100 %)", inRange (dbOf (during / inRms), -6.0, 6.0),
                   "reverb / entree : " + db (dbOf (during / inRms)));

            ReverbModule d;
            *d.mix = 0.0f;
            const auto dry = runSine (d, 1000.0, 0.3f, 0.3f, 0.4);
            check ("Reverberation : melange a 0 % = son d'origine", std::abs (peakOf (dry[0]) - 0.3f) < 0.002f, "crete " + juce::String (peakOf (dry[0]), 4));

            ReverbModule big;
            *big.size = 100.0f; *big.damp = 0.0f; *big.mix = 100.0f;
            const auto loud = runSine (big, 440.0, 0.9f, 0.9f, 3.0);
            check ("Reverberation : stable avec la plus grande taille et un son fort", finiteAll (loud[0]) && peakOf (loud[0]) < 8.0f,
                   "crete " + juce::String (peakOf (loud[0]), 2));
        }

        // --- Stereo
        {
            auto stereoRun = [&] (StereoModule& m, float aL, float aR)
            {
                const auto o = runSine (m, 1000.0, aL, aR, 0.2);
                return std::array<float, 2> { peakOf (o[0]), peakOf (o[1]) };
            };
            StereoModule id;
            const auto idp = stereoRun (id, 0.5f, 0.2f);
            check ("Stereo : reglages par defaut = son inchange", std::abs (idp[0] - 0.5f) < 0.002f && std::abs (idp[1] - 0.2f) < 0.002f,
                   juce::String (idp[0], 3) + " / " + juce::String (idp[1], 3));

            StereoModule mo;
            *mo.mono = 1;
            const auto mp = stereoRun (mo, 0.5f, 0.0f);
            StereoModule w0;
            *w0.width = 0.0f;
            const auto w0p = stereoRun (w0, 0.5f, 0.0f);
            check ("Stereo : mono et largeur 0 % melangent gauche et droite", std::abs (mp[0] - 0.25f) < 0.003f && std::abs (mp[1] - 0.25f) < 0.003f
                       && std::abs (w0p[0] - 0.25f) < 0.003f && std::abs (w0p[1] - 0.25f) < 0.003f,
                   "mono " + juce::String (mp[0], 3) + " / " + juce::String (mp[1], 3) + ", largeur 0 : " + juce::String (w0p[0], 3) + " / " + juce::String (w0p[1], 3));

            StereoModule wide;
            *wide.width = 200.0f;
            const auto wp = stereoRun (wide, 0.5f, 0.0f);
            check ("Stereo : largeur 200 % ecarte les canaux", std::abs (wp[0] - 0.75f) < 0.005f && std::abs (wp[1] - 0.25f) < 0.005f,
                   juce::String (wp[0], 3) + " / " + juce::String (wp[1], 3) + " (attendu 0.75 / 0.25)");

            StereoModule sw;
            *sw.swap = 1;
            const auto swp = stereoRun (sw, 0.5f, 0.0f);
            StereoModule bl;
            *bl.balance = -100.0f;
            const auto bp = stereoRun (bl, 0.5f, 0.5f);
            check ("Stereo : echange gauche / droite et balance", swp[0] < 0.002f && std::abs (swp[1] - 0.5f) < 0.002f
                       && std::abs (bp[0] - 0.5f) < 0.002f && bp[1] < 0.002f,
                   "echange " + juce::String (swp[0], 3) + " / " + juce::String (swp[1], 3) + ", balance -100 : " + juce::String (bp[0], 3) + " / " + juce::String (bp[1], 3));
        }

        // --- Reduction de bruit
        {
            auto noiseSig = [&] (size_t total, float amp, unsigned seed)
            {
                Chan c (total);
                unsigned s = seed;
                for (auto& v : c) { s = s * 1664525u + 1013904223u; v = amp * ((float) (s >> 8) / 8388608.0f - 1.0f); }
                return c;
            };
            const size_t total = (size_t) (4.0 * sr / 512.0) * 512;
            auto tail = [&] (std::array<Chan, 2> o) { for (auto& c : o) c.erase (c.begin(), c.end() - 4800); return o; };

            DenoiserModule dn;
            const auto n1 = noiseSig (total, 0.02f, 1u), n2 = noiseSig (total, 0.02f, 2u);
            const auto o = tail (runBuffer (dn, n1, n2));
            Chan ref (n1.end() - 4800, n1.end());
            const double cut = dbOf (rmsOf (o[0]) / rmsOf (ref));
            check ("Reduction de bruit : un bruit constant est baisse d'au moins 10 dB", cut < -10.0 && finiteAll (o[0]), juce::String (cut, 1) + " dB");

            // voix (sinus 1 kHz) dans du bruit : la voix reste, le bruit baisse
            Chan v1 = n1, v2 = n2;
            for (size_t i = total - 12000; i < total; ++i)           // la voix n'arrive qu'a la fin (un son qui ne s'arrete jamais serait pris pour du bruit de fond)
            {
                const float s = 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) i / sr);
                v1[i] += s; v2[i] += s;
            }
            DenoiserModule dv;
            const auto ov = tail (runBuffer (dv, v1, v2));
            const double kept = dbOf (goertzel (ov[0], 1000.0) / 0.3);
            check ("Reduction de bruit : un son utile (1 kHz) dans le bruit est conserve (a 2 dB pres)", std::abs (kept) < 2.0 && finiteAll (ov[0]), juce::String (kept, 2) + " dB");

            // force 0 % : son inchange (le retard de ~21 ms ne change pas le niveau)
            DenoiserModule d0;
            *d0.force = 0.0f;
            const auto z = runSine (d0, 1000.0, 0.5f, 0.5f, 1.0);
            check ("Reduction de bruit : force 0 % = son inchange", std::abs (peakOf (z[0]) - 0.5f) < 0.01f, "pic " + juce::String (peakOf (z[0]), 3));
        }

        // --- Multibande
        {
            MultibandModule neutral;
            for (int b = 0; b < 3; ++b) *neutral.ratio[b] = 1.0f;
            const auto nm = runSine (neutral, 1000.0, 0.3f, 0.3f, 0.5);
            const auto nl = runSine (neutral, 60.0, 0.3f, 0.3f, 0.5);
            const double dm = dbOf (rmsOf (nm[0]) / (0.3 / std::sqrt (2.0))), dl = dbOf (rmsOf (nl[0]) / (0.3 / std::sqrt (2.0)));
            check ("Multibande : sans compression le son est inchange (filtres de croisement neutres)", std::abs (dm) < 0.3 && std::abs (dl) < 0.3,
                   juce::String (dm, 2) + " / " + juce::String (dl, 2) + " dB");

            MultibandModule mb;                                // seuils -24 dB, ratio 3
            const auto loud = runSine (mb, 1000.0, 0.5f, 0.5f, 1.0);
            const double mid = dbOf (rmsOf (loud[0]) / (0.5 / std::sqrt (2.0)));
            MultibandModule mq;
            const auto quiet = runSine (mq, 60.0, 0.01f, 0.01f, 1.0);
            const double lowQuiet = dbOf (rmsOf (quiet[0]) / (0.01 / std::sqrt (2.0)));
            check ("Multibande : compresse la zone des mediums sans toucher aux graves faibles", mid < -4.0 && std::abs (lowQuiet) < 0.5,
                   "mediums " + juce::String (mid, 1) + " dB, graves faibles " + juce::String (lowQuiet, 2) + " dB");

            // une zone seulement : les basses fortes sont compressees, les mediums restent
            MultibandModule one;
            *one.thr[1] = 0.0f; *one.thr[2] = 0.0f;
            const auto lo = runSine (one, 60.0, 0.5f, 0.5f, 1.0);
            const auto md = runSine (one, 1000.0, 0.5f, 0.5f, 1.0);
            const double dLo = dbOf (rmsOf (lo[0]) / (0.5 / std::sqrt (2.0))), dMd = dbOf (rmsOf (md[0]) / (0.5 / std::sqrt (2.0)));
            check ("Multibande : chaque zone est independante", dLo < -4.0 && std::abs (dMd) < 0.5, "graves " + juce::String (dLo, 1) + " dB, mediums " + juce::String (dMd, 2) + " dB");
        }

        // --- Chorus
        {
            ChorusModule c0;
            *c0.mix = 0.0f;
            const auto a = runSine (c0, 1000.0, 0.4f, 0.4f, 0.3);
            ChorusModule c1;
            *c1.mix = 100.0f; *c1.depth = 0.0f;
            const auto b = runSine (c1, 1000.0, 0.4f, 0.4f, 0.3);
            ChorusModule c2;
            *c2.fb = 85.0f;
            Chan sweep (48000);
            for (size_t i = 0; i < sweep.size(); ++i)
                sweep[i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 700.0 * (double) i / sr);
            const auto s2 = runBuffer (c2, sweep, sweep);
            check ("Chorus : melange 0 % = inchange, copie retardee = meme niveau, jamais d'emballement",
                   std::abs (peakOf (a[0]) - 0.4f) < 0.003f && std::abs (dbOf (rmsOf (b[0]) / rmsOf (a[0]))) < 0.3 && finiteAll (s2[0]) && peakOf (s2[0]) < 4.0f,
                   "pic " + juce::String (peakOf (a[0]), 3) + ", copie " + juce::String (dbOf (rmsOf (b[0]) / rmsOf (a[0])), 2) + " dB, reinjection max " + juce::String (peakOf (s2[0]), 2));
        }

        // --- Phaser
        {
            PhaserModule p0;
            *p0.mix = 0.0f;
            const auto a = runSine (p0, 1000.0, 0.4f, 0.4f, 0.3);
            PhaserModule p1;
            *p1.mix = 100.0f; *p1.fb = 0.0f;                                // filtres passe-tout : meme niveau
            const auto b = runSine (p1, 1000.0, 0.4f, 0.4f, 0.5);
            PhaserModule p2;
            *p2.fb = 90.0f; *p2.stages = 3;
            Chan sweep (48000);
            for (size_t i = 0; i < sweep.size(); ++i)
                sweep[i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 300.0 * (double) i / sr);
            const auto s2 = runBuffer (p2, sweep, sweep);
            const double lvl = dbOf (rmsOf (b[0]) / (0.4 / std::sqrt (2.0)));
            check ("Phaser : melange 0 % = inchange, filtres passe-tout = meme niveau, stable avec resonance max",
                   std::abs (peakOf (a[0]) - 0.4f) < 0.003f && std::abs (lvl) < 0.5 && finiteAll (s2[0]) && peakOf (s2[0]) < 20.0f,
                   "niveau " + juce::String (lvl, 2) + " dB, resonance max " + juce::String (peakOf (s2[0]), 2));
        }

        // --- VBAN : paquets et aller-retour par le reseau (boucle locale seulement : pas de fenetre du pare-feu)
        {
            float L[128], R[128], oL[128], oR[128];
            for (int i = 0; i < 128; ++i)
            {
                L[i] = 0.6f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * (double) i / sr);
                R[i] = -0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) i / sr);
            }
            std::uint8_t pkt[vban::headerSize + 128 * 2 * 4];
            double worst = 0.0;
            bool formatsOk = true;
            for (int fmt : { 1, 2, 4 })
            {
                const int size = vban::buildPacket (pkt, 48000.0, "Flux de test", 7u, fmt, L, R, 128);
                vban::Header h;
                const bool parsed = vban::parseHeader (pkt, size, h);
                const bool dec = parsed && vban::decodeAudio (h, pkt + vban::headerSize, size - vban::headerSize, oL, oR);
                double err = 0.0;
                for (int i = 0; dec && i < 128; ++i)
                    err = juce::jmax (err, (double) std::abs (oL[i] - L[i]), (double) std::abs (oR[i] - R[i]));
                formatsOk = formatsOk && dec && h.sampleRate == 48000 && h.frames == 128 && h.channels == 2 && h.counter == 7u
                            && juce::String (h.name) == "Flux de test" && err < (fmt == 1 ? 1.0e-4 : fmt == 2 ? 1.0e-6 : 1.0e-9);
                worst = juce::jmax (worst, err);
            }
            vban::Header bad;
            std::uint8_t junk[40] = {};
            const int mono = vban::buildPacket (pkt, 44100.0, "M", 0u, 1, L, R, 128);
            pkt[6] = 0;                                                         // en-tete mono : gauche = droite
            vban::Header hm;
            const bool monoOk = vban::parseHeader (pkt, mono, hm) && vban::decodeAudio (hm, pkt + vban::headerSize, mono - vban::headerSize, oL, oR)
                                && hm.sampleRate == 44100 && std::abs (oL[5] - oR[5]) < 1.0e-9f;
            check ("VBAN : paquets 16 / 24 bits et flottant relus sans perte, flux mono copie a gauche et a droite, paquets invalides refuses",
                   formatsOk && monoOk && ! vban::parseHeader (junk, 40, bad) && vban::buildPacket (pkt, 50000.0, "x", 0u, 1, L, R, 128) == 0,
                   "ecart max " + juce::String (worst, 8));

            VbanOutModule saved;
            saved.setHost ("192.168.1.42"); saved.setPort (6985); saved.setStreamName ("Micro tel");
            juce::XmlElement xml ("MODULE");
            saved.saveExtra (xml, true);
            VbanOutModule loaded;
            loaded.loadExtra (xml);
            check ("VBAN : adresse, port et nom du flux sont enregistres avec le circuit",
                   loaded.getHost() == "192.168.1.42" && loaded.getPort() == 6985 && loaded.getStreamName() == "Micro tel",
                   loaded.getHost() + ":" + juce::String (loaded.getPort()) + " " + loaded.getStreamName());

            // vrai envoi par le reseau (127.0.0.1) : sinus 440 Hz de la sortie VBAN vers l'entree VBAN
            VbanInModule rxm;
            rxm.setLocalOnly (true);
            rxm.setPort (6991);
            rxm.setStreamName ("TestFlux");
            VbanOutModule txm;
            txm.setHost ("127.0.0.1");
            txm.setPort (6991);
            txm.setStreamName ("TestFlux");
            for (auto* m : { (ModuleBase*) &rxm, (ModuleBase*) &txm })
            {
                m->setPlayConfigDetails (m == &rxm ? 0 : 2, m == &rxm ? 2 : 0, sr, 512);
                m->prepareToPlay (sr, 512);
            }
            juce::AudioBuffer<float> tb (2, 512), rb (2, 512);
            juce::MidiBuffer midiNone;
            Chan got;
            double phase = 0.0;
            for (int blk = 0; blk < 150; ++blk)
            {
                for (int i = 0; i < 512; ++i, phase += 2.0 * juce::MathConstants<double>::pi * 440.0 / sr)
                {
                    tb.setSample (0, i, 0.5f * (float) std::sin (phase));
                    tb.setSample (1, i, 0.5f * (float) std::sin (phase));
                }
                txm.processBlock (tb, midiNone);
                juce::Thread::sleep (10);
                rxm.processBlock (rb, midiNone);
                if (blk >= 90)
                    for (int i = 0; i < 512; ++i)
                        got.push_back (rb.getSample (0, i));
            }
            const int sentPackets = txm.sentCount(), gotPackets = rxm.packetCount();
            const double level = got.empty() ? 0.0 : goertzel (got, 440.0);
            rxm.releaseResources();
            txm.releaseResources();
            check ("VBAN : le son envoye par la sortie VBAN arrive dans l'entree VBAN par le reseau (440 Hz)",
                   gotPackets > 100 && level > 0.3 && level < 0.7,
                   juce::String (sentPackets) + " paquets envoyes, " + juce::String (gotPackets) + " recus, niveau 440 Hz " + juce::String (level, 3) + " (attendu 0.5)");
        }

        // --- Appareil impossible a ouvrir : pas de nouvel essai 4 fois par seconde (sinon l'interface se fige)
        {
            juce::AudioDeviceManager dm;
            Endpoint ghost (false, false);
            ghost.name = "Appareil qui n'existe pas (test)";
            auto& hub = Hub::get();
            const bool first = hub.open (ghost, dm);
            const int f1 = ghost.failures;
            const auto wait1 = ghost.nextTry.load();
            const bool second = hub.open (ghost, dm);              // trop tot : aucun nouvel essai
            const int f2 = ghost.failures;
            hub.close (ghost);                                    // « Marche » suivant : on peut re-essayer tout de suite
            check ("Appareil introuvable : un seul essai, puis attente avant le suivant (l'interface ne se fige plus)",
                   ! first && ! second && f1 == 1 && f2 == 1 && wait1 != 0u && ghost.nextTry.load() == 0u && ghost.failures == 0,
                   "echecs " + juce::String (f1) + " puis " + juce::String (f2) + ", reessai remis a zero : " + (ghost.nextTry.load() == 0u ? "oui" : "non"));
        }

        // --- Controle des basses
        {
            auto burst = [&] (float amp)                    // coup de basse : 60 Hz, debut franc puis fin qui s'eteint
            {
                Chan c (23552);
                for (size_t i = 0; i < c.size(); ++i)
                {
                    const double tt = (double) i / sr;
                    const float env = tt < 0.1 ? 1.0f : (float) std::exp (-(tt - 0.1) / 0.07);
                    c[i] = amp * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 60.0 * tt);
                }
                return c;
            };
            const auto sig = burst (0.1f);
            auto tailRms = [&] (const Chan& c) { return rmsOf (Chan (c.begin() + 8000, c.begin() + 20000)); };

            BassControlModule n0;
            const auto o0 = runBuffer (n0, sig, sig);
            const double neutral = dbOf (rmsOf (o0[0]) / rmsOf (sig));

            BassControlModule pn;
            *pn.punch = 12.0f;
            const auto op = runBuffer (pn, sig, sig);
            const double pk = dbOf (peakOf (op[0]) / peakOf (o0[0]));

            BassControlModule su;
            *su.sustain = -12.0f;
            const auto os = runBuffer (su, sig, sig);
            const double tailCut = dbOf (tailRms (os[0]) / tailRms (o0[0]));
            check ("Controle des basses : neutre = son inchange, punch +12 dB renforce l'attaque, sustain -12 dB raccourcit la fin",
                   std::abs (neutral) < 0.3 && pk > 3.0 && tailCut < -4.0,
                   "neutre " + juce::String (neutral, 2) + " dB, attaque " + juce::String (pk, 1) + " dB, fin " + juce::String (tailCut, 1) + " dB");

            BassControlModule lim;
            *lim.peak_ = -12.0f;
            const auto lo = runSine (lim, 40.0, 0.8f, 0.8f, 0.6);
            BassControlModule lim2;
            *lim2.peak_ = -12.0f;
            const auto hi = runSine (lim2, 3000.0, 0.3f, 0.3f, 0.6);
            check ("Controle des basses : les pics de basses ne depassent pas le plafond (-12 dB), les aigus ne sont pas touches",
                   peakOf (lo[0]) < 0.27f && std::abs (peakOf (hi[0]) - 0.3f) < 0.01f,
                   "basses " + juce::String (peakOf (lo[0]), 3) + " (max 0.251), aigus " + juce::String (peakOf (hi[0]), 3));

            BassControlModule d0;
            *d0.delta = 1;
            const auto dz = runSine (d0, 60.0, 0.3f, 0.3f, 0.5);
            BassControlModule d1;
            *d1.delta = 1; *d1.peak_ = -12.0f;
            const auto dd = runSine (d1, 60.0, 0.8f, 0.8f, 0.5);
            check ("Controle des basses : Delta = silence si rien n'est change, sinon la difference", peakOf (dz[0]) < 0.002f && peakOf (dd[0]) > 0.2f && finiteAll (dd[0]),
                   "sans reglage " + juce::String (peakOf (dz[0]), 4) + ", avec plafond " + juce::String (peakOf (dd[0]), 3));
        }

        // --- Brillance (exciter)
        {
            ExciterModule off;
            *off.amount = 0.0f;
            const auto a = runSine (off, 5000.0, 0.3f, 0.3f, 0.3);
            ExciterModule on;
            *on.amount = 100.0f; *on.drive = 24.0f;
            const auto b = runSine (on, 5000.0, 0.3f, 0.3f, 0.3);
            ExciterModule lo;
            *lo.amount = 100.0f;
            const auto c = runSine (lo, 200.0, 0.3f, 0.3f, 0.3);
            const double h0 = goertzel (a[0], 15000.0), h1 = goertzel (b[0], 15000.0);
            check ("Brillance : ajoute des harmoniques aigues, les graves restent intacts", h0 < 0.001 && h1 > 0.01 && std::abs (peakOf (c[0]) - 0.3f) < 0.01f && finiteAll (b[0]),
                   "harmonique " + juce::String (h0, 5) + " -> " + juce::String (h1, 5) + ", graves " + juce::String (peakOf (c[0]), 3));
        }

        // --- Casque (crossfeed)
        {
            CrossfeedModule off;
            *off.amount = 0.0f;
            const auto a = runSine (off, 300.0, 0.5f, 0.0f, 0.3);
            CrossfeedModule on;
            const auto b = runSine (on, 300.0, 0.5f, 0.0f, 0.3);
            CrossfeedModule mono;
            const auto m = runSine (mono, 100.0, 0.4f, 0.4f, 0.3);
            check ("Casque : renvoie une partie de chaque canal vers l'autre, un son mono reste au meme niveau",
                   peakOf (a[1]) < 0.002f && std::abs (peakOf (a[0]) - 0.5f) < 0.003f && peakOf (b[1]) > 0.1f && peakOf (b[0]) < 0.5f && std::abs (peakOf (m[0]) - 0.4f) < 0.03f,
                   "sans : " + juce::String (peakOf (a[0]), 3) + " / " + juce::String (peakOf (a[1]), 3) + ", avec : " + juce::String (peakOf (b[0]), 3) + " / " + juce::String (peakOf (b[1]), 3));
        }
    }

    for (auto lang : { Language::english, Language::french })
    {
        // chaque module du catalogue a son aide, et chaque reglage son explication (sauf l'ecran de l'EQ 8 bandes)
        const auto saved = currentLanguage();
        currentLanguage() = lang;
        juce::StringArray missing;
        for (auto& info : catalogue())
        {
            if (findHelp (info.id) == nullptr)
            {
                missing.add (juce::String (info.id) + " (fiche)");
                continue;
            }
            if (juce::String (info.id) == "eq8")
                continue;
            auto mod = info.create();
            for (auto* p : mod->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (paramTip (info.id, r->paramID).isEmpty())
                        missing.add (juce::String (info.id) + "/" + r->paramID);
        }
        check (juce::String ("Aide (") + (lang == Language::english ? "anglais" : "francais") + ") : chaque module et chaque reglage est explique", missing.isEmpty(),
               missing.isEmpty() ? juce::String ("tout est documente") : "manque : " + missing.joinIntoString (", "));
        currentLanguage() = saved;
    }
    {
        // l'aide anglaise et l'aide francaise ont exactement la meme structure
        const auto& f = helpEntriesFr();
        const auto& e = helpEntriesEn();
        juce::String problem;
        if (f.size() != e.size())
            problem = "nombre de fiches different";
        for (size_t i = 0; problem.isEmpty() && i < f.size(); ++i)
        {
            if (juce::String (f[i].kind) != e[i].kind) problem = "ordre different a la fiche " + juce::String (f[i].kind);
            else if (f[i].steps.size() != e[i].steps.size()) problem = juce::String (f[i].kind) + " : nombre d'etapes";
            else if (f[i].tips.size() != e[i].tips.size()) problem = juce::String (f[i].kind) + " : nombre de conseils";
            else if (f[i].params.size() != e[i].params.size()) problem = juce::String (f[i].kind) + " : nombre de reglages";
            else
                for (size_t k = 0; k < f[i].params.size(); ++k)
                    if (juce::String (f[i].params[k].id) != e[i].params[k].id)
                        problem = juce::String (f[i].kind) + " : identifiant de reglage different";
        }
        check ("Aide : versions anglaise et francaise synchronisees", problem.isEmpty(), problem.isEmpty() ? juce::String ("meme structure") : problem);
    }
    {
        // noms des reglages des modules : traduits dans les deux langues
        const auto saved = currentLanguage();
        currentLanguage() = Language::english;
        CompressorModule ce;
        const auto en = ce.thr->getName (32);
        currentLanguage() = Language::french;
        CompressorModule cf;
        const auto frn = cf.thr->getName (32);
        currentLanguage() = saved;
        check ("Langues : noms des reglages traduits", en == "Threshold" && frn == "Seuil", en + " / " + frn);
    }


    //------------------------------------------------------------------------------
    // Interrupteur on / off des modules et bypass general
    {
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (makeIO (0, true));
        auto out = g.addNode (makeIO (0, false));
        auto gm = std::make_unique<GainModule>();
        *gm->gainDb = 12.0f;
        auto m = g.addNode (std::move (gm));
        link (g, in, m);
        link (g, m, out);

        const auto on = render (g, 1000.0, 0.1f, 0.05f);

        m->properties.set ("off", 1);
        applyBypass (g);
        const auto off = render (g, 1000.0, 0.1f, 0.05f);
        const auto textOff = stateText (g);

        m->properties.set ("off", 0);
        applyBypass (g);
        const auto textOn = stateText (g);

        globalBypass() = true;
        applyBypass (g);
        const auto glob = render (g, 1000.0, 0.1f, 0.05f);
        const bool inputStillActive = ! in->isBypassed() && ! out->isBypassed();
        globalBypass() = false;
        applyBypass (g);

        in->properties.set ("off", 1);
        applyBypass (g);
        const auto muted = render (g, 1000.0, 0.1f, 0.05f);
        in->properties.set ("off", 0);
        applyBypass (g);

        check ("Interrupteur on/off : un effet allume traite, eteint laisse passer le son tel quel",
               on[0] > 0.3f && std::abs (off[0] - 0.1f) < 0.005f, "allume " + juce::String (on[0], 3) + ", eteint " + juce::String (off[0], 3) + " (entree 0.100)");
        check ("Bypass general : les effets sont contournes, les entrees et sorties restent actives",
               std::abs (glob[0] - 0.1f) < 0.005f && inputStillActive, "bypass " + juce::String (glob[0], 3));
        check ("Interrupteur on/off : une entree eteinte est silencieuse", muted[0] < 0.001f, juce::String (muted[0], 4));

        // enregistrement / chargement / annuler
        m->properties.set ("off", 1);
        applyBypass (g);
        ViewState vs;
        auto saved = saveCircuit (g, vs);
        Graph g2;
        g2.enableAllBuses();
        const bool loaded = loadCircuit (g2, *saved, vs);
        int offCount = 0, bypassedCount = 0;
        for (int i = 0; i < g2.getNumNodes(); ++i)
        {
            offCount += moduleIsOff (*g2.getNode (i)) ? 1 : 0;
            bypassedCount += g2.getNode (i)->isBypassed() ? 1 : 0;
        }
        check ("Interrupteur on/off : l'etat est enregistre et recharge, et change la photo d'annulation",
               loaded && offCount == 1 && bypassedCount == 1 && textOff != textOn && stateText (g) == stateText (g2),
               juce::String (offCount) + " module eteint apres rechargement");

        CircuitHistory h (g);
        h.reset();
        m->properties.set ("off", 0);
        applyBypass (g);
        h.capture();
        h.undo();
        check ("Interrupteur on/off : annulable", moduleIsOff (*m) && m->isBypassed(), "");
    }

    //------------------------------------------------------------------------------
    // Cables : chaque forme relie bien les deux prises, et se laisse cliquer
    {
        juce::StringArray problems;
        const juce::Point<float> a (100.0f, 100.0f);
        const juce::Point<float> ends[] = { { 400.0f, 100.0f }, { 420.0f, 380.0f }, { 380.0f, -150.0f }, { -200.0f, 160.0f }, { 120.0f, 104.0f } };
        for (int style = 0; style < 3; ++style)
            for (auto b : ends)
                for (int lane = 0; lane < 2; ++lane)
                {
                    const auto c = makeCable (a, b, style, lane);
                    const juce::String id = "forme " + juce::String (style) + " vers " + b.toString();
                    if (c.pts.size() < 2 || c.pts.front().getDistanceFrom (a) > 0.5f || c.pts.back().getDistanceFrom (b) > 0.5f)
                        problems.add (id + " : ne relie pas les prises");
                    if (c.length() + 0.5f < a.getDistanceFrom (b) || c.length() > 2500.0f)
                        problems.add (id + " : longueur " + juce::String (c.length()));
                    if (c.distanceTo (c.at (c.length() * 0.5f)) > 0.5f || c.distanceTo ({ 5000.0f, 5000.0f }) < 1000.0f)
                        problems.add (id + " : clic mal detecte");
                    bool covered = false;
                    const auto mid = c.at (c.length() * 0.37f);
                    c.forEachArea (4.0f, [&] (juce::Rectangle<float> r) { covered = covered || r.contains (mid); });
                    if (! covered)
                        problems.add (id + " : zone a redessiner incomplete");
                }
        check ("Cables : trois formes, clic et zones a redessiner", problems.isEmpty(), problems.joinIntoString ("; "));
    }

    // Cables animes : un module eteint laisse passer la lumiere, une entree eteinte non
    {
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (makeIO (0, true));
        auto m1 = g.addNode (std::make_unique<GainModule>());
        auto m2 = g.addNode (std::make_unique<GainModule>());
        auto out = g.addNode (makeIO (0, false));
        link (g, in, m1);
        link (g, m1, m2);
        link (g, m2, out);
        auto measured = [&] (Graph::NodeID id) { return id == in->nodeID ? 0.5f : 0.0f; };
        const float blocked = cableLevels (g, measured)[m2->nodeID.uid];
        m1->setBypassed (true);
        m2->setBypassed (true);
        const float through = cableLevels (g, measured)[m2->nodeID.uid];
        in->setBypassed (true);
        const float silent = cableLevels (g, measured)[m2->nodeID.uid];
        check ("Cables animes : suivent le son, meme a travers les modules eteints",
               blocked == 0.0f && through == 0.5f && silent == 0.0f, juce::String (through, 2));
    }

    // Parametres : options enregistrees puis relues, valeurs abimees corrigees, chaque page s'affiche et ses boutons agissent
    {
        const auto keep = uiOptions();
        UiOptions o;
        o.animations = false; o.fades = false; o.cableFlow = false; o.flowSpeed = 2; o.smoothness = 1;
        o.cableShape = 2; o.cableWidth = 0; o.cableColour = 2; o.cableGlow = false; o.grid = false; o.tooltips = false;
        juce::XmlElement x ("S"), y ("S");
        o.save (x);
        UiOptions r;
        r.load (x);
        r.save (y);
        const bool same = x.isEquivalentTo (&y, false);
        x.setAttribute ("cableShape", 99);
        r.load (x);
        const bool clamped = r.cableShape == 2;
        r.load (juce::XmlElement ("VIDE"));
        const bool defaults = r.animations && r.cableFlow && r.cableShape == 0 && r.tooltips;

        uiOptions() = UiOptions();
        int notified = 0;
        SettingsHost host;
        host.optionsChanged = [&notified] { ++notified; };
        SettingsContent content (host);
        content.setSize (820, 640);
        juce::String counts;
        bool filled = true;
        for (int s = 0; s < SettingsContent::numSections; ++s)
        {
            content.showSection (s);
            counts << content.getPage().getNumItems() << " ";
            filled = filled && content.getPage().getNumItems() >= 4;
        }
        auto* master = dynamic_cast<juce::ToggleButton*> (content.getPage().getControl (0));
        auto* flow = content.getPage().getControl (1);
        const bool before = master != nullptr && master->getToggleState() && flow->isEnabled();
        if (master != nullptr)
        {
            master->setToggleState (false, juce::dontSendNotification);
            if (master->onClick)
                master->onClick();
        }
        const bool after = ! uiOptions().animations && ! uiOptions().flowOn() && ! flow->isEnabled() && notified == 1;
        uiOptions() = keep;
        check ("Parametres : options memorisees, trois pages, interrupteur general", same && clamped && defaults && filled && before && after,
               counts + "options, " + juce::String (notified) + " notification");
    }

    // Interrupteurs : le bouton reste du cote choisi, avec ou sans la souris dessus
    {
        PremiumLookAndFeel look;
        juce::ToggleButton b;
        b.setLookAndFeel (&look);
        b.setSize (38, 22);
        auto knobOnRight = [&] (bool mouseOver)
        {
            for (int i = 0; i < 3; ++i)         // dessine, laisse le temps passer, redessine
            {
                juce::Image img (juce::Image::ARGB, 38, 22, true, juce::SoftwareImageType());
                {
                    juce::Graphics g (img);
                    look.drawToggleButton (g, b, mouseOver, false);
                }
                look.stepAnimations (80);
                if (i == 2)
                    return img.getPixelAt (26, 11).getPerceivedBrightness() > img.getPixelAt (10, 11).getPerceivedBrightness();
            }
            return false;
        };

        juce::StringArray problems;
        for (bool on : { true, false, true })
        {
            b.setToggleState (on, juce::dontSendNotification);
            for (bool over : { true, false })
                if (knobOnRight (over) != on)
                    problems.add (juce::String (on ? "active" : "desactive") + (over ? " avec" : " sans") + " la souris");
        }
        b.setLookAndFeel (nullptr);
        check ("Interrupteurs : restent du cote choisi", problems.isEmpty(), problems.joinIntoString (", "));
    }

    // Titres des boites : traduits dans les deux langues
    {
        const auto keep = currentLanguage();
        juce::StringArray wrong;
        for (auto l : { Language::english, Language::french })
        {
            currentLanguage() = l;
            for (auto& m : catalogue())
                if (auto made = m.create())
                    if (made->getName() != fr (m.name))
                        wrong.add (made->getName());
        }
        currentLanguage() = keep;
        check ("Titres des modules traduits dans les deux langues", wrong.isEmpty(), wrong.joinIntoString (", "));
    }

    // Themes : noms uniques et sans accent, textes lisibles (contraste)
    {
        auto lum = [] (juce::Colour c)
        {
            auto lin = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
            return 0.2126f * lin (c.getFloatRed()) + 0.7152f * lin (c.getFloatGreen()) + 0.0722f * lin (c.getFloatBlue());
        };
        auto contrast = [&] (juce::Colour a, juce::Colour b)
        {
            const float x = lum (a), y = lum (b);
            return (juce::jmax (x, y) + 0.05f) / (juce::jmin (x, y) + 0.05f);
        };

        juce::StringArray problems, names;
        for (auto& t : allThemes())
        {
            const juce::String name (juce::CharPointer_UTF8 (t.name));
            if (names.contains (name) || ! juce::CharPointer_ASCII::isValidString (t.name, 100))
                problems.add (name + " : nom en double ou avec accent");
            names.add (name);

            auto need = [&] (const char* what, juce::Colour a, juce::Colour b, float minimum)
            {
                if (contrast (a, b) < minimum)
                    problems.add (name + " : " + what + " " + juce::String (contrast (a, b), 1));
            };
            need ("texte / boite", t.text, t.node, 7.0f);
            need ("texte / panneau", t.text, t.panel, 7.0f);
            need ("texte discret / panneau", t.textDim, t.panel, 4.0f);
            need ("texte discret / boite", t.textDim, t.node, 4.0f);
            need ("cable / fond", t.cable, t.canvas, 3.0f);
            for (auto& f : t.family)
                need ("titre / bandeau", t.headerText, f.darker (0.1f), 2.6f);
        }
        check ("Themes : noms valides et textes lisibles", problems.isEmpty(),
               problems.isEmpty() ? juce::String (names.size()) + " themes" : problems.joinIntoString ("; "));
    }

    // Guide : la liste defile, et toutes les fiches sont atteignables meme dans une petite fenetre
    {
        HelpContent guide;
        guide.setSize (640, 400);
        const bool scrolls = guide.hiddenListHeight() > 0;
        const bool lastHiddenFirst = ! guide.isRowVisible (helpEntries().back().kind);
        juce::StringArray unreachable;
        for (auto& h : helpEntries())
        {
            guide.select (h.kind);
            if (! guide.isRowVisible (h.kind))
                unreachable.add (h.kind);
        }
        check ("Guide : la liste defile et montre toutes les fiches (petite fenetre)",
               scrolls && lastHiddenFirst && unreachable.isEmpty() && guide.getNumRows() == (int) helpEntries().size(),
               juce::String (guide.getNumRows()) + " fiches" + (unreachable.isEmpty() ? juce::String() : ", inaccessibles : " + unreachable.joinIntoString (", ")));
    }

    // Icones : chaque module a la sienne, differente de toutes les autres
    {
        juce::StringArray problems;
        std::vector<std::pair<juce::String, juce::Image>> icons;
        for (auto& info : catalogue())
        {
            juce::Image img (juce::Image::ARGB, 32, 32, true, juce::SoftwareImageType());
            bool own = false;
            {
                juce::Graphics g (img);
                own = drawOwnModuleIcon (g, info.id, { 0.0f, 0.0f, 32.0f, 32.0f }, juce::Colours::white, 1.5f);
            }
            int inked = 0;
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    inked += img.getPixelAt (x, y).getAlpha() > 128 ? 1 : 0;
            if (! own || inked < 40 || inked > 800)
                problems.add (juce::String (info.id) + " : icone absente ou vide (" + juce::String (inked) + " points)");

            for (auto& [otherId, other] : icons)
            {
                int different = 0;
                for (int y = 0; y < 32; ++y)
                    for (int x = 0; x < 32; ++x)
                        different += std::abs ((int) img.getPixelAt (x, y).getAlpha() - (int) other.getPixelAt (x, y).getAlpha()) > 128 ? 1 : 0;
                if (different < 25)
                    problems.add (juce::String (info.id) + " ressemble trop a " + otherId);
            }
            icons.push_back ({ info.id, img });
        }
        check ("Icones : une par module, toutes differentes", problems.isEmpty(),
               problems.isEmpty() ? juce::String ((int) icons.size()) + " icones" : problems.joinIntoString ("; "));
    }

    // Panneau de gauche : tous les modules sont ranges dans des dossiers tries
    {
        const auto numModules = (int) catalogue().size();
        int filed = 0;
        bool sorted = true, noneEmpty = true;
        for (int cat = 0; cat < numCategories; ++cat)
        {
            const auto ids = modulesInCategory (cat);
            filed += (int) ids.size();
            noneEmpty = noneEmpty && ! ids.empty();
            for (size_t k = 1; k < ids.size(); ++k)
                sorted = sorted && fr (catalogue()[(size_t) ids[k - 1]].name).compareNatural (fr (catalogue()[(size_t) ids[k]].name)) <= 0;
        }
        check ("Dossiers : chaque module est dans un dossier, trie par nom", filed == numModules && sorted && noneEmpty,
               juce::String (filed) + " / " + juce::String (numModules) + " modules, " + juce::String (numCategories) + " dossiers");

        LibraryPanel panel;
        auto count = [&panel] (bool folders)
        {
            int n = 0;
            for (auto& r : panel.describeRows())
                if (r.startsWithChar ('[') == folders) ++n;
            return n;
        };
        const int closedFolders = count (true), closedModules = count (false);
        panel.openAllModuleFolders();
        const int openModules = count (false);
        const auto saved = panel.getOpenFolders();
        LibraryPanel again;
        again.setOpenFolders (saved);
        const bool same = again.describeRows() == panel.describeRows();
        again.setOpenFolders ({});
        again.setSearchText ("Phaser");
        const bool found = again.describeRows().contains ("Phaser");
        check ("Dossiers : fermes, ouverts, memorises, et la recherche trouve dans un dossier ferme",
               closedFolders == numCategories + 2 && closedModules == 0 && openModules == numModules && same && found,
               juce::String (closedFolders) + " dossiers, " + juce::String (openModules) + " modules une fois ouverts");
    }

    //------------------------------------------------------------------------------
    // Hote de plugins VST3 (sans plugin reel : les tests avec un vrai plugin sont dans "--plugintest")
    {
        auto desc = [] (const char* category, bool instrument = false, int in = 0, int out = 0)
        {
            juce::PluginDescription d;
            d.category = category;
            d.isInstrument = instrument;
            d.numInputChannels = in;
            d.numOutputChannels = out;
            return d;
        };

        check ("Plugins : categories reconnues",
               pluginCategoryKey (desc ("Fx|Dynamics|Compressor")) == juce::String (juce::CharPointer_UTF8 ("Dynamique"))
                   && pluginCategoryKey (desc ("Fx|EQ")) == "EQ"
                   && pluginCategoryKey (desc ("Fx|Reverb")) == juce::String (juce::CharPointer_UTF8 ("R\xc3\xa9verb\xc3\xa9ration"))
                   && pluginCategoryKey (desc ("Fx")) == "Autres"
                   && pluginCategoryKey (desc ("Fx|Weird")) == "Weird",
               pluginCategoryKey (desc ("Fx|Dynamics")) + ", " + pluginCategoryKey (desc ("Fx")));

        check ("Plugins : instruments et generateurs exclus, effets gardes (canaux inconnus = 0)",
               ! isUsableEffect (desc ("Instrument|Synth", true, 0, 2)) && ! isUsableEffect (desc ("Fx|Generator", false, 0, 2))
                   && isUsableEffect (desc ("Fx", false, 2, 2)) && isUsableEffect (desc ("Fx", false, 0, 0)), "");

        // un plugin absent reste un module : le son le traverse, l'etat est garde
        juce::PluginDescription ghost;
        ghost.name = "Ghost EQ";
        ghost.pluginFormatName = "VST3";
        ghost.fileOrIdentifier = "C:\\nulle-part\\Ghost EQ.vst3";
        ghost.uniqueId = 4242;
        ghost.deprecatedUid = 4242;
        ghost.manufacturerName = "Nobody";
        ghost.category = "Fx|EQ";

        juce::MemoryBlock secret;
        for (int i = 0; i < 64; ++i)
            secret.append (&i, 1);

        juce::XmlElement ghostXml ("MODULE");
        ghostXml.setAttribute ("kind", "plugin");
        ghostXml.addChildElement (ghost.createXml().release());
        ghostXml.setAttribute ("state", secret.toBase64Encoding());

        PluginModule absent;
        absent.loadExtra (ghostXml);
        check ("Plugin absent : le module existe mais n'est pas charge", ! absent.isLoaded() && absent.hasDescription() && absent.getName() == "Ghost EQ"
                                                                       && absent.error().isNotEmpty(), absent.error());

        absent.prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> pb2 (2, 256);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
                pb2.setSample (c, i, 0.1f * (float) (c + 1));
        juce::MidiBuffer noMidi;
        absent.processBlock (pb2, noMidi);
        check ("Plugin absent : le son passe sans changement", pb2.getSample (0, 100) == 0.1f && pb2.getSample (1, 100) == 0.2f, "");

        juce::XmlElement again ("MODULE");
        absent.saveExtra (again, true);
        juce::XmlElement noState ("MODULE");
        absent.saveExtra (noState, false);
        check ("Plugin absent : identite et etat conserves a la sauvegarde (et pas dans la photo d'annulation)",
               again.getChildByName ("PLUGIN") != nullptr && again.getStringAttribute ("state") == secret.toBase64Encoding()
                   && noState.getChildByName ("PLUGIN") != nullptr && ! noState.hasAttribute ("state"), "");

        // dans un circuit : cables gardes, rechargement, annuler / refaire garde l'etat du plugin absent
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (std::make_unique<InputModule>());
        auto mid = g.addNode (std::make_unique<PluginModule>());
        auto out = g.addNode (std::make_unique<OutputModule>());
        dynamic_cast<PluginModule*> (mid->getProcessor())->loadExtra (ghostXml);
        for (int c = 0; c < 2; ++c)
        {
            g.addConnection ({ { in->nodeID, c }, { mid->nodeID, c } });
            g.addConnection ({ { mid->nodeID, c }, { out->nodeID, c } });
        }
        in->properties.set ("x", 0);  mid->properties.set ("x", 300);  out->properties.set ("x", 600);

        ViewState vs;
        auto saved = saveCircuit (g, vs);
        Graph g2;
        g2.enableAllBuses();
        const bool loaded = loadCircuit (g2, *saved, vs);
        PluginModule* reborn = nullptr;
        for (int i = 0; i < g2.getNumNodes(); ++i)
            if (auto* p = dynamic_cast<PluginModule*> (g2.getNode (i)->getProcessor()))
                reborn = p;
        check ("Plugin absent : le circuit se recharge avec ses 3 modules et ses 4 cables",
               loaded && g2.getNumNodes() == 3 && g2.getConnections().size() == 4 && reborn != nullptr && reborn->getName() == "Ghost EQ",
               juce::String (g2.getNumNodes()) + " modules, " + juce::String ((int) g2.getConnections().size()) + " cables");
        check ("Plugin absent : l'etat survit a un aller-retour enregistrement / chargement",
               reborn != nullptr && reborn->getStateBlock() == secret, "");

        CircuitHistory hist (g2);
        hist.reset();
        auto cons = g2.getConnections();
        g2.removeConnection (cons.front());            // changement de structure
        hist.capture();
        check ("Annuler : la suppression d'un cable est annulable avec un plugin dans le circuit", hist.canUndo(), "");
        hist.undo();
        PluginModule* afterUndo = nullptr;
        for (int i = 0; i < g2.getNumNodes(); ++i)
            if (auto* p = dynamic_cast<PluginModule*> (g2.getNode (i)->getProcessor()))
                afterUndo = p;
        check ("Annuler : le cable est revenu et le plugin garde son etat",
               g2.getConnections().size() == 4 && afterUndo != nullptr && afterUndo->getStateBlock() == secret,
               juce::String ((int) g2.getConnections().size()) + " cables");

        auto empty = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pb-selftest-empty");
        empty.createDirectory();
        auto res2 = PluginHost::get().scanFiles (PluginHost::findPluginFiles ({ empty.getFullPathName() }), true, {}, [] (const juce::String&) {});
        check ("Scan : un dossier vide ne donne rien", res2.found.empty() && res2.failures.isEmpty(), "");
        empty.deleteRecursively();
    }

    // ---- Modules crees (.pbmodule)
    {
        auto setParam = [] (Graph::Node::Ptr n, const char* id, float v)
        {
            if (auto* p = findParam (*n->getProcessor(), id))
                p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        // joue un son riche dans un circuit et garde tout ce qui en sort
        auto play = [&] (Graph& g)
        {
            g.setPlayConfigDetails (2, 2, sr, prepared);
            g.prepareToPlay (sr, prepared);
            juce::AudioBuffer<float> in (2, blockSize), out (2, blockSize), scratch (2, prepared);
            juce::MidiBuffer midi;
            juce::Random rnd (7);
            std::vector<float> all;
            for (int block = 0; block < 200; ++block)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const double t = (block * blockSize + i) / sr;
                    in.setSample (0, i, 0.3f * (float) std::sin (t * 1382.0) + 0.1f * (rnd.nextFloat() - 0.5f));
                    in.setSample (1, i, 0.2f * (float) std::sin (t * 4021.0));
                }
                Engine::renderBlock (g, scratch, midi, in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, blockSize);
                for (int c = 0; c < 2; ++c)
                    all.insert (all.end(), out.getReadPointer (c), out.getReadPointer (c) + blockSize);
            }
            g.releaseResources();
            return all;
        };
        auto biggestGap = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            float d = a.size() == b.size() ? 0.0f : 1000.0f, level = 0.0f;
            for (size_t i = 0; i < juce::jmin (a.size(), b.size()); ++i)
            {
                d = juce::jmax (d, std::abs (a[i] - b[i]));
                level = juce::jmax (level, std::abs (a[i]));
            }
            return level > 0.01f ? d : 1000.0f;          // deux silences ne prouvent rien
        };
        auto communityIn = [] (Graph& g) -> CommunityModule*
        {
            for (int i = 0; i < g.getNumNodes(); ++i)
                if (auto* m = dynamic_cast<CommunityModule*> (g.getNode (i)->getProcessor()))
                    return m;
            return nullptr;
        };

        // Entree -> compresseur -> (limiteur, qui retarde le son  +  saturation) -> gain -> Sortie : deux branches paralleles
        Graph g;
        g.enableAllBuses();
        auto in = g.addNode (std::make_unique<InputModule>());
        auto comp = g.addNode (std::make_unique<CompressorModule>());
        auto lim = g.addNode (std::make_unique<LimiterModule>());
        auto sat = g.addNode (catalogue()[(size_t) findModuleIndex ("sat")].create());
        auto gain = g.addNode (std::make_unique<GainModule>());
        auto out = g.addNode (std::make_unique<OutputModule>());
        link (g, in, comp); link (g, comp, lim); link (g, comp, sat); link (g, lim, gain); link (g, sat, gain); link (g, gain, out);
        setParam (comp, "thr", -24.0f);
        setParam (gain, "gain", -7.0f);
        int px = 0;
        for (auto n : { in, comp, lim, sat, gain, out })
            n->properties.set ("x", px += 300);

        const auto before = play (g);
        std::vector<Graph::NodeID> everything;
        for (int i = 0; i < g.getNumNodes(); ++i)
            everything.push_back (g.getNode (i)->nodeID);
        auto x = extractModule (g, everything);
        check ("Module cree : quatre effets du circuit sont repris, avec leurs cables", x.ok && x.module.blocks.size() == 4 && x.module.cables.size() == 12,
               x.error + juce::String ((int) x.module.blocks.size()) + " blocs, " + juce::String ((int) x.module.cables.size()) + " cables");
        x.module.name = "Test";

        // aller-retour texte
        const auto text = writeModuleText (x.module);
        const auto back = readModuleText (text);
        const auto twice = back.ok ? readModuleText (writeModuleText (back.module)) : back;
        check ("Module cree : enregistre puis relu sans rien perdre", back.ok && twice.ok && back.module.blocks.size() == 4 && back.module.cables.size() == 12
                   && writeModuleText (back.module) == writeModuleText (twice.module), back.error);

        // refus expliques
        const auto gapChoice = extractModule (g, { comp->nodeID, gain->nodeID });
        const auto nothing = extractModule (g, { in->nodeID, out->nodeID });
        check ("Module cree : une boite oubliee au milieu, ou aucun effet : refus explique", ! gapChoice.ok && gapChoice.error.isNotEmpty() && ! nothing.ok && nothing.error.isNotEmpty(),
               gapChoice.error);

        // micro et musique separes (circuit de l'utilisateur) : deux chaines, chacune devient un module sans toucher a l'autre
        {
            Graph two;
            two.enableAllBuses();
            std::vector<Graph::NodeID> all;
            auto chain = [&] (int y, std::initializer_list<const char*> kinds)
            {
                Graph::Node::Ptr prev;
                int cx = 0;
                for (auto* k : kinds)
                {
                    auto n = two.addNode (catalogue()[(size_t) findModuleIndex (k)].create());
                    n->properties.set ("x", cx += 300);
                    n->properties.set ("y", y);
                    all.push_back (n->nodeID);
                    if (prev != nullptr)
                        link (two, prev, n);
                    prev = n;
                }
            };
            chain (624, { "input", "eq8", "mbcomp", "bassctl", "limiter", "comp", "output" });
            chain (0, { "input", "denoise", "gate", "eq8", "deess", "comp", "limiter", "output" });
            const auto soundBefore = play (two);
            const auto chains = effectChains (two, all);
            const bool found = ! extractModule (two, all).ok && chains.size() == 2 && chains[0].size() == 6 && chains[1].size() == 5
                               && juce::String (dynamic_cast<ModuleBase*> (two.getNodeForId (chains[0][0])->getProcessor())->kindId()) == "denoise";
            bool each = found;
            for (size_t i = 0; each && i < 2; ++i)
            {
                auto one = extractModule (two, chains[i]);
                one.module.name = "Chaine";
                each = one.ok && readModuleText (writeModuleText (one.module)).ok && replaceWithModule (two, one.nodes, std::make_unique<CommunityModule> (one.module)) != nullptr;
            }
            const float d = each ? biggestGap (soundBefore, play (two)) : 1000.0f;
            check ("Module cree : micro et musique separes donnent deux chaines, et deux modules au meme son", each && two.getNumNodes() == 6 && two.getConnections().size() == 8 && d < 1.0e-4f,
                   juce::String ((int) chains.size()) + " chaines, ecart " + juce::String (d, 7));
        }

        // boutons : un reglage limite a une plage, et un bouton commun sur deux reglages
        CreatorModel model (back.module);
        model.suggestControls();
        const int suggested = model.numControls();
        for (auto& r : model.rows)
        {
            r.mode = CreatorModel::hidden;
            const auto kind = model.module.blocks[(size_t) r.block].kind;
            if (kind == "gain" && r.param->paramID == "gain")   { r.mode = CreatorModel::own; r.name = "Volume"; r.low = r.param->convertTo0to1 (-20.0f); r.high = r.param->convertTo0to1 (0.0f); }
            if (kind == "comp" && r.param->paramID == "thr")    { r.mode = CreatorModel::firstGroup; r.groupEnd = r.param->convertTo0to1 (-40.0f); }
            if (kind == "limiter" && r.param->paramID == "ceil") { r.mode = CreatorModel::firstGroup; r.groupEnd = r.param->convertTo0to1 (-12.0f); }
        }
        model.groupNames[0] = "Punch";
        auto withControls = model.build();
        const auto reread = readModuleText (writeModuleText (withControls));
        check ("Module cree : boutons proposes, puis un bouton simple et un bouton commun", suggested > 0 && suggested <= 8 && reread.ok && reread.module.controls.size() == 2,
               juce::String (suggested) + " proposes ; " + reread.error);

        PbPreset loud;
        loud.name = "Fort";
        if (reread.ok)
            for (auto& c : reread.module.controls)
                loud.values[c.id] = 1.0f;
        withControls.presets.push_back (loud);

        // remplacement dans le circuit : meme son, a l'echantillon pres
        CircuitHistory hist (g);
        hist.reset();
        replaceWithModule (g, x.nodes, std::make_unique<CommunityModule> (withControls));
        hist.capture();
        const auto after = play (g);
        const float gap = biggestGap (before, after);
        check ("Module cree : le son est le meme que celui des boites separees", g.getNumNodes() == 3 && g.getConnections().size() == 4 && gap < 1.0e-4f,
               "ecart maximal " + juce::String (gap, 7));

        // enregistrement du circuit : le module voyage avec lui
        auto* cm = communityIn (g);
        auto* volume = cm != nullptr ? cm->controlParam (0) : nullptr;
        for (int i = 0; cm != nullptr && i < 2; ++i)
            if (cm->controlParam (i)->getName (30) == "Volume")
                volume = cm->controlParam (i);
        const bool rangeOk = volume != nullptr && std::abs (volume->convertFrom0to1 (0.0f) + 20.0f) < 0.11f && std::abs (volume->convertFrom0to1 (1.0f)) < 0.11f
                             && std::abs (volume->convertFrom0to1 (volume->getValue()) + 7.0f) < 0.11f && volume->getLabel() == "dB";
        check ("Module cree : le bouton garde l'unite et la plage choisies", rangeOk, volume != nullptr ? volume->getCurrentValueAsText() : juce::String());
        if (volume != nullptr)
            volume->setValueNotifyingHost (volume->convertTo0to1 (-15.0f));
        const auto quieter = play (g);
        ViewState vs;
        auto saved = saveCircuit (g, vs);
        Graph g2;
        g2.enableAllBuses();
        const bool loaded = saved != nullptr && loadCircuit (g2, *juce::XmlDocument::parse (saved->toString()), vs);
        auto* again = communityIn (g2);
        check ("Module cree : circuit enregistre et rouvert, meme module, memes reglages, meme son",
               loaded && again != nullptr && again->isValid() && cm != nullptr && again->definitionText() == cm->definitionText() && biggestGap (quieter, play (g2)) < 1.0e-4f
                   && biggestGap (before, quieter) > 0.02f,
               again == nullptr || cm == nullptr ? juce::String ("absent") : juce::String (again->definitionText() == cm->definitionText() ? "" : "texte different ") + again->error()
                   + " ecart " + juce::String (biggestGap (quieter, play (g2)), 5) + ", effet du bouton " + juce::String (biggestGap (before, quieter), 5));

        // annuler / refaire
        hist.capture();
        hist.undo();
        auto* sameModule = communityIn (g);
        const bool settingUndone = sameModule == cm && cm != nullptr && std::abs (volume->convertFrom0to1 (volume->getValue()) + 7.0f) < 0.11f;
        hist.undo();
        const bool boxesBack = g.getNumNodes() == 6 && communityIn (g) == nullptr && g.getConnections().size() == 12;
        hist.redo();
        auto* redone = communityIn (g);
        check ("Module cree : annuler remet le reglage, puis les boites ; refaire remet le module", settingUndone && boxesBack && redone != nullptr && redone->isValid(),
               juce::String (settingUndone ? "reglage " : "") + (boxesBack ? "boites " : juce::String ((int) g.getConnections().size()) + " cables ") + (redone != nullptr ? "module" : ""));

        // prereglage, puis ouverture en boites separees avec les reglages du moment
        if (redone != nullptr)
        {
            redone->applyPreset (0);
            const auto asModule = play (g);
            const bool open = explodeModule (g, [&] { for (int i = 0; i < g.getNumNodes(); ++i) if (g.getNode (i)->getProcessor() == redone) return g.getNode (i)->nodeID; return Graph::NodeID(); }());
            const float d = biggestGap (asModule, play (g));
            check ("Module cree : ouvert en boites separees, le son ne change pas", open && g.getNumNodes() == 6 && g.getConnections().size() == 12 && d < 1.0e-4f, "ecart maximal " + juce::String (d, 7));
        }

        // panneau
        CommunityModule shown (withControls);
        auto panel = shown.createPanel();
        panel->setMetrics (22, 12.0f);
        check ("Module cree : le panneau montre ses boutons", panel->heightForWidth (240) > 40 && shown.preferredBodyWidth (230) >= 230, juce::String (panel->heightForWidth (240)) + " px");

        // un module tres fort est limite a +6 dB
        {
            PbModule boost;
            boost.name = "Boost";
            for (int i = 0; i < 6; ++i)
            {
                PbBlock b;
                b.kind = "gain";
                b.params["gain"] = 24.0f;
                boost.blocks.push_back (b);
                for (int c = 0; c < 2; ++c)
                    boost.cables.push_back ({ i - 1, c, i, c });
            }
            for (int c = 0; c < 2; ++c)
                boost.cables.push_back ({ 5, c, pbm::ioEnd, c });
            const auto r = readModuleText (writeModuleText (boost));
            CommunityModule m (boost);
            m.prepareToPlay (sr, 256);
            juce::AudioBuffer<float> b (2, 256);
            juce::MidiBuffer midi;
            float top = 0.0f;
            for (int k = 0; k < 40; ++k)
            {
                for (int i = 0; i < 256; ++i)
                    for (int c = 0; c < 2; ++c)
                        b.setSample (c, i, 0.5f * std::sin (0.1f * (float) i));
                m.processBlock (b, midi);
                top = juce::jmax (top, b.getMagnitude (0, 256));
            }
            b.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
            m.processBlock (b, midi);
            const bool clean = std::isfinite (b.getSample (0, 10)) && std::isfinite (b.getSample (0, 200));
            check ("Module cree : jamais plus de +6 dB, et un son invalide n'en sort jamais", r.ok && top > 1.9f && top <= 2.0f && clean, juce::String (top, 3) + " " + r.error);
            const bool stopped = m.haltReason() == CommunityModule::Halt::badSound;
            m.restart();
            b.clear();
            m.processBlock (b, midi);
            check ("Module cree : arrete par sa protection, il se relance", stopped && m.haltReason() == CommunityModule::Halt::none && b.getMagnitude (0, 256) < 0.001f, "");
        }

        // ---- fichiers pieges : tous refuses, sans plantage, avec une explication
        {
            const juce::String good = writeModuleText (withControls);
            auto wrap = [] (const juce::String& blocks, const juce::String& cables, const juce::String& rest = {})
            {
                return "{\"format\":\"patchbay-module\",\"version\":1,\"name\":\"X\",\"sound\":{\"blocks\":[" + blocks + "],\"cables\":[" + cables + "]}" + rest + "}";
            };
            const juce::String one = "{\"kind\":\"gain\"}", path = "[-1,0,0,0],[0,0,-1,0]";
            juce::StringArray many, lots, controls;
            for (int i = 0; i < 400; ++i)
                many.add (one);
            for (int i = 0; i < 12; ++i)
                lots.add ("{\"kind\":\"denoise\"}");
            for (int i = 0; i < 60; ++i)
                controls.add ("{\"id\":\"c" + juce::String (i) + "\",\"name\":\"a\",\"value\":0,\"targets\":[{\"block\":0,\"param\":\"gain\",\"from\":0,\"to\":1}]}");
            auto control = [] (const juce::String& id, const juce::String& value, const juce::String& target)
            {
                return ",\"controls\":[{\"id\":\"" + id + "\",\"name\":\"a\",\"value\":" + value + ",\"targets\":[" + target + "]}]";
            };
            const juce::String target = "{\"block\":0,\"param\":\"gain\",\"from\":-10,\"to\":0}";

            const std::vector<std::pair<const char*, juce::String>> traps {
                { "vide", {} }, { "pas du JSON", "MZ\x01 programme" }, { "autre format", "{\"format\":\"patchbay-preset\",\"version\":1}" },
                { "liste au lieu d'un objet", "[1,2,3]" }, { "coupe au milieu", good.substring (0, good.length() / 2) },
                { "imbrication folle", juce::String::repeatedString ("[", 100000) }, { "imbrication fermee", juce::String::repeatedString ("{\"a\":", 5000) + "1" + juce::String::repeatedString ("}", 5000) },
                { "trop gros", wrap (one, path, ",\"description\":\"" + juce::String::repeatedString ("a", 300000) + "\"") },
                { "version future", good.replace ("\"version\": 1,", "\"version\": 99,") },
                { "sans nom", wrap (one, path).replace ("\"X\"", "\"  \"") },
                { "aucun bloc", wrap ({}, path) }, { "400 blocs", wrap (many.joinIntoString (","), path) }, { "trop lourd", wrap (lots.joinIntoString (","), path) },
                { "bloc inconnu", wrap ("{\"kind\":\"cmd.exe\"}", path) }, { "bloc reseau", wrap ("{\"kind\":\"vbanout\"}", path) }, { "bloc entree", wrap ("{\"kind\":\"input\"}", path) },
                { "bloc plugin", wrap ("{\"kind\":\"plugin\"}", path) }, { "module dans un module", wrap ("{\"kind\":\"pbmodule\"}", path) },
                { "valeur infinie", wrap ("{\"kind\":\"gain\",\"params\":{\"gain\":1e999}}", path) }, { "valeur texte", wrap ("{\"kind\":\"gain\",\"params\":{\"gain\":\"nan\"}}", path) },
                { "cable vers rien", wrap (one, "[-1,0,7,0],[0,0,-1,0]") }, { "canal impossible", wrap (one, "[-1,5,0,0],[0,0,-1,0]") }, { "cable incomplet", wrap (one, "[-1,0,0]") },
                { "boucle", wrap (one + "," + one, "[-1,0,0,0],[0,0,1,0],[1,0,0,0],[1,0,-1,0]") }, { "boucle sur soi", wrap (one, "[-1,0,0,0],[0,0,0,0],[0,0,-1,0]") },
                { "aucune sortie", wrap (one, "[-1,0,0,0]") },
                { "60 boutons", wrap (one, path, ",\"controls\":[" + controls.joinIntoString (",") + "]") },
                { "bouton vers rien", wrap (one, path, control ("c1", "0", "{\"block\":3,\"param\":\"gain\",\"from\":0,\"to\":1}")) },
                { "reglage inconnu", wrap (one, path, control ("c1", "0", "{\"block\":0,\"param\":\"zzz\",\"from\":0,\"to\":1}")) },
                { "identifiant piege", wrap (one, path, control ("../../a", "0", target)) }, { "position hors limites", wrap (one, path, control ("c1", "7", target)) },
                { "reglage pris deux fois", wrap (one, path, control ("c1", "0", target + "," + target)) } };

            juce::StringArray accepted;
            for (auto& [name, trap] : traps)
            {
                const auto r = readModuleText (trap);
                if (r.ok || r.error.isEmpty())
                    accepted.add (name);
            }
            const auto fine = readModuleText (wrap (one, path, control ("c1", "0.5", target)));
            check ("Fichiers pieges : tous refuses avec une explication, et le meme fichier sans piege est accepte", accepted.isEmpty() && fine.ok,
                   accepted.isEmpty() ? juce::String ((int) traps.size()) + " pieges " + fine.error : "acceptes a tort : " + accepted.joinIntoString (", "));

            // valeurs demesurees ramenees dans les limites, textes nettoyes
            auto odd = readModuleText (wrap ("{\"kind\":\"gain\",\"params\":{\"gain\":500000,\"inconnu\":3}}", path)
                                           .replace ("\"X\"", "\"A\\u202eB\\nC" + juce::String::repeatedString ("z", 500) + "\""));
            auto* gp = odd.ok ? &odd.module.blocks[0].params : nullptr;
            check ("Fichiers pieges : reglage demesure ramene dans les limites, nom nettoye et raccourci",
                   gp != nullptr && gp->size() == 1 && gp->begin()->second <= 60.0f && odd.module.name.length() <= 40 && odd.module.name.startsWith ("AB") && ! odd.module.name.containsChar ('\n'),
                   odd.error + odd.module.name);

            // fichiers abimes au hasard : jamais de plantage, et ce qui est accepte peut etre joue
            juce::Random rnd (1234);
            int kept = 0;
            for (int k = 0; k < 400; ++k)
            {
                juce::MemoryBlock data (good.toRawUTF8(), good.getNumBytesAsUTF8());
                for (int j = 0; j < 1 + k % 5; ++j)
                    data[rnd.nextInt ((int) data.getSize())] = (char) (k % 2 == 0 ? rnd.nextInt (256) : "0123456789-,.[]{}\"e"[rnd.nextInt (19)]);
                const auto* bytes = static_cast<const char*> (data.getData());
                if (! pbm::looksSafe (bytes, data.getSize()))
                    continue;
                const auto r = readModuleText (juce::String::fromUTF8 (bytes, (int) data.getSize()));
                if (! r.ok)
                    continue;
                ++kept;
                CommunityModule m (r.module);
                m.prepareToPlay (sr, 64);
                juce::AudioBuffer<float> b (2, 64);
                b.clear();
                juce::MidiBuffer midi;
                m.processBlock (b, midi);
            }
            check ("Fichiers pieges : 400 fichiers abimes au hasard, aucun plantage", true, juce::String (kept) + " encore valables, joues sans probleme");

            // circuit contenant un module illisible : le son passe, les cables sont gardes
            Graph h;
            h.enableAllBuses();
            auto a = h.addNode (std::make_unique<InputModule>());
            auto b = h.addNode (CommunityModule::fromText (traps[13].second));
            auto c = h.addNode (std::make_unique<OutputModule>());
            link (h, a, b); link (h, b, c);
            const auto p = render (h, 1000.0, 0.25f, 0.0f);
            auto xml = saveCircuit (h, vs);
            Graph h2;
            h2.enableAllBuses();
            loadCircuit (h2, *xml, vs);
            check ("Module illisible dans un circuit : le son passe, les cables restent", std::abs (p[0] - 0.25f) < 0.01f && h2.getConnections().size() == 4 && communityIn (h2) != nullptr
                       && ! communityIn (h2)->isValid(), juce::String (p[0], 3));
        }

        // ---- bibliotheque, dans un dossier temporaire
        {
            auto& lib = PbLibrary::get();
            const auto realFolder = lib.folder;
            lib.folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pb-selftest-modules");
            lib.folder.deleteRecursively();
            juce::String error;
            juce::File first, second;
            auto evil = withControls;
            evil.name = "..\\..\\CON: <x>";
            const bool a = lib.install (writeModuleText (withControls), error, {}, &first);
            auto other = withControls;
            other.description = "autre";
            const bool b = lib.install (writeModuleText (other), error, {}, &second);
            juce::File strange;
            const bool c = lib.install (writeModuleText (evil), error, {}, &strange);
            const bool refused = ! lib.install ("{}", error) && error.isNotEmpty();
            lib.folder.getChildFile ("casse.pbmodule").replaceWithText ("{{{{");
            {
                juce::FileOutputStream big (lib.folder.getChildFile ("enorme.pbmodule"));
                const juce::String line = juce::String::repeatedString (" ", 1000);
                for (int i = 0; i < 2000; ++i)
                    big << line;
            }
            lib.reload();
            check ("Bibliotheque : ajout, noms identiques gardes a part, nom piege range dans le bon dossier", a && b && c && first != second && strange.getParentDirectory() == lib.folder && refused
                       && lib.entries().size() == 3, strange.getFileName());
            check ("Bibliotheque : un fichier casse et un fichier enorme sont ignores", lib.getNumUnreadable() == 2, juce::String (lib.getNumUnreadable()));

            const auto keep = currentLanguage();
            currentLanguage() = Language::french;
            LibraryPanel panelLeft;
            panelLeft.setSize (216, 700);
            const auto rows = panelLeft.describeRows();
            currentLanguage() = keep;
            Graph h;
            h.enableAllBuses();
            GraphCanvas canvas (h);
            canvas.setSize (900, 600);
            canvas.addModule (communityIndexBase, { 0.0f, 0.0f });
            canvas.addModule (communityIndexBase + 50, { 0.0f, 0.0f });
            check ("Bibliotheque : les modules crees sont dans le panneau de gauche et s'ajoutent au circuit", rows.contains ("Test") && h.getNumNodes() == 1 && communityIn (h) != nullptr
                       && communityIn (h)->definitionText() == lib.entries()[0].text, rows.joinIntoString (", "));

            canvas.addModule (findModuleIndex ("gain"), { 300.0f, 0.0f });
            canvas.addModule (findModuleIndex ("comp"), { 600.0f, 0.0f });
            const int u0 = (int) h.getNode (0)->nodeID.uid, u1 = (int) h.getNode (1)->nodeID.uid;
            canvas.selectNode (u0);
            canvas.toggleSelected (u1);
            const int two = canvas.getNumSelected();
            canvas.toggleSelected (u1);
            const int oneLeft = canvas.getNumSelected();
            canvas.toggleSelected (u1);
            canvas.deleteSelected();
            check ("Selection : Ctrl + clic ajoute et retire une boite, supprimer agit sur toutes", two == 2 && oneLeft == 1 && h.getNumNodes() == 1 && canvas.getNumSelected() == 0,
                   juce::String (h.getNumNodes()) + " boite restante");

            lib.folder.deleteRecursively();
            lib.folder = realFolder;
            lib.reload();
        }

        // ---- fenetre de creation
        {
            CreatorRequest r;
            r.module = x.module;
            r.module.name = {};
            r.canReplace = true;
            ModuleCreatorContent content (r);
            content.setSize (980, 680);
            int saves = 0;
            bool closed = false;
            PbModule result;
            content.onSave = [&] (const PbModule& m, bool replace, juce::String&) { saves += replace ? 1 : 100; result = m; return true; };
            content.onClose = [&] { closed = true; };
            content.save();
            const bool asked = saves == 0 && ! closed && content.getMessage().isNotEmpty();
            content.getModel().module.name = "Nom";
            content.save();
            for (int p = 0; p < ModuleCreatorContent::numPages; ++p)
                content.showPage (p);
            check ("Fenetre de creation : demande un nom, puis enregistre un module valable", asked && saves == 1 && closed && readModuleText (writeModuleText (result)).ok && ! result.controls.empty(),
                   juce::String ((int) result.controls.size()) + " boutons");
        }
    }

    // ---- Langage de code et briques (Script.h, Bricks.h)
    {
        // joue un code pendant "seconds" et renvoie [gauche, droite] ; entree : gauche 0.5, droite -0.25
        auto run = [&] (const juce::String& code, int samples)
        {
            ScriptModule m ("t", "code", code, false);
            juce::AudioBuffer<float> b (2, samples);
            for (int i = 0; i < samples; ++i)
            {
                b.setSample (0, i, 0.5f);
                b.setSample (1, i, -0.25f);
            }
            juce::MidiBuffer midi;
            m.prepareToPlay (sr, samples);
            if (m.program().ok)
                m.processBlock (b, midi);
            else
                b.clear();
            return std::pair<float, float> { b.getSample (0, samples - 1), b.getSample (1, samples - 1) };
        };
        struct Sum { const char* code; float l, r; };
        const std::vector<Sum> sums {
            { "left = 1 + 2 * 3 - 4 / 2\nright = (1 + 2) * 3", 5.0f, 9.0f },
            { "left = 2 ^ 3 ^ 2 / 512\nright = -2 ^ 2", 1.0f, -4.0f },
            { "left = 7 % 4 + (3 > 2) + (3 <= 2) + (1 && 0) + (1 || 0) + !0\nright = 1 != 1", 6.0f, 0.0f },
            { "channel { x = x * 2 }", 1.0f, -0.5f },
            { "channel { n = n + 1 ; x = n + side * 100 }", 10.0f, 110.0f },                                   // memoire separee pour chaque cote
            { "var v = 3\nleft = v\nv = v + 1\nright = v > 0 ? 7 : 8", 12.0f, 7.0f },
            { "a = 0\nrepeat (5) as i { a += i }\nleft = a\nif (a == 10) { right = 1 } else if (a > 10) { right = 2 } else { right = 3 }", 10.0f, 1.0f },
            { "function twice (v) { return v * 2 }\nfunction count () { c = c + 1\n return c }\nleft = twice (twice (3))\nright = count () + count ()", 12.0f, 20.0f },   // un compteur par appel
            { "buffer t = 4\nt[1] = 5\nt[-1] = 6\nleft = t[5]\nright = t[3]", 5.0f, 6.0f },
            { "start { k = 4 }\nleft = k\nright = sr / 48000", 4.0f, (float) (sr / 48000.0) },
            { "left = clamp (9, 0, 1) + min (2, 3) + max (2, 3) + floor (1.7) + round (1.7) + abs (-1)\nright = mix (10, 20, 0.5) + sign (-3) + frac (2.25)", 10.0f, 14.25f },
            { "left = gain (20)\nright = todb (0.1)", 10.0f, -20.0f },
            { "left = 1 / 0\nright = sqrt (-1) + log (0) * 0", 0.0f, 0.0f },
            { "param p = 5, 0, 10\ntoggle t = 1\nchoice c = 1, \"C\", \"a\", \"b\", \"c\"\nleft = p\nright = t * 10 + c", 5.0f, 11.0f },
            { "left = delay (left, 0.1)\nright = 1 +\n 2 // suite sur la ligne d'apres", 0.5f, 3.0f }
        };
        juce::StringArray wrong;
        for (auto& s : sums)
        {
            const auto [l, r] = run (s.code, 10);
            if (std::abs (l - s.l) > 1.0e-4f || std::abs (r - s.r) > 1.0e-4f)
                wrong.add (juce::String (s.code).upToFirstOccurrenceOf ("\n", false, false) + " = " + juce::String (l, 4) + " / " + juce::String (r, 4) + " " + script::Compiler::compile (s.code).error);
        }
        check ("Code : calculs, conditions, boucles, fonctions, memoire", wrong.isEmpty(), wrong.isEmpty() ? juce::String ((int) sums.size()) + " programmes" : wrong.joinIntoString (" ; "));

        // erreurs expliquees, a la bonne ligne
        const std::vector<std::pair<const char*, int>> mistakes {
            { "left = 1\nright = zorg", 2 }, { "left = (1 + 2", 1 }, { "a = 1\nb = 2\nleft = lopass (a)", 3 }, { "left = tanh (1, 2)", 1 }, { "pi = 3", 1 }, { "x = 1", 1 },
            { "param a = 1, 5, 2", 1 }, { "param a = 1, 0, 5\na = 2", 2 }, { "param left = 1, 0, 2", 1 }, { "\n\nif (1) { left = 1", 3 }, { "left = \"abc", 1 }, { "left = 1 @ 2", 1 },
            { "repeat (100) { left = 1 }", 1 }, { "repeat (left) { left = 1 }", 1 }, { "return 3", 1 }, { "param f = 0, 0, 10, \"Hz\", \"F\", log", 1 }, { "choice c = 0, \"C\", \"seul\"", 1 },
            { "left = left right", 1 }, { "import os", 1 }, { "left = fopen (\"x\")", 1 } };
        juce::StringArray badErrors;
        for (auto& [code, line] : mistakes)
        {
            const auto p = script::Compiler::compile (code);
            if (p.ok || p.error.isEmpty() || p.errorLine != line)
                badErrors.add (juce::String (code).replaceCharacter ('\n', '|') + " -> " + juce::String (p.errorLine) + " " + p.error);
        }
        check ("Code : chaque faute est expliquee, a la bonne ligne", badErrors.isEmpty(), badErrors.isEmpty() ? juce::String ((int) mistakes.size()) + " fautes" : badErrors.joinIntoString (" ; "));

        // codes malveillants : refuses vite, sans bloquer
        {
            juce::String nested = "left = 1", calls = "function f0 (a) { return a }\n", deep = "left = " + juce::String::repeatedString ("(", 5000) + "1", hugeText;
            for (int i = 0; i < 12; ++i)
                nested = "repeat (64) { " + nested + " }";
            juce::String empty = "{ }";
            for (int i = 0; i < 20; ++i)
                empty = (i == 0 ? "repeat (64) " : "repeat (64) { ") + empty + (i == 0 ? "" : " }");
            for (int i = 1; i < 12; ++i)
                calls << "function f" << i << " (a) { return f" << (i - 1) << " (a) + f" << (i - 1) << " (a) + f" << (i - 1) << " (a) }\n";
            calls << "left = f11 (1)";
            juce::StringArray adds;
            for (int i = 0; i < 9000; ++i)
                adds.add ("a=" + juce::String (i));
            const std::vector<std::pair<const char*, juce::String>> evil {
                { "boucles imbriquees", nested }, { "boucles vides", empty }, { "fonctions en cascade", calls }, { "parentheses", deep }, { "recursion", "function f (a) { return f (a) }\nleft = f (1)" },
                { "signes moins", "left = " + juce::String::repeatedString ("-", 20000) + "1" }, { "memoire", "buffer b = 999999999\nleft = b[0]" },
                { "cent retards", "repeat (64) { left = delay (left, time * 1000) }" }, { "code enorme", juce::String::repeatedString ("left = left + 1\n", 3000) }, { "9000 lignes", adds.joinIntoString ("\n") } };
            juce::StringArray let;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            double slowest = 0.0;
            for (auto& [name, code] : evil)
            {
                const auto t1 = juce::Time::getMillisecondCounterHiRes();
                if (script::Compiler::compile (code).ok)
                    let.add (name);
                slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - t1);
            }
            check ("Code malveillant : boucles, recursion, memoire : refuse, et vite", let.isEmpty() && juce::Time::getMillisecondCounterHiRes() - t0 < 2000.0,
                   let.joinIntoString (", ") + " le plus long : " + juce::String (slowest, 1) + " ms");
        }

        // un calcul qui s'emballe ne sort jamais
        {
            ScriptModule m ("t", "code", "a = a * 1.5 + left\nleft = a\nright = a * a", false);
            m.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> b (2, 512);
            juce::MidiBuffer midi;
            bool fine = m.program().ok;
            for (int k = 0; k < 50; ++k)
            {
                for (int i = 0; i < 512; ++i) { b.setSample (0, i, 0.5f); b.setSample (1, i, 0.5f); }
                m.processBlock (b, midi);
                for (int i = 0; i < 512; ++i)
                    fine = fine && std::isfinite (b.getSample (0, i)) && std::isfinite (b.getSample (1, i));
            }
            check ("Code : un calcul qui s'emballe repart de zero, jamais de son invalide", fine, "");
        }

        // ---- chaque brique
        const auto keep = currentLanguage();
        juce::StringArray broken, silent, heavy, texts;
        std::set<juce::String> ids;
        double worst = 0.0;
        juce::String worstName;
        int maxCostSeen = 0;
        for (auto& b : scriptBricks())
        {
            const juce::String id (b.id), code = juce::String::fromUTF8 (b.code);
            const auto p = script::Compiler::compile (code);
            if (! ids.insert (id).second || ! p.ok || p.params.empty())
            {
                broken.add (id + " ligne " + juce::String (p.errorLine) + " " + p.error);
                continue;
            }
            maxCostSeen = juce::jmax (maxCostSeen, programCost (p));
            if (programCost (p) > 8)
                heavy.add (id + " " + juce::String (programCost (p)));
            if (findLibraryIcon (b.icon) == nullptr)
                texts.add (id + " sans icone");
            currentLanguage() = Language::english;
            for (auto* s : { b.name, b.help })
                if (englishTable().count (s) == 0)
                    texts.add (id + " sans texte anglais");
            for (auto lang : { Language::english, Language::french })
            {
                currentLanguage() = lang;
                const auto readable = script::Compiler::compile (readableCode (b));
                if (! readable.ok || readable.params.size() != p.params.size() || readable.weight != p.weight)
                    broken.add (id + " (code lisible) " + readable.error);
            }

            // reglages de depart, tous au minimum, tous au maximum, puis au hasard : le son reste valable et raisonnable
            juce::Random rnd (5);
            for (int setting = 0; setting < 6; ++setting)
            {
                auto m = makeBlock (id);
                for (auto* prm : m->getParameters())
                    if (setting > 0)
                        prm->setValue (setting == 1 ? 0.0f : (setting == 2 ? 1.0f : rnd.nextFloat()));
                m->prepareToPlay (sr, 480);
                juce::AudioBuffer<float> a (2, 480);
                juce::MidiBuffer midi;
                float top = 0.0f;
                bool valid = true;
                const auto t1 = juce::Time::getMillisecondCounterHiRes();
                for (int k = 0; k < 100; ++k)
                {
                    for (int i = 0; i < 480; ++i)
                    {
                        const double t = (k * 480 + i) / sr;
                        const float env = 0.55f + 0.45f * (float) std::sin (t * 12.0);
                        a.setSample (0, i, env * (0.35f * (float) std::sin (t * 1382.0) + 0.15f * (float) std::sin (t * 9000.0)) + 0.02f * (rnd.nextFloat() - 0.5f));
                        a.setSample (1, i, env * 0.4f * (float) std::sin (t * 700.0));
                    }
                    m->processBlock (a, midi);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 480; ++i)
                            valid = valid && std::isfinite (a.getSample (c, i));
                    top = juce::jmax (top, a.getMagnitude (0, 480));
                }
                const double spent = (juce::Time::getMillisecondCounterHiRes() - t1) / (100.0 * 480.0 / sr * 1000.0) * 100.0;
                if (setting == 0 && spent > worst) { worst = spent; worstName = id; }
                if (! valid || top > 40.0f)
                    broken.add (id + " instable (" + juce::String (setting) + ") " + juce::String (top, 1));
                if (setting == 0 && (top < 0.02f || top > 2.5f))
                    silent.add (id + " " + juce::String (top, 3));
            }
        }
        currentLanguage() = keep;
        check ("Briques : les " + juce::String ((int) scriptBricks().size()) + " fonctionnent, a tous les reglages", broken.isEmpty(), broken.joinIntoString (" ; "));
        check ("Briques : un volume normal aux reglages de depart", silent.isEmpty(), silent.joinIntoString (" ; "));
        check ("Briques : legeres pour l'ordinateur", heavy.isEmpty() && worst < 25.0, heavy.joinIntoString (", ") + " la plus lourde : " + worstName + " " + juce::String (worst, 2) + " % d'un coeur, cout max " + juce::String (maxCostSeen));
        check ("Briques : une icone et un texte anglais pour chacune", texts.isEmpty(), texts.joinIntoString (" ; "));

        // quelques briques font vraiment ce qu'elles annoncent
        {
            auto level = [&] (const char* id, double freq, std::initializer_list<std::pair<const char*, float>> settings, double measure)
            {
                auto m = makeBlock (id);
                for (auto& [name, v] : settings)
                    if (auto* p = findParam (*m, name))
                        p->setValueNotifyingHost (p->convertTo0to1 (v));
                m->prepareToPlay (sr, 480);
                juce::MidiBuffer midi;
                double re = 0.0, im = 0.0;
                int n = 0;
                juce::AudioBuffer<float> a (2, 480);
                for (int k = 0; k < 200; ++k)
                {
                    for (int i = 0; i < 480; ++i)
                        for (int c = 0; c < 2; ++c)
                            a.setSample (c, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * freq * (k * 480 + i) / sr));
                    m->processBlock (a, midi);
                    for (int i = 0; i < 480 && k >= 100; ++i, ++n)
                    {
                        const double w = juce::MathConstants<double>::twoPi * measure * (k * 480 + i) / sr;
                        re += a.getSample (0, i) * std::cos (w);
                        im += a.getSample (0, i) * std::sin (w);
                    }
                }
                return (float) juce::Decibels::gainToDecibels (2.0 * std::sqrt (re * re + im * im) / n / 0.5);
            };
            const float lowPass = level ("fx:lowpass", 100.0, { { "freq", 1000.0f } }, 100.0), lowStop = level ("fx:lowpass", 8000.0, { { "freq", 1000.0f } }, 8000.0);
            const float highStop = level ("fx:highpass", 50.0, { { "freq", 500.0f } }, 50.0), bell = level ("fx:bell", 1000.0, { { "freq", 1000.0f }, { "boost", 6.0f } }, 1000.0);
            const float hum = level ("fx:notch", 50.0, { { "freq", 50.0f } }, 50.0), shelf = level ("fx:tilt", 60.0, { { "tilt", 0.0f }, { "bass", 6.0f } }, 60.0);
            const float shelfHigh = level ("fx:tilt", 12000.0, { { "tilt", 0.0f }, { "air", -6.0f } }, 12000.0);
            float octave = -100.0f;                         // la note obtenue peut s'ecarter de quelques Hz
            for (double f = 870.0; f <= 890.0; f += 1.0)
                octave = juce::jmax (octave, level ("fx:pitch", 440.0, { { "shift", 12.0f } }, f));
            check ("Briques : filtres, cloche, plateaux et hauteur font ce qu'ils annoncent",
                   std::abs (lowPass) < 0.5f && lowStop < -50.0f && highStop < -50.0f && std::abs (bell - 6.0f) < 0.3f && hum < -30.0f && std::abs (shelf - 6.0f) < 0.5f && std::abs (shelfHigh + 6.0f) < 0.5f && octave > -6.0f,
                   juce::StringArray { juce::String (lowPass, 1), juce::String (lowStop, 1), juce::String (highStop, 1), juce::String (bell, 1), juce::String (hum, 1), juce::String (shelf, 1), juce::String (shelfHigh, 1), juce::String (octave, 1) }.joinIntoString (" / "));
        }

        // code abime au hasard : jamais de plantage
        {
            juce::Random rnd (99);
            int kept = 0;
            for (int k = 0; k < 1500; ++k)
            {
                auto code = juce::String::fromUTF8 (scriptBricks()[(size_t) k % scriptBricks().size()].code);
                for (int j = 0; j < 1 + k % 4; ++j)
                {
                    const int at = rnd.nextInt (code.length());
                    code = code.replaceSection (at, rnd.nextInt (6), juce::String::charToString ((juce::juce_wchar) "(){}[]+-*/=,;?:\"0123456789.xyabc\n #"[rnd.nextInt (36)]));
                }
                ScriptModule m ("t", "code", code, false);
                if (! m.program().ok)
                    continue;
                ++kept;
                m.prepareToPlay (sr, 64);
                juce::AudioBuffer<float> b (2, 64);
                b.clear();
                b.setSample (0, 3, 1.0f);
                juce::MidiBuffer midi;
                m.processBlock (b, midi);
                m.processBlock (b, midi);
            }
            check ("Code : 1500 programmes abimes au hasard, aucun plantage", true, juce::String (kept) + " encore valables, joues sans probleme");
        }
    }

    // ---- Modules crees a partir de rien
    {
        auto sound = [&] (juce::AudioProcessor& m)
        {
            m.setPlayConfigDetails (2, 2, sr, 480);
            m.prepareToPlay (sr, 480);
            juce::AudioBuffer<float> a (2, 480);
            juce::MidiBuffer midi;
            std::vector<float> all;
            for (int k = 0; k < 60; ++k)
            {
                for (int i = 0; i < 480; ++i)
                {
                    const double t = (k * 480 + i) / sr;
                    a.setSample (0, i, 0.3f * (float) std::sin (t * 1382.0));
                    a.setSample (1, i, 0.2f * (float) std::sin (t * 4021.0));
                }
                m.processBlock (a, midi);
                for (int c = 0; c < 2; ++c)
                    all.insert (all.end(), a.getReadPointer (c), a.getReadPointer (c) + 480);
            }
            return all;
        };
        auto gap = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            float d = a.size() == b.size() ? 0.0f : 1000.0f;
            for (size_t i = 0; i < juce::jmin (a.size(), b.size()); ++i)
                d = juce::jmax (d, std::abs (a[i] - b[i]));
            return d;
        };
        auto kinds = [] (const CreatorModel& m) { juce::StringArray s; for (auto& b : m.module.blocks) s.add (b.kind); return s.joinIntoString (" "); };

        juce::String e;
        CreatorModel model { PbModule() };
        bool added = true;
        for (auto* k : { "fx:fuzz", "gain", "fx:echo", "eq8" })
            added = added && model.addBlock (k, {}, e);
        for (auto& r : model.rows)
            if (r.block == 0 && r.param->paramID == "drive")
                r.current = r.param->convertTo0to1 (12.0f);
        const int shown = model.numControls();
        model.moveBlock (0, 1);
        const auto order = kinds (model);
        const bool followed = std::any_of (model.rows.begin(), model.rows.end(), [] (const CreatorModel::Row& r) { return r.block == 1 && r.param->paramID == "drive" && r.mode == CreatorModel::own && std::abs (r.param->convertFrom0to1 (r.current) - 12.0f) < 0.1f; });
        model.removeBlock (2);
        check ("Creation : ajouter, deplacer et retirer des briques garde les reglages", added && shown == 7 && order == "gain fx:fuzz fx:echo eq8" && followed && kinds (model) == "gain fx:fuzz eq8" && isChain (model.module),
               juce::String (shown) + " boutons ; " + order + " ; " + kinds (model));

        // la chaine sonne comme les briques l'une apres l'autre
        model.removeBlock (2);
        model.module.name = "Deux briques";
        const auto built = model.build();
        const auto read = readModuleText (writeModuleText (built));
        CommunityModule whole (built);
        const auto one = sound (whole);
        std::vector<float> two;
        {
            Graph g;
            auto a = makeBlock ("gain"), b = makeBlock ("fx:fuzz");
            if (auto* p = findParam (*b, "drive")) p->setValueNotifyingHost (p->convertTo0to1 (12.0f));
            g.setPlayConfigDetails (2, 2, sr, 480);
            auto na = g.addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioInputNode)), nz = g.addNode (std::make_unique<Graph::AudioGraphIOProcessor> (Graph::AudioGraphIOProcessor::audioOutputNode));
            auto n1 = g.addNode (std::move (a)), n2 = g.addNode (std::move (b));
            link (g, na, n1); link (g, n1, n2); link (g, n2, nz);
            two = sound (g);
        }
        check ("Creation : le module sonne comme ses briques l'une apres l'autre", read.ok && gap (one, two) < 1.0e-4f, read.error + " ecart " + juce::String (gap (one, two), 6));

        // du code : les reglages qui existent encore gardent leur valeur
        const bool coded = model.addBlock ("code", CodePage::starter(), e);
        const int at = (int) model.module.blocks.size() - 1;
        for (auto& r : model.rows)
            if (r.block == at && r.param->paramID == "wet")
                r.current = 0.25f;
        model.setCode (at, "// Le mien\nparam wet = 50, 0, 100, \"%\", \"Dosage\"\nparam plus = 1, 0, 2\nchannel { x = x * plus * wet / 100 }");
        bool kept = false, fresh = false, old = false;
        for (auto& r : model.rows)
            if (r.block == at)
            {
                kept = kept || (r.param->paramID == "wet" && std::abs (r.current - 0.25f) < 0.001f && r.mode == CreatorModel::own);
                fresh = fresh || (r.param->paramID == "plus" && r.mode == CreatorModel::own);
                old = old || r.param->paramID == "drive";
            }
        const auto withCode = readModuleText (writeModuleText (model.build()));
        check ("Creation : changer le code garde les reglages communs et montre les nouveaux", coded && kept && fresh && ! old && withCode.ok && withCode.module.blocks.back().code.startsWith ("// Le mien")
                   && blockName ("code", withCode.module.blocks.back().code) == "Le mien", withCode.error);

        // trop de briques : refus explique
        CreatorModel full { PbModule() };
        juce::String why;
        int n = 0;
        while (n < 60 && full.addBlock ("fx:vowel", {}, why))
            ++n;
        check ("Creation : un module plein refuse une brique de plus, avec une explication", n > 3 && n <= pbm::maxBlocks && why.isNotEmpty() && readModuleText (writeModuleText ([&] { auto m = full.build(); m.name = "x"; return m; }())).ok,
               juce::String (n) + " briques");

        // fichiers pieges avec du code
        {
            auto file = [] (const juce::String& block)
            {
                return "{\"format\":\"patchbay-module\",\"version\":1,\"name\":\"X\",\"sound\":{\"blocks\":[" + block + "],\"cables\":[[-1,0,0,0],[0,0,-1,0]]}}";
            };
            const auto memory = juce::StringArray { file ("{\"kind\":\"code\",\"code\":\"buffer b = 2000000\\nleft = b[0]\"},{\"kind\":\"code\",\"code\":\"buffer b = 2000000\\nleft = b[0]\"}") };
            const bool refused = ! readModuleText (file ("{\"kind\":\"code\"}")).ok && ! readModuleText (file ("{\"kind\":\"code\",\"code\":\"left = \"}")).ok && ! readModuleText (file ("{\"kind\":\"code\",\"code\":7}")).ok
                                 && ! readModuleText (file ("{\"kind\":\"fx:inconnu\"}")).ok && ! readModuleText (memory[0]).ok
                                 && ! readModuleText (file ("{\"kind\":\"code\",\"code\":\"repeat (64) { repeat (64) { left = tanh (left) } }\"}")).ok;
            const auto good = readModuleText (file ("{\"kind\":\"code\",\"code\":\"left = left * 0.5\"}"));
            check ("Fichiers pieges : code absent, faux, trop lourd ou trop gourmand : refuse ; code correct : accepte", refused && good.ok, good.error);
        }

        // une brique sortie d'un module, puis reprise dans un autre
        {
            Graph g;
            g.enableAllBuses();
            auto in = g.addNode (std::make_unique<InputModule>());
            auto mid = g.addNode (std::make_unique<CommunityModule> (built));
            auto out = g.addNode (std::make_unique<OutputModule>());
            link (g, in, mid); link (g, mid, out);
            const bool open = explodeModule (g, mid->nodeID);
            std::vector<Graph::NodeID> all;
            CommunityModule* alone = nullptr;
            Graph::NodeID aloneId;
            for (int i = 0; i < g.getNumNodes(); ++i)
            {
                all.push_back (g.getNode (i)->nodeID);
                if (auto* c = dynamic_cast<CommunityModule*> (g.getNode (i)->getProcessor())) { alone = c; aloneId = g.getNode (i)->nodeID; }
            }
            const bool single = alone != nullptr && asSingleBlock (*alone).has_value() && alone->definition().controls.size() == 5 && ! explodeModule (g, aloneId);
            auto again = extractModule (g, all);
            again.module.name = "Deux briques";
            CommunityModule rebuilt (again.module);
            check ("Creation : ouvert en boites, une brique reste utilisable et peut etre reprise dans un module", open && g.getNumNodes() == 4 && single && again.ok && again.module.blocks.size() == 2 && gap (one, sound (rebuilt)) < 1.0e-4f, again.error);
        }

        // la fenetre, comme un utilisateur : briques, puis code, puis enregistrer
        {
            ModuleCreatorContent w { CreatorRequest() };
            w.setSize (1080, 760);
            int saves = 0, tries = 0;
            PbModule result;
            w.onSave = [&] (const PbModule& m, bool, juce::String&) { ++saves; result = m; return true; };
            w.onTry = [&] (const PbModule&) { ++tries; };
            w.save();
            const bool emptyRefused = saves == 0 && w.getMessage().isNotEmpty() && ! w.isDirty();
            w.addBrick ("fx:robot");
            w.addBrick ("reverb");
            w.addCode();
            w.settle();
            const bool three = kinds (w.getModel()) == "fx:robot reverb code" && w.getCode().currentBlock() == 2 && w.isDirty();
            w.getCode().setText ("left = oups (");
            w.getModel().module.name = "Fenetre";
            w.save();
            const bool wrongRefused = saves == 0 && w.getCode().hasError() && w.getMessage().isNotEmpty();
            w.getCode().setText ("// Moitie\nparam g = 50, 0, 100, \"%\", \"G\"\nchannel { x = x * g / 100 }");
            w.settle();
            w.getCode().showBlock (0);                                                 // le code d'une brique, modifie, devient du code
            const bool brickText = w.getCode().getText().contains ("carrier");
            w.getCode().setText (w.getCode().getText().replace ("1.5", "1.2"));
            w.settle();
            const bool converted = kinds (w.getModel()) == "code reverb code" && blockName ("code", w.getModel().module.blocks[0].code) == fr ("Robot");
            for (int p = ModuleCreatorContent::numPages; --p >= 0;)
                w.showPage (p);
            w.getSound().onMove (2, 1);
            w.getSound().onRemove (0);
            w.settle();
            const bool moved = kinds (w.getModel()) == "code reverb" && w.getCode().hasError() == false;
            w.tryIt();
            w.save();
            const auto r = readModuleText (writeModuleText (result));
            check ("Fenetre de creation : vide refuse, briques, code faux refuse, code corrige, enregistre", emptyRefused && three && wrongRefused && brickText && converted && moved && tries == 1 && saves == 1 && r.ok && ! w.isDirty(),
                   juce::StringArray { emptyRefused ? "" : "vide", three ? "" : "trois", wrongRefused ? "" : "faux", brickText ? "" : "texte", converted ? "" : "converti", moved ? "" : "deplace " + kinds (w.getModel()) }.joinIntoString (" ") + r.error + w.getMessage());

            auto& pick = w.getPicker();
            const int all = pick.numShown();
            pick.setGroup (3);
            const int movement = pick.numShown();
            pick.setSearch (fr ("Robot"));
            check ("Fenetre de creation : catalogue de briques, rubriques et recherche, beaucoup d'icones", all == (int) scriptBricks().size() + 18 && movement >= 8 && pick.numShown() >= 1 && pick.numShown() < 6 && w.getLook().numIcons() > 110,
                   juce::String (all) + " briques, " + juce::String (movement) + " en mouvement, " + juce::String (w.getLook().numIcons()) + " icones");
        }

        // apparence : tous les styles, tailles et ecrans
        {
            juce::StringArray bad;
            for (int style = 0; style < 3; ++style)
                for (int face = 0; face < 3; ++face)
                    for (int screen = 0; screen < 4; ++screen)
                    {
                        auto m = built;
                        m.style = style; m.face = face; m.screen = screen; m.size = (face + screen) % 3;
                        const auto r = readModuleText (writeModuleText (m));
                        CommunityModule c (r.ok ? r.module : m);
                        auto p = c.createPanel();
                        p->setMetrics (22, 12.0f);
                        const int w = c.preferredBodyWidth (230);
                        p->setSize (w, p->heightForWidth (w));
                        const auto image = p->createComponentSnapshot (p->getLocalBounds());
                        if (! r.ok || r.module.style != style || r.module.face != face || r.module.screen != screen || r.module.size != m.size || p->getHeight() < 22 || ! image.isValid())
                            bad.add (juce::String (style) + juce::String (face) + juce::String (screen));
                    }
            check ("Creation : 36 apparences enregistrees, relues et dessinees", bad.isEmpty(), bad.joinIntoString (" "));
        }

        // deux dossiers : les miens, et ceux des autres
        {
            auto& lib = PbLibrary::get();
            const auto realFolder = lib.folder;
            lib.folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pb-selftest-folders");
            lib.folder.deleteRecursively();
            auto other = built;
            other.name = "Recu";
            const bool ok = lib.install (writeModuleText (built), e) && lib.install (writeModuleText (other), e, {}, nullptr, true);
            const auto keep = currentLanguage();
            currentLanguage() = Language::french;
            LibraryPanel left;
            left.setSize (216, 900);
            const auto rows = left.describeRows();
            lib.folder.deleteRecursively();
            lib.reload();
            left.refreshPlugins();
            const auto none = left.describeRows();
            currentLanguage() = keep;
            const int mine = rows.indexOf ("[Mes modules] 1"), shop = rows.indexOf (juce::String (juce::CharPointer_UTF8 ("[Boutique et partagés] 1")));
            check ("Panneau de gauche : un dossier pour mes modules, un autre pour la boutique et les modules recus",
                   ok && mine >= 0 && rows[mine + 1] == "Deux briques" && shop == mine + 2 && rows[shop + 1] == "Recu" && none.contains ("[Mes modules] 0") && ! none.contains ("Recu"), rows.joinIntoString (", "));
            lib.folder = realFolder;
            lib.reload();
        }
    }

    // ---- Boutons ronds des petits modules
    {
        const juce::StringArray round { "input", "output", "vbanin", "vbanout", "gain", "eq3", "stereo", "denoise", "sat", "delay", "exciter", "xfeed" },
                                lines { "deess", "reverb", "chorus", "phaser", "mbcomp", "comp", "gate", "limiter", "bassctl" };
        juce::StringArray bad;
        std::function<void (juce::Component&, int&, int&)> count = [&] (juce::Component& c, int& rotary, int& straight)
        {
            for (auto* k : c.getChildren())
                if (auto* s = dynamic_cast<juce::Slider*> (k))
                    ++(s->isRotary() ? rotary : straight);
                else
                    count (*k, rotary, straight);
        };
        for (auto& info : catalogue())
        {
            const juce::String id (info.id);
            auto m = info.create();
            auto p = m->createPanel();
            int r = 0, s = 0;
            count (*p, r, s);
            if ((round.contains (id) && (r == 0 || s > 0)) || (lines.contains (id) && r > 0))
                bad.add (id + " " + juce::String (r) + " ronds, " + juce::String (s) + " curseurs");

            // toutes les tailles, et une boite retrecie ou elargie : rien ne deborde, rien ne se recouvre
            if (! round.contains (id) && id != "sysvol")
                continue;
            for (auto& size : allMetrics())
                for (int w : { 134, m->preferredBodyWidth (size.bodyW) - 16, 500 })
                {
                    p->setMetrics (size.rowH, size.font);
                    p->setSize (w, p->heightForWidth (w));
                    auto* inside = p.get();
                    for (auto* k : p->getChildren())
                        if (auto* pp = dynamic_cast<ParameterPanel*> (k))
                            inside = pp;
                    const auto& kids = inside->getChildren();
                    for (int a = 0; a < kids.size(); ++a)
                    {
                        const auto ra = kids[a]->getBounds();
                        if (! inside->getLocalBounds().contains (ra) || ra.getWidth() < 20 || ra.getHeight() < 10)
                            bad.add (id + " deborde a " + juce::String (w) + " : " + ra.toString());
                        for (int b = a + 1; b < kids.size(); ++b)
                            if (ra.intersects (kids[b]->getBounds()))
                                bad.add (id + " se recouvre a " + juce::String (w));
                    }
                }
        }
        check ("Boutons ronds : sur les petits modules seulement, sans rien qui deborde", bad.isEmpty(), bad.isEmpty() ? juce::String (round.size()) + " modules" : bad.joinIntoString (" ; "));

        // les boites Entree et Sortie n'ont pas grandi : les circuits deja ranges restent ranges
        InputModule in;
        ParameterPanel panel (in);
        panel.setMetrics (22, 12.0f);
        juce::Slider* knob = nullptr;
        for (auto* k : panel.getChildren())
            if (auto* s = dynamic_cast<juce::Slider*> (k)) knob = s;
        if (knob != nullptr)
            knob->setValue (-9.0, juce::sendNotificationSync);
        check ("Boutons ronds : l'Entree garde sa taille et le bouton regle bien le gain", panel.heightForWidth (214) == 66 && std::abs (in.gainDb->get() + 9.0f) < 0.05f && knob->getTextFromValue (-9.0) == "-9.0 dB", juce::String (panel.heightForWidth (214)) + " px");
    }

    // ---- Volume systeme (avec un faux PC : le vrai volume n'est jamais touche)
    {
        const auto before = volumeBackendFactory();
        volumeBackendFactory() = [] { return std::make_unique<FakeVolume>(); };
        auto& pc = FakeVolume::pc();
        pc.volume = 0.30f; pc.muted = false; pc.plugged = true; pc.writes = 0;
        auto until = [] (std::function<bool()> done) { for (int i = 0; i < 250 && ! done(); ++i) juce::Thread::sleep (10); return done(); };

        Graph g;
        ViewState view;
        auto n = g.addNode (std::make_unique<SystemVolumeModule>());
        auto& m = *dynamic_cast<SystemVolumeModule*> (n->getProcessor());
        auto panel = m.createPanel();
        auto& p = *dynamic_cast<SystemVolumePanel*> (panel.get());
        const bool seen = until ([&] { p.refresh(); return p.knob.getValue() == 30.0; });
        const bool quiet = pc.writes == 0;                                          // afficher ne change rien
        p.knob.setValue (62.0, juce::sendNotificationSync);
        const bool turned = until ([&] { return std::abs (pc.volume - 0.62f) < 0.001f; });
        p.mute.onClick();
        const bool cutNow = until ([&] { return pc.muted.load(); }) && p.mute.getToggleState();
        p.mute.onClick();
        const bool backOn = until ([&] { return ! pc.muted.load(); });
        juce::Thread::sleep (250);
        pc.volume = 0.11f;                                                          // changement fait ailleurs dans Windows
        const bool followed = until ([&] { p.refresh(); return p.knob.getValue() == 11.0; });
        const bool showsLevel = until ([&] { return m.level[0].load() > 0.3f && m.level[1].load() > 0.2f; });
        check ("Volume systeme : suit Windows, regle le volume, coupe et remet le son", seen && quiet && turned && cutNow && backOn && followed && showsLevel,
               juce::String (pc.volume.load(), 2) + " / " + juce::StringArray { seen ? "" : "vu", quiet ? "" : "muet", turned ? "" : "tourne", cutNow ? "" : "coupe", backOn ? "" : "remis", followed ? "" : "suivi", showsLevel ? "" : "niveau" }.joinIntoString (" "));

        const int writes = pc.writes;
        auto xml = saveCircuit (g, view);
        Graph other;
        const bool loaded = loadCircuit (other, *xml, view) && other.getNumNodes() == 1;
        auto* copy = loaded ? dynamic_cast<SystemVolumeModule*> (other.getNode (0)->getProcessor()) : nullptr;
        auto copyPanel = copy != nullptr ? copy->createPanel() : nullptr;
        const bool alive = copy != nullptr && until ([&] { return copy->present.load(); });
        check ("Volume systeme : ouvrir un circuit ne change jamais le volume du PC", alive && pc.writes == writes && ! xml->toString().contains ("0.11"), juce::String (pc.writes - writes) + " ecriture");
        check ("Volume systeme : pas de prise, et le son du circuit n'est pas gene", m.getTotalNumInputChannels() == 0 && m.getTotalNumOutputChannels() == 0 && ! isAllowedBlock ("sysvol"), "");

        pc.plugged = false;
        const bool gone = until ([&] { p.refresh(); return ! p.knob.isEnabled(); });
        p.knob.setValue (90.0, juce::sendNotificationSync);
        juce::Thread::sleep (60);
        pc.plugged = true;
        m.setDevice ("absent");
        juce::Thread::sleep (60);
        const bool absent = ! m.present.load();
        m.setDevice ("Casque");
        const bool again = until ([&] { return m.present.load(); });
        check ("Volume systeme : appareil debranche puis rebranche, sans saut de volume", gone && absent && again && std::abs (pc.volume - 0.11f) < 0.001f, juce::String (pc.volume.load(), 2));
        copyPanel.reset();
        panel.reset();
        g.clear();
        other.clear();
        volumeBackendFactory() = before;
    }

    runShopTests ([&check] (const juce::String& n, bool ok, const juce::String& d) { check (n, ok, d); });

    // ---- Menu du clic droit : des dossiers, ouverts au survol et refermes en sortant
    {
        juce::PopupMenu menu;
        fillAddMenu (menu, 1, communityIndexBase + 1, pluginIndexBase + 1);
        int folders = 0, loose = 0, modules = 0;
        std::set<int> ids;
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            auto& item = it.getItem();
            if (item.subMenu == nullptr) { loose += item.isSeparator ? 0 : 1; continue; }
            ++folders;
            for (juce::PopupMenu::MenuItemIterator in (*item.subMenu); in.next();)
                if (in.getItem().itemID > 0 && in.getItem().itemID <= (int) catalogue().size() && in.getItem().image != nullptr)
                {
                    ++modules;
                    ids.insert (in.getItem().itemID);
                }
        }
        check ("Clic droit : tous les modules sont dans des dossiers", loose == 0 && folders >= numCategories + 1 && modules == (int) catalogue().size() && ids.size() == catalogue().size(),
               juce::String (folders) + " dossiers, " + juce::String (modules) + " modules");

        // vrais menus JUCE, dans un cadre qui n'est pas a l'ecran
        juce::Component frame;
        frame.setSize (900, 700);
        const auto before = MenuAutoClose::openMenus().size();
        menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (&frame), [] (int) {});
        auto* root = juce::Component::getCurrentlyModalComponent();
        const juce::KeyPress down (juce::KeyPress::downKey), right (juce::KeyPress::rightKey);
        auto opened = [&] { return MenuAutoClose::openMenus().size() - before; };
        root->keyPressed (down);
        root->keyPressed (right);
        const bool one = opened() == 2;
        MenuAutoClose closer;
        closer.step (false, 1000);
        closer.step (false, 5000);
        const bool keyboard = opened() == 2;                                  // ouvert au clavier, souris ailleurs : reste ouvert
        closer.step (true, 5100);
        closer.step (false, 5200);
        const bool patient = opened() == 2;                                   // sortie tres breve : reste ouvert
        closer.step (false, 5100 + MenuAutoClose::delayMs);
        const bool closed = opened() == 1 && root->isVisible() && juce::Component::getCurrentlyModalComponent() == root;
        root->keyPressed (right);
        const bool again = opened() == 2;
        closer.step (true, 6000);
        closer.step (false, 7000);
        const bool closedAgain = opened() == 1;
        root->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check ("Clic droit : un dossier se referme quand la souris sort, et peut se rouvrir", one && keyboard && patient && closed && again && closedAgain && opened() == 0,
               juce::StringArray { one ? "" : "ouvrir", keyboard ? "" : "clavier", patient ? "" : "delai", closed ? "" : "fermer", again ? "" : "rouvrir", closedAgain ? "" : "refermer" }.joinIntoString (" "));
    }

    report << (allOk ? "\nTOUS LES TESTS SONT PASSES\n" : "\nDES TESTS ONT ECHOUE\n");
    return allOk;
}

} // namespace pb

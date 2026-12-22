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
               closedFolders == numCategories && closedModules == 0 && openModules == numModules && same && found,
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

    report << (allOk ? "\nTOUS LES TESTS SONT PASSES\n" : "\nDES TESTS ONT ECHOUE\n");
    return allOk;
}

} // namespace pb

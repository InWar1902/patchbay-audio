#pragma once

#include "Catalogue.h"
#include <array>
#include <cstring>
#include <initializer_list>

// Prereglages d'usine de chaque module (menu "..." dans l'en-tete du module).
// Un prereglage = une liste (identifiant du reglage, valeur). Tout ce qui n'est pas cite revient a sa valeur par defaut,
// sauf le choix de canaux des modules Entree / Sortie (on ne change jamais ce que l'utilisateur a branche).
// Les noms sont ecrits en francais et traduits par fr() (voir I18n.h).

namespace pb
{
struct PresetValue
{
    const char* id;
    float value;
};

struct Preset
{
    const char* name;
    std::vector<PresetValue> values;
};

// Identifiants des bandes : tableau statique (pas d'allocation, durees de vie fixes).
inline const char* bandId (int band, const char* what)
{
    static const char* const names[8][6] = {
        { "b1_on", "b1_freq", "b1_gain", "b1_q", "b1_slope", "b1_type" },
        { "b2_on", "b2_freq", "b2_gain", "b2_q", "b2_slope", "b2_type" },
        { "b3_on", "b3_freq", "b3_gain", "b3_q", "b3_slope", "b3_type" },
        { "b4_on", "b4_freq", "b4_gain", "b4_q", "b4_slope", "b4_type" },
        { "b5_on", "b5_freq", "b5_gain", "b5_q", "b5_slope", "b5_type" },
        { "b6_on", "b6_freq", "b6_gain", "b6_q", "b6_slope", "b6_type" },
        { "b7_on", "b7_freq", "b7_gain", "b7_q", "b7_slope", "b7_type" },
        { "b8_on", "b8_freq", "b8_gain", "b8_q", "b8_slope", "b8_type" } };
    const int k = std::strcmp (what, "on") == 0 ? 0 : std::strcmp (what, "freq") == 0 ? 1 : std::strcmp (what, "gain") == 0 ? 2
                : std::strcmp (what, "q") == 0 ? 3 : std::strcmp (what, "slope") == 0 ? 4 : 5;
    return names[band - 1][k];
}

// Ajoute une bande (active) a un prereglage d'EQ.
inline void addBand (std::vector<PresetValue>& v, int band, float freq, float gain, float q = -1.0f)
{
    v.push_back ({ bandId (band, "on"), 1.0f });
    v.push_back ({ bandId (band, "freq"), freq });
    v.push_back ({ bandId (band, "gain"), gain });
    if (q > 0.0f)
        v.push_back ({ bandId (band, "q"), q });
}

inline Preset eqPreset (const char* name, std::initializer_list<std::array<float, 4>> bands)
{
    Preset p { name, {} };
    for (auto& b : bands)        // { bande, frequence, gain, Q (0 = defaut) }
        addBand (p.values, (int) b[0], b[1], b[2], b[3]);
    return p;
}

inline const std::vector<Preset>& presetsFor (const juce::String& kind)
{
    static const std::vector<Preset> none;

    static const std::vector<Preset> eq8 {
        eqPreset ("Clarté de la voix",     { { 1, 90.0f, 0.0f, 0.0f }, { 3, 280.0f, -3.0f, 1.2f }, { 5, 3000.0f, 2.5f, 1.0f }, { 7, 10000.0f, 2.0f, 0.0f } }),
        eqPreset ("Présence de la voix",   { { 1, 80.0f, 0.0f, 0.0f }, { 3, 250.0f, -2.0f, 1.0f }, { 5, 4000.0f, 3.5f, 1.2f }, { 7, 9000.0f, 1.5f, 0.0f } }),
        eqPreset ("Voix chaude",           { { 1, 70.0f, 0.0f, 0.0f }, { 2, 140.0f, 2.5f, 0.0f }, { 5, 3500.0f, -1.5f, 1.0f }, { 8, 14000.0f, 0.0f, 0.0f } }),
        eqPreset ("Renforcer les graves",  { { 2, 100.0f, 5.0f, 0.0f } }),
        eqPreset ("Air / brillance",       { { 6, 6500.0f, 1.0f, 0.8f }, { 7, 11000.0f, 4.5f, 0.0f } }),
        eqPreset ("Couper les graves",     { { 1, 80.0f, 0.0f, 0.0f } }),
        eqPreset ("Retirer le flou (boue)", { { 1, 60.0f, 0.0f, 0.0f }, { 3, 250.0f, -4.0f, 1.2f } }),
        eqPreset ("Adoucir les aigus",     { { 5, 3500.0f, -2.5f, 1.5f }, { 6, 6500.0f, -2.0f, 1.2f }, { 8, 16000.0f, 0.0f, 0.0f } }),
        eqPreset ("Téléphone",             { { 1, 400.0f, 0.0f, 0.0f }, { 5, 1500.0f, 3.0f, 0.8f }, { 8, 3400.0f, 0.0f, 0.0f } }),
        eqPreset ("Son en V (loisir)",     { { 2, 90.0f, 4.0f, 0.0f }, { 4, 900.0f, -2.0f, 0.8f }, { 7, 9000.0f, 4.0f, 0.0f } }),
        eqPreset ("Micro de casque",       { { 1, 120.0f, 0.0f, 0.0f }, { 3, 350.0f, -3.0f, 1.0f }, { 5, 3200.0f, 3.0f, 1.0f }, { 7, 8000.0f, -2.0f, 0.0f } }),
        eqPreset ("Drums et basses en avant", { { 1, 30.0f, 0.0f, 0.0f }, { 2, 90.0f, 5.0f, 0.0f }, { 3, 250.0f, -2.0f, 1.2f },
                                                { 5, 4500.0f, 3.0f, 1.0f }, { 7, 10000.0f, 2.0f, 0.0f } })
    };

    static const std::vector<Preset> eq3 {
        { "Clarté de la voix",    { { "low", -2.0f }, { "mid", 3.0f }, { "midf", 2500.0f }, { "high", 3.0f } } },
        { "Présence de la voix",  { { "low", -3.0f }, { "mid", 4.0f }, { "midf", 3000.0f } } },
        { "Voix chaude",          { { "low", 3.0f }, { "high", -2.0f } } },
        { "Renforcer les graves", { { "low", 6.0f } } },
        { "Aigus brillants",      { { "high", 5.0f } } }
    };

    static const std::vector<Preset> comp {
        { "Voix douce",       { { "thr", -20.0f }, { "ratio", 2.5f }, { "atk", 15.0f }, { "rel", 200.0f }, { "knee", 10.0f }, { "makeup", 3.0f } } },
        { "Voix podcast",     { { "thr", -24.0f }, { "ratio", 4.0f }, { "atk", 8.0f }, { "rel", 120.0f }, { "knee", 6.0f }, { "makeup", 6.0f }, { "hpf", 80.0f } } },
        { "Collage musique",  { { "thr", -18.0f }, { "ratio", 2.0f }, { "atk", 30.0f }, { "rel", 200.0f }, { "knee", 12.0f }, { "makeup", 2.0f } } },
        { "Punch parallèle",  { { "thr", -30.0f }, { "ratio", 8.0f }, { "atk", 5.0f }, { "rel", 100.0f }, { "knee", 4.0f }, { "makeup", 8.0f }, { "mix", 40.0f } } },
        { "Contrôle fort",    { { "thr", -28.0f }, { "ratio", 10.0f }, { "atk", 3.0f }, { "rel", 80.0f }, { "knee", 3.0f }, { "makeup", 10.0f } } },
        { "Micro automatique", { { "thr", -22.0f }, { "ratio", 3.0f }, { "atk", 10.0f }, { "rel", 150.0f }, { "knee", 8.0f }, { "makeup", 4.0f }, { "hpf", 80.0f } } }
    };

    static const std::vector<Preset> limiter {
        { "Sécurité (−1 dB)",        { { "gain", 0.0f }, { "ceil", -1.0f }, { "rel", 100.0f } } },
        { "Sécurité casque (−3 dB)", { { "gain", 0.0f }, { "ceil", -3.0f }, { "rel", 100.0f } } },
        { "Voix en direct",          { { "gain", 3.0f }, { "ceil", -2.0f }, { "rel", 100.0f } } },
        { "Plus fort",               { { "gain", 6.0f }, { "ceil", -1.0f }, { "rel", 80.0f } } }
    };

    static const std::vector<Preset> gate {
        { "Voix au micro",    { { "thr", -48.0f }, { "range", 25.0f }, { "atk", 1.0f }, { "hold", 80.0f }, { "rel", 200.0f }, { "hyst", 4.0f }, { "hpf", 80.0f } } },
        { "Doux et naturel",  { { "thr", -55.0f }, { "range", 12.0f }, { "atk", 3.0f }, { "hold", 120.0f }, { "rel", 300.0f }, { "hyst", 3.0f } } },
        { "Coupure nette",    { { "thr", -45.0f }, { "range", 80.0f }, { "atk", 0.5f }, { "hold", 30.0f }, { "rel", 100.0f }, { "hyst", 5.0f } } },
        { "Bruit de clavier", { { "thr", -40.0f }, { "range", 40.0f }, { "atk", 1.0f }, { "hold", 60.0f }, { "rel", 150.0f }, { "hyst", 4.0f }, { "hpf", 150.0f } } },
        { "Micro peu sensible",      { { "thr", -38.0f }, { "range", 40.0f }, { "atk", 1.0f }, { "hold", 100.0f }, { "rel", 200.0f }, { "hyst", 5.0f }, { "hpf", 100.0f } } },
        { "Micro très sensible (voix douce)", { { "thr", -62.0f }, { "range", 10.0f }, { "atk", 2.0f }, { "hold", 150.0f }, { "rel", 350.0f }, { "hyst", 3.0f } } }
    };

    static const std::vector<Preset> gain {
        { "Silence", { { "gain", -60.0f } } },
        { "−12 dB",  { { "gain", -12.0f } } },
        { "−6 dB",   { { "gain", -6.0f } } },
        { "−3 dB",   { { "gain", -3.0f } } },
        { "+3 dB",   { { "gain", 3.0f } } },
        { "+6 dB",   { { "gain", 6.0f } } }
    };

    static const std::vector<Preset> input {
        { "Micro faible (+12 dB)",  { { "gain", 12.0f } } },
        { "Renfort micro (+6 dB)",  { { "gain", 6.0f } } },
        { "Baisser (−6 dB)",        { { "gain", -6.0f } } },
        { "Micro moins sensible (−10 dB)", { { "gain", -10.0f } } },
        { "Micro peu sensible (−18 dB)",   { { "gain", -18.0f } } }
    };

    static const std::vector<Preset> output {
        { "Sécurité (−12 dB)", { { "gain", -12.0f } } },
        { "Baisser (−6 dB)",   { { "gain", -6.0f } } },
        { "Silence",           { { "gain", -60.0f } } }
    };

    static const std::vector<Preset> deess {
        { "Voix d'homme",  { { "freq", 5500.0f }, { "width", 1.5f }, { "thr", -30.0f }, { "ratio", 4.0f }, { "max", 10.0f } } },
        { "Voix de femme", { { "freq", 7500.0f }, { "width", 1.5f }, { "thr", -30.0f }, { "ratio", 4.0f }, { "max", 10.0f } } },
        { "Discret",       { { "freq", 6500.0f }, { "width", 1.2f }, { "thr", -26.0f }, { "ratio", 3.0f }, { "max", 6.0f } } },
        { "Fort",          { { "freq", 6500.0f }, { "width", 1.5f }, { "thr", -36.0f }, { "ratio", 8.0f }, { "max", 16.0f } } }
    };

    static const std::vector<Preset> sat {
        { "Chaleur légère",  { { "drive", 4.0f }, { "type", 1.0f }, { "tone", 16000.0f }, { "mix", 60.0f } } },
        { "Son de lampe",    { { "drive", 10.0f }, { "type", 1.0f }, { "tone", 12000.0f }, { "mix", 80.0f }, { "out", -3.0f } } },
        { "Grain de bande",  { { "drive", 8.0f }, { "type", 0.0f }, { "tone", 9000.0f }, { "mix", 70.0f }, { "out", -2.0f } } },
        { "Distorsion forte", { { "drive", 22.0f }, { "type", 2.0f }, { "tone", 8000.0f }, { "mix", 100.0f }, { "out", -8.0f } } }
    };

    static const std::vector<Preset> delay {
        { "Écho slap",          { { "time", 110.0f }, { "fb", 12.0f }, { "damp", 8000.0f }, { "pp", 0.0f }, { "mix", 25.0f } } },
        { "Écho de voix",       { { "time", 300.0f }, { "fb", 25.0f }, { "damp", 4000.0f }, { "pp", 0.0f }, { "mix", 18.0f } } },
        { "Écho au tempo 120",  { { "time", 500.0f }, { "fb", 35.0f }, { "damp", 6000.0f }, { "pp", 0.0f }, { "mix", 30.0f } } },
        { "Ping-pong large",    { { "time", 375.0f }, { "fb", 45.0f }, { "damp", 5000.0f }, { "pp", 1.0f }, { "mix", 30.0f } } },
        { "Long et doux",       { { "time", 700.0f }, { "fb", 55.0f }, { "damp", 3500.0f }, { "pp", 0.0f }, { "mix", 25.0f } } }
    };

    static const std::vector<Preset> reverb {
        { "Petite pièce",     { { "size", 25.0f }, { "damp", 60.0f }, { "width", 80.0f }, { "pre", 5.0f }, { "mix", 18.0f } } },
        { "Studio voix",      { { "size", 35.0f }, { "damp", 55.0f }, { "width", 100.0f }, { "pre", 15.0f }, { "mix", 15.0f } } },
        { "Grande salle",     { { "size", 75.0f }, { "damp", 40.0f }, { "width", 100.0f }, { "pre", 25.0f }, { "mix", 28.0f } } },
        { "Cathédrale",       { { "size", 95.0f }, { "damp", 30.0f }, { "width", 100.0f }, { "pre", 40.0f }, { "mix", 35.0f } } },
        { "Plaque brillante", { { "size", 50.0f }, { "damp", 20.0f }, { "width", 100.0f }, { "pre", 10.0f }, { "mix", 25.0f } } }
    };

    static const std::vector<Preset> denoise {
        { "Léger",                    { { "force", 30.0f }, { "red", 10.0f }, { "smooth", 60.0f } } },
        { "Voix de micro",            { { "force", 55.0f }, { "red", 18.0f }, { "smooth", 50.0f } } },
        { "Ventilateur et souffle",   { { "force", 80.0f }, { "red", 28.0f }, { "smooth", 60.0f } } },
        { "Doux et naturel",          { { "force", 40.0f }, { "red", 12.0f }, { "smooth", 75.0f } } },
        { "Très fort (pièce bruyante)", { { "force", 100.0f }, { "red", 36.0f }, { "smooth", 40.0f } } }
    };

    static const std::vector<Preset> mbcomp {
        { "Drums et basses punchy", { { "xo1", 130.0f }, { "xo2", 3500.0f }, { "thrL", -24.0f }, { "ratL", 3.0f }, { "gainL", 3.0f },
                                      { "thrM", -20.0f }, { "ratM", 2.0f }, { "thrH", -22.0f }, { "ratH", 2.0f }, { "gainH", 1.5f },
                                      { "atk", 20.0f }, { "rel", 150.0f } } },
        { "Musique homogène",      { { "xo1", 120.0f }, { "xo2", 3500.0f }, { "thrL", -22.0f }, { "thrM", -22.0f }, { "thrH", -24.0f },
                                     { "ratL", 2.5f }, { "ratM", 2.5f }, { "ratH", 2.5f }, { "atk", 25.0f }, { "rel", 250.0f } } },
        { "Basses contrôlées",     { { "thrL", -26.0f }, { "ratL", 4.0f }, { "thrM", -6.0f }, { "ratM", 1.5f }, { "thrH", -6.0f }, { "ratH", 1.5f },
                                     { "atk", 30.0f }, { "rel", 200.0f } } },
        { "Aigus maîtrisés",       { { "thrL", -6.0f }, { "ratL", 1.5f }, { "thrM", -6.0f }, { "ratM", 1.5f }, { "thrH", -28.0f }, { "ratH", 4.0f },
                                     { "atk", 5.0f }, { "rel", 120.0f } } },
        { "Mastering doux",        { { "xo1", 100.0f }, { "xo2", 4000.0f }, { "thrL", -18.0f }, { "thrM", -18.0f }, { "thrH", -18.0f },
                                     { "ratL", 1.8f }, { "ratM", 1.8f }, { "ratH", 1.8f }, { "gainH", 1.0f }, { "atk", 35.0f }, { "rel", 300.0f } } },
        { "Voix de stream",        { { "xo1", 150.0f }, { "xo2", 4500.0f }, { "thrL", -26.0f }, { "ratL", 3.0f }, { "thrM", -22.0f }, { "ratM", 3.0f },
                                     { "thrH", -24.0f }, { "ratH", 3.5f }, { "atk", 10.0f }, { "rel", 150.0f } } }
    };

    static const std::vector<Preset> chorus {
        { "Chorus doux",   { { "rate", 0.6f }, { "depth", 35.0f }, { "delay", 14.0f }, { "mix", 40.0f } } },
        { "Chorus large",  { { "rate", 0.4f }, { "depth", 60.0f }, { "delay", 18.0f }, { "mix", 50.0f } } },
        { "Flanger",       { { "rate", 0.25f }, { "depth", 70.0f }, { "delay", 3.0f }, { "fb", 60.0f }, { "mix", 50.0f } } },
        { "Vibrato",       { { "rate", 5.0f }, { "depth", 40.0f }, { "delay", 8.0f }, { "width", 0.0f }, { "mix", 100.0f } } },
        { "Voix doublée",  { { "rate", 0.3f }, { "depth", 25.0f }, { "delay", 25.0f }, { "mix", 35.0f } } }
    };

    static const std::vector<Preset> phaser {
        { "Classique",        { { "rate", 0.5f }, { "depth", 80.0f }, { "centre", 1000.0f }, { "stages", 1.0f }, { "fb", 40.0f }, { "mix", 50.0f } } },
        { "Lent et profond",  { { "rate", 0.15f }, { "depth", 100.0f }, { "centre", 600.0f }, { "stages", 3.0f }, { "fb", 55.0f }, { "mix", 60.0f } } },
        { "Jet",              { { "rate", 0.3f }, { "depth", 100.0f }, { "centre", 1500.0f }, { "stages", 3.0f }, { "fb", 80.0f }, { "mix", 70.0f } } },
        { "Subtil",           { { "rate", 0.3f }, { "depth", 40.0f }, { "centre", 1200.0f }, { "stages", 0.0f }, { "fb", 20.0f }, { "mix", 35.0f } } }
    };

    static const std::vector<Preset> bassctl {
        { "Basses et drums en avant", { { "freq", 110.0f }, { "punch", 7.0f }, { "sustain", 0.0f }, { "peak", -4.0f } } },
        { "Basses nettes",        { { "freq", 120.0f }, { "punch", 4.0f }, { "sustain", -3.0f }, { "peak", -6.0f } } },
        { "Grosse caisse percutante", { { "freq", 100.0f }, { "punch", 6.0f }, { "sustain", -2.0f }, { "peak", -4.0f } } },
        { "Basses longues et rondes", { { "freq", 110.0f }, { "punch", 0.0f }, { "sustain", 5.0f }, { "peak", -6.0f } } },
        { "Moins de boum",        { { "freq", 140.0f }, { "punch", 1.0f }, { "sustain", -8.0f }, { "peak", -9.0f } } },
        { "Sécurité enceintes",   { { "freq", 150.0f }, { "peak", -12.0f } } }
    };

    static const std::vector<Preset> exciter {
        { "Air",                  { { "freq", 8000.0f }, { "amount", 30.0f }, { "drive", 10.0f } } },
        { "Clarté",               { { "freq", 4000.0f }, { "amount", 35.0f }, { "drive", 12.0f } } },
        { "Présence de la voix",  { { "freq", 3000.0f }, { "amount", 25.0f }, { "drive", 8.0f } } },
        { "Subtil",               { { "freq", 5000.0f }, { "amount", 15.0f }, { "drive", 8.0f } } }
    };

    static const std::vector<Preset> xfeed {
        { "Naturel",                 { { "amount", 50.0f }, { "freq", 700.0f }, { "delay", 0.3f } } },
        { "Léger",                   { { "amount", 30.0f }, { "freq", 800.0f }, { "delay", 0.25f } } },
        { "Fort",                    { { "amount", 75.0f }, { "freq", 600.0f }, { "delay", 0.35f } } },
        { "Jeux (garde la direction)", { { "amount", 25.0f }, { "freq", 900.0f }, { "delay", 0.2f } } }
    };

    static const std::vector<Preset> stereo {
        { "Mono (micro)",               { { "mono", 1.0f } } },
        { "Élargir",                    { { "width", 140.0f } } },
        { "Étroit",                     { { "width", 60.0f } } },
        { "Inverser gauche et droite",  { { "swap", 1.0f } } }
    };

    if (kind == "deess") return deess;
    if (kind == "sat") return sat;
    if (kind == "delay") return delay;
    if (kind == "reverb") return reverb;
    if (kind == "stereo") return stereo;
    if (kind == "denoise") return denoise;
    if (kind == "mbcomp") return mbcomp;
    if (kind == "chorus") return chorus;
    if (kind == "phaser") return phaser;
    if (kind == "bassctl") return bassctl;
    if (kind == "exciter") return exciter;
    if (kind == "xfeed") return xfeed;
    if (kind == "eq8") return eq8;
    if (kind == "eq3") return eq3;
    if (kind == "comp") return comp;
    if (kind == "limiter") return limiter;
    if (kind == "gate") return gate;
    if (kind == "gain") return gain;
    if (kind == "input") return input;
    if (kind == "output") return output;
    return none;
}

// Valeur visee pour un reglage : celle du prereglage, sinon sa valeur par defaut.
inline float presetTarget (const Preset* p, juce::RangedAudioParameter& r)
{
    if (p != nullptr)
        for (auto& v : p->values)
            if (r.paramID == v.id)
                return v.value;
    return r.convertFrom0to1 (r.getDefaultValue());
}

inline bool presetKeepsParam (const juce::RangedAudioParameter& r) { return r.paramID != "pair"; }

// Applique un prereglage (nullptr = tout remettre par defaut). A appeler depuis le thread de l'interface.
inline void applyPreset (ModuleBase& m, const Preset* p)
{
    for (auto* prm : m.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (presetKeepsParam (*r))
                r->setValueNotifyingHost (r->convertTo0to1 (presetTarget (p, *r)));
}

// Vrai si les reglages actuels sont ceux du prereglage (pour cocher le prereglage en cours).
inline bool presetMatches (ModuleBase& m, const Preset& p)
{
    for (auto* prm : m.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (presetKeepsParam (*r))
            {
                const float cur = r->convertFrom0to1 (r->getValue()), want = presetTarget (&p, *r);
                if (std::abs (cur - want) > 0.06f + 0.01f * std::abs (want))
                    return false;
            }
    return true;
}

} // namespace pb

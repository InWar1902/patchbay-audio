#pragma once

#include "Catalogue.h"
#include "Script.h"

// Briques : les elements qu'on empile pour fabriquer un module sans circuit.
// Il y a les modules maison (compresseur, reverberation...) et celles ci-dessous, ecrites dans le petit langage de Script.h :
// l'utilisateur peut donc ouvrir leur code et le changer.
//
// Ajouter une brique : une entree ici (identifiant unique et definitif), puis ses textes dans I18n.h. L'auto-test la verifie.

namespace pb
{
struct Brick
{
    const char* id;            // "fx:..." ; enregistre dans les fichiers, ne jamais le changer
    const char* name;
    const char* group;
    const char* icon;
    const char* help;
    const char* code;
};

inline const std::vector<const char*>& brickGroups()
{
    static const std::vector<const char*> g { "Filtres et EQ", "Couleur du son", "Mouvement", "Espace et stéréo", "Voix et hauteur", "Dynamique", "Utilitaires" };
    return g;
}

// Couleur d'une rubrique (pastilles de la liste, modules faits d'une seule brique).
inline juce::Colour brickColour (const juce::String& group)
{
    static const juce::uint32 c[] = { 0xff3b82f6, 0xfff97316, 0xff8b5cf6, 0xff06b6d4, 0xffec4899, 0xff22c55e, 0xff64748b };
    for (size_t i = 0; i < brickGroups().size(); ++i)
        if (group == juce::String (juce::CharPointer_UTF8 (brickGroups()[i])))
            return juce::Colour (c[i]);
    return juce::Colour (c[6]);
}

inline const std::vector<Brick>& scriptBricks()
{
    static const std::vector<Brick> b {
        //==================================================================== filtres
        { "fx:lowpass", "Passe-bas", "Filtres et EQ", "lowpass", "Garde les graves, coupe les aigus.", R"(
param freq = 1200, 20, 20000, "Hz", "Fréquence", log
param res = 0.7, 0.3, 12, "", "Résonance"
choice slope = 1, "Pente", "Douce", "Raide"
param wet = 100, 0, 100, "%", "Dosage"
channel {
    y = lowpass (x, freq, res)
    if (slope == 1) { y = lowpass (y, freq, 0.7) }
    x = mix (x, y, wet / 100)
})" },
        { "fx:highpass", "Passe-haut", "Filtres et EQ", "highpass", "Garde les aigus, coupe les graves.", R"(
param freq = 120, 20, 20000, "Hz", "Fréquence", log
param res = 0.7, 0.3, 12, "", "Résonance"
choice slope = 1, "Pente", "Douce", "Raide"
param wet = 100, 0, 100, "%", "Dosage"
channel {
    y = highpass (x, freq, res)
    if (slope == 1) { y = highpass (y, freq, 0.7) }
    x = mix (x, y, wet / 100)
})" },
        { "fx:bandpass", "Passe-bande", "Filtres et EQ", "bandpass", "Ne garde qu'une zone du son.", R"(
param freq = 1000, 40, 16000, "Hz", "Fréquence", log
param width = 1, 0.3, 20, "", "Finesse"
param wet = 100, 0, 100, "%", "Dosage"
param out = 0, -12, 18, "dB", "Volume"
channel { x = mix (x, bandpass (x, freq, width), wet / 100) * gain (out) })" },
        { "fx:notch", "Coupe-bande", "Filtres et EQ", "notch", "Retire une zone précise, comme un ronflement.", R"(
param freq = 50, 20, 16000, "Hz", "Fréquence", log
param width = 6, 0.5, 40, "", "Finesse"
toggle harmonics = 0, "Harmoniques"
channel {
    x = notch (x, freq, width)
    if (harmonics) {
        x = notch (x, freq * 2, width)
        x = notch (x, freq * 3, width)
        x = notch (x, freq * 4, width)
    }
})" },
        { "fx:bell", "Cloche", "Filtres et EQ", "bell", "Monte ou baisse une zone du son.", R"(
param freq = 2500, 30, 18000, "Hz", "Fréquence", log
param boost = 4, -18, 18, "dB", "Gain"
param width = 1, 0.2, 12, "", "Finesse"
channel { x = peak (x, freq, width, boost) })" },
        { "fx:tilt", "Bascule", "Filtres et EQ", "tilt", "Penche le son vers les graves ou vers les aigus.", R"(
param tilt = 2, -9, 9, "dB", "Bascule"
param centre = 800, 200, 4000, "Hz", "Centre", log
param bass = 0, -12, 12, "dB", "Graves"
param air = 0, -12, 12, "dB", "Aigus"
channel {
    x = lowshelf (x, centre, bass - tilt)
    x = highshelf (x, centre, air + tilt)
})" },
        { "fx:comb", "Peigne", "Filtres et EQ", "comb", "Résonance métallique accordée sur une note.", R"(
param note = 110, 40, 2000, "Hz", "Note", log
param ring = 80, -98, 98, "%", "Résonance"
param soft = 6000, 500, 18000, "Hz", "Amorti", log
param wet = 40, 0, 100, "%", "Dosage"
channel {
    y = delay (x + back * ring / 100, 1000 / note, 30)
    back = onepole (y, soft)
    x = mix (x, y * 0.6, wet / 100)
})" },
        { "fx:autowah", "Auto-wah", "Filtres et EQ", "wah", "Filtre qui s'ouvre quand le son est fort.", R"(
param low = 300, 80, 2000, "Hz", "Départ", log
param sens = 24, 0, 48, "dB", "Sensibilité"
param res = 4, 0.7, 12, "", "Résonance"
param attack = 8, 1, 100, "ms", "Attaque"
param release = 160, 20, 1000, "ms", "Relâche"
param wet = 100, 0, 100, "%", "Dosage"
level = follow ((left + right) / 2, attack, release) * gain (sens)
freq = min (low * (1 + level * 6), 12000)
channel { x = mix (x, bandpass (x, freq, res) * 1.6, wet / 100) })" },
        { "fx:lfofilter", "Filtre mobile", "Filtres et EQ", "lfofilter", "Filtre qui monte et descend tout seul.", R"(
param rate = 0.4, 0.02, 12, "Hz", "Vitesse", log
param low = 300, 40, 8000, "Hz", "Fréquence basse", log
param high = 5000, 100, 18000, "Hz", "Fréquence haute", log
param res = 2, 0.5, 12, "", "Résonance"
choice shape = 0, "Forme", "Ronde", "Triangle", "Marches"
a = sine (rate)
b = triangle (rate)
c = smooth (hold (noise (), rate * 4), 15)
wave = shape == 0 ? a : (shape == 1 ? b : c)
freq = low * pow (max (high / low, 1), wave * 0.5 + 0.5)
channel { x = lowpass (x, freq, res) })" },
        { "fx:vowel", "Voyelles", "Filtres et EQ", "vowel", "Fait parler le son : A, E, I, O, OU.", R"(
param vowel = 0, 0, 4, "", "Voyelle"
param move = 0, 0, 100, "%", "Mouvement"
param rate = 0.5, 0.05, 8, "Hz", "Vitesse", log
param wet = 80, 0, 100, "%", "Dosage"
v = clamp (vowel + sine (rate) * move / 50, 0, 4)
function path (p, a, e, i, o, u) {
    r = p < 1 ? mix (a, e, p) : (p < 2 ? mix (e, i, p - 1) : (p < 3 ? mix (i, o, p - 2) : mix (o, u, p - 3)))
    return r
}
f1 = path (v, 800, 420, 280, 450, 320)
f2 = path (v, 1200, 2100, 2300, 800, 750)
f3 = path (v, 2600, 2800, 3000, 2700, 2400)
channel {
    y = bandpass (x, f1, 7) + bandpass (x, f2, 9) * 0.7 + bandpass (x, f3, 9) * 0.4
    x = mix (x, y * 2, wet / 100)
})" },

        //==================================================================== couleur
        { "fx:crush", "Bitcrush", "Couleur du son", "crush", "Son de vieille console : moins de détails.", R"(
param bits = 6, 1, 16, "bit", "Précision"
param rate = 9000, 200, 48000, "Hz", "Finesse", log
param soft = 20000, 500, 20000, "Hz", "Adoucir", log
param wet = 100, 0, 100, "%", "Dosage"
levels = pow (2, bits - 1)
channel {
    y = quantize (hold (x, rate), levels)
    y = onepole (y, soft)
    x = mix (x, y, wet / 100)
})" },
        { "fx:fold", "Repli", "Couleur du son", "fold", "Replie le son sur lui-même : riche et agressif.", R"(
param drive = 10, 0, 36, "dB", "Force"
param offset = 0, -100, 100, "%", "Asymétrie"
param tone = 9000, 500, 20000, "Hz", "Tonalité", log
param out = -4, -24, 12, "dB", "Volume"
param wet = 100, 0, 100, "%", "Dosage"
channel {
    y = dcblock (fold (x * gain (drive) + offset / 100))
    x = mix (x, onepole (y, tone) * gain (out), wet / 100)
})" },
        { "fx:fuzz", "Fuzz", "Couleur du son", "fuzz", "Grosse distorsion de guitare.", R"(
param drive = 30, 0, 60, "dB", "Force"
param low = 120, 20, 800, "Hz", "Coupe graves", log
param tone = 4500, 500, 16000, "Hz", "Tonalité", log
param shape = 40, 0, 100, "%", "Dureté"
param out = -12, -36, 6, "dB", "Volume"
channel {
    y = highpass (x, low, 0.7) * gain (drive)
    y = mix (tanh (y), clamp (y, -1, 1), shape / 100)
    x = lowpass (dcblock (y), tone, 0.7) * gain (out)
})" },
        { "fx:clip", "Écrêtage doux", "Couleur du son", "softclip", "Rend plus fort en arrondissant les pics.", R"(
param drive = 6, 0, 24, "dB", "Force"
param ceiling = -1, -12, 0, "dB", "Plafond"
param wet = 100, 0, 100, "%", "Dosage"
channel {
    y = softclip (x * gain (drive) / gain (ceiling)) * gain (ceiling)
    x = mix (x, y, wet / 100)
})" },
        { "fx:tape", "Bande magnétique", "Couleur du son", "cassette", "Chaleur et flottement d'une vieille cassette.", R"(
param drive = 6, 0, 24, "dB", "Chaleur"
param wow = 25, 0, 100, "%", "Flottement"
param speed = 0.8, 0.1, 8, "Hz", "Vitesse", log
param tone = 11000, 2000, 20000, "Hz", "Tonalité", log
param hiss = 0, 0, 100, "%", "Souffle"
wobble = 6 + (sine (speed) * 3 + sine (speed * 7.3) * 0.4) * wow / 100
channel {
    y = tanh (x * gain (drive)) * gain (0 - drive * 0.6)
    y = delay (y, wobble, 20)
    y = lowshelf (lowpass (y, tone, 0.6), 110, 1.5)
    x = y + onepole (noise (), 7000) * hiss * 0.0002
})" },
        { "fx:phone", "Téléphone", "Couleur du son", "phone", "Voix au téléphone, vieille radio, talkie-walkie.", R"(
param low = 350, 80, 1200, "Hz", "Coupe graves", log
param high = 3200, 1000, 9000, "Hz", "Coupe aigus", log
param dirt = 40, 0, 100, "%", "Saleté"
param crackle = 0, 0, 100, "%", "Parasites"
param wet = 100, 0, 100, "%", "Dosage"
channel {
    y = lowpass (highpass (highpass (x, low, 0.7), low, 0.7), high, 0.9)
    y = mix (y, tanh (y * 8) * 0.35, dirt / 100)
    y = y + noise () * crackle * 0.0003
    x = mix (x, lowpass (y, high, 0.7) * 1.3, wet / 100)
})" },
        { "fx:vinyl", "Vinyle", "Couleur du son", "vinyl", "Craquements et bruit d'un disque usé.", R"(
param crackle = 40, 0, 100, "%", "Craquements"
param dust = 30, 0, 100, "%", "Souffle"
param warp = 20, 0, 100, "%", "Voile"
param age = 30, 0, 100, "%", "Usure"
wobble = 4 + sine (0.55) * warp * 0.025
tick = abs (noise ()) > 1 - crackle * 0.000006 ? noise () : 0
pop = bandpass (tick, 2800, 1.2) * 2.5
channel {
    y = delay (x, wobble, 12)
    y = lowpass (y, 18000 - age * 130, 0.6)
    x = highpass (y, 25 + age, 0.7) + pop + onepole (noise (), 3000) * dust * 0.0002
})" },
        { "fx:sub", "Sub-octave", "Couleur du son", "subbass", "Ajoute une octave plus grave dessous.", R"(
param amount = 40, 0, 100, "%", "Quantité"
param track = 140, 60, 400, "Hz", "Écoute sous", log
param tone = 110, 40, 300, "Hz", "Rondeur", log
param dry = 0, -24, 6, "dB", "Son d'origine"
bass = lowpass (lowpass ((left + right) / 2, track, 0.7), track, 0.7)
positive = bass > 0 ? 1 : 0
if (positive == 1 && before == 0) { flip = 1 - flip }
before = positive
level = follow (bass, 8, 60)
low = lowpass (lowpass ((flip * 2 - 1) * level, tone, 0.7), tone, 0.7) * amount * 0.025
channel { x = x * gain (dry) + low })" },

        //==================================================================== mouvement
        { "fx:tremolo", "Trémolo", "Mouvement", "tremolo", "Le volume monte et descend régulièrement.", R"(
param rate = 5, 0.1, 30, "Hz", "Vitesse", log
param depth = 60, 0, 100, "%", "Profondeur"
choice shape = 0, "Forme", "Ronde", "Triangle", "Carrée"
a = sine (rate)
b = triangle (rate)
c = smooth (square (rate), 3)
wave = shape == 0 ? a : (shape == 1 ? b : c)
level = 1 - depth / 100 * (0.5 - 0.5 * wave)
channel { x = x * level })" },
        { "fx:autopan", "Va-et-vient", "Mouvement", "autopan", "Le son passe d'une oreille à l'autre.", R"(
param rate = 0.5, 0.02, 12, "Hz", "Vitesse", log
param width = 80, 0, 100, "%", "Largeur"
param centre = 0, -100, 100, "%", "Centre"
pan = clamp (centre / 100 + sine (rate) * width / 100, -1, 1)
left = left * sqrt (1 - pan)
right = right * sqrt (1 + pan))" },
        { "fx:vibrato", "Vibrato", "Mouvement", "vibrato", "La hauteur ondule, comme une voix qui tremble.", R"(
param rate = 5, 0.1, 14, "Hz", "Vitesse", log
param depth = 35, 0, 100, "%", "Profondeur"
param spread = 0, 0, 100, "%", "Écart G / D"
channel {
    move = sine (rate, side * spread / 200)
    x = delay (x, 6 + move * depth * 0.05, 20)
})" },
        { "fx:ringmod", "Modulateur en anneau", "Mouvement", "ringmod", "Sons de cloche ou de robot, très étranges.", R"(
param freq = 220, 1, 4000, "Hz", "Fréquence", log
param drift = 0, 0, 100, "%", "Dérive"
param wet = 60, 0, 100, "%", "Dosage"
tone = sine (freq * (1 + sine (0.3) * drift / 400))
channel { x = mix (x, x * tone * 1.4, wet / 100) })" },
        { "fx:chopper", "Hacheur", "Mouvement", "chopper", "Coupe le son en rythme.", R"(
param bpm = 120, 40, 220, "BPM", "Tempo"
choice division = 2, "Division", "1/4", "1/8", "1/16", "1/32"
param open = 50, 5, 95, "%", "Ouverture"
param soft = 4, 0.5, 40, "ms", "Douceur"
param depth = 100, 0, 100, "%", "Profondeur"
speed = bpm / 60 * pow (2, division)
place = saw (speed) * 0.5 + 0.5
door = smooth (place < open / 100 ? 1 : 0, soft)
channel { x = x * mix (1, door, depth / 100) })" },
        { "fx:flanger", "Flanger", "Mouvement", "flanger", "Balayage façon avion qui passe.", R"(
param rate = 0.25, 0.02, 8, "Hz", "Vitesse", log
param depth = 70, 0, 100, "%", "Profondeur"
param back = 50, -95, 95, "%", "Retour"
param spread = 50, 0, 100, "%", "Écart G / D"
param wet = 50, 0, 100, "%", "Dosage"
channel {
    move = sine (rate, side * spread / 200) * 0.5 + 0.5
    y = delay (x + old * back / 100, 0.4 + move * depth * 0.06, 12)
    old = y
    x = mix (x, y, wet / 100)
})" },

        //==================================================================== espace
        { "fx:echo", "Écho", "Espace et stéréo", "echo", "Répétitions, plus sombres à chaque fois.", R"(
param timing = 350, 20, 1500, "ms", "Temps"
param back = 45, 0, 95, "%", "Répétitions"
param dark = 5000, 500, 18000, "Hz", "Aigus", log
param thin = 120, 20, 1500, "Hz", "Coupe graves", log
param cross = 60, 0, 100, "%", "Ping-pong"
param wet = 30, 0, 100, "%", "Dosage"
inL = left + mix (backL, backR, cross / 100) * back / 100
inR = right + mix (backR, backL, cross / 100) * back / 100
backL = highpass (lowpass (delay (inL, timing, 1600), dark, 0.6), thin, 0.6)
backR = highpass (lowpass (delay (inR, timing * (1 + cross * 0.0012), 1700), dark, 0.6), thin, 0.6)
left = left + backL * wet / 70
right = right + backR * wet / 70)" },
        { "fx:riser", "Écho qui monte", "Espace et stéréo", "riser", "Chaque répétition est plus aiguë (ou plus grave).", R"(
param timing = 280, 60, 1200, "ms", "Temps"
param shift = 7, -12, 12, "st", "Demi-tons"
param back = 55, 0, 85, "%", "Répétitions"
param dark = 6000, 1000, 16000, "Hz", "Aigus", log
param wet = 35, 0, 100, "%", "Dosage"
channel {
    y = delay (x + old * back / 100, timing, 1300)
    old = lowpass (pitch (y, shift), dark, 0.6)
    x = x + old * wet / 80
})" },
        { "fx:haas", "Élargisseur", "Espace et stéréo", "wide", "Élargit le son avec un tout petit décalage.", R"(
param timing = 14, 1, 35, "ms", "Décalage"
param amount = 60, 0, 100, "%", "Largeur"
param safe = 150, 20, 500, "Hz", "Graves au centre", log
middle = (left + right) / 2
sides = (left - right) / 2
extra = highpass (delay (middle, timing, 40), safe, 0.7) * amount / 100
left = middle + sides + extra * 0.7
right = middle - sides - extra * 0.7)" },
        { "fx:rotary", "Haut-parleur tournant", "Espace et stéréo", "rotary", "Cabine d'orgue qui tourne.", R"(
choice speed = 0, "Vitesse", "Lente", "Rapide"
param amount = 70, 0, 100, "%", "Quantité"
param warm = 4, 0, 18, "dB", "Chaleur"
param split = 800, 300, 2000, "Hz", "Coupure", log
turn = smooth (speed == 0 ? 0.8 : 6.6, 700)
low = lowpass ((left + right) / 2, split, 0.7)
high = tanh (highpass ((left + right) / 2, split, 0.7) * gain (warm))
channel {
    move = sine (turn, side * 0.35)
    slow = sine (turn * 0.85, side * 0.5)
    y = delay (high, 2 + move * 0.8, 10) * (0.8 + move * 0.3)
    x = mix (x, y + low * (0.9 + slow * 0.15), amount / 100)
})" },
        { "fx:room", "Petite pièce", "Espace et stéréo", "room", "Réverbération courte et naturelle.", R"(
param size = 50, 10, 100, "%", "Taille"
param decay = 55, 0, 92, "%", "Durée"
param dark = 5000, 800, 16000, "Hz", "Aigus", log
param wet = 25, 0, 100, "%", "Dosage"
s = 0.4 + size / 100
g = decay / 100
source = (left + right) / 2
soft = allpass (allpass (source, 4.7, 0.6), 1.7, 0.6)
channel {
    k = 1 + side * 0.04
    y = comb (soft, 29.7 * s * k, g, 60) + comb (soft, 37.1 * s * k, g, 60) + comb (soft, 41.1 * s * k, g, 70) + comb (soft, 43.7 * s * k, g, 70)
    y = allpass (allpass (y * 0.25, 5 * k, 0.6), 1.9 * k, 0.6, 5)
    x = x + lowpass (y, dark, 0.6) * wet / 60
})" },

        //==================================================================== voix
        { "fx:pitch", "Hauteur", "Voix et hauteur", "pitch", "Voix plus grave ou plus aiguë.", R"(
param shift = -4, -24, 24, "st", "Demi-tons"
param fine = 0, -100, 100, "ct", "Réglage fin"
param wet = 100, 0, 100, "%", "Dosage"
channel { x = mix (x, pitch (x, shift + fine / 100), wet / 100) })" },
        { "fx:harmony", "Harmonie", "Voix et hauteur", "harmony", "Ajoute deux voix qui chantent avec toi.", R"(
param one = 4, -24, 24, "st", "Voix 1"
param two = 7, -24, 24, "st", "Voix 2"
param level1 = 50, 0, 100, "%", "Volume 1"
param level2 = 40, 0, 100, "%", "Volume 2"
param wide = 60, 0, 100, "%", "Largeur"
source = (left + right) / 2
a = pitch (source, round (one)) * level1 / 100
b = pitch (source, round (two)) * level2 / 100
w = wide / 200
left = left + a * (0.5 + w) + b * (0.5 - w)
right = right + a * (0.5 - w) + b * (0.5 + w))" },
        { "fx:robot", "Robot", "Voix et hauteur", "robot", "Voix de robot, sur une note fixe.", R"(
param note = 90, 40, 400, "Hz", "Note", log
param metal = 60, 0, 100, "%", "Métal"
param grit = 30, 0, 100, "%", "Saleté"
param wet = 90, 0, 100, "%", "Dosage"
carrier = square (note) * 0.6 + saw (note * 1.005) * 0.4
channel {
    y = x * carrier * 1.5
    y = mix (y, comb (y, 1000 / note, 0.75, 30) * 0.4, metal / 100)
    y = mix (y, quantize (y, 12), grit / 100)
    x = mix (x, lowpass (y, 7000, 0.7), wet / 100)
})" },
        { "fx:doubler", "Doubleur", "Voix et hauteur", "doubler", "Comme si tu chantais plusieurs fois.", R"(
param amount = 50, 0, 100, "%", "Quantité"
param detune = 12, 0, 50, "ct", "Désaccord"
param timing = 22, 5, 60, "ms", "Décalage"
param wide = 100, 0, 100, "%", "Largeur"
source = (left + right) / 2
a = delay (pitch (source, detune / 100), timing, 70)
b = delay (pitch (source, 0 - detune / 100), timing * 1.35, 90)
w = wide / 200
left = left + (a * (0.5 + w) + b * (0.5 - w)) * amount / 100
right = right + (a * (0.5 - w) + b * (0.5 + w)) * amount / 100)" },
        { "fx:whisper", "Chuchotement", "Voix et hauteur", "whisper", "Remplace la voix par du souffle.", R"(
param amount = 80, 0, 100, "%", "Quantité"
param bright = 3000, 1000, 8000, "Hz", "Clarté", log
param speed = 15, 2, 80, "ms", "Réaction"
source = (left + right) / 2
n = noise ()
low = follow (bandpass (source, 500, 1), 3, speed) * bandpass (n, 500, 1)
mid = follow (bandpass (source, 1500, 1), 3, speed) * bandpass (n, 1500, 1)
high = follow (bandpass (source, bright, 1), 3, speed) * bandpass (n, bright, 1)
air = (low + mid * 1.5 + high * 2) * 6
channel { x = mix (x, air, amount / 100) })" },

        //==================================================================== dynamique
        { "fx:transient", "Attaque et tenue", "Dynamique", "transient", "Rend les coups plus secs ou plus longs.", R"(
param attack = 4, -12, 12, "dB", "Attaque"
param sustain = 0, -12, 12, "dB", "Tenue"
param out = 0, -12, 12, "dB", "Volume"
level = max (abs (left), abs (right))
fast = follow (level, 1, 60)
slow = follow (level, 25, 60)
long = follow (level, 1, 500)
hit = clamp ((fast - slow) / (fast + 0.0001), 0, 1)
tail = clamp ((long - fast) / (long + 0.0001), 0, 1)
g = gain (smooth (attack * hit * 1.5 + sustain * tail, 1) + out)
channel { x = x * g })" },
        { "fx:easycomp", "Compresseur facile", "Dynamique", "easycomp", "Un seul bouton pour égaliser le volume.", R"(
param amount = 40, 0, 100, "%", "Quantité"
param speed = 40, 0, 100, "%", "Rapidité"
param out = 0, -12, 12, "dB", "Volume"
threshold = 0 - amount * 0.4
level = todb (follow (max (abs (left), abs (right)), 30 - speed * 0.28, 400 - speed * 3.4))
over = max (0, level - threshold)
g = gain (amount * 0.12 + out - over * 0.75)
channel { x = x * g })" },
        { "fx:expander", "Porte douce", "Dynamique", "expander", "Baisse les bruits entre les phrases.", R"(
param threshold = -45, -80, -10, "dB", "Seuil"
param amount = 12, 0, 40, "dB", "Réduction"
param release = 200, 20, 1500, "ms", "Relâche"
level = todb (follow (max (abs (left), abs (right)), 1, release))
door = clamp ((level - threshold) / 6 + 1, 0, 1)
g = gain (smooth ((door - 1) * amount, 8))
channel { x = x * g })" },
        { "fx:pump", "Pompe", "Dynamique", "pump", "Le son respire en rythme, comme en électro.", R"(
param bpm = 124, 60, 200, "BPM", "Tempo"
param depth = 70, 0, 100, "%", "Profondeur"
param curve = 1.5, 0.3, 5, "", "Courbe"
place = saw (bpm / 60) * 0.5 + 0.5
g = smooth (1 - depth / 100 * (1 - pow (place, curve)), 4)
channel { x = x * g })" },

        //==================================================================== utilitaires
        { "fx:volume", "Volume et balance", "Utilitaires", "volume", "Règle le volume et le côté.", R"(
param level = 0, -60, 12, "dB", "Volume"
param pan = 0, -100, 100, "%", "Balance"
g = level <= -60 ? 0 : gain (level)
left = left * g * min (1, 1 - pan / 100)
right = right * g * min (1, 1 + pan / 100))" },
        { "fx:monobass", "Graves au centre", "Utilitaires", "monobass", "Met les graves en mono, garde les aigus larges.", R"(
param freq = 150, 40, 600, "Hz", "Fréquence", log
param width = 100, 0, 200, "%", "Largeur"
middle = (left + right) / 2
sides = highpass (highpass ((left - right) / 2, freq, 0.7), freq, 0.7) * width / 100
left = middle + sides
right = middle - sides)" },
        { "fx:midside", "Milieu et côtés", "Utilitaires", "midside", "Règle à part la voix au centre et le reste.", R"(
param centre = 0, -40, 12, "dB", "Milieu"
param edges = 0, -40, 12, "dB", "Côtés"
param air = 0, -12, 12, "dB", "Aigus des côtés"
middle = (left + right) / 2 * gain (centre)
sides = highshelf ((left - right) / 2, 4000, air) * gain (edges)
left = middle + sides
right = middle - sides)" },
        { "fx:channels", "Canaux", "Utilitaires", "channels", "Échange, copie ou inverse gauche et droite.", R"(
choice mode = 0, "Mode", "Normal", "Échanger", "Gauche partout", "Droite partout", "Mono"
toggle flipL = 0, "Inverser gauche"
toggle flipR = 0, "Inverser droite"
a = left
b = right
if (mode == 1) { left = b  ; right = a }
if (mode == 2) { right = a }
if (mode == 3) { left = b }
if (mode == 4) { left = (a + b) / 2  ; right = (a + b) / 2 }
left = flipL ? -left : left
right = flipR ? -right : right)" },
        { "fx:latency", "Retard", "Utilitaires", "offset", "Décale le son, par exemple pour suivre une vidéo.", R"(
param timing = 100, 0, 2000, "ms", "Temps"
param gap = 0, -40, 40, "ms", "Écart G / D"
left = delay (left, timing + max (0, 0 - gap), 2000)
right = delay (right, timing + max (0, gap), 2000))" },
        { "fx:tone", "Générateur", "Utilitaires", "generator", "Ajoute une note ou du bruit, pour tester.", R"(
choice kind = 0, "Son", "Note", "Bruit blanc", "Bruit doux"
param freq = 440, 20, 12000, "Hz", "Fréquence", log
param level = -30, -80, -6, "dB", "Volume"
toggle keep = 1, "Garder l'entrée"
n = noise ()
note = sine (freq)
rose = onepole (n, 900) * 3
y = (kind == 0 ? note : (kind == 1 ? n : rose)) * gain (level)
left = (keep ? left : 0) + y
right = (keep ? right : 0) + y)" }
    };
    return b;
}

inline const Brick* findBrick (const juce::String& id)
{
    for (auto& b : scriptBricks())
        if (id == b.id)
            return &b;
    return nullptr;
}

// Code d'une brique, avec les noms affiches traduits dans la langue du logiciel (pour etre lu et modifie).
inline juce::String readableCode (const Brick& b)
{
    const auto code = juce::String::fromUTF8 (b.code).trim();
    juce::String out = "// " + fr (b.name) + "\n";
    bool inside = false;
    for (auto& part : juce::StringArray::fromTokens (code, "\"", {}))
    {
        out << (inside ? "\"" + fr (part.toRawUTF8()) + "\"" : part);
        inside = ! inside;
    }
    return out + "\n";
}

// Rubrique d'un module maison dans la liste des briques.
inline const char* brickGroupOf (const ModuleInfo& m)
{
    const juce::String id (m.id), cat (juce::CharPointer_UTF8 (m.category));
    if (id == "gain")                                      return brickGroups()[6];
    if (id == "eq8" || id == "eq3")                        return brickGroups()[0];
    if (id == "deess" || id == "denoise")                  return brickGroups()[4];
    if (id == "gate" || cat == "Dynamique")                return brickGroups()[5];
    if (id == "sat" || id == "exciter")                    return brickGroups()[1];
    if (id == "chorus" || id == "phaser")                  return brickGroups()[2];
    return brickGroups()[3];
}

} // namespace pb

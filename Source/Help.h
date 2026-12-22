#pragma once

#include "Theme.h"
#include "HelpTypes.h"
#include "HelpEn.h"
#include <vector>

// Textes d'aide : a quoi sert chaque module, comment s'en servir, ce que fait chaque reglage.
// Utilises par le "Guide des modules" (menu Aide, bouton ? des modules) et par les info-bulles des reglages.
// Pour un nouveau module : ajouter une entree dans helpEntries() (kind = identifiant du module).

namespace pb
{
inline const std::vector<HelpEntry>& helpEntriesFr()
{
    static const std::vector<HelpEntry> e {
        //----------------------------------------------------------------------------------------
        { "general", "Prise en main", "Bases",
          "Patchbay Audio est un circuit audio libre : le son entre par des modules Entrée, passe dans des modules de traitement que tu choisis, "
          "puis sort par des modules Sortie. Tu relies tout avec des câbles, comme sur Carla ou sur une table de patch.",
          { "Ajoute un module : ouvre un dossier dans le panneau de gauche (un clic), puis double-clique sur le module, ou glisse-le dans le circuit (clic droit sur le fond marche aussi).",
            "Relie : tire un câble depuis une prise de sortie (à droite d'un module) jusqu'à une prise d'entrée (à gauche d'un autre). L = gauche, R = droite.",
            "Règle l'Entrée et la Sortie : choisis l'appareil Windows et la paire de canaux dans chaque module.",
            "Clique sur Marche (en haut à gauche) : le son circule. Le petit vu-mètre en bas de chaque module montre le niveau qui en sort.",
            "Supprime avec clic droit sur un module ou un câble, ou sélectionne un module et appuie sur Suppr.",
            "Ton circuit est enregistré tout seul à la fermeture ; tu peux aussi l'enregistrer dans un fichier (menu Fichier)." },
          { { "", "Marche / Arrêt", "Démarre ou coupe tout le traitement. Les appareils ne sont ouverts que pendant la marche." },
            { "", "Fréquence et Tampon", "Réglages de la carte son. Le tampon est la taille des paquets de son : petit = moins de retard mais risque de craquements ; "
                                         "grand = très stable mais plus de retard. 256 ou 512 échantillons est un bon départ." },
            { "", "Plusieurs entrées / sorties", "Ajoute autant de modules Entrée et Sortie que tu veux, chacun sur son propre appareil. "
                                                 "Exemple : micro dans une Entrée, musique (Voicemeeter) dans une autre." },
            { "", "Langue", "Menu Affichage > Langue / Language : English ou Français. Ton choix est mémorisé." },
            { "", "Préréglages (•••)", "Le bouton à trois points dans l'en-tête de chaque module ouvre une liste de réglages prêts à l'emploi "
                                     "(par exemple « Clarté de la voix » pour l'EQ, « Voix podcast » pour le compresseur). Choisis-en un, puis affine à ta façon. "
                                     "« Réinitialiser » remet tous les réglages du module à leur valeur de départ. Le préréglage en cours est coché." },
            { "", "Mes préréglages et partage", "Dans le même menu : « Enregistrer comme mon préréglage… » garde tes réglages sous un nom (ils apparaissent ensuite dans « Mes préréglages »). "
                                                "« Partager » permet de copier les réglages en texte, de les coller, ou de les exporter / importer dans un fichier (.pbpreset, du texte lisible). "
                                                "Un préréglage ne se charge que dans le même type de module : un réglage d'EQ 8 bandes est refusé par un compresseur." },
            { "", "Interrupteur on / off d'un module", "Le petit bouton rond tout à gauche des trois boutons de l'en-tête met le module de côté : un effet laisse alors passer le son sans le changer, "
                                                      "une Entrée devient silencieuse et une Sortie n'envoie plus rien. Le module grisé reste dans le circuit avec ses réglages ; rallume-le d'un clic. "
                                                      "Pratique pour comparer avant / après. L'état est enregistré avec le circuit." },
            { "", "Bypass général", "Le bouton Bypass de la barre d'outils (ou menu Audio) met tous les modules de traitement de côté d'un coup : tu entends ton son d'origine. "
                                   "Les Entrées et les Sorties restent actives. Il est rouge tant qu'il est actif, et il n'est pas enregistré : au prochain démarrage, tout est de nouveau actif." },
            { "", "Annuler / Refaire", "Ctrl+Z annule la dernière action (ajout ou suppression d'un module, câble, déplacement, réglage, préréglage, circuit chargé), Ctrl+Y la rétablit. "
                                      "Les mêmes commandes sont dans le menu Circuit. Quand seul un réglage a changé, le son n'est pas interrompu. L'historique garde les 100 dernières étapes." },
            { "", "Paramètres", "Le bouton en forme de roue dentée, en haut à droite (ou menu Affichage, ou Ctrl+,). Apparence : thème, taille, langue, grille, infobulles. "
                               "Câbles : forme, épaisseur, couleur, halo. Animations : câbles animés, fondus, fluidité, ou tout couper d'un coup." },
            { "", "Circuits prêts à l'emploi", "Menu Circuit > Circuits prêts à l'emploi : voix de stream, voix avec ambiance, podcast, micro + musique, musique plus punchy, casque en sécurité, effet téléphone. "
                                              "Le circuit actuel est remplacé, mais tu peux revenir avec Ctrl+Z. Chaque modèle utilise les préréglages d'usine : tu peux tout ajuster ensuite." } },
          { "Des lumières avancent dans les câbles là où le son passe : si elles s'arrêtent après un module, c'est lui qui bloque. Un module sélectionné allume ses câbles.",
            "Évite d'envoyer la sortie vers un appareil que le circuit écoute aussi : ça fait une boucle (larsen)." } },

        //----------------------------------------------------------------------------------------
        { "input", "Entrée", "Modules de base",
          "Fait entrer du son dans le circuit : une paire de canaux (gauche / droite) d'un appareil Windows, par exemple un micro ou la sortie d'un programme.",
          { "Choisis l'Appareil dans la liste (« Par défaut » = l'appareil choisi dans Windows).",
            "Choisis la paire de Canaux : 1-2, 3-4, etc. (certains appareils ont plus de deux canaux).",
            "Relie les prises L et R de l'Entrée vers le premier module de traitement." },
          { { "", "Appareil", "Micro, carte son, câble virtuel, sortie Voicemeeter… Chaque Entrée peut avoir son propre appareil." },
            { "pair", "Canaux", "Quelle paire de canaux de l'appareil tu utilises. Un micro simple est en général sur 1-2." },
            { "gain", "Gain", "Monte ou baisse le niveau en entrée (−60 à +12 dB). Utile si le micro est trop faible ou trop fort. 0 dB = inchangé." } },
          { "Un micro mono apparaît sur les deux côtés (L et R) : c'est normal.",
            "Si le vu-mètre ne bouge pas : vérifie l'appareil choisi et que Marche est allumé." } },

        { "output", "Sortie", "Modules de base",
          "Fait sortir le son du circuit vers une paire de canaux d'un appareil Windows : enceintes, casque, ou entrée d'un autre logiciel.",
          { "Choisis l'Appareil de destination.",
            "Choisis la paire de Canaux.",
            "Relie les sorties L et R du dernier module vers la Sortie." },
          { { "", "Appareil", "Où part le son. « Par défaut » = la sortie choisie dans Windows." },
            { "pair", "Canaux", "Paire de canaux de l'appareil qui reçoit le son." },
            { "gain", "Gain", "Niveau final avant l'appareil (−60 à +12 dB)." } },
          { "Plusieurs Sorties sur le même appareil et la même paire s'additionnent.",
            "Avec Voicemeeter, envoie vers « Voicemeeter AUX Input » plutôt que « Voicemeeter Input » si tu écoutes aussi une sortie B, pour éviter une boucle.",
            "Le logiciel coupe tout ce qui dépasse 0 dB (pas de distorsion violente), mais mieux vaut finir par un Limiteur." } },

        { "sysvol", "Volume système", "Modules de base",
          "Règle le volume de Windows sans quitter ton circuit, et montre le niveau du son que joue le PC. C'est le même volume que celui de la barre des tâches.",
          { "Pose-le où tu veux : aucun son ne passe dedans, il n'a donc pas de prise à relier.",
            "Tourne le bouton pour changer le volume. Il bouge aussi tout seul si tu utilises les touches du clavier ou la barre des tâches.",
            "Choisis un Appareil précis si tu ne veux pas suivre celui de Windows, par exemple ton casque." },
          { { "", "Appareil", "Quel volume régler. « Par défaut » suit la sortie choisie dans Windows, même si tu en changes." },
            { "", "Volume", "De 0 à 100 %, comme dans Windows. Glisse la souris vers le haut ou vers la droite pour monter." },
            { "", "Couper le son", "Coupe ou remet le son de cet appareil, sans perdre le volume." },
            { "", "Niveau", "Les deux barres montrent ce que l'appareil joue en ce moment, à gauche et à droite. Près de 0 dB, elles deviennent rouges." } },
          { "Le volume n'est pas enregistré avec le circuit : ouvrir un circuit ne change jamais le volume de ton PC.",
            "Il fonctionne même quand Marche est arrêté." } },

        { "gain", "Gain", "Modules de base",
          "Monte ou baisse le volume du son qui le traverse.",
          { "Place-le où tu veux dans le circuit, par exemple avant un compresseur pour mieux le « nourrir », ou à la fin pour régler le volume.",
            "Double-clique sur le bouton pour revenir à 0 dB." },
          { { "gain", "Gain", "De −60 à +12 dB. +6 dB = environ deux fois plus fort. En dessous de −59,9 dB, le son est coupé." } },
          { "Baisse un peu le niveau (−3 à −6 dB) avant un EQ qui ajoute beaucoup de gain, pour éviter la saturation." } },

        //----------------------------------------------------------------------------------------
        { "eq8", "EQ 8 bandes", "Égaliseurs",
          "Un égaliseur complet à 8 bandes, dans l'esprit d'Ozone. Il sert à corriger ou colorer le son : enlever des graves qui bourdonnent, "
          "rendre une voix plus claire, adoucir des aigus agressifs. L'écran montre le son qui passe (spectre) et la courbe que tu dessines.",
          { "Clique sur un numéro de bande (1 à 8) ou sur un point de l'écran pour la choisir.",
            "Glisse le point : à gauche/droite = fréquence, en haut/en bas = gain (renforcer ou atténuer).",
            "Molette sur le point = largeur de la bande (Q). Double-clic dans le vide = ajoute une bande. Double-clic sur un point = la retire. Clic droit = menu (type, remise à zéro, retirer).",
            "Choisis le Type de la bande dans la liste : Cloche, Plateau grave, Plateau aigu, Passe-haut, Passe-bas…",
            "Les trois barres du bas règlent précisément Fréquence, Gain et Q (double-clic pour taper une valeur)." },
          { { "", "Actif", "Allume ou éteint la bande choisie sans perdre ses réglages." },
            { "", "Type : Cloche", "Renforce ou atténue autour d'une fréquence. Q petit = large et doux, Q grand = étroit et précis." },
            { "", "Type : Plateau grave / aigu", "Monte ou baisse tout ce qui est plus grave (ou plus aigu) qu'une fréquence." },
            { "", "Type : Passe-haut", "Coupe les graves sous la fréquence choisie (bruits de manipulation, souffle du bureau, plosives). Pente réglable de 12 à 48 dB par octave." },
            { "", "Type : Passe-bas", "Coupe les aigus au-dessus de la fréquence (adoucit, retire du sifflement)." },
            { "", "Type : Coupe-bande (notch)", "Retire une seule fréquence très précisément, par exemple un bourdonnement à 50 Hz." },
            { "", "Type : Inclinaison", "Bascule le son vers les graves ou les aigus, comme un seul gros réglage de tonalité." },
            { "", "Fréquence", "De 20 Hz à 20 kHz. Graves ≈ 20–250 Hz, médiums ≈ 250 Hz–4 kHz, aigus ≈ au-dessus de 4 kHz." },
            { "", "Gain", "De −18 à +18 dB. Quelques dB suffisent presque toujours." },
            { "", "Q", "Largeur de la bande. Environ 0,7 pour une correction douce, 3 ou plus pour cibler un défaut." },
            { "", "Pente", "Seulement pour passe-haut / passe-bas : 12, 24, 36 ou 48 dB par octave (plus raide = coupe plus net)." } },
          { "Voix : passe-haut vers 80–100 Hz, creux de 2–3 dB vers 300 Hz si ça sonne « dans le nez », léger plateau aigu vers 10 kHz pour de l'air.",
            "Pour trouver un défaut : monte une bande étroite (Q élevé) de +10 dB et balaie la fréquence, puis redescends en négatif quand tu l'as trouvé.",
            "Atténuer sonne en général plus naturel que renforcer." } },

        { "eq3", "EQ 3 bandes", "Égaliseurs",
          "Un égaliseur très simple : graves, médiums, aigus. Pratique pour un réglage de tonalité rapide, sans écran.",
          { "Bouge les trois curseurs pendant que le son passe, jusqu'à ce que ça te plaise." },
          { { "low", "Graves", "De −12 à +12 dB sous environ 120 Hz : le poids, la rondeur." },
            { "mid", "Médiums", "De −12 à +12 dB autour de la fréquence choisie : la présence, le corps de la voix." },
            { "midf", "Fréq. méd.", "Où se place le réglage des médiums (200 Hz à 5 kHz)." },
            { "high", "Aigus", "De −12 à +12 dB au-dessus d'environ 6 kHz : la brillance, l'air." } },
          { "Pour un contrôle plus fin, utilise l'EQ 8 bandes." } },

        //----------------------------------------------------------------------------------------
        { "comp", "Compresseur", "Dynamique",
          "Rend le volume plus régulier : il baisse automatiquement les passages trop forts. Une voix compressée reste claire quand tu parles fort comme quand tu murmures, "
          "et une musique prend plus de corps. C'est l'outil de base pour « coller » un son.",
          { "Place-le après l'EQ de correction, avant le Limiteur.",
            "Baisse le Seuil jusqu'à ce que la barre « Réduction » à droite de l'écran bouge sur les passages forts (3 à 6 dB en général).",
            "Choisis le Ratio : plus il est grand, plus les passages forts sont écrasés.",
            "Règle Attaque et Relâche (voir plus bas), puis compense la perte de volume avec Gain sortie.",
            "Compare avec et sans en coupant le module (retire le câble) pour vérifier que ça sonne mieux, pas seulement plus fort." },
          { { "", "Écran", "La courbe montre le niveau d'entrée (horizontal) et de sortie (vertical). Le point lumineux montre le son en direct. "
                           "Plus la courbe s'éloigne de la diagonale, plus il y a de compression. La barre de droite indique de combien de dB le son est baissé." },
            { "thr", "Seuil", "Le niveau à partir duquel le compresseur agit (−60 à 0 dB). Plus il est bas, plus le compresseur travaille." },
            { "ratio", "Ratio", "Force de la compression. 2:1 = doux, 4:1 = franc, 10:1 et plus = quasi limiteur. À 4:1, 8 dB au-dessus du seuil deviennent 2 dB." },
            { "atk", "Attaque", "Temps que met le compresseur à réagir (0,1 à 200 ms). Court = rattrape tout mais peut étouffer les débuts de sons ; "
                                "long = laisse passer le « claquement » d'une consonne ou d'un instrument." },
            { "rel", "Relâche", "Temps pour lâcher prise une fois le son redevenu faible (5 à 2000 ms). Trop court = effet de « pompage » ; trop long = le son reste écrasé." },
            { "knee", "Coude", "Douceur de l'entrée en compression (0 à 24 dB). 0 = coup net ; 6 à 12 = transition progressive, plus naturelle." },
            { "makeup", "Gain sortie", "Remonte le volume après compression (0 à 24 dB) pour compenser ce qui a été baissé." },
            { "mix", "Mélange", "Part du son compressé (0 à 100 %). 100 % = normal ; 50 % = compression « parallèle » : garde la vie du son d'origine tout en ajoutant du corps." },
            { "hpf", "Filtre dét.", "Filtre les graves uniquement pour la détection (20 à 400 Hz). Les basses fortes ne font plus « pomper » le compresseur. 20 Hz = désactivé." } },
          { "Voix parlée : seuil −20 dB, ratio 3:1, attaque 10 ms, relâche 150 ms, coude 8 dB, réduction visée 3–5 dB.",
            "Musique : ratio 2:1, attaque 30 ms, relâche 200 ms, 1 à 3 dB de réduction. Si tu l'entends « travailler », baisse le ratio.",
            "Si le son devient plat et sans vie : monte l'attaque, baisse le ratio, ou utilise Mélange vers 60 %.",
            "Le Gain sortie sert à comparer à volume égal : sinon c'est toujours le plus fort qui paraît meilleur." } },

        { "limiter", "Limiteur", "Dynamique",
          "Empêche le son de dépasser un niveau maximum (le plafond). Il protège tes oreilles et ton matériel, et évite la saturation. "
          "On le place tout à la fin du circuit, juste avant la Sortie.",
          { "Place-le en dernier, juste avant la Sortie.",
            "Fixe le Plafond (−1 dB est un bon réglage sûr).",
            "Monte Gain entrée pour rendre le son plus fort : tout ce qui dépasse le plafond est rabattu sans distorsion. Surveille la barre « Réduction ».",
            "Si la réduction dépasse 3 à 6 dB en permanence, tu pousses trop fort : baisse le Gain entrée." },
          { { "", "Écran", "La courbe montre où le son est bloqué : horizontal = niveau d'entrée, vertical = niveau de sortie. Au-dessus du plafond, la courbe est plate. La barre de droite montre la réduction." },
            { "gain", "Gain entrée", "Pousse le son dans le limiteur (0 à 24 dB). Plus c'est haut, plus le limiteur travaille et plus le volume perçu augmente." },
            { "ceil", "Plafond", "Niveau maximum de sortie (−12 à 0 dB). Rien ne le dépasse. −1 dB laisse une petite marge de sécurité." },
            { "rel", "Relâche", "Vitesse à laquelle le volume revient après une pointe (10 à 1000 ms). Court = plus fort mais peut sonner « haché » ; long = plus doux et naturel." } },
          { "Le limiteur anticipe de 2 ms : il ajoute ce petit retard au circuit (le logiciel le compense automatiquement entre les chemins).",
            "Il ne mesure que les crêtes numériques (pas les crêtes « vraies » après conversion). Garde 1 dB de marge si tu envoies vers un programme qui compresse ensuite.",
            "Pour la voix en direct : plafond −2 dB, relâche 100 ms, gain entrée 0 à 6 dB." } },

        { "gate", "Gate", "Dynamique",
          "Coupe (ou baisse fort) le son quand il est trop faible. Il sert à supprimer le souffle du micro, le bruit du clavier ou de la pièce entre deux phrases : "
          "quand tu parles, la porte s'ouvre ; quand tu te tais, elle se referme.",
          { "Place-le tôt dans le circuit, juste après l'Entrée (avant le compresseur, qui remonterait le bruit).",
            "Parle normalement, puis tais-toi : règle le Seuil entre le niveau de ta voix et celui du bruit de fond. La diode « Ouvert » à l'écran s'allume quand la porte est ouverte.",
            "Ajuste Maintien et Relâche pour que la fin des mots ne soit pas coupée.",
            "Si ça ouvre et ferme sans cesse (« bégaiement »), augmente Hystérésis ou Maintien." },
          { { "", "Écran", "La courbe montre la porte : sous le seuil, le son est baissé ; au-dessus, il passe tel quel. Le point lumineux montre le niveau en direct, la barre de droite combien le son est baissé." },
            { "thr", "Seuil", "Niveau d'ouverture (−90 à 0 dB). Au-dessus, la porte s'ouvre. Un micro dans une pièce calme : environ −50 dB." },
            { "range", "Plancher", "De combien le son est baissé quand la porte est fermée (0 à 80 dB). 80 = silence ; 15 à 25 = réduction douce et naturelle du bruit." },
            { "atk", "Attaque", "Temps d'ouverture (0,1 à 100 ms). Court = aucun début de mot coupé ; trop court sur un son grave peut faire « clic »." },
            { "hold", "Maintien", "Temps pendant lequel la porte reste ouverte après que le son soit passé sous le seuil (0 à 500 ms). Évite de couper entre deux syllabes." },
            { "rel", "Relâche", "Temps de fermeture (5 à 2000 ms). Plus long = fin de mot naturelle, mais laisse passer un peu de bruit après." },
            { "hyst", "Hystérésis", "Écart entre le seuil d'ouverture et le seuil de fermeture (0 à 12 dB). Avec 4 dB, il faut que le son tombe 4 dB sous le seuil pour refermer : évite les battements." },
            { "hpf", "Filtre dét.", "Filtre les graves pour la détection uniquement (20 à 400 Hz). Les bruits de table ou de ventilateur grave n'ouvrent plus la porte. 20 Hz = désactivé." } },
          { "Micro de voix : seuil −48 dB, plancher 25 dB, attaque 1 ms, maintien 80 ms, relâche 200 ms, hystérésis 4 dB.",
            "Pour supprimer complètement le bruit : plancher à 80 dB. Pour un résultat plus discret : plancher 15 à 25 dB.",
            "Si la fin de tes phrases est coupée : monte le maintien ou la relâche, ou baisse le seuil." } },

        { "deess", "De-esser", "Dynamique",
          "Adoucit les « s » trop sifflants d'une voix (les sibilantes). Il ne baisse que la zone des aigus où se trouvent les « s » et les « ch », "
          "et seulement quand elles deviennent trop fortes : le reste de la voix n'est pas touché.",
          { "Place-le après le compresseur ou l'EQ, car ces modules peuvent faire ressortir les « s ».",
            "Active « Écoute » : tu n'entends plus que la zone surveillée. Bouge la Fréquence jusqu'à ce que tu entendes bien les « s », puis remets « Écoute » sur Désactivé.",
            "Baisse le Seuil jusqu'à ce que les « s » deviennent naturels, sans que la voix paraisse zozotante.",
            "Si c'est trop marqué, baisse « Réd. max » ou le Ratio." },
          { { "freq", "Fréquence", "Centre de la zone surveillée (2000 à 12000 Hz). Voix d'homme : environ 5000 à 6000 Hz ; voix de femme : environ 7000 à 8000 Hz." },
            { "width", "Largeur", "Largeur de la zone (0,5 à 4). Petit = zone large qui touche plus de sons ; grand = zone étroite, plus précise." },
            { "thr", "Seuil", "Niveau à partir duquel la zone est baissée (−60 à 0 dB). Plus bas = le module agit plus souvent." },
            { "ratio", "Ratio", "Force de la baisse (1 à 20). 3 à 4 est discret ; 8 ou plus est très marqué." },
            { "max", "Réd. max", "Baisse maximale appliquée (0 à 24 dB). 6 à 10 dB suffisent presque toujours ; plus peut rendre la voix « zozotante »." },
            { "listen", "Écoute", "Activé : tu n'entends que la zone surveillée, pour trouver la bonne fréquence. À remettre sur Désactivé ensuite." } },
          { "Voix d'homme : 5500 Hz, seuil −30 dB, ratio 4, réduction max 10 dB. Voix de femme : 7500 Hz.",
            "Un micro à condensateur proche de la bouche accentue les « s » : le de-esser est alors presque indispensable.",
            "Ne le laisse pas travailler en permanence : si la baisse est constante, remonte le seuil." } },

        { "sat", "Saturation", "Effets",
          "Arrondit les pointes du son pour lui donner de la chaleur, du corps ou du mordant, comme une lampe, une bande magnétique ou une pédale de distorsion.",
          { "Place-la après l'EQ et avant le compresseur ou le limiteur.",
            "Monte le Drive : plus il est haut, plus le son est saturé. Quelques dB (3 à 8) donnent de la chaleur ; 20 dB et plus, de la distorsion franche.",
            "Choisis le Type, puis mélange avec le son d'origine grâce à Mélange (pratique pour garder la voix claire).",
            "Baisse le Gain sortie si le volume augmente trop." },
          { { "drive", "Drive", "Force de la saturation (0 à 30 dB). 0 dB = quasiment aucun effet sur un son faible." },
            { "type", "Type", "Doux : courbe progressive, chaleureuse. Chaud : ajoute des harmoniques paires, son de lampe. Dur : coupe net les pointes, distorsion plus agressive." },
            { "tone", "Coupe aigus", "Adoucit les aigus après la saturation (1000 à 20000 Hz). 20000 Hz = désactivé. Utile pour enlever le côté « agressif »." },
            { "mix", "Mélange", "Proportion de son saturé (0 à 100 %). 50 % = saturation parallèle : de la chaleur sans perdre la clarté." },
            { "out", "Gain sortie", "Niveau de sortie (−24 à +12 dB), pour compenser la hausse de volume due à la saturation." } },
          { "Aucun retard n'est ajouté, et le son ne « repli » pas dans les aigus grâce à un traitement anti-repliement.",
            "Pour une voix : drive 3 à 5 dB, type Chaud, mélange 50 à 70 %.",
            "Sur un son déjà fort, la saturation fait paraître le volume plus grand : surveille le niveau." } },

        { "delay", "Delay", "Effets",
          "Ajoute un écho : le son est répété plusieurs fois, de plus en plus faible. On s'en sert pour donner de l'espace à une voix ou un effet de rythme.",
          { "Règle le Temps entre deux échos (500 ms = un écho toutes les demi-secondes).",
            "Règle les Répétitions : combien d'échos on entend. 0 % = un seul écho.",
            "Baisse Amorti pour que chaque écho soit plus sombre que le précédent, comme dans une vraie pièce.",
            "Mélange règle le volume des échos par rapport au son direct." },
          { { "time", "Temps", "Délai entre le son et son écho (1 à 2000 ms). 80 à 150 ms : écho très court (slap). 300 à 600 ms : écho classique." },
            { "fb", "Répétitions", "Part de l'écho renvoyée dans le delay (0 à 95 %). 20 à 35 % : quelques échos ; au-delà de 70 %, ça devient très long." },
            { "damp", "Amorti", "Coupe les aigus des échos (500 à 20000 Hz). 20000 Hz = désactivé. Des valeurs basses rendent les échos plus doux et plus discrets." },
            { "pp", "Ping-pong", "Activé : les échos rebondissent entre la gauche et la droite." },
            { "mix", "Mélange", "Volume des échos (0 à 100 %). Le son direct reste toujours à son niveau." } },
          { "Pour caler l'écho sur un tempo : temps (ms) = 60000 ÷ tempo (battements par minute). Par exemple, 120 BPM donne 500 ms.",
            "Sur une voix, garde le mélange bas (15 à 25 %) pour que les mots restent compréhensibles.",
            "Changer le Temps en cours de lecture glisse doucement : c'est normal, et ça ne fait pas de clic." } },

        { "reverb", "Réverbération", "Effets",
          "Simule l'ambiance d'un espace (pièce, salle, église) en ajoutant une traîne de son très dense après chaque sonorité.",
          { "Choisis la Taille de l'espace : petit pour une pièce, grand pour une salle ou une cathédrale.",
            "Ajuste Amorti : plus il est haut, plus la réverbération est sombre et étouffée.",
            "Le Pré-délai retarde le début de la réverbération : la voix reste claire avant que l'ambiance arrive.",
            "Règle Mélange pour doser la quantité de réverbération." },
          { { "size", "Taille", "Taille de l'espace (0 à 100 %). Plus c'est grand, plus la réverbération dure longtemps." },
            { "damp", "Amorti", "Absorption des aigus (0 à 100 %). Haut = ambiance chaude, comme une pièce avec des rideaux ; bas = ambiance brillante et claire." },
            { "width", "Largeur", "Largeur stéréo de la réverbération (0 à 100 %). 0 % = mono." },
            { "pre", "Pré-délai", "Délai avant la réverbération (0 à 200 ms). 10 à 30 ms garde la voix nette et devant." },
            { "mix", "Mélange", "Quantité de réverbération (0 à 100 %). Pour une voix, 10 à 20 % suffit souvent." } },
          { "Place-la presque à la fin du circuit, avant le limiteur.",
            "Sur une voix de stream ou d'appel, une très petite pièce (taille 20 à 30 %) donne de la présence sans noyer les mots.",
            "Une réverbération sur un micro qui entend déjà la pièce peut sonner confus : commence par un mélange bas." } },

        { "stereo", "Stéréo", "Effets",
          "Règle la largeur stéréo, l'équilibre gauche / droite, passe le son en mono ou échange la gauche et la droite.",
          { "Un micro mono sorti sur deux côtés n'a pas besoin de réglage : il est déjà au centre.",
            "Largeur : au-dessus de 100 %, le son s'élargit ; en dessous, il se resserre vers le centre ; 0 % = mono.",
            "Balance : pousse le son vers la gauche (−) ou la droite (+).",
            "Active Mono pour vérifier comment sonne un mix sur une seule enceinte, ou pour mixer en un seul canal." },
          { { "width", "Largeur", "Largeur stéréo (0 à 200 %). 100 % = inchangé. 0 % = mono." },
            { "bal", "Balance", "Équilibre gauche / droite (−100 à +100 %). 0 = centré. −100 = tout à gauche, +100 = tout à droite." },
            { "mono", "Mono", "Activé : gauche et droite sont mélangées en un seul son identique des deux côtés." },
            { "swap", "Échanger G/D", "Activé : la gauche devient la droite et inversement." } },
          { "Si un câble ou un micro est branché à l'envers, « Échanger G/D » le corrige.",
            "Avec une largeur très grande, le son peut disparaître en mono : vérifie avec le bouton Mono.",
            "Le niveau n'est jamais augmenté par la largeur : seule la répartition change." } },

        { "denoise", "Réduction de bruit", "Dynamique",
          "Retire le souffle du micro, le ventilateur, le bourdonnement d'un ordinateur et tous les bruits de fond constants, même quand tu parles. Le module apprend tout seul le bruit de la pièce.",
          { "Place-le tout au début de la chaîne du micro, juste après l'Entrée (avant le gate et le compresseur).",
            "Règle Force : plus c'est haut, plus le bruit est retiré. Commence à 50 %.",
            "Active Écoute pour n'entendre QUE ce qui est retiré : si tu entends des bouts de ta voix, baisse la Force ; si tu n'entends que du souffle, c'est parfait.",
            "Au début de l'écoute, laisse-lui une ou deux secondes de « silence » (sans parler) pour qu'il apprenne le bruit de fond." },
          { { "force", "Force", "Quantité de bruit retirée (0 à 100 %). Bas = très naturel, haut = fond très propre mais la voix peut devenir « métallique »." },
            { "red", "Réd. max", "Baisse maximale appliquée au bruit (0 à 40 dB). 12 dB : léger ; 20 dB : bon départ ; 30 dB et plus : le fond disparaît presque complètement." },
            { "smooth", "Douceur", "Vitesse à laquelle le traitement se relâche (0 à 100 %). Haut = plus doux et sans petits gazouillis ; bas = plus réactif." },
            { "listen", "Écoute", "Activé : tu n'entends que le bruit retiré (pour régler la Force). Éteins-le pour le fonctionnement normal." } },
          { "Ce module ajoute un petit retard d'environ 21 ms au son (invisible à l'oreille). Il est compensé automatiquement dans le circuit.",
            "Il est fait pour les bruits constants (souffle, ventilateur). Un clavier ou une souris qui claque se traite mieux avec le Gate.",
            "Chaîne conseillée pour un micro : Réduction de bruit → Gate → EQ → Compresseur → Limiteur." } },

        { "mbcomp", "Multibande", "Dynamique",
          "Un compresseur qui travaille séparément sur trois zones : les graves, les médiums et les aigus. Il contrôle une zone sans toucher aux autres (par exemple des basses trop fortes sans abîmer la voix).",
          { "Choisis les deux fréquences de coupure : Coupure 1 sépare graves et médiums, Coupure 2 sépare médiums et aigus.",
            "Pour chaque zone, baisse le Seuil jusqu'à ce que le compresseur travaille, puis règle le Ratio.",
            "Utilise le Gain de chaque zone pour rééquilibrer le son après compression.",
            "Choisis un préréglage (•••) comme point de départ : « Musique homogène » pour du son varié, « Basses contrôlées » pour une basse trop présente." },
          { { "xo1", "Coupure 1", "Fréquence qui sépare les graves des médiums (40 à 1000 Hz)." },
            { "xo2", "Coupure 2", "Fréquence qui sépare les médiums des aigus (1000 à 12000 Hz)." },
            { "thrL", "Seuil bas", "Niveau à partir duquel les graves sont compressés (−60 à 0 dB)." },
            { "thrM", "Seuil méd.", "Niveau à partir duquel les médiums sont compressés (−60 à 0 dB)." },
            { "thrH", "Seuil haut", "Niveau à partir duquel les aigus sont compressés (−60 à 0 dB)." },
            { "ratL", "Ratio bas", "Force de la compression des graves (1 à 10). 1 = aucune ; 3 = modéré ; 10 = presque limité." },
            { "ratM", "Ratio méd.", "Force de la compression des médiums (1 à 10)." },
            { "ratH", "Ratio haut", "Force de la compression des aigus (1 à 10)." },
            { "gainL", "Gain bas", "Volume des graves après compression (−12 à +12 dB)." },
            { "gainM", "Gain méd.", "Volume des médiums après compression (−12 à +12 dB)." },
            { "gainH", "Gain haut", "Volume des aigus après compression (−12 à +12 dB)." },
            { "atk", "Attaque", "Vitesse de réaction du compresseur (1 à 100 ms). Rapide = coupe les pics ; lent = garde le punch." },
            { "rel", "Relâche", "Vitesse à laquelle le compresseur relâche (20 à 1000 ms). Court = nerveux ; long = fluide." } },
          { "Le son est séparé puis recombiné avec des filtres qui gardent un son neutre : sans compression et gains à 0, le son est inchangé.",
            "Le niveau général ne monte pas tout seul : compense avec les Gains ou ajoute un Limiteur après.",
            "Ne sur-compresse pas : 2 à 4 dB de réduction par zone suffisent généralement." } },

        { "chorus", "Chorus", "Effets",
          "Double le son avec une copie très légèrement retardée dont le retard bouge doucement : le son devient plus large, plus épais, comme plusieurs instruments ou voix. Avec le délai court et la réinjection, on obtient un flanger.",
          { "Mélange règle la force de l'effet (30 à 50 % pour un chorus classique).",
            "Vitesse et Profondeur règlent la vitesse et l'amplitude du mouvement.",
            "Délai : 10 à 25 ms = chorus ; moins de 5 ms avec de la Réinjection = flanger (effet « avion »).",
            "Largeur répartit les deux côtés (gauche et droite) différemment pour un son plus large." },
          { { "rate", "Vitesse", "Vitesse de balancement du retard (0,05 à 8 Hz)." },
            { "depth", "Profondeur", "Amplitude du mouvement (0 à 100 %). Plus c'est haut, plus le son « vibre »." },
            { "delay", "Délai", "Retard de base de la copie (1 à 40 ms)." },
            { "fb", "Réinjection", "Part du son retardé renvoyée dans l'effet (0 à 85 %). Haut = effet flanger plus métallique." },
            { "width", "Largeur", "Décalage du mouvement entre gauche et droite (0 à 100 %). 0 = identique des deux côtés ; 100 = largeur maximale." },
            { "mix", "Mélange", "Quantité d'effet (0 à 100 %)." } },
          { "Sur une voix, garde un mélange bas (20 à 35 %) et un délai long (20 à 30 ms) pour un effet de doublage discret.",
            "Pour un vibrato pur : mélange 100 %, largeur 0 %.",
            "Place-le après l'EQ et le compresseur, avant la réverbération." } },

        { "phaser", "Phaser", "Effets",
          "Fait balayer des creux dans le son (comme un souffle qui passe) en mélangeant le son avec une version déphasée. Très utilisé sur les guitares, les claviers et la musique électronique.",
          { "Mélange règle la force de l'effet.",
            "Vitesse règle la rapidité du balayage ; Profondeur sa largeur.",
            "Étages : plus il y en a, plus il y a de creux dans le son (effet plus marqué).",
            "Résonance rend l'effet plus prononcé et plus « sifflant »." },
          { { "rate", "Vitesse", "Vitesse du balayage (0,05 à 5 Hz)." },
            { "depth", "Profondeur", "Étendue du balayage autour de la fréquence centre (0 à 100 %)." },
            { "centre", "Fréq. centre", "Fréquence autour de laquelle le balayage se déplace (200 à 4000 Hz)." },
            { "stages", "Étages", "Nombre de filtres : 2, 4, 6 ou 8. Plus il y en a, plus l'effet est profond." },
            { "fb", "Résonance", "Part du son renvoyée dans l'effet (0 à 90 %). Haut = effet plus fort et plus métallique." },
            { "mix", "Mélange", "Quantité d'effet (0 à 100 %). 50 % donne l'effet maximum." } },
          { "Sur une voix, l'effet est très marqué : garde un mélange bas, ou utilise-le comme effet spécial.",
            "Le balayage gauche / droite est décalé : en stéréo, l'effet « tourne » autour de la tête." } },

        { "bassctl", "Contrôle des basses", "Dynamique",
          "Travaille uniquement sur les basses : il rend chaque coup de basse plus percutant ou plus rond, allonge ou raccourcit sa fin, et limite les pics qui font saturer. L'écran montre la forme d'onde des basses qui défile.",
          { "Règle Coupure : seul ce qui est en dessous de cette fréquence est traité (120 Hz convient à la plupart des musiques ; plus bas pour une basse seule).",
            "Punch : monte-le pour que le début de chaque coup de basse (le « toc » de la grosse caisse) ressorte plus ; baisse-le pour l'adoucir.",
            "Sustain : monte-le pour des basses plus longues et plus rondes ; baisse-le pour les raccourcir et obtenir un son plus sec et net.",
            "Pics : baisse le plafond jusqu'à ce que la ligne pointillée rouge de l'écran touche le haut des vagues les plus fortes ; elles ne le dépasseront plus.",
            "Active Delta pour n'entendre QUE ce que le module change (utile pour vérifier ses réglages)." },
          { { "freq", "Coupure", "Fréquence qui sépare les basses (traitées) du reste du son (inchangé) (40 à 300 Hz)." },
            { "punch", "Punch", "Gain appliqué au début de chaque note de basse (−12 à +12 dB). Positif = attaque plus marquée ; négatif = attaque adoucie." },
            { "sustain", "Sustain", "Gain appliqué à la fin de chaque note de basse (−12 à +12 dB). Positif = basses plus longues ; négatif = basses plus courtes et sèches." },
            { "peak", "Pics", "Plafond des basses (−24 à 0 dB). Les basses ne dépassent jamais ce niveau. 0 dB = quasiment aucun effet." },
            { "delta", "Delta", "Activé : tu n'entends que la différence entre le son d'origine et le son traité. Éteins-le pour le fonctionnement normal." },
            { "zoom", "Zoom", "Agrandit seulement le dessin de l'écran (100 à 1000 %), pas le son. Monte-le si les vagues paraissent trop petites ; la ligne rouge des pics suit le zoom." } },
          { "Les aigus et les médiums ne sont jamais touchés : seules les basses sous la coupure changent.",
            "Sur une musique trop « boumeuse » : sustain −5 à −8 dB et pics à −9 dB. Pour un kick plus claquant : punch +4 à +6 dB.",
            "Avec Punch et Sustain à 0 et Pics à 0 dB, le son est inchangé. Le module n'ajoute aucun retard.",
            "Place-le avant le limiteur final, après l'EQ." } },

        { "exciter", "Brillance", "Effets",
          "Ajoute de la clarté et de l'air en fabriquant de légères harmoniques dans les aigus. Le son paraît plus détaillé, sans que l'EQ ne rende les aigus agressifs.",
          { "Choisis la Fréquence à partir de laquelle tu veux plus de brillance (4000 Hz pour la clarté, 8000 Hz pour l'air).",
            "Monte Quantité jusqu'à entendre plus de détails, puis redescends un peu.",
            "Intensité règle à quel point les harmoniques sont marquées." },
          { { "freq", "Fréquence", "Début de la zone traitée (1500 à 12000 Hz). Seuls les sons au-dessus sont enrichis." },
            { "amount", "Quantité", "Quantité de brillance ajoutée (0 à 100 %). 0 = aucun effet." },
            { "drive", "Intensité", "Force avec laquelle les aigus sont saturés pour créer les harmoniques (0 à 24 dB)." } },
          { "Sur une voix étouffée, essaie 3000 Hz et 25 % de quantité.",
            "Trop de brillance fatigue les oreilles : si les « s » deviennent durs, ajoute un De-esser.",
            "Place-le après l'EQ et avant le limiteur." } },

        { "xfeed", "Casque", "Effets",
          "Rend l'écoute au casque plus naturelle et moins fatigante. Dans un casque, chaque oreille n'entend qu'un seul côté, ce qui est artificiel ; ce module renvoie un peu de chaque côté vers l'autre, comme le feraient des enceintes.",
          { "Place-le à la fin du circuit, juste avant la Sortie casque.",
            "Monte Quantité jusqu'à ce que la musique paraisse venir « devant » toi plutôt que de l'intérieur de la tête.",
            "Si le son perd trop de largeur, baisse la Quantité." },
          { { "amount", "Quantité", "Quantité de son renvoyée de chaque côté vers l'autre (0 à 100 %). 0 = aucun effet." },
            { "freq", "Fréquence", "Les aigus renvoyés sont adoucis au-dessus de cette fréquence (300 à 2000 Hz), comme l'ombre de la tête." },
            { "delay", "Délai", "Petit retard du son renvoyé (0 à 0,6 ms), pour imiter la distance entre les oreilles." } },
          { "Ne l'utilise pas sur des enceintes, seulement au casque.",
            "Pour des jeux vidéo, garde la quantité basse : sinon la direction des sons est moins précise.",
            "Sur un son mono, ce module ne change rien." } },

        { "vbanin", "VBAN Entrée", "Entrées",
          "Reçoit du son par le réseau (Wi-Fi ou câble) avec le protocole VBAN : ton téléphone utilisé comme micro (application OpenTalkie, VBAN Receptor…), Voicemeeter ou un autre PC. Le son arrive dans ton circuit comme n'importe quelle entrée.",
          { "Ajoute ce module, clique sur Marche : la boîte affiche l'adresse de ce PC (par exemple 192.168.1.20).",
            "Sur le téléphone (OpenTalkie) : ajoute un flux d'envoi du micro, mets l'adresse de ce PC, le port 6980 et un nom de flux (par exemple Stream1).",
            "Ici, écris le même nom de flux (ou laisse vide pour accepter n'importe quel flux), puis démarre l'envoi sur le téléphone.",
            "Quand le son arrive, un point vert s'allume et la boîte affiche la qualité reçue.",
            "Au premier lancement, Windows demande d'autoriser le logiciel sur le réseau : accepte pour les réseaux privés, sinon rien n'arrive." },
          { { "", "Autoriser le réseau", "Bouton qui demande à Windows d'autoriser ce logiciel à recevoir du réseau (pare-feu). Windows affiche une fenêtre « administrateur » : valide-la. À faire une seule fois ; c'est nécessaire sur un réseau Wi-Fi défini comme « Public »." },
            { "", "Port", "Port réseau d'écoute (6980 par défaut). Doit être le même que sur l'émetteur. Si le port est déjà pris par un autre programme (Voicemeeter, par exemple), choisis-en un autre, comme 6981." },
            { "", "Nom du flux", "Nom (16 lettres maximum) du flux à écouter. Laisse vide pour accepter le premier flux qui arrive." },
            { "buf", "Tampon", "Réserve de son (10 à 500 ms) pour absorber les ralentissements du Wi-Fi. Petit = moins de retard mais risque de coupures ; grand = plus stable. 60 ms convient en général." },
            { "gain", "Gain", "Volume du son reçu (−60 à +12 dB). Utile si le téléphone envoie un micro faible." } },
          { "Un téléphone en micro envoie un son mono : il est copié à gauche et à droite.",
            "Les coupures viennent presque toujours du Wi-Fi : monte le Tampon, rapproche-toi du routeur, ou utilise la bande 5 GHz.",
            "« perdus » compte les paquets qui ne sont pas arrivés. Si ce nombre monte vite, augmente le tampon.",
            "Pour recevoir Voicemeeter : dans Voicemeeter, active VBAN et ajoute un flux sortant vers 127.0.0.1 avec un port différent du sien (6981), puis mets le même port ici.",
            "Ce module n'utilise aucun appareil Windows : il marche même sans micro branché." } },

        { "vbanout", "VBAN Sortie", "Sorties",
          "Envoie le son de ton circuit par le réseau avec le protocole VBAN : vers un téléphone, vers Voicemeeter (sur ce PC ou un autre), ou vers un autre PC.",
          { "Écris l'adresse IP du destinataire (127.0.0.1 = ce même PC, par exemple pour Voicemeeter).",
            "Règle le port (6980 par défaut) et le nom du flux, identiques à ceux que le destinataire attend.",
            "Clique sur Marche : la boîte affiche le nombre de paquets envoyés.",
            "Dans Voicemeeter : active VBAN, ajoute un flux entrant avec ce nom de flux et l'adresse de ce PC (ou laisse vide pour tout accepter)." },
          { { "", "Adresse IP", "Adresse du destinataire : 127.0.0.1 pour ce PC, ou l'adresse affichée par le destinataire sur ton réseau." },
            { "", "Port", "Port réseau du destinataire (6980 par défaut)." },
            { "", "Nom du flux", "Nom (16 lettres maximum) du flux. Le destinataire doit utiliser le même nom." },
            { "fmt", "Format", "Qualité d'envoi : 16 bits (léger, convient presque toujours), 24 bits ou 32 bits flottants (plus lourd, qualité maximale)." },
            { "gain", "Gain", "Volume envoyé (−60 à +12 dB)." } },
          { "Le son part en stéréo, à la fréquence de ta carte son (44100 ou 48000 Hz).",
            "Plusieurs modules VBAN Sortie peuvent envoyer vers plusieurs destinataires en même temps.",
            "Ce module n'utilise aucun appareil Windows." } },

        { "plugin", "Plugin VST3", "Plugins",
          "Fait passer le son dans un plugin VST3 (EQ, compresseur, réverbération…) que tu as installé sur ton ordinateur. Le plugin garde sa propre interface, qui s'ouvre dans une fenêtre séparée.",
          { "Ajoute d'abord tes plugins : menu Audio > Plugins VST3…, puis « Ajouter un dossier… » et choisis le dossier qui contient tes plugins. Le scan se fait tout seul en arrière-plan.",
            "Les plugins trouvés apparaissent dans le panneau de gauche, dans la section Plugins, rangés par dossiers de catégorie (EQ, Dynamique, Réverbération…). Double-clique ou glisse-en un dans le circuit.",
            "Dans le circuit, le plugin est une petite boîte : clique sur « Ouvrir le plugin » pour afficher son interface dans une fenêtre. Tu peux la fermer sans couper le son.",
            "Relie le plugin comme n'importe quel autre module : une entrée (L/R) à gauche, une sortie (L/R) à droite. Les entrées secondaires (sidechain) ne sont pas utilisées." },
          { { "", "Ouvrir le plugin", "Ouvre l'interface du plugin dans sa propre fenêtre. Si le plugin n'a pas pu se charger, le bouton devient « Réessayer »." },
            { "", "Interrupteur on / off", "Le bouton rond de l'en-tête met le plugin de côté : le son passe sans traitement. Pratique pour comparer avant / après." } },
          { "Les plugins sont en stéréo uniquement. Un plugin qui ne sait pas travailler en stéréo est refusé avec un message.",
            "Si un plugin est désinstallé ou déplacé, sa boîte reste dans le circuit en gris : le son passe tel quel, les câbles sont gardés, et ses réglages ne sont pas perdus. Réinstalle-le puis clique sur « Réessayer ».",
            "Les réglages internes du plugin (dont ses propres préréglages) sont enregistrés avec le circuit. Annuler / Refaire ne les défait pas : utilise l'historique du plugin lui-même.",
            "Un plugin mal programmé peut faire planter le logiciel. Pour te protéger, chaque plugin est d'abord analysé dans un petit processus séparé pendant le scan : s'il plante, il est simplement mis de côté." } },

        //----------------------------------------------------------------------------------------
        { "pbmodule", "Modules créés", "Tes modules",
          "Fabrique ton propre module, à partir de rien : avec des briques toutes prêtes, avec du code, ou les deux. Tu choisis ses réglages, son icône, ses couleurs et son nom. Il se partage dans un petit fichier « .pbmodule ».",
          { "Dans le panneau de gauche, tout en bas : « Créer un module… » (aussi dans le menu Circuit).",
            "Page « Le son » : « Ajouter une brique » ouvre un catalogue de plus de 60 effets. Le son traverse les briques de haut en bas ; les flèches changent l'ordre, l'œil montre ou cache un réglage sur le module.",
            "Page « Le code » : écris ton propre effet, ou ouvre le code d'une brique avec le bouton </> et change-le. Les exemples à droite s'insèrent d'un clic, et une faute est signalée avec son numéro de ligne.",
            "Page « Les boutons » : change le nom et les limites des réglages. Donne la même lettre à plusieurs réglages pour les commander avec un seul bouton.",
            "Pages « Le visuel » et « La fiche » : style des boutons, écran, couleur, icône, nom et description.",
            "« Essayer dans le circuit » pose le module dans ton circuit pour l'écouter ; reclique après chaque changement. « Enregistrer le module » le range dans le dossier « Mes modules ».",
            "Pour le donner à quelqu'un : clic droit sur le module > « Exporter pour partager… ». Pour en recevoir un : glisse le fichier sur la fenêtre ; il va dans « Boutique et partagés ».",
            "Boutique : « Ouvrir la boutique… », à gauche, montre les modules gratuits des autres ; un clic les installe, sans compte. Pour y mettre le tien : clic droit sur ton module > « Publier dans la boutique… » (il faut un compte GitHub)." },
          { { "", "Bouton commun", "Un seul bouton de 0 à 100 % qui déplace plusieurs réglages. À 0 %, chaque réglage garde sa valeur de départ ; à 100 %, il prend la valeur choisie avec le curseur." },
            { "", "Créer un module avec ces boîtes…", "Pour partir de ton circuit : Ctrl + clic sur plusieurs boîtes reliées, puis clic droit. Le module reprend ces effets et leurs réglages." },
            { "", "Modifier ce module…", "Rouvre la fenêtre de création. Si tu gardes le même nom, le module est mis à jour ; avec un nouveau nom, l'original est conservé. Le module de quelqu'un d'autre n'est jamais changé : ta version va dans « Mes modules »." },
            { "", "Ouvrir en boîtes séparées", "Remet chaque brique dans sa propre boîte dans le circuit, avec les réglages actuels." },
            { "", "Ajouter ces réglages aux préréglages…", "Enregistre la position des boutons dans le module. Ses préréglages voyagent avec le fichier." } },
          { "Le code d'un module ne sait faire que des calculs sur le son : il ne peut toucher ni à tes fichiers ni à Internet. Chaque fichier reçu est vérifié avant d'être utilisé.",
            "Un module créé ne dépasse jamais +6 dB en sortie, et il s'arrête tout seul s'il devient instable ou trop lourd : le son passe alors sans traitement.",
            "Les plugins VST3, les entrées et les sorties ne peuvent pas être mis dans un module : il ne marcherait pas sur un autre ordinateur.",
            "Le module voyage avec tes circuits : un circuit enregistré le contient en entier, même si tu le retires de la liste." } },

        //----------------------------------------------------------------------------------------
        { "recipes", "Circuits conseillés", "Aller plus loin",
          "Quelques enchaînements de modules qui fonctionnent bien. Dans chaque cas, relie les modules dans cet ordre, de gauche à droite.",
          { "Voix de micro propre : Entrée → Gate → EQ 8 bandes (passe-haut ~90 Hz) → Compresseur → Limiteur → Sortie.",
            "Musique plus homogène : Entrée → EQ 8 bandes → Compresseur (ratio 2:1, doux) → Limiteur → Sortie.",
            "Protéger tes oreilles : place un Limiteur (plafond −3 dB) en dernier sur n'importe quel circuit.",
            "Micro + musique séparés : deux Entrées, chacune avec sa propre chaîne (la voix : Gate + Compresseur), puis les deux chaînes vers des Sorties (ou la même Sortie : elles s'additionnent)." },
          {},
          { "L'ordre compte : on enlève d'abord ce qui gêne (Gate, EQ de correction), puis on régularise (Compresseur), puis on protège (Limiteur)." } }
    };
    return e;
}

// Fiches dans la langue courante (memes identifiants, meme ordre dans les deux langues).
inline const std::vector<HelpEntry>& helpEntries() { return isFrench() ? helpEntriesFr() : helpEntriesEn(); }

inline const HelpEntry* findHelp (const juce::String& kind)
{
    for (auto& h : helpEntries())
        if (kind == h.kind)
            return &h;
    return nullptr;
}

// Texte d'info-bulle d'un reglage ("" si aucun).
inline juce::String paramTip (const juce::String& kind, const juce::String& paramId)
{
    if (auto* h = findHelp (kind))
        for (auto& p : h->params)
            if (paramId == p.id && paramId.isNotEmpty())
                return fr (p.name) + " : " + fr (p.text);
    return {};
}

inline juce::String paramTipByName (const juce::String& kind, const juce::String& name)
{
    if (auto* h = findHelp (kind))
        for (auto& p : h->params)
            if (name == fr (p.name))
                return fr (p.name) + " : " + fr (p.text);
    return {};
}

} // namespace pb

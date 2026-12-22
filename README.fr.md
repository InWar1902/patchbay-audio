<p align="center"><img src="docs/images/icon.png" width="96" alt=""></p>
<h1 align="center">Patchbay Audio</h1>
<p align="center">Un patchbay audio modulaire en temps réel pour Windows.<br>
Branche ton micro, ta musique et tes applications à des effets avec des câbles, et envoie le son où tu veux.</p>
<p align="center"><a href="README.md">English</a> · <b>Français</b></p>

![Un circuit avec des câbles animés](docs/images/fr/main.png)

> **Bêta (0.10).** Le logiciel fonctionne, mais il n'a servi que sur peu de configurations. Commence avec le volume bas.

## Ce qu'il fait

- **Des câbles, pas des menus.** Ajoute des boîtes, relie-les, et entends le résultat tout de suite. Des lumières avancent dans les câbles là où le son passe : tu vois où il s'arrête.
- **Plusieurs appareils à la fois.** Combine différents micros, entrées et sorties dans le même circuit.
- **23 modules intégrés**, chacun avec un bouton marche/arrêt et une page d'aide. Les effets ont des préréglages.
- **Crée tes propres modules**, sans code (plus de 60 briques toutes prêtes) ou avec un petit langage simple. Tu choisis les réglages, l'icône et les couleurs.
- **Une boutique de modules gratuits.** Regarde et installe les modules des autres, sans compte. Pour en publier un, il faut un compte GitHub gratuit.
- **Tes plugins VST3** s'utilisent comme des boîtes, à côté des modules intégrés.
- **Le son par le réseau (VBAN).** Utilise un téléphone comme micro, ou échange du son avec Voicemeeter ou un autre PC.
- **Des circuits prêts à l'emploi** pour le stream, le podcast, la musique et le casque.
- **Français et anglais**, 11 thèmes, annuler/rétablir.

| Dossier | Modules |
|---|---|
| Entrées / sorties | Entrée, Sortie, VBAN Entrée, VBAN Sortie, Volume système |
| Micro et voix | Réduction de bruit, Gate, De-esser |
| EQ et volume | EQ 8 bandes, EQ 3 bandes, Gain |
| Dynamique | Compresseur, Limiteur, Multibande, Contrôle des basses |
| Couleur du son | Saturation, Brillance |
| Espace et stéréo | Réverbération, Delay, Stéréo, Casque |
| Modulation | Chorus, Phaser |

## Captures

| Dynamique (thème Cyberpunk) | Thème Matrix, câbles tombants |
|---|---|
| ![Gate, compresseur et limiteur](docs/images/fr/dynamics.png) | ![Thème Matrix](docs/images/fr/matrix.png) |
| **Paramètres** | **Guide intégré** |
| ![Paramètres](docs/images/fr/settings.png) | ![Guide](docs/images/fr/guide.png) |
| **Créer un module : le son** | **Créer un module : le visuel** |
| ![Briques et réglages](docs/images/fr/creator.png) | ![Couleurs, icône et style](docs/images/fr/look.png) |

## Installer

1. Télécharge le `.zip` dans la partie [**Releases**](https://github.com/InWar1902/patchbay-audio/releases) de cette page et extrais-le.
2. Lance **Patchbay Audio.exe**. Il n'y a rien à installer.
3. Choisis tes appareils dans les boîtes Entrée et Sortie, puis clique sur **Marche**.

Au premier lancement, le logiciel est en anglais : menu **View > Language / Langue > Français**.

**Windows affiche un avertissement ?** Le logiciel n'est pas signé, car un certificat de signature est en général payant. Si tu l'as téléchargé depuis cette page, clique sur *Informations complémentaires*, puis *Exécuter quand même*. Tu peux aussi le compiler toi-même à partir du code.

Il faut Windows 64 bits. Développé et testé sur Windows 11.

## Bon à savoir

- **Il ne crée pas de câbles virtuels.** Pour envoyer le son vers Discord, OBS ou un jeu, il faut un câble audio virtuel comme [VB-CABLE](https://vb-audio.com/Cable/), à choisir ensuite dans la boîte Sortie.
- **Évite les boucles.** Ne renvoie pas la sortie dans l'entrée : mets un casque quand un micro est ouvert.
- **Casques Bluetooth :** si tu utilises leur micro, Windows les passe en qualité « appel téléphonique ».
- **Tes données restent sur ton PC.** Les réglages sont dans `%APPDATA%\PatchbayAudio`. Le logiciel n'utilise le réseau que si tu ajoutes un module VBAN ou si tu ouvres la boutique de modules (servie par GitHub).

## Les modules des autres

Un module est un petit fichier texte (`.pbmodule`), pas un programme. Patchbay Audio le vérifie avant de l'utiliser, et il ne peut ni ouvrir tes fichiers ni utiliser le réseau. Les modules envoyés à la [boutique](https://github.com/InWar1902/patchbay-modules) sont vérifiés automatiquement, puis acceptés à la main. Un module peut quand même être fort : garde le volume bas la première fois.

## Le compiler soi-même

Il faut Visual Studio 2022 ou plus récent (outils C++ pour le bureau), CMake 3.22+ et Git. JUCE est téléchargé automatiquement.

```
cmake -S . -B build
cmake --build build --config Release
```

Le logiciel se trouve ensuite dans `build/PatchbayAudio_artefacts/Release`. L'option `--selftest` lance les tests automatiques ; le résultat va dans `selftest.txt`.

## Questions et bugs

Ouvre une [**Issue**](https://github.com/InWar1902/patchbay-audio/issues) sur cette page. Indique ta version de Windows, les appareils de ton circuit et ce que tu entends.

## Licence

Patchbay Audio est un logiciel libre sous licence [GNU Affero General Public License v3](LICENSE). Tu peux l'utiliser, l'étudier, le modifier et le partager ; si tu distribues une version modifiée, tu dois partager son code sous la même licence. Il est fourni sans aucune garantie.

Construit avec [JUCE](https://juce.com). Les autres composants sont listés dans [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). VST est une marque déposée de Steinberg Media Technologies GmbH. VBAN, Voicemeeter et VB-CABLE sont des produits de VB-Audio Software. Ce projet n'est lié à aucune de ces deux sociétés.

Réalisé avec l'aide de Claude (Anthropic).

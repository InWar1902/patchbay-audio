<p align="center"><img src="docs/images/icon.png" width="96" alt=""></p>
<h1 align="center">Patchbay Audio</h1>
<p align="center">A real-time modular audio patchbay for Windows.<br>
Plug your mic, music and apps into effects with cables, and send the sound wherever you want.</p>
<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

![A circuit with animated cables](docs/images/main.png)

> **Beta (0.10).** It works, but it has only been used on a few setups so far. Start with the volume low.

## What it does

- **Cables, not menus.** Add boxes, connect them, and hear the result right away. Lights travel along the cables wherever sound flows, so you can see where it stops.
- **Several devices at once.** Combine different microphones, inputs and outputs in the same circuit.
- **23 built-in modules**, each with an on/off button and a help page. Effects come with presets.
- **Make your own modules**, without code (pick from more than 60 ready-made bricks) or with a small, simple language. Choose the settings, icon and colours.
- **A free module shop.** Browse and install modules made by others, without an account. Publishing one needs a free GitHub account.
- **Your VST3 plugins** can be used as boxes, next to the built-in modules.
- **Sound over the network (VBAN).** Use a phone as a microphone, or exchange sound with Voicemeeter or another PC.
- **Ready-made circuits** for streaming, podcasts, music and headphones.
- **English and French**, 11 themes, undo/redo.

| Folder | Modules |
|---|---|
| Inputs / outputs | Input, Output, VBAN Input, VBAN Output, System volume |
| Mic and voice | Noise reduction, Gate, De-esser |
| EQ and volume | 8-band EQ, 3-band EQ, Gain |
| Dynamics | Compressor, Limiter, Multiband, Bass control |
| Tone colour | Saturation, Sparkle |
| Space and stereo | Reverb, Delay, Stereo, Headphones |
| Modulation | Chorus, Phaser |

## Screenshots

| Dynamics (Cyberpunk theme) | Matrix theme, hanging cables |
|---|---|
| ![Gate, compressor and limiter](docs/images/dynamics.png) | ![Matrix theme](docs/images/matrix.png) |
| **Settings** | **Built-in guide** |
| ![Settings](docs/images/settings.png) | ![Guide](docs/images/guide.png) |
| **Make a module: the sound** | **Make a module: the look** |
| ![Bricks and their settings](docs/images/creator.png) | ![Colours, icon and style](docs/images/look.png) |

## Install

1. Download the `.zip` from the [**Releases**](https://github.com/InWar1902/patchbay-audio/releases) section of this page and extract it.
2. Run **Patchbay Audio.exe**. There is nothing to install.
3. Choose your devices in the Input and Output boxes, then click **Start**.

**Windows shows a warning?** The app is not signed, because a signing certificate usually costs money. If you downloaded it from this page, click *More info*, then *Run anyway*. If you prefer, you can build it yourself from the source code.

Needs 64-bit Windows. Developed and tested on Windows 11.

## Good to know

- **It does not create virtual cables.** To send the sound to Discord, OBS or a game, you need a virtual audio cable such as [VB-CABLE](https://vb-audio.com/Cable/), then choose it in the Output box.
- **Avoid loops.** Do not send the output back into the input: use headphones when a microphone is on.
- **Bluetooth headsets:** using their microphone makes Windows switch them to low "phone call" quality.
- **Your data stays on your PC.** Settings are in `%APPDATA%\PatchbayAudio`. The app only uses the network if you add a VBAN module or open the module shop (served by GitHub).

## Modules made by others

A module is a small text file (`.pbmodule`), not a program. Patchbay Audio checks it before using it, and it cannot open your files or use the network. Modules sent to the [shop](https://github.com/InWar1902/patchbay-modules) are checked automatically, then accepted by hand. A module can still be loud: keep the volume low the first time.

## Build it yourself

You need Visual Studio 2022 or later (C++ desktop tools), CMake 3.22+ and Git. JUCE is downloaded automatically.

```
cmake -S . -B build
cmake --build build --config Release
```

The app is then in `build/PatchbayAudio_artefacts/Release`. Run it with `--selftest` to run the automatic tests; results go to `selftest.txt`.

## Questions and bugs

Open an [**Issue**](https://github.com/InWar1902/patchbay-audio/issues) on this page. Say which version of Windows you use, which devices are in your circuit, and what you hear.

## Licence

Patchbay Audio is free software under the [GNU Affero General Public License v3](LICENSE). You can use, study, change and share it; if you distribute a modified version, you must share its source code under the same licence. It comes with no warranty.

Built with [JUCE](https://juce.com). Other components are listed in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). VST is a registered trademark of Steinberg Media Technologies GmbH. VBAN, Voicemeeter and VB-CABLE are products of VB-Audio Software. This project is not affiliated with either company.

Made with the help of Claude (Anthropic).

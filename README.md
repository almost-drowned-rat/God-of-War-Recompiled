<p align="center">
  <img src="assets/icon_256.png" alt="God of War Recompiled" width="160">
</p>

<h1 align="center">God of War Recompiled</h1>

<p align="center">
  <b>God of War (PS2) as native PC code - translated and compiled from your own disc on your own PC.</b>
</p>

<p align="center">
  <a href="https://github.com/almost-drowned-rat/God-of-War-Recompiled/releases"><img alt="Latest release" src="https://img.shields.io/github/v/release/almost-drowned-rat/God-of-War-Recompiled?include_prereleases&label=release"></a>
  <img alt="Open beta" src="https://img.shields.io/badge/status-open%20beta-orange">
  <img alt="Windows" src="https://img.shields.io/badge/platform-Windows-informational">
  <img alt="Vulkan 1.3" src="https://img.shields.io/badge/renderer-Vulkan%201.3-red">
  <a href="LICENSE"><img alt="GPL-3.0" src="https://img.shields.io/badge/licence-GPL--3.0-green"></a>
</p>

<p align="center">
  <a href="#highlights">Highlights</a> ·
  <a href="#play-in-three-steps">Play in three steps</a> ·
  <a href="#what-you-need">What you need</a> ·
  <a href="#features">Features</a> ·
  <a href="#known-issues">Known issues</a> ·
  <a href="#building-from-source">Building</a>
</p>

A static recompilation of *God of War* (PlayStation 2, Europe/PAL, SCES-53133) into native PC code, with a Vulkan
renderer and a set of modern extras: higher resolutions, widescreen, antialiasing, a 120 Hz mode, and a settings menu
inside the game.

> **Open beta.** The game is playable, but expect bugs - reports are very welcome (see *Known issues*).

> This project contains **no game data, no game code and no keys**. You need your own copy of the game (Europe/PAL
> disc). The download holds a translator and a compiler: on the first start it translates **your** disc's program to
> C++ and compiles it on your PC.

> **AI disclosure:**  AI assistance yes (Claude Code by Anthropic).

## Highlights

| | | |
|---|---|---|
| ⚙️ | **Native PC code, no emulator** | - the PS2's program translated to C++ ahead of time<br>- its vector units and the sound processor translated too<br>- no CPU emulation at run time<br>- the picture drawn with Vulkan<br>- window, input and sound through SDL3 |
| 💿 | **Built from your own disc** | - your Europe/PAL disc image, ISO or CHD<br>- translated and compiled on your own PC<br>- your disc unpacked into the `game` folder<br>- disc images only read, never changed<br>- keep the `game` folder and you need no disc image again |
| 🕹️ | **60 Hz and 120 Hz** | - the PAL game at 60 Hz (movies at their own speed)<br>- FRAME RATE 120: the game's logic at 120 per second |
| 🖥️ | **Resolution and widescreen** | - higher render resolutions<br>- 16:9, 16:10, 21:9 and 32:9 - widened, never stretched<br>- window, fullscreen or borderless |
| ✨ | **Post processing** | - antialiasing (FXAA, SMAA)<br>- anisotropic filter<br>- upscaling (bilinear or AMD FSR 1) and sharpening |
| 🩸 | **Game enhancements** | - GOD OF WAR II CONTROLS<br>- SKIP CUTSCENES<br>- BETTER SHADOWS, NATURAL SHADOWS<br>- BLOOD STAYS<br>- AUTO QTE, CIRCLE MASH, ONE PRESS CHESTS, NO KICK CHARGE<br>- each on or off |
| 🧰 | **RECOMP OPTIONS** | - a settings menu inside the game's own OPTIONS menu<br>- drawn in the game's own style |
| 🎮 | **Controls** | - a controller works as a DualShock 2, with rumble<br>- keyboard, with BUTTON MAPPING<br>- button icons for PlayStation, Xbox or Nintendo controllers<br>- Alt+Enter: window or fullscreen<br>- F1: the performance overlay |
| 🛟 | **Crash reports** | - after a crash: a zip with the log, your settings and the system's details<br>- `data/logs` holds what the last run did<br>- attach it to an issue |

## Play in three steps

1. **Download** `GoW1-windows-x86_64.zip` from the [latest release](https://github.com/almost-drowned-rat/God-of-War-Recompiled/releases/latest) and unzip `gow1_launcher.exe` into a folder you can write to.
2. **Start it and pick your disc image** - *God of War* (Europe/PAL, SCES-53133) as ISO or CHD.
3. **Press Go and wait once (about 10 minutes)** while your game is translated and compiled - then play. Every later start goes
   straight in.

---

## What you need

| Requirement | Details |
|---|---|
| Processor | AVX2 |
| Graphics | Vulkan 1.3 |
| Game | your *God of War* (Europe/PAL, SCES-53133) disc image, ISO or CHD |
| Space | about 8 GB, and about 16 GB free during the first start (a temporary copy of the disc) |
| First start | about 10 minutes, once (on my PC; longer on slower ones) |

## Getting started

Direct download of the latest release:
[`GoW1-windows-x86_64.zip`](https://github.com/almost-drowned-rat/God-of-War-Recompiled/releases/latest/download/GoW1-windows-x86_64.zip)

1. Download `GoW1-windows-x86_64.zip` from the [Releases](../../releases) page and unzip `gow1_launcher.exe` into a
   folder you can write to (not *Program Files*) - the game keeps its saves and settings in that folder. (The zip's
   `recomplauncher.json` is for RecompLauncher.)
2. Start it - it is the only program on top of the folder, now and later. A small window asks for your disc image
   and the folder the game is set up in.
3. Press **Go**. The first start translates and compiles the game (into the `data` folder) and **unpacks your disc
   into its `game` folder**. From then on the game reads everything from there: your disc image is needed only this
   once (it is only read, never changed or deleted). You can close the window while this runs: it asks first, then
   stops cleanly, and the next start begins again from the start.

**Keep the `game` folder** and you need no disc image again: on a new PC, choose that folder in the setup window's
first line instead of an image.

## Features

<details>
<summary><b>RECOMP OPTIONS</b></summary>

The game's OPTIONS hold **RECOMP OPTIONS**, pages drawn in the game's own style: display (window / fullscreen /
borderless, render resolution, aspect ratio), post processing (antialiasing, anisotropic filter, upscaling,
sharpening), performance (V-sync, FRAME RATE 60 / 120, the overlay), button mapping and the game enhancements.

- **FRAME RATE 120** runs the game's logic at 120 per second - smoother motion on a 120 Hz display; it needs a
  strong CPU. 60 is the safe choice.
- **Texture filtering FAST** uses the graphics card's own filtering: lighter on weak graphics cards.

</details>

<details>
<summary><b>Game enhancements</b></summary>

- **GOD OF WAR II CONTROLS** - the controls of the second game.
- **SKIP CUTSCENES** - every movie can be skipped the first time too.
- **BETTER SHADOWS**, **NATURAL SHADOWS**.
- **BLOOD STAYS** - blood on the floor lasts longer.
- **AUTO QTE** - button prompts pass by themselves (OFF / ON / AUTO).
- **CIRCLE MASH** - doors, levers and struggles need one press, or none.
- **ONE PRESS CHESTS** - chests open with one press of R1 instead of holding it.
- **NO KICK CHARGE** - the kick is at full strength at once.

All are off by default.

</details>

<details>
<summary><b>Controls</b></summary>

- A controller works as a DualShock 2, **with rumble**.
- Keyboard, with BUTTON MAPPING in RECOMP OPTIONS.
- Alt+Enter switches between window and fullscreen, F1 shows or hides the performance overlay.

</details>

## Files in the game's folder

| File | What it is |
|---|---|
| `gow1_launcher.exe` | start here |
| `game\` | your disc, unpacked - keep it as your backup |
| `data\` | the built game and everything the launcher made; `data\logs\` holds what the last run did - please attach it to a bug report |
| `pc_settings.ini` | your settings |
| `memcard\` | your memory card: the game's saves |
| `crash reports\` | after a crash: a zip with the log, your settings and the system's details - attach it to an issue |

## Known issues

- This is an **open beta**. If something looks or sounds wrong, please open an issue with the log.
- Movies are shown in 4:3, with bars at the sides.
- At very wide aspect ratios (32:9) the button symbols can look blocky.
- In a new game the HUD stays in the middle (4:3) until the first pickup; after that it sits at the screen's edges.
- **FRAME RATE 120** needs a strong CPU; 60 is the safe choice.

## Building from source

This repository holds the port's own code (`games/gow1/port`: the game's hooks, the OPTIONS and RECOMP OPTIONS
pages), its configuration and analysis scripts (`tools/analysis`); the toolkit is
[Option-P](https://github.com/almost-drowned-rat/Option-P) (the `engine` submodule), the same one as
[God of War II Recompiled](https://github.com/almost-drowned-rat/God-of-War-2-Recompiled) and
[Zone of the Enders Recompiled](https://github.com/almost-drowned-rat/ZoneOfTheEnders-Recompiled). The release is built with the
toolkit's `tools/player_release.py`; the translation itself runs from your disc image.

## Credits and licences

- The toolkit, Option-P, is my fork of [ps2-port-engine](https://github.com/danielgomesvieira2000/ps2-port-engine).
- Fonts and libraries: Liberation Sans (SIL Open Font License 1.1), SDL3 (zlib), stb_truetype and stb_image (MIT /
  public domain), pl_mpeg (MIT), miniz (MIT), xxHash (BSD-2-Clause), bcdec (MIT), minimp3 (CC0), AMD FidelityFX FSR 1
  (MIT), SMAA (MIT), libchdr (BSD-3-Clause). Their licence texts are in the toolkit's `LICENSES` folder.
- Keyboard & mouse icons: [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0).
- [PCSX2](https://pcsx2.net) served as a reference for comparisons during development; no code was taken.

This project is licensed under the GNU General Public License v3.0 (see `LICENSE`).

*God of War* is a trademark of Sony Interactive Entertainment. This project is not affiliated with, endorsed by or
sponsored by Sony Interactive Entertainment or Santa Monica Studio.

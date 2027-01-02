# Snakes (N-Gage) Decompilation & HD Port

[![CI](https://github.com/Naxeron/snakes-decomp/actions/workflows/ci.yml/badge.svg)](https://github.com/Naxeron/snakes-decomp/actions/workflows/ci.yml)
[![Release](https://github.com/Naxeron/snakes-decomp/actions/workflows/release.yml/badge.svg)](https://github.com/Naxeron/snakes-decomp/releases)

A clean-room C11 decompilation and native HD PC / Android port of **Snakes** (`6r45_1.app`, Nokia / IOMO, Symbian OS 6.1 / N-Gage).

<p align="center">
  <img src="docs/screenshots/gameplay-hd.png" alt="Snakes HD widescreen gameplay" width="100%">
</p>

## Highlights

- **100% Native C11 Decompilation** — Full game logic, 3D math, arena/snake/BIX gameplay, groove synth, and Symbian UI preserved bit-for-bit in [`decomp/`](decomp/).
- **HD OpenGL 3.3 / GLES 3.0 Renderer** — Float32 GPU 3D pipeline, 24-bit lighting, cyber-glass floor tiles, smooth horizon fog, dual-scale neon bloom, MSAA, 4xBRZ sprites, FreeType fonts, high-FPS 3D interpolation, and edge-to-edge widescreen & portrait modes.
- **Instant Vanilla / Upgraded Toggle** — Switch live between the authentic 2005 `176×208` look and the HD remaster (`F5` or in-game **Options → Preferences → Visuals**).
- **15-Voice Stereo DSP Audio** — 44.1 kHz floating-point remix of the original groove stems and SFX with stereo room reverb (or toggle raw 8 kHz mono with `F7`).
- **6-Language Repo Locales + Russian** — Editable UTF-8 JSON translations (`en`, `fr`, `de`, `es`, `it`, `ru`) in [`port/lang/`](port/lang/) covering the full game, level names/briefings, HUD banners, port settings menus, touch controls, and Android UI — embedded at build time with optional runtime JSON overrides and full Cyrillic support in both HD and `176×208` Vanilla modes.
- **Cross-Platform LAN Multiplayer & Android Port** — Play over local Wi-Fi/LAN across desktop and Android, with native OpenGL multi-touch controls and 1:1 in-game settings.

## Screenshots

| Original 2005 (`decomp/`, `176×208`) | HD Remaster (`port/`, `1280×720`) |
| :---: | :---: |
| <img src="docs/screenshots/original-2005.png" alt="Original 2005 software renderer" height="320"> | <img src="docs/screenshots/upgraded-hd.png" alt="HD widescreen remaster" height="320"> |

| Native 1:1 In-Game Settings | Android Portrait & Native Touch |
| :---: | :---: |
| <img src="docs/screenshots/settings-menu.png" alt="Native in-game Visuals settings menu" height="320"> | <img src="docs/screenshots/mobile-portrait.png" alt="Full-screen portrait mode with native touch controls" height="320"> |

## Downloads & Game Files

Prebuilt portable binaries for **Android** (Universal APK), **Windows** (`x86_64`), **macOS** (Apple Silicon `arm64`), and **Linux** (`x86_64`) are published on [GitHub Releases](https://github.com/Naxeron/snakes-decomp/releases).

> **Clean-room project**: No copyrighted game files are included in this repository or in releases. Supply your own copy of **Snakes** from Nokia N-Gage (`6R45_1` folder / `.zip`) or Symbian S60 2nd/3rd Edition (`.sis` / `.sisx`).
>
> - **Desktop**: Place your game files in `apps/6r45_1/` next to the binary (or pass `--app-dir <dir>`).
> - **Android**: Import your `.zip`, `.sis`/`.sisx`, or extracted folder directly from the in-game setup screen.

## Repository Layout

The repository keeps the original bit-exact decompilation completely separate from the enhanced release port:

| Directory | Contents |
| --- | --- |
| [`decomp/`](decomp/) | Untouched, standalone C11 decompilation of `6r45_1.app` (original `176×208` software rasterizer, 8 kHz mono audio, Symbian HLE, RE scripts, and `verify_parity.py` baseline). |
| [`port/`](port/) | Enhanced cross-platform PC & Android release codebase built by CI & GitHub Releases (GPU 3D renderer, HQ DSP audio, LAN multiplayer, Controls Lab, native port menus, touch UI, Android Gradle/NDK project). |
| [`docs/`](docs/) | Build instructions, controls/CLI reference, architecture notes, and screenshots. |

## Quick Build

**Release HD Port (`port/`)** — requires CMake >= 3.19, C11 compiler, `SDL3`, `FreeType 2`, `OpenGL`, `zlib`:

```bash
cmake -S port -B port/build -G Ninja
cmake --build port/build
./port/build/snakes_recomp
```

**Original Bit-Exact Decompile (`decomp/`)** — requires CMake >= 3.19, C11 compiler, `SDL3`, `zlib` only:

```bash
cmake -S decomp -B decomp/build -G Ninja
cmake --build decomp/build
python3 decomp/tools/verify_parity.py
```

## Documentation

- [**Building, Android APK & CI/Releases**](docs/BUILDING.md) — Desktop & Android build steps, dependencies, and release signing.
- [**Controls, Hotkeys & CLI Options**](docs/CONTROLS_AND_CLI.md) — Keyboard/gamepad bindings, live `F2`–`F12` toggles, INI settings, and CLI flags.
- [**Architecture & Parity Verification**](docs/ARCHITECTURE.md) — Detailed breakdown of `decomp/` vs `port/`, Android features, and bit-exact verification.

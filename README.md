# Snakes (N-Gage) Decompilation & HD Port

[![CI](https://github.com/Naxeron/snakes-decomp/actions/workflows/ci.yml/badge.svg)](https://github.com/Naxeron/snakes-decomp/actions/workflows/ci.yml)
[![Release](https://github.com/Naxeron/snakes-decomp/actions/workflows/release.yml/badge.svg)](https://github.com/Naxeron/snakes-decomp/releases)

A standalone clean-room C11 decompilation and native HD PC / Android port of **Snakes** (`6r45_1.app`, Nokia / IOMO, Symbian OS 6.1 / N-Gage).

All original game logic, 3D math, camera/frustum pipeline, display-list builder, software rasterizer, audio groove synth, arena/snake/BIX gameplay, native multi-touch controls, and Symbian UI are implemented in C (~58k LOC across `src/`), paired with an optional OpenGL 3.3 / OpenGL ES 3.0 HD renderer (24-bit smooth Blinn-Phong lighting, cyber-glass floor tiles, smooth pure-black GPU horizon fog, depth-tapered AA neon lines, glowing plasma orb particles, alpha-aware 4xBRZ HD sprite upscaling, dual-scale Screen-Blended Neon Bloom, FreeType HD typography, true 3D high-FPS interpolation, full edge-to-edge widescreen & portrait support) and a 15-voice 44.1 kHz floating-point stereo DSP audio engine.

## Downloads

Prebuilt binaries are published on [GitHub Releases](https://github.com/Naxeron/snakes-decomp/releases):

- **Android (Universal APK — `arm64-v8a`, `armeabi-v7a`, `x86_64`)**: `SnakesHD-<version>-android.apk` (Android 7.0+ / API 24+, 16 KB page-size aligned for Android 15+)
- **Windows (x86_64 portable ZIP)**: `snakes-decomp-<version>-windows-x86_64.zip` (`snakes_recomp.exe` + bundled `SDL3.dll`)
- **macOS (Apple Silicon `arm64` portable bundle)**: `snakes-decomp-<version>-macos-arm64.tar.gz` (`snakes_recomp` + bundled `libSDL3.0.dylib`)
- **Linux (x86_64 portable bundle)**: `snakes-decomp-<version>-linux-x86_64.tar.gz` (`snakes_recomp` + bundled `libSDL3.so.0`)
- **Checksums**: `SHA256SUMS.txt`

> **Clean-room builds**: No copyrighted game files are bundled in this repository, CI artifacts, or releases. Provide your own Nokia N-Gage (`6R45_1` `.zip` / folder) or Symbian S60 2nd/3rd Edition (`.sis` / `.sisx`) **Snakes** game files.

## Requirements

- **OS**: Linux (`x86_64`), Windows (`x86_64`), macOS (Apple Silicon `arm64`), or Android 7.0+ (API 24+)
- **Build tools**: CMake >= 3.19, C11 compiler (`gcc`, `clang`, or MSVC), Ninja / Make / Visual Studio
- **Libraries**: `SDL3`, `FreeType 2`, `OpenGL`, `zlib`
- **Game files (not included)**: Your own copy of **Snakes** game assets placed in `apps/6r45_1/` — either the N-Gage `6r45_1` files (`6r45-zz01.pak`..`6r45-zz05.pak`, `.r01`..`.r05`; `6r45_1.app` optional), Symbian S60 2nd Edition (e.g. Nokia N70) extracted files, or Symbian S60 3rd Edition extracted `.sis`/`.sisx` assets (`6r45-zz01.pakc`..`6r45-zz05.pakc`, `6r45_1b.r01`..`.r05`)

## Building

```bash
cmake -B build -G Ninja
cmake --build build
```

## Running

Run from the project root (or from `build/` — the executable automatically searches `./apps/6r45_1` and `../apps/6r45_1`). Desktop preferences are saved automatically to `saves/snakes.ini` whenever you toggle live hotkeys (CLI flags override `snakes.ini`; pass `--no-ini` to ignore it):

```bash
./build/snakes_recomp
```

### CLI Options

| Flag | Description |
| --- | --- |
| `--app-dir <dir>` | Custom path to `6r45_1` game files (default: `apps/6r45_1`) |
| `--save-dir <dir>` | Custom save directory (default: `saves/`) |
| `--no-ini` | Ignore and skip saving `saves/snakes.ini` |
| `--vanilla` | Boot with authentic 2005 Nokia N-Gage visuals (`176x208` software, `4:5`, 21 FPS, pixel sprites/font) |
| `--upgraded` | Boot with full HD remaster visuals (OpenGL HD, Widescreen, 60+ FPS, 24-bit lighting, bloom, fog, 4x MSAA, 4xBRZ, HD font) |
| `--software` | Boot in bit-exact original `176x208` software rasterizer mode |
| `--no-widescreen` | Boot in original `4:5` aspect ratio |
| `--raw-audio` | Use bit-exact original 4-channel 8 kHz mono mixer instead of 44.1 kHz stereo DSP |
| `--no-reverb` / `--reverb` | Disable or enable Studio Space stereo room reverb (HQ audio mode) |
| `--volume <0-100>` | Host master output volume (`0` = muted, `100` = full) |
| `--pixel-font` | Use original bitmap pixel font instead of FreeType HD font |
| `--no-high-fps` | Run at original ~21.3 FPS game tick cadence without 3D interpolation |
| `--no-fog` | Disable GPU horizon fog & seamless toroidal wrapping |
| `--no-hd-shaders` / `--hd-shaders` | Disable or enable HD 24-bit lighting, cyber-glass tiles & depth-tapered AA lines |
| `--no-bloom` / `--bloom` | Disable or enable dual-scale Screen-Blended 3D Neon Bloom |
| `--msaa <0\|2\|4>` | Select MSAA sample count (`0` = off, `2` = 2x, `4` = 4x) |
| `--fps` | Show compact FPS & frame-time HUD badge |
| `--pixel-sprites` / `--smooth-sprites` / `--hd-sprites` | Select 2D sprite upscaling (`Pixel`, `Smooth` bilinear + alpha-bleed, or `4xBRZ` default) |
| `--no-vsync` | Disable VSync |
| `--skip-intro` | Skip boot splash logos and jump straight to the main menu |
| `--ctrl-tap-latch` | Latch brief directional taps until the next game tick |
| `--ctrl-turn-queue` | Enable 2-step turn buffering across consecutive grid turns |
| `--ctrl-corner-grace <0-2>` | Corner-turn grace window in ticks (`0` = off, `1`–`2` = retry buffered turn across turns) |
| `--ctrl-steer-mode <0-2>` | Steering mode (`0` = Original relative L/R, `1` = 4-Way Fixed, `2` = 4-Way Chase) |
| `--ctrl-turn-snap <0-100>` | Turn-commit interpolation responsiveness (`0` = original, `100` = instant) |
| `--ctrl-cam-stiffness <35-100>` | Camera follow damping stiffness (`35` = smooth/floaty, `100` = tight) |
| `--ctrl-low-latency` | Reduce frame pacing latency on supported displays |
| `--headless <steps>` | Run headless for `<steps>` virtual ticks (`--gl-headless`, `--demo`, `--dump-wav <file>`) |

## Controls

### Gameplay & Menus

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Move / Navigate | Arrow keys or `WASD` | D-Pad / Left Stick |
| Select / Confirm | `Enter` / `Space` | `A` / Cross |
| Boost (`5`) | `Z` / `5` | `X` / Square / `RT` |
| Secondary (`7`) | `X` / `7` | `Y` / Triangle / `LT` |
| Left Softkey | `Q` / `F1` | `Back` / `LB` |
| Right Softkey / Pause | `E` / `Esc` | `B` / Circle / `Start` / `RB` |
| In-Game Options Menu | `F2` (or Main/Pause → Options) | Main/Pause → Options |
| Backspace | `Backspace` | — |
| Numpad `0`–`9`, `*`, `#` | `0`–`9`, `-`, `=` | — |

Gamepads with force feedback receive live rumble cues on pickups, boosts, combos, wall impacts, and crashes.

### Live Enhancement Toggles

| Key | Feature |
| --- | --- |
| `F2` | Open / close native Snakes **Settings** / **Pause Options** menu (`Visuals`, `Controls`, `Sound`, `Language`) |
| `F3` | Cycle controls preset (`Original` / `Crisp` / `Arcade`) |
| `F4` | Toggle compact FPS & frame-time HUD badge |
| `F5` | Toggle Visual Preset (`Vanilla` authentic 2005 `176x208` vs `Upgraded` HD remaster) |
| `Shift+F5` | Cycle MSAA anti-aliasing (`4x` / `2x` / `Off`) |
| `F6` | Toggle Full Aspect (full-screen edge-to-edge Widescreen & Portrait) vs original `4:5` |
| `F7` | Toggle 44.1 kHz 15-voice stereo DSP audio vs original 4-ch 8 kHz mono |
| `Shift+F7` | Toggle Studio Space stereo room reverb (HQ audio mode) |
| `F8` | Toggle FreeType HD font vs original bitmap pixel font |
| `Shift+F8` | Cycle 2D sprite upscaling (`4xBRZ` / `Smooth` / `Pixel`) |
| `F9` | Toggle true 3D High-FPS (`60/120/144+ Hz` VSync) vs original ~21 FPS |
| `F10` | Toggle per-pixel GPU horizon fog & seamless toroidal arena wrapping |
| `Shift+F10` | Toggle HD Lighting (24-bit sheen, cyber-glass tiles & depth-tapered AA lines) |
| `F11` / `Alt+Enter` | Toggle fullscreen |
| `F12` | Toggle dual-scale Screen-Blended 3D Neon Bloom |

## Project Layout

- `src/main.c` — Portable SDL3 window/input/audio/rumble loop, INI config, CLI flags, headless driver
- `src/decomp/` — Clean-room C decompilation of `6r45_1.app` (engine, 3D math/camera/mesh, arena/level loader, snake/BIX/entities, audio synth, UI, native port options & touch menu input in `menu_port_options.c`, software rasterizer, dispatch)
- `src/runtime/` — Symbian E32/EUSER/Cone/FS/Gfx HLE runtime, virtual memory, feature hooks, INI persistence, 3D scene interpolation (`interp.c`)
- `src/renderer/` — OpenGL 3.3 Core / OpenGL ES 3.0 MSAA HD renderer with 24-bit lighting, cyber-glass shaders, pure-black horizon fog, dual-scale Screen-Blended Bloom, alpha-aware 4xBRZ sprite upscaler (`xbrz_lite.c`), FreeType atlas, native touch UI primitives & FPS HUD
- `src/platform/` — Native in-game C/OpenGL/SDL3 multi-touch controls (`touch_controls.c`) & Android JNI bridge (`android_bridge.c`)
- `src/audio/` — 44.1 kHz 15-voice (3 Groove music stems + 12 polyphonic SFX) floating-point stereo DSP engine with harmonic exciter, bass warmth, stereo room reverb, seam de-clicking & peak limiter
- `tools/` & `recomp/` — Reverse-engineering, dispatch-generation, and parity-verification utilities

## Parity Verification

Software mode (`--software --raw-audio --no-ini`) maintains bit-exact frame and PCM audio parity with the original ARM executable. With `apps/6r45_1/` in place and a clean save directory, verify against `analysis/golden_baseline.json`:

```bash
python3 tools/verify_parity.py
```

## Android Port

The `android/` directory contains a native Android Gradle/NDK port using SDL3, OpenGL ES 3.0 MSAA, FreeType HD fonts, and true edge-to-edge portrait & landscape rendering:

- **User-supplied game files & save backups (100% in-game)**: On first launch, a clean-room 1:1 Snakes-styled setup screen imports your own **Snakes** package via Android's file picker — supporting N-Gage `6R45_1` `.zip` archives, Symbian S60 3rd Edition `.sis`/`.sisx` installers (standalone or inside a `.zip`, with automatic Blowfish `.pakc` decryption and compressed Unicode `.rXX` decoding), Symbian S60 2nd Edition (e.g. Nokia N70) `.sis` installers, or an extracted game folder — and boots directly into the game. Once imported, the app launches straight into Snakes every time, and **Options → Settings → Game Files** runs natively as a 1:1 Snakes `CMenuPage` with live save backup export, hot-reloading save restore, edition switching, and native asset removal confirmation.
- **True full-screen Portrait & Landscape + 100% native in-game touch controls**: Both Portrait and Landscape render edge-to-edge across the entire display (including behind display cutouts, with full-bleed 2D scrolling menu wallpaper and extended vertical 3D frustum). All touch controls are rendered natively inside Snakes' own OpenGL renderer (using the exact Symbian RGB444 palette, cyber-glass sheen, and HD FreeType / Vanilla Symbian pixel font) and driven directly by SDL3 multi-touch with zero Android view overlay. Gameplay controls automatically hide during menus (leaving direct touch on every button, selector, and slider), adapt HUD positioning to stay clear of cutouts and thumb zones, support **D-Pad**, **L/R Pads**, and **Swipe/Tap** layouts, left-handed mirroring, size (`80%–125%`) & opacity sliders, UI/gameplay haptics, and automatic hide when Bluetooth/USB gamepads are connected.
- **1:1 Native In-Game Settings with Vanilla & Upgraded presets**: All Visuals (**Vanilla** authentic 2005 `176x208` vs **Upgraded** HD remaster + **HD Effects**), Controls (**Original** / **Crisp** / **Arcade** + **Control Tuning** + classic **Key Bindings**), **Sound** (native **Sounds** / **Music** / **Volume** sliders + **HD Audio** & **Reverb**), **Touch** & **Deck Style**, **Language**, and **Game Files** are built directly out of Snakes' own native `CMenuPage` widgets inside the real Settings and Pause Options menus. Android **Audio Focus** smoothly ducks notifications and pauses cleanly for calls or other media (muting Volume to minimum releases focus so background music/podcasts keep playing).

### Building the APK

Requires Android SDK (API 35), NDK `27.3.13750724`, CMake `3.31.6`, and JDK 17+. The Gradle build automatically fetches the official SDL3 Android Prefab AAR and builds FreeType via CMake `FetchContent`:

```bash
cd android
./gradlew assembleDebug
```

To build a release APK with custom version metadata:

```bash
cd android
./gradlew assembleRelease -PversionName=0.2.0 -PversionCode=200
```

By default, `assembleRelease` falls back to the Android debug signing key so the APK is immediately installable. To sign with a release keystore locally, export `ANDROID_KEYSTORE_PATH`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, and `ANDROID_KEY_PASSWORD` before running `assembleRelease`.

## CI & Releases (GitHub Actions)

- **Continuous Integration** (`.github/workflows/ci.yml`): Runs on every push and pull request to `main`, verifying clean-room asset hygiene and building **Linux (`x86_64`)**, **Windows (`x86_64`)**, **macOS (`arm64`)**, and the universal **Android APK** (`aapt2`, `apksigner`, 16 KB `zipalign`, 16 KB ELF `LOAD` alignment, clean-room APK check).
- **Automated Releases** (`.github/workflows/release.yml`): Triggered automatically when pushing a version tag matching `v*` (for example `git tag -a v0.2.0 -m "Snakes HD v0.2.0" && git push origin v0.2.0`), or manually via **Actions -> Release -> Run workflow**. Builds all four platform archives, generates `SHA256SUMS.txt`, and publishes a GitHub Release.

### Optional Android Release Signing in GitHub Actions

If no signing secrets are configured, the Release workflow signs the release APK with an ephemeral debug key so it installs out of the box (note that updating later to a differently signed APK requires uninstalling first). To sign release APKs with a persistent release key for seamless in-place upgrades:

1. Generate a keystore once locally (keep the `.jks` file and passwords backed up securely):
   ```bash
   keytool -genkeypair -v -keystore snakes-release.jks -alias snakes \
     -keyalg RSA -keysize 4096 -validity 10000
   base64 -w0 snakes-release.jks
   ```
2. Add the following repository secrets under **Settings -> Secrets and variables -> Actions**:
   - `ANDROID_KEYSTORE_BASE64` — single-line base64 output of `snakes-release.jks`
   - `ANDROID_KEYSTORE_PASSWORD` — keystore password
   - `ANDROID_KEY_ALIAS` — key alias (e.g. `snakes`)
   - `ANDROID_KEY_PASSWORD` — key password

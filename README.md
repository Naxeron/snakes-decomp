# Snakes (N-Gage) Decompilation & HD Port

[![CI](https://github.com/Naxeron/snakes-decomp/actions/workflows/ci.yml/badge.svg)](https://github.com/Naxeron/snakes-decomp/actions/workflows/ci.yml)
[![Release](https://github.com/Naxeron/snakes-decomp/actions/workflows/release.yml/badge.svg)](https://github.com/Naxeron/snakes-decomp/releases)

A standalone clean-room C11 decompilation and native HD PC / Android port of **Snakes** (`6r45_1.app`, Nokia / IOMO, Symbian OS 6.1 / N-Gage).

All original game logic, 3D math, camera/frustum pipeline, display-list builder, software rasterizer, audio groove synth, arena/snake/BIX gameplay, and Symbian UI are implemented in C (~56k LOC across `src/`), paired with an optional OpenGL 3.3 / OpenGL ES 3.0 HD renderer, widescreen support, true 3D high-FPS interpolation, smooth per-pixel horizon fog, and 44.1 kHz stereo audio upsampling.

## Downloads

Prebuilt binaries are published on [GitHub Releases](https://github.com/Naxeron/snakes-decomp/releases):

- **Android (Universal APK — `arm64-v8a`, `armeabi-v7a`, `x86_64`)**: `SnakesHD-<version>-android.apk` (Android 7.0+ / API 24+, 16 KB page-size aligned for Android 15+)
- **Linux (x86_64 portable bundle)**: `snakes-decomp-<version>-linux-x86_64.tar.gz` (includes `snakes_recomp` and bundled `libSDL3.so.0`)
- **Checksums**: `SHA256SUMS.txt`

> **Clean-room builds**: No copyrighted game files are bundled in this repository, CI artifacts, or releases. Provide your own Nokia N-Gage (`6R45_1` `.zip` / folder) or Symbian S60 2nd/3rd Edition (`.sis` / `.sisx`) **Snakes** game files.

## Requirements

- **OS**: Linux (x86_64) or Android 7.0+ (API 24+)
- **Build tools**: CMake >= 3.19, C11 compiler (`gcc` / `clang`), `pkg-config`, Ninja or Make
- **Libraries**: `SDL3`, `FreeType 2`, `OpenGL`, `zlib`
- **Game files (not included)**: Your own copy of **Snakes** game assets placed in `apps/6r45_1/` — either the N-Gage `6r45_1` files (`6r45-zz01.pak`..`6r45-zz05.pak`, `.r01`..`.r05`; `6r45_1.app` optional), Symbian S60 2nd Edition (e.g. Nokia N70) extracted files, or Symbian S60 3rd Edition extracted `.sis`/`.sisx` assets (`6r45-zz01.pakc`..`6r45-zz05.pakc`, `6r45_1b.r01`..`.r05`)

## Building

```bash
cmake -B build -G Ninja
cmake --build build
```

## Running

Run from the project root (or from `build/` — the executable automatically searches `./apps/6r45_1` and `../apps/6r45_1`):

```bash
./build/snakes_recomp
```

### CLI Options

| Flag | Description |
| --- | --- |
| `--app-dir <dir>` | Custom path to `6r45_1` game files (default: `apps/6r45_1`) |
| `--save-dir <dir>` | Custom save directory (default: `saves/`) |
| `--software` | Boot in bit-exact original `176x208` software rasterizer mode |
| `--no-widescreen` | Boot in original `4:5` aspect ratio |
| `--raw-audio` | Use raw 8 kHz mono audio instead of 44.1 kHz stereo upsampling |
| `--pixel-font` | Use original bitmap pixel font instead of FreeType HD font |
| `--no-high-fps` | Run at original ~21.3 FPS game tick cadence without 3D interpolation |
| `--no-fog` | Disable GPU horizon fog & seamless toroidal wrapping |
| `--smooth-sprites` | Enable bilinear filtering on HUD/menu sprites |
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
| Right Softkey / Pause | `E` / `Esc` / `F2` | `B` / Circle / `Start` / `RB` |
| Backspace | `Backspace` | — |
| Numpad `0`–`9`, `*`, `#` | `0`–`9`, `-`, `=` | — |

### Live Enhancement Toggles

| Key | Feature |
| --- | --- |
| `F5` | Toggle OpenGL 3.3 HD MSAA renderer vs original `176x208` software mode |
| `F6` | Toggle Widescreen (`16:9` / dynamic aspect) vs `4:5` portrait |
| `F7` | Toggle 44.1 kHz Catmull-Rom stereo audio vs raw 8 kHz mono |
| `F8` | Toggle FreeType HD font vs original bitmap pixel font |
| `F9` | Toggle true 3D High-FPS (`60/120/144+ Hz` VSync) vs original ~21 FPS |
| `F10` | Toggle per-pixel GPU horizon fog & seamless toroidal arena wrapping |
| `F11` / `Alt+Enter` | Toggle fullscreen |

## Project Layout

- `src/main.c` — SDL3 window/input/audio loop, CLI flags, headless driver
- `src/decomp/` — Clean-room C decompilation of `6r45_1.app` (engine, 3D math/camera/mesh, arena/level loader, snake/BIX/entities, audio synth, UI, software rasterizer, dispatch)
- `src/runtime/` — Symbian E32/EUSER/Cone/FS/Gfx HLE runtime, virtual memory, feature hooks, 3D scene interpolation (`interp.c`)
- `src/renderer/` — OpenGL 3.3 Core MSAA HD renderer with FreeType atlas & GPU horizon fog
- `src/audio/` — 44.1 kHz Catmull-Rom stereo upsampler
- `tools/` & `recomp/` — Reverse-engineering, dispatch-generation, and parity-verification utilities

## Parity Verification

Software mode (`--software --raw-audio`) maintains bit-exact frame and PCM audio parity with the original ARM executable. With `apps/6r45_1/` in place and a clean save directory, verify against `analysis/golden_baseline.json`:

```bash
python3 tools/verify_parity.py
```

## Android Port

The `android/` directory contains a native Android Gradle/NDK port using SDL3, OpenGL ES 3.0 MSAA, FreeType HD fonts, and both portrait & landscape layouts:

- **User-supplied game files**: On first launch, import your own **Snakes** package via Android's file picker — supports N-Gage `6R45_1` `.zip` archives, Symbian S60 3rd Edition `.sis`/`.sisx` installers (standalone or inside a `.zip`, with automatic Blowfish `.pakc` decryption and compressed Unicode `.rXX` decoding), Symbian S60 2nd Edition (e.g. Nokia N70) `.sis` installers, or an extracted game folder. No `6r45_1.app` binary is required.
- **Both orientations & touch layouts**: Portrait renders the HD 4:5 viewport above an unobstructed Nokia-style touch deck; rotating to Landscape switches live to widescreen 3D with translucent floating controls. Switch between **D-Pad**, **L/R Pads**, and **Swipe/Tap** touch layouts, with quick-access **Cam**, **Brk** (Brake), and **HEX** (numpad) controls. Bluetooth/USB gamepads are supported automatically.
- **Live HD toggles & Controls Lab**: Tap `SET` in-game (or configure in the launcher) to toggle the HD OpenGL ES 3.0 renderer, widescreen, 44.1 kHz stereo audio, HD fonts, high-FPS 3D interpolation, GPU horizon fog, skip intro logos, touch opacity, haptics, and live **Controls Lab** tuning (tap-latch, 2-step turn queue, corner grace, 4-Way Fixed / 4-Way Chase steering, turn-snap, and camera follow stiffness).

### Building the APK

Requires Android SDK (API 35), NDK `27.3.13750724`, CMake `3.31.6`, and JDK 17+. The Gradle build automatically fetches the official SDL3 Android Prefab AAR and builds FreeType via CMake `FetchContent`:

```bash
cd android
./gradlew assembleDebug
```

To build a release APK with custom version metadata:

```bash
cd android
./gradlew assembleRelease -PversionName=0.1.0 -PversionCode=100
```

By default, `assembleRelease` falls back to the Android debug signing key so the APK is immediately installable. To sign with a release keystore locally, export `ANDROID_KEYSTORE_PATH`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, and `ANDROID_KEY_PASSWORD` before running `assembleRelease`.

## CI & Releases (GitHub Actions)

- **Continuous Integration** (`.github/workflows/ci.yml`): Runs on every push and pull request to `main`, verifying clean-room asset hygiene, building the Linux `x86_64` portable bundle (`snakes_recomp` + `libSDL3.so.0`), and building & verifying the universal Android APK (`aapt2`, `apksigner`, 16 KB `zipalign`, 16 KB ELF `LOAD` alignment, clean-room APK check).
- **Automated Releases** (`.github/workflows/release.yml`): Triggered automatically when pushing a version tag matching `v*` (for example `git tag -a v0.1.0 -m "Snakes HD v0.1.0" && git push origin v0.1.0`), or manually via **Actions -> Release -> Run workflow**. Builds both Linux `x86_64` and universal Android release artifacts, generates `SHA256SUMS.txt`, and publishes a GitHub Release.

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

# Snakes (N-Gage) Decompilation & HD Port

A standalone clean-room C11 decompilation and native HD PC port of **Snakes** (`6r45_1.app`, Nokia / IOMO, Symbian OS 6.1 / N-Gage).

All original game logic, 3D math, camera/frustum pipeline, display-list builder, software rasterizer, audio groove synth, arena/snake/BIX gameplay, and Symbian UI are implemented in C (~56k LOC across `src/`), paired with an optional OpenGL 3.3 HD renderer, widescreen support, true 3D high-FPS interpolation, smooth per-pixel horizon fog, and 44.1 kHz stereo audio upsampling.

## Requirements

- **OS**: Linux (x86_64)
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
| `--no-vsync` | Disable VSync |
| `--skip-intro` | Skip boot splash logos and jump straight to the main menu |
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
- **Both orientations**: Portrait renders the HD 4:5 viewport above an unobstructed Nokia-style touch control deck; rotating to Landscape switches live to widescreen 3D with translucent floating controls. Bluetooth/USB gamepads are supported automatically.
- **Live HD toggles**: Tap `SET` in-game (or configure in the launcher) to toggle the HD OpenGL ES 3.0 renderer, widescreen, 44.1 kHz stereo audio, HD fonts, high-FPS 3D interpolation, GPU horizon fog, skip intro logos, touch opacity, and haptics.

### Building the APK

Requires Android SDK (API 35), NDK `27.3.13750724`, CMake `3.31.6`, and JDK 17+. The Gradle build automatically fetches the official SDL3 Android Prefab AAR and builds FreeType via CMake `FetchContent`:

```bash
cd android
./gradlew assembleDebug
```

The debug APK is written to `android/app/build/outputs/apk/debug/app-debug.apk`.


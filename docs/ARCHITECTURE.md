# Architecture & Parity Verification

This repository separates the **untouched original decompilation** (`decomp/`) from the **enhanced PC & Android release port** (`port/`) into two independent, self-contained source trees.

---

## 1. Original Decompilation (`decomp/`)

`decomp/` is a pure, minimal C11 decompilation of the original 2005 Nokia N-Gage binary (`6r45_1.app`). It contains **zero** OpenGL, FreeType, HD shader, interpolation, LAN networking, or port-UI changes.

- `decomp/src/main.c` — Minimal SDL3 host loop displaying the authentic `176×208` RGB444 software framebuffer and raw 8 kHz mono audio, plus the deterministic headless parity driver.
- `decomp/src/decomp/` — 1:1 decompiled `6r45_1.app` modules (3D fixed-point math, camera/frustum, display-list builder, `rasterizer_sw.c` software 3D rasterizer, arena/quadtree, snake/BIX/entities, 4-channel groove synth, Symbian UI, and native C dispatch).
- `decomp/src/runtime/` — Minimal Symbian E32/EUSER/Cone/FS/Gfx/Audio HLE runtime (`cpu.h`, `mem.c`, `symbian.h`, `font.h`, `iat_table.h`, `hle*.c`).
- `decomp/recomp/` — Static ARMv4T→C reference recompiler (`arm2c.py`) and function hook registry (`decomp_hooks.py`).
- `decomp/tools/` — Reverse-engineering, disassembly, dispatch generation, PAK unpacking, and parity verification scripts.
- `decomp/golden_baseline.json` — Bit-exact MD5 hashes for 30 reference frames across boot, menus, and live 3D gameplay.

### Bit-Exact Parity Verification

With your own original `apps/6r45_1/` files present, verify that `decomp/` produces bit-exact frames and 8 kHz mono PCM WAV output:

```bash
cmake -S decomp -B decomp/build -G Ninja
cmake --build decomp/build
python3 decomp/tools/verify_parity.py
```

`verify_parity.py` runs `snakes_decomp` headlessly with an isolated temporary save directory and verifies all 30 frames against `decomp/golden_baseline.json` plus the exact 1,429,292-byte raw 8 kHz mono PCM WAV hash.

---

## 2. Enhanced Release Port (`port/`)

`port/` contains the modernized codebase used for all desktop and Android releases:

- `port/src/main.c` — Portable SDL3 window, gamepad/rumble, audio, INI persistence, CLI flags, and headless OpenGL capture driver.
- `port/src/game/` — Port-adapted game modules: native float32 GPU 3D submission hooks, Controls Lab (`snake_core.c`), responsive LAN multiplayer lockstep & interpolation (`engine_mp.c`, `view_core.c`), and S60 `.pakc` Blowfish decryption (`utils_pak_crypto.c`).
- `port/src/ui/` — Native 1:1 `CMenuPage` in-game settings (`Visuals`, `HD Effects`, `Controls`, `Control Tuning`, `Sound`, `Touch`, `Deck Style`, `Game Files`, `Multiplayer`) and direct touch/mouse menu interaction (`menu_port_options.c`).
- `port/src/renderer/` — Modular OpenGL 3.3 Core / OpenGL ES 3.0 MSAA renderer:
  - `gl_gpu3d.c` — Native float32 GPU 3D vertex pipeline with persistent VRAM-cached arena buffers and `uWorldOffset` 3×3 toroidal instancing.
  - `gl_shaders.c` — 24-bit Blinn-Phong lighting, cyber-glass floor tiles, pure-black horizon fog, depth-tapered AA neon lines, plasma orb particles, dual-scale Screen-Blended Neon Bloom, and crisp `176×208` retro FBO for Vanilla mode.
  - `gl_sprites.c` & `xbrz_lite.c` — O(1) hashed premultiplied-alpha sprite cache with single-pass Zenju 4xBRZ/6xBRZ, MMPX 2×, GPU Sharp-Bilinear Pixel-AA, Catmull-Rom Bicubic, and EWA Jinc2 filters.
  - `gl_text.c` — O(1) hashed FreeType HD glyph atlas and bitmap pixel font fallback.
  - `gl_renderer.c` — Frame lifecycle, batched 2D draw submission, quad-buffered ring VBOs, and FPS HUD.
- `port/src/audio/` — 44.1 kHz 15-voice (3 groove stems + 12 polyphonic SFX) floating-point stereo DSP engine with harmonic exciter, bass warmth, Studio Space stereo room reverb, seam de-clicking, and peak limiter (`audio_hq.c`).
- `port/src/net/` — Cross-platform UDP/TCP LAN discovery, lobby, and low-latency session sync (`lan_comms.c`).
- `port/src/platform/` — Native OpenGL/SDL3 multi-touch controls (`touch_controls.c`), Android JNI bridge (`android_bridge.c`), Web/Emscripten bridge (`web_bridge.c`), and PC Send Game portable ZIP bundler + offline LAN HTTP share server with ISO/IEC 18004 QR overlay (`pc_send_game.c`, `qr_encode.c`).
- `port/lang/` — Human-readable UTF-8 JSON locale files (`en.json`, `fr.json`, `de.json`, `es.json`, `it.json`, `ru.json`) containing all game resource strings, level names & tutorial briefings, HUD popup banners, port menu labels, and touch control labels. Embedded into the binary at build time via `port/cmake/embed_locales.cmake` (pure CMake, zero Python build dependency) with optional runtime per-key overrides loaded from `lang/<code>.json`.
- `port/src/runtime/` — Symbian HLE with 32-bin O(1) segregated free-list guest allocator (`mem.c`), clean-room `.rodata` synthesis (`rodata_synth.c`), embedded/override localization engine (`i18n.c`), Cyrillic-extended bitmap pixel font (`font.h`), S60 2nd/3rd Edition asset loader (`s60_assets.c`), high-FPS 3D scene interpolation (`interp.c`), and preset/INI configuration (`hooks.c`).
- `port/android/` — Native Android Gradle/NDK port.

---

## 3. Android Port Details

- **100% In-Game Asset Importer & Save Backups**: On first launch, a clean-room 1:1 Snakes-styled setup screen imports user-supplied N-Gage `6R45_1` `.zip` archives, Symbian S60 3rd Edition `.sis`/`.sisx` packages (with automatic Blowfish `.pakc` decryption and compressed Unicode `.rXX` decoding), S60 2nd Edition `.sis` installers, or an extracted game folder. Once imported, **Options → Preferences → Game Files** provides live save backup/restore, edition switching, and asset removal natively inside Snakes.
- **Full-Screen Portrait & Landscape + Native Touch Controls**: Both orientations render edge-to-edge (including behind display cutouts). All touch controls are rendered inside Snakes' own OpenGL renderer using the Symbian RGB444 palette and driven directly by SDL3 multi-touch with zero Android view overlay. Supports **D-Pad**, **L/R Pads**, and **Swipe/Tap** layouts, left-handed mirroring, size (`80%–125%`) & opacity sliders, UI/gameplay haptics, and auto-hide when a Bluetooth/USB gamepad is connected.
- **6-Language Localization**: Android launcher, SAF file status messages, Send Game progress, and multiplayer input dialogs are localized via `res/values-{fr,de,es,it,ru}/strings.xml` and dynamically stay in sync with the active in-game language via `SnakesNative.nativeGetLangCode()`.
- **Audio Focus & Lifecycle**: Smoothly ducks notifications, pauses cleanly for calls or other media, releases focus when Volume is muted, and recovers cleanly from EGL surface/context loss on app switch.

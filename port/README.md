# Snakes HD Port (`port/`)

The enhanced cross-platform PC (Linux, Windows, macOS) and Android release port of **Snakes** — built and published by CI / GitHub Releases.

For the untouched, bit-exact original `6r45_1.app` C11 decompilation, see [`../decomp/`](../decomp/).

## Layout

- `src/main.c` — SDL3 desktop/Android host loop, gamepad & rumble, INI persistence, CLI flags
- `src/game/` — Port-adapted game logic (GPU 3D hooks, Controls Lab, LAN MP sync, S60 `.pakc` support)
- `src/ui/` — Native 1:1 `CMenuPage` in-game Settings/Options & direct touch/mouse menu input (`menu_port_options.c`)
- `src/renderer/` — OpenGL 3.3 Core / GLES 3.0 MSAA HD renderer (`gl_gpu3d`, `gl_shaders`, `gl_sprites`, `gl_text`, `xbrz_lite`, `gl_renderer`)
- `src/audio/` — 44.1 kHz 15-voice floating-point stereo DSP engine (`audio_hq.c`)
- `src/net/` — Cross-platform LAN multiplayer (`lan_comms.c`)
- `src/platform/` — Native multi-touch controls (`touch_controls.c`) and Android JNI bridge (`android_bridge.c`)
- `src/runtime/` — Symbian HLE, O(1) guest allocator, clean-room `.rodata` synthesis, S60 2nd/3rd Ed asset loader, high-FPS interpolation (`interp.c`), config/presets (`hooks.c`)
- `android/` — Gradle / NDK Android port

## Build

See [`../docs/BUILDING.md`](../docs/BUILDING.md) for full desktop, Android, and signing instructions.

```bash
cmake -S port -B port/build -G Ninja
cmake --build port/build
```

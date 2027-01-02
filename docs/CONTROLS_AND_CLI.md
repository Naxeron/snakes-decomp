# Controls, Hotkeys & CLI Reference

## Gameplay & Menu Controls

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

---

## Live Enhancement Toggles (`port/`)

Desktop preferences are saved automatically to `saves/snakes.ini` whenever you toggle hotkeys or change in-game settings. CLI flags override `snakes.ini`; pass `--no-ini` to ignore and skip saving it.

| Key | Feature |
| --- | --- |
| `F2` | Open / close native Snakes **Preferences** / **Pause Options** menu (`Visuals`, `Controls`, `Sound`, `Language`) |
| `F3` | Cycle controls preset (`Original` / `Crisp` / `Arcade`) |
| `F4` | Toggle compact FPS & frame-time HUD badge |
| `F5` | Toggle Visual Preset (`Vanilla` authentic 2005 `176×208` vs `Upgraded` HD remaster) |
| `Shift+F5` | Cycle MSAA anti-aliasing (`4x` / `2x` / `Off`) |
| `F6` | Toggle Full Aspect (full-screen edge-to-edge Widescreen & Portrait) vs original `4:5` |
| `F7` | Toggle 44.1 kHz 15-voice stereo DSP audio vs original 4-ch 8 kHz mono |
| `Shift+F7` | Toggle Studio Space stereo room reverb (HQ audio mode) |
| `F8` | Toggle FreeType HD font vs original bitmap pixel font |
| `Shift+F8` | Cycle 2D sprite upscaling (`Pixel` / `Sharp AA` / `4xBRZ` / `6xBRZ` / `Bicubic` / `Jinc` / `MMPX`) |
| `F9` | Toggle true 3D High-FPS (`60/120/144+ Hz` VSync) vs original ~21 FPS |
| `F10` | Toggle per-pixel GPU horizon fog & seamless toroidal arena wrapping |
| `Shift+F10` | Toggle HD Lighting (24-bit sheen, cyber-glass tiles & depth-tapered AA lines) |
| `F11` / `Alt+Enter` | Toggle fullscreen |
| `F12` | Toggle dual-scale Screen-Blended 3D Neon Bloom |

---

## CLI Options (`port/`)

### Paths & Configuration

| Flag | Description |
| --- | --- |
| `--app-dir <dir>` | Custom path to `6r45_1` game files (default: `apps/6r45_1`) |
| `--save-dir <dir>` | Custom save directory (default: `saves/`) |
| `--lang <code>` | Launch in a specific language (`en`, `fr`, `de`, `es`, `it`, `ru`), overriding saved/OS language |
| `--no-ini` | Ignore and skip saving `saves/snakes.ini` |
| `--skip-intro` | Skip boot splash logos while still running staged asset loaders |

#### Runtime Translation Overrides

All 6 languages (`en`, `fr`, `de`, `es`, `it`, `ru`) are embedded from `port/lang/*.json` at build time. To customize or test translations without rebuilding, place a partial or full UTF-8 JSON override file at `lang/<code>.json` next to the binary, inside `--app-dir`, or inside `--save-dir` (later paths win per key).

### Visuals & Display

| Flag | Description |
| --- | --- |
| `--vanilla` | Boot with authentic 2005 Nokia N-Gage visuals (`176×208` retro FBO, `4:5`, ~21 FPS, pixel sprites/font) |
| `--upgraded` | Boot with full HD remaster visuals (OpenGL HD, Full Aspect, High FPS, 24-bit lighting, bloom, fog, 4x MSAA, 4xBRZ, HD font) |
| `--software` | Boot in `176×208` nearest-neighbor retro mode |
| `--no-widescreen` | Boot in original `4:5` aspect ratio |
| `--pixel-font` | Use original bitmap pixel font instead of FreeType HD font |
| `--no-high-fps` | Run at original ~21.3 FPS game tick cadence without 3D interpolation |
| `--no-fog` | Disable GPU horizon fog & seamless toroidal wrapping |
| `--no-hd-shaders` / `--hd-shaders` | Disable or enable HD 24-bit lighting, cyber-glass tiles & depth-tapered AA lines |
| `--no-bloom` / `--bloom` | Disable or enable dual-scale Screen-Blended 3D Neon Bloom |
| `--msaa <0\|2\|4>` | Select MSAA sample count (`0` = off, `2` = 2x, `4` = 4x) |
| `--fps` | Show compact FPS & frame-time HUD badge |
| `--pixel-sprites` / `--smooth-sprites` / `--hd-sprites` / `--6xbrz-sprites` / `--bicubic-sprites` / `--jinc-sprites` / `--mmpx-sprites` | Select 2D sprite upscaling (`Pixel`, `Sharp AA` sharp-bilinear, `4xBRZ` default, `6xBRZ`, `Bicubic` Catmull-Rom, `Jinc` EWA radial Lanczos, or `MMPX` 2× + Sharp AA) |
| `--no-vsync` | Disable VSync |
| `--win-w <px>` / `--win-h <px>` | Custom initial window dimensions |
| `--touch-overlay` / `--touch-layout <0-2>` | Enable native on-screen touch controls on desktop (`0` = D-Pad, `1` = L/R Pads, `2` = Swipe/Tap) |

### Audio

| Flag | Description |
| --- | --- |
| `--raw-audio` | Use bit-exact original 4-channel 8 kHz mono mixer instead of 44.1 kHz stereo DSP |
| `--no-reverb` / `--reverb` | Disable or enable Studio Space stereo room reverb (HQ audio mode) |
| `--volume <0-100>` | Host master output volume (`0` = muted, `100` = full) |

### Controls Lab

| Flag | Description |
| --- | --- |
| `--ctrl-tap-latch` | Latch brief directional taps until the next game tick |
| `--ctrl-turn-queue` | Enable 2-step turn buffering across consecutive grid turns |
| `--ctrl-corner-grace <0-2>` | Corner-turn grace window in ticks (`0` = off, `1`–`2` = retry buffered turn across turns) |
| `--ctrl-steer-mode <0-2>` | Steering mode (`0` = Original relative L/R, `1` = 4-Way Fixed, `2` = 4-Way Chase) |
| `--ctrl-turn-snap <0-100>` | Turn-commit interpolation responsiveness (`0` = original, `100` = instant) |
| `--ctrl-cam-stiffness <35-100>` | Camera follow damping stiffness (`35` = smooth/floaty, `100` = tight) |
| `--ctrl-low-latency` | Reduce frame pacing latency on supported displays |

### LAN Multiplayer

| Flag | Description |
| --- | --- |
| `--mp-name <name>` | Override multiplayer display name |
| `--mp-host <ip>` | Preconfigure direct-connect host IP |
| `--mp-port <port>` | Override LAN discovery/session port (`1024`–`65535`) |

### Headless & Diagnostics

| Flag | Description |
| --- | --- |
| `--headless <steps>` | Run headless for `<steps>` virtual ticks (`--gl-headless`, `--demo`, `--script <spec>`, `--dump-prefix <pfx>`, `--dump-wav <file>`) |
| `--trace` / `--trace-all` | Log Symbian HLE / virtual thunk calls to stderr |

# Original Bit-Exact Decompilation (`decomp/`)

Standalone, unmodified C11 decompilation of the original 2005 Nokia N-Gage **Snakes** binary (`6r45_1.app`) with its original `176x208` RGB444 software 3D rasterizer (`rasterizer_sw.c`) and 4-channel 8 kHz mono audio mixer.

This tree contains **no HD renderer, OpenGL/FreeType code, high-FPS interpolation, LAN networking, or port UI changes**. For the enhanced PC & Android releases, see [`../port/`](../port/).

## Build

Requires CMake >= 3.19, a C11 compiler, `SDL3`, and `zlib`.

```bash
cmake -S decomp -B decomp/build -G Ninja
cmake --build decomp/build
```

## Run

Place your own original N-Gage `6r45_1` files (`6r45_1.app`, `6r45-zz01.pak`..`6r45-zz05.pak`, `.r01`..`.r05`) in `apps/6r45_1/` at the repository root, then run:

```bash
./decomp/build/snakes_decomp
```

## Parity Verification

Verify 100% bit-exact frame and PCM WAV output against the original ARM executable baseline (`golden_baseline.json`):

```bash
python3 decomp/tools/verify_parity.py
```

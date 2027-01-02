# Building, Android & Releases

## Game Files (Required to Run)

No copyrighted game files are bundled in this repository, CI artifacts, or releases. Provide your own copy of **Snakes** placed in `apps/6r45_1/` at the repository root (or passed via `--app-dir <dir>`):

- **Nokia N-Gage (`6r45_1`)**: `6r45-zz01.pak`..`6r45-zz05.pak` (`6r45_1.app` and `6r45_1.r01`..`.r05` are required for `decomp/`, optional for `port/` since all 6 locales are embedded from `port/lang/*.json`).
- **Symbian S60 2nd Edition** (e.g. Nokia N70): extracted game assets (`port/` only).
- **Symbian S60 3rd Edition**: extracted `.sis`/`.sisx` assets (`6r45-zz01.pakc`..`6r45-zz05.pakc`; `6r45_1b.r01`..`.r05` optional) (`port/` only).

---

## Building the Release Port (`port/`)

### Desktop Requirements

- **OS**: Linux (`x86_64`), Windows (`x86_64`), or macOS (Apple Silicon `arm64`)
- **Build tools**: CMake >= 3.19, C11 compiler (`gcc`, `clang`, or MSVC), Ninja / Make / Visual Studio
- **Libraries**: `SDL3`, `FreeType 2`, `OpenGL`, `zlib`

### Configure & Build

```bash
cmake -S port -B port/build -G Ninja
cmake --build port/build
```

Run from the repository root, `port/`, or `port/build/` — the executable automatically searches `./apps/6r45_1`, `../apps/6r45_1`, and `../../apps/6r45_1`:

```bash
./port/build/snakeshd
```

---

## Building the Original Decompilation (`decomp/`)

`decomp/` is standalone and depends only on `SDL3` and `zlib` (no OpenGL or FreeType):

```bash
cmake -S decomp -B decomp/build -G Ninja
cmake --build decomp/build
./decomp/build/snakes_decomp
```

Verify bit-exact frame and PCM WAV parity against the original ARM binary baseline (requires original N-Gage `apps/6r45_1/6r45_1.app`):

```bash
python3 decomp/tools/verify_parity.py
```

---

## Building the Android APK (`port/android/`)

Requires Android SDK (API 35), NDK `27.3.13750724`, CMake `3.31.6`, and JDK 17+. The Gradle build automatically fetches the official SDL3 Android Prefab AAR and builds FreeType via CMake `FetchContent`.

### Debug APK

```bash
cd port/android
./gradlew assembleDebug
```

### Release APK

```bash
cd port/android
./gradlew assembleRelease -PversionName=0.4.0 -PversionCode=400
```

By default, `assembleRelease` falls back to the Android debug signing key so the APK installs immediately. To sign locally with a release keystore, export `ANDROID_KEYSTORE_PATH`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, and `ANDROID_KEY_PASSWORD` before running `assembleRelease`.

---

## Building for Web Browsers (`port/web/`, Emscripten / WebAssembly + WebGL 2.0)

Requires the [Emscripten SDK (`emsdk`)](https://emscripten.org/docs/getting_started/downloads.html) and CMake >= 3.19 (Ninja recommended). Emscripten's official built-in `sdl3`, `freetype`, and `zlib` ports are fetched and built automatically.

### Build Static Web Bundle

```bash
bash port/web/build.sh
```

This compiles `port/` to WebAssembly + WebGL 2.0 (`snakeshd.mjs` + `snakeshd.wasm`) and stages a self-contained, clean-room static site in `port/build-web/dist/` (zero copyrighted game assets bundled).

### Run Locally

```bash
python3 port/web/serve.py
```

Open `http://127.0.0.1:8080/` in any WebGL 2.0 browser (Chrome, Firefox, Safari, Edge). On first launch, drag-and-drop or import your own Nokia N-Gage (`6r45_1` folder / `.zip`) or Symbian S60 2nd/3rd Edition (`.sis` / `.sisx`) game files — they are extracted client-side and stored persistently in browser IndexedDB along with your saves (`sno.bin`, `sts.bin`, `snakes.ini`).

### Hosting on GitHub Pages

`.github/workflows/pages.yml` automatically builds and publishes `port/build-web/dist/` to GitHub Pages whenever `port/**` changes on `main` (or when triggered manually via **Actions → Deploy Web Edition (GitHub Pages) → Run workflow**). To enable it on your repository:

1. Open **Settings → Pages → Build and deployment**.
2. Set **Source** to **GitHub Actions**.
3. Push to `main` (or run the workflow manually) — the clean-room site will go live at `https://<owner>.github.io/<repo>/`.

---

## CI & Automated Releases (GitHub Actions)

- **Continuous Integration** (`.github/workflows/ci.yml`): Runs on every push and pull request to `main`, verifying clean-room asset hygiene and building both `port/` and `decomp/` across **Linux (`x86_64`)**, **Windows (`x86_64`)**, and **macOS (`arm64`)**, plus the universal **Android APK** (`aapt2`, `apksigner`, 16 KB `zipalign`, 16 KB ELF `LOAD` alignment, clean-room APK check) and the **Web (Emscripten / WebAssembly + WebGL 2.0)** bundle (`SnakesHD-web`).
- **GitHub Pages** (`.github/workflows/pages.yml`): Automatically compiles and deploys the clean-room WebAssembly site (`port/build-web/dist/`) to GitHub Pages on pushes to `main`.
- **Automated Releases** (`.github/workflows/release.yml`): Triggered automatically when pushing a version tag matching `v*` (e.g. `git tag -a v0.4.0 -m "Snakes HD v0.4.0" && git push origin v0.4.0`), or manually via **Actions → Release → Run workflow**. Builds all four platform release packages from `port/`, generates `SHA256SUMS.txt`, and publishes a GitHub Release:
  - `SnakesHD-<version>-android.apk` (Universal `arm64-v8a`, `armeabi-v7a`, `x86_64`; Android 7.0+ / API 24+, 16 KB aligned)
  - `SnakesHD-<version>-windows-x86_64.zip` (`snakeshd.exe` + `SDL3.dll`)
  - `SnakesHD-<version>-macos-arm64.tar.gz` (`snakeshd` + `libSDL3.0.dylib`)
  - `SnakesHD-<version>-linux-x86_64.tar.gz` (`snakeshd` + `libSDL3.so.0`)
  - `SHA256SUMS.txt`

### Optional Android Release Signing in GitHub Actions

Without signing secrets configured, the Release workflow signs the APK with an ephemeral debug key (updating later to a differently signed APK requires uninstalling first). To sign release APKs with a persistent release key:

1. Generate a keystore once locally (keep the `.jks` file and passwords backed up securely):
   ```bash
   keytool -genkeypair -v -keystore snakes-release.jks -alias snakes \
     -keyalg RSA -keysize 4096 -validity 10000
   base64 -w0 snakes-release.jks
   ```
2. Add these repository secrets under **Settings → Secrets and variables → Actions**:
   - `ANDROID_KEYSTORE_BASE64` — single-line base64 output of `snakes-release.jks`
   - `ANDROID_KEYSTORE_PASSWORD` — keystore password
   - `ANDROID_KEY_ALIAS` — key alias (e.g. `snakes`)
   - `ANDROID_KEY_PASSWORD` — key password

# Super Mario Eclipse DS

A standalone GPL-3.0 native ARM64 dual-screen port of **Super Mario Eclipse v1.1.0** for the **AYN Thor** (and compatible dual-screen Android handhelds such as the Retroid Dual Screen and AYANEO Pocket DS), with a Linux 64-bit dual-window preview loop sharing the exact same C++ companion renderer.

## Legal & Bring-Your-Own-Disc Notice

- This repository contains **zero copyrighted Nintendo or Super Mario Eclipse assets**—no disc images (`.iso`/`.gcm`/`.rvz`), no `.xdelta` patches, no saves, no extracted textures, fonts, or pre-baked maps.
- You must supply your own legally obtained **Super Mario Eclipse v1.1.0 (`GMSE04`)** disc image—or a vanilla US **Super Mario Sunshine rev 0 (`GMSE01`)** disc image plus the official Eclipse v1.1.0 `.xdelta` patch—at launch time.
- All companion UI icons, fonts, and overhead stage maps are extracted or baked locally on-device from your own disc at runtime and cached in private persistent app storage.
- Licensed under **GNU General Public License v3.0** (`LICENSE`). Upstream `sms-port` is pinned as a read-only git submodule (`sms-port/`) with minimal dual-screen hooks staged cleanly at build time via `patches/sms-port/`.

## Features

- **Clean Top / Classic Top HUD**: Clean Top (Wii U style) hides gameplay HUD counters on the 16:9 top display while moving live health, lives, character, FLUDD/ability gauge, coins, Red Coins, and stage/total Shine & Blue Coin counters onto the bottom screen's persistent HUD strip. Pause menus, FLUDD dialogue, subtitles, and animations stay intact, and Clean Top automatically falls back to Classic Top whenever only one display is connected.
- **Offline On-Device Stage Map Baker & Interactive Map Tab**: Bakes clean overhead topographic maps directly from each stage's loaded collision geometry (including every vanilla Sunshine stage and every Eclipse custom stage), caches them by disc + stage key, supports custom map overrides, and provides multi-touch pan/pinch-zoom, North-up / Heading-up rotation, Recenter, and spoiler-safe Shine/Blue Coin/Exit pin toggles.
- **Full 240-Shine / 420-Blue-Coin Eclipse Progress Tracker**: Tracks all 240 Shines and 420 Blue Coins across Isle Delfino, Eclipse Worlds, Transit & Mini-Courses, and Bonus/Trade categories, auto-highlighting and auto-scrolling to your current stage.
- **Progression-Faithful Quick Deck**: One-tap Top HUD mode toggle, Eclipse Reset Area, Return to Delfino Plaza (two-tap confirmed), progression-validated character switching (Mario, Luigi, Il Piantissimo, Shadow Mario—validated on the game thread against live save flags), and 3 Portable save-state slots with live thumbnails and full Eclipse extended flag preservation.
- **Context-Aware Companion & OLED Power Controls**: Dedicated Title banner and 3-slot File Select overview, smooth cutscene/fade dimming synced with the game's fader, configurable inactivity auto-dim, and one-tap pure-black **OLED Off** (tap anywhere to wake).
- **Android Dual-Screen Architecture & Side-by-Side Coexistence**:
  - Unique package ID **`dev.eclipseds.android`** and label **Super Mario Eclipse DS**—installs cleanly side-by-side alongside upstream SMS Launcher, WiiDS, and Dolphin without storage or save collisions.
  - Non-focusable Android `Presentation` (`FLAG_NOT_FOCUSABLE`) keeps bottom-screen touch input completely isolated from top-screen physical gamepad focus, with synchronous EGL teardown on sleep/lid-close/hot-unplug.
  - Built-in **Screen Setup** UI (Auto, Swap Screens, Explicit Display IDs, Identify Displays) and direct `GMSE04` disc import + Dolphin `.gci` / `card-a` `.zip` save import/export.

## Repository Layout

- `companion/` — Shared C++17 `CompanionBridge`, HUD mode controller, offline map baker, 240/420 tracker, Quick Deck, context/OLED state machine, OpenGL 3.3 / GLES 3.1 renderer, and host unit tests.
- `patches/sms-port/` — Minimal ordered patches (`01`..`04`) staged over the pinned `sms-port` submodule without mutating upstream git history.
- `app/` — Android ARM64 launcher, `GameActivity`, `CompanionPresentation`, `ScreenSetupActivity`, `DiscImporter`, `SaveManager`, and `android_companion_egl.cpp` JNI bridge.
- `tools/` — Reproducible build, staging, and APK audit scripts (`build-desktop.sh`, `build-android.sh`, `audit-apk.sh`, `stage-sms-port.py`).
- `tests/` — Deterministic C++ and pure-Java host test suites (`tests/run-all.sh`).
- `docs/` — Physical hardware verification guides (`docs/AYN-THOR-VERIFICATION.md`).

## Running All Host Tests

No Android SDK, emulator, or game disc is required to run the full host verification suite (C++ CompanionBridge/HUD/Map/Tracker/Quick Deck/Context-OLED tests + repo hygiene + Android identity & all 9 pure-Java launcher tests):

```bash
./tests/run-all.sh
```

## Building & Running on Linux Desktop (Dual-Window Preview)

### Prerequisites

- `cmake`, `ninja`, `python3`, `gcc`, `g++`, `clang`, `clang++`, `objcopy`, `patch`, and SDL2 development libraries (`libsdl2-dev`).
- On WSL2/Linux hosts where `clang`/`llvm-dwarfdump` are installed via Homebrew, `tools/build-desktop.sh` automatically detects `/home/linuxbrew/.linuxbrew/opt/llvm/bin`.

### Build & Launch

```bash
# 1. Configure and build build-desktop/sms (64-bit, SMS_ECLIPSE=ON)
./tools/build-desktop.sh

# 2. Launch dual-window preview (16:9 game window + ~8:7 AYN Thor companion window)
./tools/build-desktop.sh --run "/path/to/(GMSE04) Super Mario Eclipse v1.1.0.iso"

# 3. Optional: run an automated timed smoke check (uses Xvfb if headless)
./tools/build-desktop.sh --smoke "/path/to/(GMSE04) Super Mario Eclipse v1.1.0.iso" 12
```

Desktop environment options:
- `SMS_DUAL_SCREEN=0` or `--no-dual-screen` — Launch single-screen (verifies automatic Classic Top HUD fallback).
- `SMS_COMPANION_SCALE=1|2|3` — Scale the companion window while keeping the AYN Thor ~8:7 aspect ratio.
- `SMS_ECLIPSE_SRC_DIR=/path/to/eclipse-src` — Reuse a pre-fetched Super Mario Eclipse source checkout across builds.
- `SMS_CUSTOM_MAPS_DIR=/path/to/custom_maps` — Optional directory of custom/illustrated PNG stage map overrides.

## Custom Map Packs (Optional)

Before running the on-device geometry baker, the companion checks for custom PNG stage map overrides:

- **Android (user-accessible over USB / file manager, no root required)**:
  `/Android/data/dev.eclipseds.android/files/custom_maps/`
- **Linux desktop**:
  `~/.local/share/eclipse-ds/custom_maps/` (or `$SMS_CUSTOM_MAPS_DIR`)

Drop standard RGBA/RGB PNGs using clean human-readable filenames (checked in priority order, with optional matching `.meta` bounds sidecar):

1. `<stageSlug>_e<episode>.png` (e.g., `s01_delfino_plaza_e0.png`)
2. `<stageSlug>.png` (e.g., `s01_delfino_plaza.png`, `s61_erto_rock.png`)
3. `s<stageId>_e<episode>.png` (e.g., `s01_e0.png`)
4. `s<stageId>.png` (e.g., `s01.png`, `s61.png`)
5. Collision-hash-qualified `<stageKey>.png` (legacy fallback)

## Building the ARM64 Android APK

### Prerequisites

- **JDK 17+**, `git`, `python3`, `curl`, `tar`, `unzip`, `patch`.
- Android SDK packages (`platforms;android-35`, `build-tools;36.0.0`, `ndk;28.2.13676358`, `cmake;3.22.1`, `platform-tools`) are installed automatically into `~/Android/Sdk` (or `$ANDROID_HOME`) on first run by `./build.sh`.

### Debug APK (with Automatic Audit)

```bash
# Builds app/build/outputs/apk/debug/app-debug.apk and audits 16 KiB alignment,
# signature, dev.eclipseds.android package identity, and zero bundled disc assets.
./tools/build-android.sh
```

To reuse a local Super Mario Eclipse source checkout:

```bash
SMS_ECLIPSE_SRC_DIR=/path/to/eclipse-src ./tools/build-android.sh
```

### Signed Release APK

```bash
# Requires a clean git working tree so the APK embeds exact source revisions.
# Signs with $ECLIPSE_DS_KEYSTORE (default ~/.android/debug.keystore), 16 KiB aligns,
# writes dist/super-mario-eclipse-ds-<version>-arm64.apk + .sha256, and runs tools/audit-apk.sh.
ECLIPSE_DS_KEYSTORE=/path/to/release.keystore \
ECLIPSE_DS_KEY_ALIAS=your-alias \
ECLIPSE_DS_KEYSTORE_PASS=your-pass \
./release.sh
```

### Installing on an AYN Thor / Dual-Screen Handheld

```bash
adb install -r dist/super-mario-eclipse-ds-*-arm64.apk
# Or for a debug build:
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

See [`docs/AYN-THOR-VERIFICATION.md`](docs/AYN-THOR-VERIFICATION.md) for the complete physical-device validation checklist.

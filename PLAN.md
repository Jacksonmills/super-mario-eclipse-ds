# Super Mario Eclipse DS — Engineering & Implementation Plan

> Companion document to `SPEC.md`. Contains concrete repository layout, build toolchains, module interfaces, milestone tasks, and verification steps.

---

## 1. Repository & Upstream Layout

Initialize `/home/jackson/projects/games/romhacks/super-mario-eclipse-ds` as a GPL-3.0 git repository with `.gitignore` configured **first** to exclude `*.iso`, `*.gcm`, `*.rvz`, `*.xdelta`, `*.7z`, `*.gci`, `build/`, and Android SDK/keystore artifacts.

```text
super-mario-eclipse-ds/
├── .gitignore                  # Ignores *.iso, build outputs, local keystores, caches
├── LICENSE                     # GPL-3.0
├── SPEC.md                     # Product & technical specification
├── PLAN.md                     # This implementation plan
├── app/                        # Forked chasem-dev/sms-android Android app (rebranded dev.eclipseds.android)
│   └── src/main/
│       ├── java/.../
│       │   ├── LauncherActivity.java         # Direct GMSE04 import + GMSE01+xdelta + .gci save manager
│       │   ├── ScreenSetupActivity.java      # Secondary display picker / swap screens
│       │   ├── EclipseGameActivity.java      # SDLActivity subclass + DisplayManager listener
│       │   └── CompanionPresentation.java    # Non-focusable android.app.Presentation + SurfaceView JNI bridge
│       └── cpp/
│           └── android_companion_egl.cpp     # EGL 3.1 surface lifecycle binding ANativeWindow -> CompanionRenderer
├── companion/                  # Shared C++17/20 Dual-Screen Companion library (Linux GL 3.3 + Android GLES 3.1)
│   ├── include/eclipse_ds/
│   │   ├── bridge.h            # CompanionSnapshot, CompanionCommand, ring-buffer/double-buffer API
│   │   ├── map_baker.h         # On-device overhead stage geometry/collision map generator & cache
│   │   ├── tracker_data.h      # Eclipse 240-Shine / 420-Blue-Coin stage catalog & flag mappings
│   │   └── renderer.h          # Platform-agnostic GL/GLES UI renderer + touch/gesture state machine
│   ├── src/
│   │   ├── bridge.cpp
│   │   ├── map_baker.cpp
│   │   ├── tracker_data.cpp
│   │   ├── input_gestures.cpp  # Tap, drag-pan, pinch-zoom, recenter, tap-to-wake
│   │   ├── ui_hud_strip.cpp    # Persistent health/FLUDD/coins/Shines/Blue Coins/lives bar
│   │   ├── ui_map_tab.cpp      # Live map, rotation, player arrow, spoiler-gated pins
│   │   ├── ui_tracker_tab.cpp  # Region-grouped 240-Shine / 420-Blue-Coin checklist
│   │   ├── ui_deck_tab.cpp     # Progression-faithful Quick Deck (Reset Area, Save States, HUD, Dim, Char Swap)
│   │   └── renderer_gl.cpp     # Shared GL/GLES shader & quad/font batcher using disc-extracted textures
│   └── tests/                  # Fast deterministic C++ host unit tests on CompanionBridge seam
├── sms-port/                   # Git submodule: our fork of chasem-dev/sms-pc-port
│   ├── platform/eclipse_ds/    # Thin hooks exporting CompanionSnapshot & draining CompanionCommand
│   │   ├── state_export.cpp    # Reads TMario, TFlagManager, Eclipse character/stage/HUD/fade state
│   │   ├── command_exec.cpp    # Applies HUD hide, Reset Area, Return to Plaza, Portable SaveState, Char Swap
│   │   └── desktop_window.cpp  # Linux SDL2 secondary OpenGL window (~8:7 Thor aspect) for fast dev loop
│   └── cmake/eclipse.cmake     # Upstream build-time fetch of Eclipse, BSE, BetterSunshineMoveset, SHI
├── patches/                    # Minimal patches applied to fetched Eclipse/BSE sources only if needed
├── tools/
│   ├── build-desktop.sh        # Linux 64-bit Eclipse + dual-window build & run helper
│   └── build-android.sh        # Wrapper over sms-android build.sh (SMS_ECLIPSE=1, unique app ID)
└── (GMSE04) Super Mario Eclipse v1.1.0.iso   # Local gitignored user disc image for testing
```

---

## 2. Core Interface Contract (`companion/include/eclipse_ds/bridge.h`)

The single primary seam connecting `sms-port` + Eclipse to the companion renderer:

```cpp
enum class GamePhase : uint8_t {
    Boot, Title, FileSelect, EpisodeSelect, InStage, Pause, Cutscene, Loading
};

enum class TopHudMode : uint8_t {
    CleanTop,   // Wii U style: hide top HUD when secondary display is active
    ClassicTop  // 3DS style: keep top HUD visible
};

struct CollectiblePin {
    float x, y, z;
    uint16_t flagId;
    uint8_t kind;      // Shine, BlueCoin, ExitPortal
    bool collected;
};

struct CompanionSnapshot {
    uint64_t frameSeq;
    GamePhase phase;
    float fadeAlpha;              // 0.0 (bright) .. 1.0 (fully faded/cutscene dim)
    uint8_t stageId;
    uint8_t episodeId;
    uint8_t activeCharacter;      // 0=Mario, 1=Luigi, 2=Il Piantissimo, 3=Shadow Mario
    uint8_t unlockedCharMask;     // Bitmask validated from live save flags
    float playerX, playerY, playerZ;
    float playerYawRad;
    int16_t health;               // 0..8
    int16_t lives;
    int32_t coins;
    int16_t redCoins;
    bool redCoinsActive;
    uint8_t secondaryNozzle;      // Hover, Rocket, Turbo, None
    float fluddWaterRatio;        // 0.0..1.0
    uint32_t shineBits[8];        // Covers all 240 Eclipse Shines
    uint32_t blueCoinBits[14];    // Covers all 420 Eclipse Blue Coins
    uint16_t stageShineGot, stageShineTotal;
    uint16_t stageBlueGot, stageBlueTotal;
    uint16_t totalShines, totalBlueCoins;
    TopHudMode effectiveTopHud;
    bool secondaryDisplayActive;
    // Fixed-capacity or double-buffered pin list for current stage + 3 file-select slot summaries
};

enum class CommandType : uint8_t {
    SetTopHudMode,
    ResetArea,
    ReturnToHub,
    SwapCharacter,       // Checked against unlockedCharMask on game thread
    SavePortableState,
    LoadPortableState,
    SaveExactState,      // Rejected unless experimentalExactStates == true
    LoadExactState,
    OpenPortSettings
};

struct CompanionCommand {
    CommandType type;
    int32_t arg0;        // slot index, character id, or TopHudMode
};
```

---

## 3. Android `Presentation` & EGL Lifecycle Design

1. **Display Discovery**: `EclipseGameActivity` queries `DisplayManager.getDisplays(DISPLAY_CATEGORY_PRESENTATION)` plus all displays (to support Retroid Dual Screen / AYANEO Pocket DS where primary/secondary may swap) and resolves the bottom display against the user's saved `ScreenSetup` preference.
2. **Non-Focusable Window**: `CompanionPresentation` configures its `Window` with `FLAG_NOT_FOCUSABLE | FLAG_NOT_TOUCH_MODAL` and hosts a full-bleed `SurfaceView`. Touch events go directly to `SurfaceView.onTouchEvent` → JNI → `companion::onTouchEvent(...)` without stealing Android input focus from the top `SDLActivity`.
3. **Surface & Thread Safety**:
   - Companion rendering runs on its own dedicated EGL 3.1 render thread (or synchronized present hook) consuming the latest lock-free `CompanionSnapshot`.
   - `surfaceDestroyed()` synchronously joins/signals the companion EGL thread to destroy the `EGLSurface` *before* returning to Android, preventing `ANativeWindow` use-after-free or Adreno context loss on sleep/lid-close.
   - `DisplayManager.DisplayListener` handles hot-plug: if the secondary display disappears, `Presentation` dismisses cleanly and `secondaryDisplayActive` becomes `false`, automatically restoring Classic Top HUD on the primary screen.

---

## 4. On-Device Overhead Stage Map Baker

1. When a stage loads, `map_baker` checks `<app-data>/custom_maps/<stageKey>.png` first (allowing optional community/HD map packs).
2. Next, it checks `<app-cache>/baked_maps/<discHash>/<stageKey>.png` + `.meta` (world `minX/maxX/minZ/maxZ` bounding box).
3. On cache miss, it reads the currently loaded stage's collision triangles (`TBGCheckData` / stage map geometry already in memory from the user's `GMSE04` ISO), projects them orthographically onto an offscreen 512×512 (or 1024×1024) buffer with elevation-shaded terrain, distinct water/goop/cliff edge shading, and saves the baked PNG + bounds to cache in <150ms.
4. Guarantees 100% offline coverage across all vanilla Delfino stages, new Eclipse stages (Erto Rock, Hotel Lacrima, Warship Island, Lighthouse Island, etc.), Transit areas, Daisy Cruiser postgame stages, and Peach's Castle.

---

## 5. Build Prerequisites

On this Linux host (`git`, `java`, and `python3` are already present):
- **For Milestones 1–2 (Linux Desktop Dual-Window)**: Install `clang`, `cmake`, `ninja`, `libsdl2-dev`, `libgl-dev`, `pkg-config`.
- **For Milestones 1 & 3 (Android ARM64 APK)**: `sms-android`'s `./build.sh` automatically bootstraps Google Android SDK (`platforms;android-35`, `build-tools;36.0.0`, `ndk;28.2.13676358`, `cmake;3.22.1`, `platform-tools` including `adb`) and SDL 2.32.10 into `~/Android/Sdk`.

---

## 6. Phased Milestones & Verification Checklist

### Milestone 1 — Repository Setup & Stock Eclipse Baseline
- [ ] Initialize git repo with `.gitignore` protecting `(GMSE04) Super Mario Eclipse v1.1.0.iso`.
- [ ] Import `chasem-dev/sms-android` as base Android app and add our fork of `chasem-dev/sms-pc-port` as `sms-port/` submodule.
- [ ] Rebrand Android app (`dev.eclipseds.android`, "Super Mario Eclipse DS", isolated storage/saves).
- [ ] Inspect Eclipse's source (fetched via `cmake/eclipse.cmake`) to map exact symbols for: 240 Shines, 420 Blue Coins, Eclipse stage IDs, Reset Area, and unlocked character switching.
- [ ] **Verify M1**:
  1. Linux 64-bit Eclipse build compiles and boots `(GMSE04) Super Mario Eclipse v1.1.0.iso` into Tutorial & Delfino Plaza.
  2. Baseline ARM64 Eclipse APK compiles (`SMS_ECLIPSE=1`) with 16 KiB ELF alignment (`zipalign -c -P 16 4`).

### Milestone 2 — Shared C++ Companion & Linux Dual-Window Preview
- [ ] Implement `companion/` library (`bridge`, `tracker_data`, `input_gestures`, `map_baker`, `ui_hud_strip`, `ui_map_tab`, `ui_tracker_tab`, `ui_deck_tab`, `renderer_gl`) with Eclipse twilight/OLED-dark theme using disc-extracted textures & fonts.
- [ ] Add thin `sms-port/platform/eclipse_ds/` hooks exporting `CompanionSnapshot` each frame and draining `CompanionCommand` safely on the game thread.
- [ ] Wire Clean Top (Wii U) vs. Classic Top (3DS) HUD toggle to `sms-port`'s per-element Hide HUD API, with auto-fallback when single-screen.
- [ ] Add Linux SDL2 dual-window dev mode (16:9 top + Thor-proportioned ~8:7 bottom with mouse drag/scroll simulating touch/pinch).
- [ ] Write deterministic C++ unit tests on the `CompanionBridge` seam (HUD counters, 240/420 tracker rollups, pan/zoom/rotation math, spoiler toggles, unlock-gated character swap, fade/OLED-off state machine).
- [ ] **Verify M2**:
  1. All C++ `CompanionBridge` unit tests pass.
  2. Running against `(GMSE04) Super Mario Eclipse v1.1.0.iso` on Linux shows both windows live: Clean Top hides HUD cleanly, Map bakes & renders current stage with live player arrow and spoiler toggles, Tracker reflects live Shine/Blue Coin collection, Reset Area and Portable Save/Load States work smoothly.

### Milestone 3 — AYN Thor Android Integration & Launcher Polish
- [ ] Implement `CompanionPresentation.java`, `ScreenSetupActivity.java` (display assignment / swap), and `android_companion_egl.cpp` (non-focusable `SurfaceView` + safe EGL surface teardown + hot-plug listener).
- [ ] Extend Android launcher to accept **direct `GMSE04` v1.1.0 ISO import** (verified by Game ID & hash) alongside `GMSE01` + `.xdelta` fallback.
- [ ] Add Dolphin `.gci` and `card-a` save import/export UI + pure-Java host unit tests for ISO verification, `.xdelta` patching, `.gci` round-trips, and `ScreenSetup` persistence.
- [ ] Build signed ARM64 release APK and audit binary alignment & packaging (no copyrighted assets bundled).
- [ ] **Verify M3**:
  1. All pure-Java launcher unit tests and C++ companion tests pass.
  2. APK installs side-by-side on AYN Thor, imports `GMSE04` ISO directly, auto-opens bottom screen on 3.92" display, maintains 60 FPS, never loses gamepad focus on bottom-screen touch, dims smoothly during cutscenes, and recovers cleanly from sleep/wake.

---

## 7. Key Risks & Mitigations

| Risk | Mitigation |
| :--- | :--- |
| **Eclipse character swap mid-stage causes model/heap instability** | Audit Eclipse's own character-switch path during M1; if unsafe mid-stage, automatically trigger a safe stage/area reload (or restrict to Plaza/Episode Select with clear UI toast). |
| **Portable save states miss Eclipse-specific custom flags** | Audit `TFlagManager` + Eclipse's extended save block in M1 and extend `PortSaveStatePortable` serialization to include Eclipse's extra Shine/Blue Coin/character flags. |
| **Adreno 740 / Android 13 dual-EGL-context contention drops FPS below 60** | Keep the companion renderer ultra-lightweight (single texture atlas + cached static map texture + simple 2D quads, rendered on dirty/30–60 Hz cadence without blocking the top-screen GX thread). |
| **GameCube 32-bit compatibility arena reservation conflicts with second GLES context on Android** | Reserve the game's 32-bit compatibility address arena *before* initializing the companion EGL thread/buffers (respecting `sms-android` Preview 15's arena allocator). |

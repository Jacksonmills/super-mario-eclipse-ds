# Super Mario Eclipse DS — Product & Technical Specification

## Problem Statement

Players running **Super Mario Eclipse v1.1.0** on dual-screen Android handhelds like the **AYN Thor** (6" 16:9 top AMOLED + 3.92" ~8:7 bottom AMOLED) currently face an awkward experience:

- **Wasted second screen**: GameCube hardware only outputs a single video signal. Running the `GMSE04` disc image in Dolphin or a single-screen native port leaves the bottom OLED blank or relegated to generic overlays.
- **Map access lost to Eclipse's moveset**: Super Mario Eclipse remaps the GameCube **Z** button to Long Jump / Backflip, removing the original one-button Delfino map. Players have to pause the game and cycle through menus just to check Shine Sprite and Blue Coin counts across Eclipse's expanded 240 Shines and 420 Blue Coins.
- **No dedicated, interactive Eclipse-first native experience**: Existing multi-game bundles (such as WiiDS) are heavyweight multi-system launchers that only provide a passive lower-screen map and counters, while Dolphin-based setups incur higher emulation overhead on Android and cannot cleanly declutter top-screen HUD elements or expose deep interactive controls without brittle memory hacks.
- **Friction for existing disc owners**: Upstream Android launchers force players who already own a patched `GMSE04` v1.1.0 ISO to start from a vanilla `GMSE01` disc and redownload an 851 MB patch on device.

## Solution

**Super Mario Eclipse DS** is a standalone, open-source (GPL-3.0) native ARM64 Android port tailored specifically for **Super Mario Eclipse v1.1.0** on dual-screen handhelds—targeting the **AYN Thor** first, with graceful scaling and display-assignment support for other dual-screen Android devices (Retroid Dual Screen add-on, AYANEO Pocket DS) and single-screen fallback.

Built by forking the native Super Mario Sunshine decompilation port and its Android launcher with Eclipse compiled natively, Super Mario Eclipse DS turns the lower display into a responsive, **interactive DS / Wii U–style companion** powered by a **shared C++ OpenGL / OpenGL ES renderer** (which also powers a Linux desktop dual-window preview mode):

- **Clean Top / Classic Top HUD toggle**: Optionally declutter the top screen (Wii U style) by relocating health, FLUDD water/nozzle, coins, red coins, Shines, Blue Coins, and lives to the bottom screen's persistent HUD strip—or keep the classic top HUD (3DS style).
- **Interactive Stage Map**: Live 60 FPS pan/pinch-zoom overhead maps for every Eclipse stage (including custom Delfino areas, Transit zones, Daisy Cruiser postgame worlds, and Peach's Castle), generated and cached offline from the user's own disc data, defaulting to a non-spoiler view with one-tap toggles for uncollected Shines and Blue Coins.
- **Full Eclipse Progress Tracker**: Instant per-stage checklist across all 240 Shines and 420 Blue Coins without pausing gameplay.
- **Progression-Faithful Quick Deck**: One-tap touch controls for Reset Area, Return to Delfino Plaza, Portable Save/Load States with thumbnails, unlocked character switching, Top HUD toggle, Screen Dim/Off, and port settings—without ever stealing gamepad focus from the top screen.
- **Seamless Import & Coexistence**: Direct import of pre-patched `GMSE04` v1.1.0 ISOs (plus `GMSE01` + `.xdelta` fallback), Dolphin `.gci` / `card-a` save import/export, and a unique Android package identity for safe side-by-side installation alongside Dolphin, WiiDS, and upstream SMS Launcher.

## User Stories

### Installation, Identity & Coexistence

1. As an AYN Thor owner, I want Super Mario Eclipse DS to install with its own unique Android package ID, app name, and isolated data directory, so that it coexists safely alongside Dolphin, WiiDS, and upstream SMS Launcher without signing conflicts or overwriting saves.
2. As an open-source contributor, I want the repository to contain zero copyrighted Nintendo or Eclipse ROM assets and adhere to GPL-3.0, so that the project can be shared and built legally from source using each player's own disc image.
3. As a developer working in the local project directory, I want local `.iso` files and build artifacts to be ignored by version control by default, so that I never accidentally commit copyrighted disc dumps.

### Disc Import & Save Management

4. As a player who already has a patched `(GMSE04) Super Mario Eclipse v1.1.0.iso`, I want to import that ISO directly through the Android file picker with Game ID and integrity validation, so that I can start playing immediately without re-patching from scratch.
5. As a player who only has a vanilla North American `GMSE01` rev 0 Super Mario Sunshine ISO and the official Eclipse v1.1.0 `.xdelta` patch, I want the launcher to support patching my disc on device as a fallback, so that I do not need a desktop computer to prepare the game.
6. As a player migrating from Dolphin or a desktop port, I want to import and export standard Dolphin `.gci` and `card-a` memory card saves from the launcher, so that I can continue my existing Super Mario Eclipse progress seamlessly.
7. As a player updating the app to a newer build, I want my imported disc, cached stage maps, settings, and saves to persist across updates, so that I never lose progress or have to re-import gigabytes of data.

### Display Detection, Layout & Input Focus

8. As an AYN Thor player, I want the app to automatically detect the secondary 3.92" bottom display at launch and render the companion UI there immediately, so that dual-screen play works out of the box with zero manual window setup.
9. As an owner of a Retroid Dual Screen add-on or AYANEO Pocket DS (where primary and secondary display indices may be inverted), I want a Screen Setup setting to assign or swap top and bottom displays, so that the game always runs on my preferred panel.
10. As a handheld player using physical controls, I want the bottom-screen Android `Presentation` window to be non-focusable, so that tapping, panning, or zooming on the touch screen never steals gamepad input focus from Mario on the top screen.
11. As a player who occasionally plays on a single-screen phone or turns off the Thor's secondary display, I want the app to automatically fall back to Classic Top HUD mode and remain fully playable on one screen, so that gameplay is never soft-locked when a second display is absent.
12. As a dual-screen player whose secondary display disconnects or reconnects mid-session, I want the app to cleanly handle display hot-plug events without crashing or leaking GPU surfaces, so that my play session survives sleep/wake and display toggles.

### Top-Screen HUD Decluttering

13. As a dual-screen player, I want Clean Top (Wii U Style) to be the default when two screens are active—hiding the top-screen health meter, FLUDD gauge, coin counter, red coin counter, Shine counter, Blue Coin counter, and lives counter—so that the top 16:9 screen stays cinematic and unobstructed.
14. As a player who prefers the original HUD overlay, I want a one-tap toggle on the Quick Deck (and in Settings) to switch live between Clean Top (Wii U Style) and Classic Top (3DS Style) without restarting the stage, so that I can choose whichever layout feels best.
15. As a player using Clean Top mode, I want in-game audio cues, FLUDD dialogue boxes, subtitles, pause menus, and animations to continue functioning normally even when HUD counters are hidden on the top screen, so that no gameplay feedback is lost.

### Persistent Bottom-Screen HUD Strip

16. As a player in Clean Top mode, I want a persistent status strip visible across all bottom-screen tabs showing Mario's (or Luigi's / Il Piantissimo's) current health meter and lives count, so that critical survival info is always legible regardless of which tab is open.
17. As a player using FLUDD, I want the persistent HUD strip to display my live water tank level and active secondary nozzle icon (Hover, Rocket, Turbo, or character-specific ability such as Il Piantissimo's water balloon / Shadow Mario's brush), so that I can monitor water and nozzle state at a glance.
18. As a player collecting coins in a stage, I want the persistent HUD strip to display live yellow coin count, active red coin progress (when in a red-coin mission or secret), current stage Shine and Blue Coin counts, and overall Eclipse totals (`X / 240` Shines, `Y / 420` Blue Coins), so that I always know my immediate and overall progress.

### Interactive Stage Map Tab

19. As a player exploring any stage in Super Mario Eclipse, I want the default bottom-screen tab to display a live overhead map of the current area with my character's real-time position and facing arrow, so that I can navigate Isle Delfino and new Eclipse worlds effortlessly without pausing.
20. As a player exploring large or vertical stages, I want to drag to pan and pinch to zoom smoothly at 60 FPS on the stage map, plus tap a recenter button to snap back to my character, so that I can inspect distant landmarks and tight corners comfortably on a 3.92" screen.
21. As a player with navigation preferences, I want a one-tap toggle between North-Up and Heading-Up map rotation, so that the map orients the way I naturally read space.
22. As a player who enjoys exploring without spoilers, I want the stage map to default to non-spoiler mode—showing only my player marker, stage exits/interconnected transit portals, and Shines/Blue Coins I have already collected—so that hidden collectibles are not given away automatically.
23. As a completionist hunting the last few collectibles, I want separate one-tap radar toggles on the Map tab to reveal uncollected Shines and/or uncollected Blue Coins in the current stage, so that I can get help with Blue Coins without spoiling Shines (or vice versa).
24. As an offline handheld player, I want stage overhead maps for every Eclipse area—including original Delfino stages, new Delfino stages, interconnected Transit zones, Daisy Cruiser postgame levels, and Peach's Castle—to be generated and cached automatically on-device from my own disc's stage geometry/collision data, so that every stage has a map with zero internet or external-server dependency.
25. As a tinkerer or artist, I want the ability to place custom/HD map image packs in the app's data folder to override auto-generated stage maps, so that community-made illustrated maps can be used optionally.

### Eclipse Progress Tracker Tab

26. As a completionist working toward 100% in Super Mario Eclipse, I want a dedicated Tracker tab listing every stage grouped by region (Isle Delfino, Interconnected Transit Areas, Daisy Cruiser Postgame, and Peach's Castle) with per-stage Shine and Blue Coin completion counts and icons, so that I can see what remains without pausing and cycling menus.
27. As a player inside a stage, I want the Tracker tab to highlight and auto-scroll to my current stage while still allowing me to touch-scroll through all other worlds, so that checking local or global completion takes a single tap.
28. As a player inspecting a stage in the Tracker, I want to see which specific Episode Shines, 100-Coin Shine, and Hidden Shines are collected versus missing, so that I can plan my route cleanly.

### Quick Deck Tab (Progression-Faithful QoL)

29. As an Eclipse player who wants to switch missions quickly, I want a one-tap **Reset Area** button on the Quick Deck (mirroring Eclipse's pause-menu Reset Area), so that I can jump back to Episode Select without navigating pause menus.
30. As a player finished with a stage, I want a one-tap **Return to Hub / Delfino Plaza** button (with confirmation when in-stage to avoid accidental taps), so that I can exit back to the hub cleanly.
31. As a handheld player who plays in short bursts, I want Quick Deck slots to **Save and Load Portable Save States** with live screenshot thumbnails, so that I can bookmark tricky platforming sections reliably across Eclipse builds.
32. As an advanced tester, I want full-RAM **Exact Save States** to remain hidden behind an opt-in experimental setting with a clear warning until verified stable on Eclipse, so that casual players do not hit corrupted audio or mod-heap crashes.
33. As an Eclipse player who has unlocked Luigi or Il Piantissimo, I want a Quick Deck character switcher that lets me swap between characters already unlocked in my current save (strictly hiding or locking characters I have not earned yet), so that using Eclipse's roster is effortless without breaking progression.
34. As a player adjusting display preferences mid-game, I want Quick Deck controls for Top HUD Mode (Clean/Classic), Bottom Screen Dim/Off, and opening Port/Display Settings, so that common adjustments never require leaving the game.

### Context-Aware States, Visual Aesthetic & OLED Care

35. As a Super Mario Eclipse fan, I want the bottom screen to feature an Eclipse-themed twilight/OLED-dark aesthetic using art, icons, brushstrokes, and fonts extracted at runtime from my own disc image, so that the companion looks cohesive and authentic while conserving AMOLED battery.
36. As a player launching the game or picking a save slot, I want the bottom screen to display a contextual Eclipse companion view on the Title Screen and Save File Select screen (showing save summaries like total Shines/Blue Coins and unlocked characters), so that both screens feel alive from boot.
37. As a player watching story cutscenes or moving through stage loading transitions, I want the bottom screen to dim smoothly in sync with top-screen fades and cutscenes, so that the lower display never glares distractingly in a dark room.
38. As a player maximizing battery life on long flights, I want an optional auto-dim inactivity timer and a one-tap **OLED Screen Off** mode (pure black, tap anywhere to wake), so that I can save power whenever I do not need the bottom screen.

### Desktop Preview & Contributor Workflow

39. As a developer building or styling the bottom-screen UI, I want a **Linux desktop dual-window mode** that launches the 16:9 game window alongside a Thor-proportioned (~8:7) interactive bottom-screen window powered by the exact same C++ OpenGL/GLES renderer, so that I can iterate visually at full speed against my local `GMSE04` ISO before deploying APKs to the AYN Thor.
40. As a contributor cloning the repository, I want a single documented build workflow covering both Linux desktop dual-window builds and ARM64 Android APK builds (automatically fetching Eclipse, BetterSunshineEngine, and BetterSunshineMoveset at configure time), so that anyone can reproduce builds cleanly.

## Implementation Decisions

### Overall Architecture & Repository Topology

- **Standalone Native Port Fork**: The project forks the native Android Sunshine launcher as the root repository and tracks a fork of the native Sunshine C++ port as a submodule. Super Mario Eclipse v1.1.0, BetterSunshineEngine, BetterSunshineMoveset, and SunshineHeaderInterface remain fetched at configure/build time via the port's existing Eclipse CMake integration, with minimal targeted patch files applied only where dual-screen hooks need Eclipse-internal state.
- **Zero Copyrighted Assets**: No ROM/ISO images, disc-extracted textures, fonts, audio, or pre-rendered map packs are committed to the repository. Local `.iso` files are gitignored. All Sunshine/Eclipse icons, brushstrokes, fonts, and stage maps are loaded or generated at runtime/import time from the user's own `GMSE04` disc image.
- **Unique Android Identity**: The Android build flavor uses an independent application ID, distinct launcher icon/title ("Super Mario Eclipse DS"), and isolated private/shared app storage so it installs side-by-side with upstream SMS Launcher, WiiDS, and Dolphin.

### Dual-Screen Companion Bridge (Core Architectural Seam)

- **Single Narrow C++ Boundary**: All communication between the decompiled Sunshine/Eclipse engine and the bottom-screen companion flows through a single C++ bridge interface consisting of two value types:
  - **`CompanionSnapshot` (Game → Companion, updated once per game frame)**: A plain, thread-safe, double-buffered struct containing game phase (Boot, Title, FileSelect, EpisodeSelect, InStage, Pause, Cutscene, Loading), fade/dim alpha, current stage & episode ID, active playable character ID & unlocked-character bitmask, player world coordinates and yaw, health, lives, active FLUDD nozzle & water level (or character ability state), yellow coins, red coins (active flag + count), full Shine Sprite (240-bit) and Blue Coin (420-bit) flag bitmasks, current-stage collectible world positions/collected states, save-file slot summaries (during File Select), and active Top HUD visibility flags.
  - **`CompanionCommand` (Companion → Game, queued and drained safely on the game thread at frame start)**: Typed commands including ToggleTopHudMode, RequestResetArea, RequestReturnToHub, RequestCharacterSwap (validated against unlocked bitmask), SavePortableState(slot), LoadPortableState(slot), SaveExactState(slot) (gated by experimental flag), LoadExactState(slot), and OpenSettings.
- **Progression Integrity Enforcement**: Commands that affect gameplay (such as character swapping) are validated on the game side against the live save-file unlock flags—never solely in the UI—so progression-faithful rules cannot be bypassed.
- **Eclipse Character-Swap Mechanics**: During Milestone 1, we will inspect Eclipse's character-switching code path to determine whether unlocked character swaps apply safely in-place or via a clean stage/area reload, and wire `RequestCharacterSwap` to match Eclipse's safe path (showing a brief prompt if a reload is required).

### Shared C++ OpenGL / OpenGL ES Bottom-Screen Renderer

- **One Renderer, Two Platforms**: A standalone C++ companion UI & renderer library builds against OpenGL ES 3.1 on Android and desktop OpenGL 3.3+ on Linux. It consumes `CompanionSnapshot`, disc-extracted UI textures/fonts, cached overhead stage maps, and normalized pointer/multi-touch events (tap, drag, pinch-zoom), and emits `CompanionCommand` actions.
- **Layout & Aspect Adaptation**: The renderer lays itself out dynamically from the secondary surface's aspect ratio (optimized for the AYN Thor's ~8:7 bottom panel at 1240×1080, while scaling cleanly to 16:9, 4:3, or square panels without clipping or stretching).
- **UI Structure**:
  - **Persistent HUD Strip** (top edge of bottom screen): Health sun meter, FLUDD/ability gauge, coin/red-coin/Shine/Blue-Coin/life counters using disc-extracted icons and fonts.
  - **Tab Bar** (bottom edge of bottom screen): Large, thumb-friendly touch targets for **Map**, **Tracker**, and **Quick Deck**, plus a compact Dim/Off button.
  - **Context-Aware Overrides**: Automatically transitions to an Eclipse Title banner on Title Screen and a 3-slot Save Summary companion on File Select; applies synchronized dimming during cutscenes/fades; supports tap-to-wake pure-black OLED Screen Off mode.
- **Top-Screen HUD Integration**: Leverages the upstream port's per-element Hide HUD hooks. When a secondary display is active and Clean Top mode is enabled, gameplay HUD counters/meters are hidden on the top display while staying active during pause screens and keeping FLUDD messages/sounds intact. When no secondary display is present, Clean Top automatically suspends so the player always sees their HUD.

### Offline On-Device Stage Map Generation

- **Self-Contained Geometry/Collision Map Baker**: Instead of relying on external map-pack mirrors, the port generates overhead orthographic stage map textures (with height/surface-type shading and water/hazard tinting) directly from each Eclipse stage's disc geometry/collision data on first load (or during background pre-warm), caching the resulting PNG/texture tiles into app storage keyed by stage ID and disc hash.
- **Universal Eclipse Coverage**: Generating directly from stage collision/geometry automatically covers every vanilla Delfino stage, every new Eclipse Delfino stage, interconnected Transit areas, Daisy Cruiser postgame levels, and Peach's Castle without manual per-stage maintenance.
- **Custom Map Pack Override**: Before invoking the on-device baker, the map loader checks a user-accessible custom maps directory so players can optionally drop in illustrated or HD stage map packs.
- **Spoiler-Aware Pin Layer**: World-to-map projection transforms player position, stage exits/portals, Shines, and Blue Coins into map coordinates. Uncollected Shine pins and uncollected Blue Coin pins are controlled by two independent boolean toggles on the Map tab, both defaulting to **off**.

### Android Dual-Screen Plumbing (`Presentation`) & Launcher Updates

- **Non-Focusable Secondary `Presentation`**: On Android, the game activity listens to `DisplayManager` for secondary displays (respecting user Screen Setup preferences for display ID assignment / screen swap). When present, it opens an `android.app.Presentation` hosting a `SurfaceView` configured with non-focusable window flags so touch events route cleanly to the companion renderer via JNI while gamepad input remains locked to the primary SDL game activity.
- **Surface Lifecycle Safety**: Surface destruction blocks teardown cleanly until the companion EGL context/surface releases its swapchain, preventing GPU device loss during sleep/wake, app switching, or display hot-plugging.
- **Direct `GMSE04` Import & Save Tools**: The launcher's disc importer recognizes and validates a pre-patched `GMSE04` v1.1.0 ISO directly (skipping the 851 MB patch download), while retaining the existing `GMSE01` + `.xdelta` patch pipeline as a secondary path. Save management adds import/export of standard Dolphin `.gci` files alongside `card-a` backups.
- **Save-State Defaults**: Quick Deck save/load buttons invoke `PortSaveStatePortable` by default (storing a companion screenshot thumbnail per slot). Full-RAM Exact save states remain gated behind an experimental toggle in Settings until verified on Eclipse.

### Linux Desktop Dual-Window Dev Mode

- **Parallel SDL2 Window**: On Linux builds, passing a dual-screen flag creates a second SDL2 OpenGL window sized by default to the AYN Thor's bottom screen proportions (e.g., 620×540 or 1240×1080) beside or beneath the 16:9 game window. Mouse drag and scroll wheel simulate touch drag and pinch-zoom so the full companion UI can be developed and verified without deploying to Android on every edit.

## Testing Decisions

### Testing Philosophy

- **Test external behavior only**: Tests assert observable outputs (what commands are emitted, which pins/counts are visible, how snapshots map to UI state, whether valid/invalid ISOs and `.gci` saves are accepted or rejected), never internal rendering calls, private helper structure, or exact pixel shading details unless validating surface invariants.
- **Prefer high-level, deterministic seams**: Keep the number of testing seams minimal and push tests to the highest seam that still runs fast and deterministically without hardware flakes.

### Testing Seams

1. **Primary Seam — Companion Bridge Boundary (`CompanionSnapshot` + Touch Input → State/Layout Model + `CompanionCommand`)**:
   - **What it tests**: Every behavioral rule of the bottom screen—persistent HUD counter formatting (including Eclipse's 240 Shines & 420 Blue Coins), Map pan/zoom/recenter math, North-up vs. Heading-up transforms, non-spoiler default pin filtering and independent Shine/Blue Coin spoiler toggles, Tracker region grouping & completion percentages, progression-gated character swap validation, Clean Top vs. Classic Top fallback when secondary display disconnects, cutscene/fade dim synchronization, OLED Screen Off tap-to-wake, and Quick Deck command dispatch.
   - **Why here**: One single seam tests almost the entire dual-screen feature set in milliseconds on Linux CI with zero GPU/Android flakiness.
2. **Secondary Seam — Launcher Disc, Patch, Save & Display-Config Boundary (Pure Host Unit Tests)**:
   - **What it tests**: Direct `GMSE04` header/checksum validation, rejection of wrong regions/revisions, `GMSE01` + `.xdelta` patching, Dolphin `.gci` / `card-a` save round-trip integrity, and Screen Setup (display assignment/swap) preference serialization.
   - **Prior art**: Mirrors upstream `sms-android`'s existing pure-Java host test suite (its VCDIFF patcher, controller mapping, input monitor, and texture/language pack verification scripts that run without the Android SDK).
3. **End-to-End Integration Seam — Native Eclipse Runtime & Map Baker Smoke Harness**:
   - **What it tests**: Running the compiled Linux dual-window build against a local `GMSE04` ISO to verify real `CompanionSnapshot` data streams from Eclipse (Title → File Select → Tutorial/Plaza), Clean Top HUD toggles visibly without breaking FLUDD/audio, on-device map generation produces valid cached maps for loaded stages, and Portable save states save/load cleanly in Eclipse. Plus Android debug/release APK build & 16 KiB ELF alignment checks (matching upstream `sms-android`'s APK audit checks) and physical AYN Thor verification for `Presentation` touch focus, display hot-plug, and 60 FPS performance.

## Out of Scope

- **Vanilla Super Mario Sunshine or multi-game support**: This app is exclusively tailored to Super Mario Eclipse v1.1.0 (unlike multi-game launchers such as WiiDS).
- **Gameplay cheats on the Quick Deck**: No moon jump, infinite water, stage-unlock bypasses, or arbitrary warp cheats in v1.
- **Bundling copyrighted assets or pre-baked map packs**: Zero Nintendo or Eclipse Team disc assets, ROMs, xdelta binaries, or extracted stage maps will be distributed in the repository or releases.
- **Dolphin emulator fork or external memory-bridge companion app**: Emulation-based dual-screen hooks are out of scope.
- **Non-ARM64 Android, iOS, or Windows/macOS dual-screen launchers**: Desktop dual-window support is specifically a Linux development/preview loop; primary player target is ARM64 Android (Android 10+, GLES 3.1+) on AYN Thor and similar dual-screen handhelds.
- **RetroAchievements integration and online/co-op multiplayer**: Not targeted in v1.

## Further Notes

- **Licensing**: Super Mario Eclipse's C++ source, BetterSunshineEngine, BetterSunshineMoveset, and `sms-pc-port` Eclipse builds fall under **GPL-3.0**. This repository will be licensed under GPL-3.0, and per upstream Eclipse Team licensing (CC BY-NC-ND 4.0 for mod assets) and Nintendo IP considerations, players must supply their own disc image and all builds must keep copyrighted assets strictly separate from the repo.
- **Upstream Evolution**: Because `chasem-dev/sms-pc-port` and `chasem-dev/sms-android` are actively maintained, keeping our dual-screen changes cleanly isolated behind the `CompanionBridge` module minimizes merge conflicts when pulling upstream fixes (e.g., Adreno shader fixes, audio timing improvements, Eclipse bug fixes).
- **Hardware Validation Watchlist**: Before tagging v1.0 for public AYN Thor users, physical-device testing must explicitly confirm: (1) sustained 60 FPS on Snapdragon 8 Gen 2 / Adreno 740 with both displays active, (2) zero gamepad focus loss while aggressively panning/tapping the bottom screen, (3) clean sleep/wake and lid-close recovery of the `Presentation` EGL surface, and (4) portable save-state stability across Eclipse's custom stages and streamed audio.

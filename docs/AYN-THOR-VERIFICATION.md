# AYN Thor Physical Hardware Verification Checklist

Use this checklist to validate a built **Super Mario Eclipse DS** ARM64 APK (`dev.eclipseds.android`) on physical **AYN Thor** hardware (6" 16:9 top OLED + 3.92" ~8:7 bottom OLED) and compatible Android dual-screen handhelds.

## 1. Install & Side-by-Side Coexistence

- [ ] Install the audited APK via `adb install -r <apk>` on a device that already has upstream **SMS Launcher**, **Dolphin**, and/or **WiiDS** installed.
- [ ] Confirm **Super Mario Eclipse DS** appears as a separate launcher icon with its own app storage (`dev.eclipseds.android`) and does not overwrite or interfere with upstream SMS Launcher or Dolphin saves.
- [ ] Confirm in Android App Info that the APK installs cleanly on Android 15 / 16 KiB page-size devices without alignment warnings.

## 2. Direct `GMSE04` Disc Import & `.gci` Save Round-Trip

- [ ] **Direct `GMSE04` import**: Open Launcher -> select a pre-patched `(GMSE04) Super Mario Eclipse v1.1.0.iso`. Confirm immediate verification and **Play** readiness with zero `.xdelta` prompt.
- [ ] **Error diagnostics**: Attempt to import a non-`GMSE04` disc (e.g., PAL/JP Sunshine or another GameCube ISO) and confirm a clear, actionable error while any existing installed `GMSE04` disc remains intact.
- [ ] **Optional `GMSE01` + `.xdelta` path**: On a clean install (or after clearing disc), import vanilla US `GMSE01` rev 0 + Eclipse v1.1.0 `.xdelta` and verify in-app patching produces a verified `GMSE04` disc.
- [ ] **Dolphin `.gci` save import**: Import an existing Eclipse `GMSE04` `.gci` save (e.g., mid-game save with Luigi/Piantissimo unlocked) via Launcher -> Saves. Boot into File Select and confirm the bottom screen displays accurate 3-slot Shine/Blue Coin totals and character unlock badges.
- [ ] **`.gci` & `card-a` `.zip` export**: Play, collect a Shine or Blue Coin, save in-game, exit to Launcher, export `.gci` and `card-a` `.zip`, and verify the exported `.gci` loads cleanly in Dolphin.
- [ ] **In-place APK update persistence**: Re-install a newer build with `adb install -r` and verify imported `GMSE04` ISO, `card-a` saves, `settings.txt`, `eclipse_ds.cfg`, and cached `baked_maps/` all persist intact.

## 3. Dual-Screen Display Routing & Screen Setup

- [ ] Launch with default **Screen Setup = Auto** on AYN Thor: verify the 16:9 game runs on the top 6" OLED and the companion `Presentation` renders immediately on the bottom 3.92" OLED.
- [ ] Open Launcher -> Settings -> **Screen Setup**:
  - [ ] Tap **Identify displays** and verify clear display ID overlays appear on both panels.
  - [ ] Switch to **Swap screens**, launch, and verify top/bottom roles swap cleanly.
  - [ ] Switch to **Custom (Explicit IDs)**, verify routing, then restore **Auto**.
  - [ ] Toggle **Clean Top HUD** in Screen Setup, launch, and verify the game respects the toggle immediately from frame 1.
- [ ] **Single-screen fallback**: Disable/disconnect the secondary display (or assign Companion = Off) and confirm Clean Top HUD automatically suspends so all Classic Top HUD counters remain visible on the primary screen.

## 4. 60 FPS Stability & Touch vs. Gamepad Focus Isolation

- [ ] Play across **Delfino Plaza**, **Bianco Hills**, **Erto Rock**, **Lighthouse Island**, and **Hotel Lacrima** at 60 FPS with the companion active on the bottom display. Confirm smooth frame pacing with zero noticeable stutter during companion rendering or tab switching.
- [ ] **Touch / gamepad focus isolation (critical)**: While holding the left analog stick to run and jumping/spraying FLUDD with physical A/R buttons on the top screen:
  - [ ] Tap bottom-screen tabs (**Map**, **Tracker**, **Quick Deck**).
  - [ ] Drag-pan and two-finger pinch-zoom the Map tab.
  - [ ] Scroll the Tracker list and toggle spoiler pins.
  - [ ] Confirm Mario **never** stops moving, drops held buttons, or loses gamepad focus when touching the bottom OLED.

## 5. Clean Top HUD, Map Baker, 240/420 Tracker & Quick Deck

- [ ] **Clean Top / Classic Top live toggle**: Toggle between Clean Top and Classic Top from the Quick Deck. Confirm top-screen gameplay counters hide/show cleanly without hiding pause menus, FLUDD dialogue, subtitles, or "GO!" / Shine banners, and confirm preference survives app restart.
- [ ] **On-device map baking & warm cache**: Enter Delfino Plaza and at least two Eclipse custom stages (e.g., Erto Rock, Hotel Lacrima). Confirm an overhead map bakes automatically on first visit and loads near-instantly from `filesDir/game/cache/baked_maps/` on revisit.
- [ ] **Map interactions & spoiler safety**: Verify North-up vs. Heading-up toggle, Recenter button, pan/pinch-zoom, player heading arrow, and default spoiler-safe pin visibility (Exits ON; uncollected Shines & Blue Coins OFF until toggled ON).
- [ ] **240/420 Tracker**: Open the Tracker tab in both vanilla and Eclipse stages; confirm current stage is auto-highlighted and scrolled into view, totals reflect `X/240` Shines and `Y/420` Blue Coins, and collecting a Shine or Blue Coin updates both HUD strip and Tracker live.
- [ ] **Quick Deck actions**:
  - [ ] Verify **Reset Area** restarts an Eclipse world into Episode Select cleanly.
  - [ ] Verify **Return to Delfino Plaza** requires two-tap confirmation before warping.
  - [ ] Verify locked characters cannot be swapped to; once unlocked on a save, verify swapping Mario/Luigi/Piantissimo/Shadow Mario reloads cleanly into the selected character.
  - [ ] **Portable Save States across Eclipse stages**: Save to Quick Deck Slots 1–3 across Delfino Plaza and an Eclipse custom stage (e.g., Erto Rock). Confirm live thumbnails appear on the cards, load back into each slot, and verify position, character, and Eclipse extended Shine/Blue Coin flags survive intact.

## 6. Lid-Close / Sleep Recovery, Cutscene Dimming & OLED Power Controls

- [ ] **Lid-close / power-button sleep & wake**: During active gameplay in Delfino Plaza and an Eclipse stage, press the power button / close the AYN Thor lid for 5+ seconds, then wake and unlock the device.
  - [ ] Confirm zero ANR, zero `EGL_BAD_SURFACE` crash, and clean recovery of both top game display and bottom companion `Presentation`.
  - [ ] Repeat with app-switching (Home -> return to Super Mario Eclipse DS) 3 times consecutively.
- [ ] **Context views**: Verify Title screen shows the clean Eclipse DS banner and File Select shows live 3-slot Shine/Blue Coin summaries.
- [ ] **Cutscene & fade sync**: Trigger a stage transition and an in-game cutscene/movie; confirm the bottom OLED dims smoothly in sync with the top screen's fader and restores smoothly when gameplay resumes.
- [ ] **OLED Off & Auto-Dim**:
  - [ ] Tap **OLED Off** on the bottom tab bar; confirm the bottom OLED turns pure black (`#000000`, zero lit pixels on AMOLED) while gameplay continues smoothly on the top screen.
  - [ ] Tap anywhere on the black bottom screen; confirm the first tap wakes the UI without accidentally firing a Quick Deck button or tab action.
  - [ ] Test **Auto-Dim** preset cycling (`Off`, `15s`, `30s`, `60s`) and verify inactivity dimming wakes cleanly on touch.

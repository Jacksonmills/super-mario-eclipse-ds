# Super Mario Eclipse DS — Agent Guide

Standalone GPL-3.0 native ARM64 dual-screen port of **Super Mario Eclipse v1.1.0** for the **AYN Thor** (and compatible dual-screen Android handhelds), with a Linux desktop dual-window preview loop.

## Context Pointers

- **Product requirements & user stories**: read `SPEC.md` when checking scope, UX behavior, spoiler/progression rules, or testing seams.
- **Architecture, bridge contract & milestones**: read `PLAN.md` when modifying module boundaries, the `CompanionBridge` struct contract, Android `Presentation` EGL lifecycle, or on-device map baking.
- **Task graph & acceptance criteria**: read `.scratch/super-mario-eclipse-ds/issues/` when picking up, reviewing, or closing tickets.
- **Upstream codebase notes**: read `/tmp/opencode/eclipse-ds-research/upstream-notes.md` (when present) before exploring upstream `sms-android`, `sms-pc-port`, or `Super-Mario-Eclipse` internals.

## Worktrees (Worktrunk)

Use **Worktrunk (`wt`)** for all worktree creation, inspection, and cleanup—keep worktree management consistent across parallel agents:

- Create a ticket worktree from the integration branch:
  `wt switch --create <branch> --base feat/eclipse-dual-screen --no-cd --format json -y`
- Inspect active worktrees: `wt list`
- Remove a merged worktree and branch: `wt remove <branch> -y`

Before starting implementation in a worktree, verify it is based on the integration branch tip (`feat/eclipse-dual-screen`), and merge the integration branch tip back in before reporting done.

## Hard Guardrails

- **Zero copyrighted assets in git**: Keep disc images (`*.iso`), `.xdelta` patches, saves (`.gci`, `card-a`), extracted textures/fonts/maps, and signing keystores untracked. All game art and overhead stage maps are extracted or baked at runtime/import time from the user's own `GMSE04` disc.
- **Single narrow bridge seam**: Route all game-to-companion state and touch commands through `CompanionBridge` (`CompanionSnapshot` / `CompanionCommand`). Validate progression-gated commands (such as character swaps) on the game thread against live save unlock flags.
- **Non-focusable Android bottom screen**: Keep the secondary `Presentation` window non-focusable (`FLAG_NOT_FOCUSABLE`) so bottom-screen touch never steals gamepad focus, and synchronize EGL surface teardown before `surfaceDestroyed()` returns.
- **Clean Top fallback**: Suspend Clean Top HUD hiding automatically whenever no secondary display is connected.
- **Side-by-side Android identity**: Keep the app's unique package ID (`dev.eclipseds.android`), branding, and isolated storage separate from upstream SMS Launcher, WiiDS, and Dolphin.

## Testing & Environment

- **Test external behavior at the highest deterministic seam**:
  1. `CompanionBridge` host unit tests (snapshot formatting, 240/420 Tracker rollups, map projection/pan/zoom/spoiler toggles, progression-gated commands, fade/OLED-off state machine).
  2. Pure-host launcher unit tests (direct `GMSE04` validation, `GMSE01` + `.xdelta` patching, `.gci` / `card-a` save round-trips, Screen Setup persistence—runnable without Android SDK).
  3. End-to-end Linux dual-window smoke run against the local gitignored `(GMSE04) Super Mario Eclipse v1.1.0.iso` + Android ARM64 APK 16 KiB ELF alignment audit.
- **WSL2 host tooling**: `sudo` requires a password on this machine. Install missing Linux build tools via Homebrew (`brew`), and let the Android build script bootstrap Google's Android SDK/NDK/CMake/SDL2 into `~/Android/Sdk`.

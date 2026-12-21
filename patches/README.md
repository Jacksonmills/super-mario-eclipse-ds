# Upstream Patch Policy (`patches/`)

Super Mario Eclipse DS pins `sms-port/` to a real upstream commit on
`chasem-dev/sms-pc-port` (`feat/android-arm64`, currently `bb9fd1d0fbd113cbe37e16a37091238026ff25f0`).

## Why `feat/android-arm64` + `patches/sms-port/`?

- `chasem-dev/sms-pc-port`'s `feat/android-arm64` branch supports **both**
  Linux 64-bit desktop builds (SDL2 + OpenGL 3.3 + `SMS_ECLIPSE=ON`) and
  Android ARM64 builds (`android/bootstrap.cpp`, GLES 3.1, relocated MEM1 arena,
  16 KiB ELF alignment, `SMS_ECLIPSE=ON`).
- Newer desktop-only features on `chasem-dev/sms-pc-port`'s `main` branch
  (such as per-element Hide HUD `ext/core/game/port_hud.cpp` and
  `SMS_ECLIPSE_GIT_CACHE`) are not yet merged into `feat/android-arm64`.
- Keeping `sms-port/` pinned to a real public upstream commit and storing any
  required Eclipse DS port/mod patches under `patches/sms-port/` and
  `patches/eclipse/` ensures:
  1. Contributors and parallel worktrees never depend on private submodule SHAs.
  2. Pulling upstream Android/Adreno/Eclipse fixes from `chasem-dev/sms-pc-port`
     stays a clean submodule bump.
  3. All dual-screen integration stays cleanly isolated behind `CompanionBridge`.

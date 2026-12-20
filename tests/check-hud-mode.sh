#!/usr/bin/env bash
# Compile and run deterministic host unit tests for Clean Top / Classic Top HUD
# mode control, preference persistence, pause override, and single-screen fallback.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
test_dir=$(mktemp -d)
trap 'rm -rf "$test_dir"' EXIT

cxx=${CXX:-g++}

"$cxx" -std=c++17 -O2 -Wall -Wextra -Werror -pthread \
  -I"$root/companion/include" \
  "$root/companion/src/bridge.cpp" \
  "$root/companion/src/bridge_c.cpp" \
  "$root/companion/src/hud_mode.cpp" \
  "$root/companion/src/ui_hud_strip.cpp" \
  "$root/companion/src/disc_assets.cpp" \
  "$root/companion/src/renderer_gl.cpp" \
  "$root/companion/tests/test_hud_mode.cpp" \
  -o "$test_dir/test_hud_mode"

"$test_dir/test_hud_mode"

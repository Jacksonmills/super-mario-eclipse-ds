#!/usr/bin/env bash
# Compile and run deterministic host unit tests for context-aware views,
# 3-slot save-summary extraction, cutscene/fade dimming, and OLED power controls.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
test_dir=$(mktemp -d)
trap 'rm -rf "$test_dir"' EXIT

cxx=${CXX:-g++}

sources=(
  "$root/companion/src/bridge.cpp"
  "$root/companion/src/bridge_c.cpp"
  "$root/companion/src/hud_mode.cpp"
  "$root/companion/src/ui_hud_strip.cpp"
  "$root/companion/src/disc_assets.cpp"
  "$root/companion/src/context_state.cpp"
  "$root/companion/src/ui_context_views.cpp"
  "$root/companion/src/tracker_data.cpp"
  "$root/companion/src/ui_tracker_tab.cpp"
  "$root/companion/src/ui_deck_tab.cpp"
  "$root/companion/src/map_baker.cpp"
  "$root/companion/src/ui_map_tab.cpp"
  "$root/companion/src/input_gestures.cpp"
  "$root/companion/src/renderer_gl.cpp"
  "$root/companion/port_hooks/file_select_export.cpp"
  "$root/companion/tests/test_context_oled.cpp"
)

existing_sources=()
for src in "${sources[@]}"; do
  if [[ -f "$src" ]]; then
    existing_sources+=("$src")
  fi
done

"$cxx" -std=c++17 -O2 -Wall -Wextra -Werror -pthread \
  -I"$root/companion/include" \
  -I"$root/companion/port_hooks" \
  "${existing_sources[@]}" \
  -o "$test_dir/test_context_oled"

"$test_dir/test_context_oled"

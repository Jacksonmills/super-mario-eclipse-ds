#!/usr/bin/env bash
# Run the complete Super Mario Eclipse DS pure-host verification suite:
#  - All C++ CompanionBridge / HUD / Map / Tracker / Quick Deck / Context & OLED tests
#  - Repository GPL-3.0 / zero-copyrighted-assets hygiene check
#  - Android package identity & isolation check + all 9 pure-Java launcher tests
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

suites=(
  tests/check-repo-hygiene.sh
  tests/check-companion-bridge.sh
  tests/check-hud-mode.sh
  tests/check-map-tab.sh
  tests/check-tracker-tab.sh
  tests/check-quick-deck.sh
  tests/check-context-oled.sh
  tests/check-android-identity.sh
)

passed=0
for s in "${suites[@]}"; do
  echo "==> $s"
  bash "$s"
  passed=$((passed + 1))
done

echo "PASS: all $passed Super Mario Eclipse DS host test suites succeeded (zero failures)"

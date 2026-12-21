#!/usr/bin/env bash
# Verify repository GPL-3.0 licensing, gitignore protection, submodule wiring,
# and absence of copyrighted game assets in tracked git history.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

# 1. GPL-3.0 license present
[[ -f LICENSE ]] || fail "LICENSE file is missing"
grep -q "GNU GENERAL PUBLIC LICENSE" LICENSE || fail "LICENSE is missing GPL header"
grep -q "Version 3, 29 June 2007" LICENSE || fail "LICENSE is not GPL-3.0"

# 2. .gitignore excludes disc images, patches, saves, keystores, and build outputs
must_ignore=(
  "(GMSE04) Super Mario Eclipse v1.1.0.iso"
  "game.ISO"
  "sunshine.gcm"
  "backup.rvz"
  "v1.1.0.xdelta"
  "eclipse.7z"
  "save.gci"
  "card-a/GMSE04_super_mario_sunshine.dat"
  "build/sms"
  "build-desktop/sms"
  "app/build/outputs/apk/eclipse/debug/app-eclipse-debug.apk"
  "dist/eclipse-ds.apk"
  "release.keystore"
  "signing.jks"
  "local.properties"
)
for sample in "${must_ignore[@]}"; do
  git check-ignore -q "$sample" || fail ".gitignore does not ignore: $sample"
done

# 3. No copyrighted disc assets, saves, keystores, or build binaries tracked in git
forbidden_regex='\.(iso|gcm|rvz|ciso|nkit|xdelta|vcdiff|7z|gci|bti|szs|bmg|thp|aw|arc|apk|aab|keystore|jks|p12)$'
tracked_bad=$(git ls-files | grep -iE "$forbidden_regex" || true)
[[ -z "$tracked_bad" ]] || fail "Forbidden files tracked in git:\n$tracked_bad"

# 4. sms-port submodule registered in .gitmodules
[[ -f .gitmodules ]] || fail ".gitmodules is missing"
grep -q 'path = sms-port' .gitmodules || fail ".gitmodules does not declare sms-port"
grep -q 'chasem-dev/sms-pc-port' .gitmodules || fail ".gitmodules does not point sms-port to chasem-dev/sms-pc-port"
git ls-files --stage sms-port | grep -q '^160000 ' || fail "sms-port is not tracked as a gitlink submodule (mode 160000)"

echo "PASS: repo hygiene checks (GPL-3.0, .gitignore, zero copyrighted assets, sms-port submodule)"

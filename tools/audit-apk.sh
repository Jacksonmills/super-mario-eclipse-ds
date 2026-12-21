#!/usr/bin/env bash
# Audit a built Super Mario Eclipse DS APK for:
#  1. 16 KiB ZIP page alignment (zipalign -c -P 16 4)
#  2. 16 KiB ELF PT_LOAD alignment on every arm64-v8a shared library
#  3. Unique Android package ID (dev.eclipseds.android) & app label
#  4. Zero bundled copyrighted disc assets
set -euo pipefail

apk=${1:-app/build/outputs/apk/debug/app-debug.apk}
[[ -f "$apk" ]] || { echo "FAIL: APK not found: $apk" >&2; exit 1; }

sdk_root=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}
build_tools="$sdk_root/build-tools/36.0.0"
zipalign_bin="$build_tools/zipalign"
aapt2_bin="$build_tools/aapt2"
apksigner_bin="$build_tools/apksigner"

[[ -x "$zipalign_bin" ]] || { echo "FAIL: zipalign not found at $zipalign_bin" >&2; exit 1; }
[[ -x "$aapt2_bin" ]] || { echo "FAIL: aapt2 not found at $aapt2_bin" >&2; exit 1; }
[[ -x "$apksigner_bin" ]] || { echo "FAIL: apksigner not found at $apksigner_bin" >&2; exit 1; }

# 1. ZIP 16 KiB alignment check
"$zipalign_bin" -c -P 16 4 "$apk" || { echo "FAIL: APK failed zipalign -c -P 16 4" >&2; exit 1; }
echo "PASS: zipalign -c -P 16 4"

# 1b. APK signature verification
"$apksigner_bin" verify "$apk" || { echo "FAIL: APK failed apksigner verify" >&2; exit 1; }
echo "PASS: apksigner verify"

# 2. Package identity & label check
badging=$("$aapt2_bin" dump badging "$apk")
echo "$badging" | grep -q "package: name='dev.eclipseds.android'" || {
  echo "FAIL: APK package name is not dev.eclipseds.android" >&2
  echo "$badging" | head -n 5 >&2
  exit 1
}
echo "$badging" | grep -q "application-label:'Super Mario Eclipse DS'" || {
  echo "FAIL: APK application-label is not 'Super Mario Eclipse DS'" >&2
  echo "$badging" | grep "application-label" >&2 || true
  exit 1
}
echo "PASS: package='dev.eclipseds.android', label='Super Mario Eclipse DS'"

# 3. Zero copyrighted disc assets bundled inside APK
entries=$(unzip -Z1 "$apk")
bad_assets=$(echo "$entries" | grep -iE '\.(iso|gcm|rvz|ciso|nkit|xdelta|vcdiff|7z|gci|bti|szs|bmg|thp|aw|arc)$' || true)
if [[ -n "$bad_assets" ]]; then
  echo "FAIL: Forbidden disc/copyrighted assets found in APK:" >&2
  echo "$bad_assets" >&2
  exit 1
fi
echo "PASS: zero copyrighted disc assets in APK"

# 4. 16 KiB PT_LOAD ELF alignment on every arm64-v8a .so
tmp_dir=$(mktemp -d)
trap 'rm -rf "$tmp_dir"' EXIT
unzip -q -o "$apk" 'lib/arm64-v8a/*.so' -d "$tmp_dir"
so_count=0
for so in "$tmp_dir"/lib/arm64-v8a/*.so; do
  [[ -f "$so" ]] || continue
  so_count=$((so_count + 1))
  base=$(basename "$so")
  python3 - "$so" <<'PY'
import subprocess, sys
so = sys.argv[1]
out = subprocess.check_output(["readelf", "-lW", so], text=True)
loads = [line.split() for line in out.splitlines() if line.strip().startswith("LOAD")]
if not loads:
    print(f"FAIL: {so} has no PT_LOAD segments", file=sys.stderr)
    sys.exit(1)
for cols in loads:
    align = int(cols[-1], 16)
    if align < 0x4000:
        print(f"FAIL: {so} PT_LOAD align 0x{align:x} < 0x4000 (16 KiB)", file=sys.stderr)
        sys.exit(1)
print(f"PASS: {so.split('/')[-1]} ({len(loads)} PT_LOAD segments >= 16 KiB)")
PY
done
for required_so in libsms.so libsmsbootstrap.so libSDL2.so libeclipse_ds_companion.so; do
  [[ -f "$tmp_dir/lib/arm64-v8a/$required_so" ]] || {
    echo "FAIL: missing required arm64-v8a shared library: $required_so" >&2
    exit 1
  }
done
[[ $so_count -ge 4 ]] || { echo "FAIL: expected at least 4 arm64-v8a .so libraries (libsms, libsmsbootstrap, libSDL2, libeclipse_ds_companion), found $so_count" >&2; exit 1; }

echo "PASS: APK audit complete ($apk, $so_count ARM64 libraries verified)"

#!/usr/bin/env bash
# Build the Super Mario Eclipse DS ARM64 debug APK and run the 16 KiB ELF /
# package / asset audit.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

extra_args=("$@")
eclipse_src_dir=${SMS_ECLIPSE_SRC_DIR:-}
if [[ -z "$eclipse_src_dir" && -d "$root/build-desktop/eclipse-src/eclipse/.git" ]]; then
  eclipse_src_dir="$root/build-desktop/eclipse-src"
fi
if [[ -n "$eclipse_src_dir" ]]; then
  extra_args=("-PsmsEclipseSrcDir=$eclipse_src_dir" "${extra_args[@]}")
fi

SMS_ECLIPSE=1 ./build.sh "${extra_args[@]}"
tools/audit-apk.sh app/build/outputs/apk/debug/app-debug.apk

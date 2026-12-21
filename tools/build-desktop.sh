#!/usr/bin/env bash
# Configure and build the Linux 64-bit Super Mario Eclipse DS desktop binary
# with the shared C++ CompanionBridge and dual-window preview.
# Usage:
#   tools/build-desktop.sh              # configure & build build-desktop/sms
#   tools/build-desktop.sh --run <iso>  # build & launch dual-window against a GMSE04 ISO
#   tools/build-desktop.sh --smoke <iso> [seconds]
#                                       # build & run timed dual-window boot verification
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
port_root=${SMS_PORT_ROOT:-$root/sms-port}
build_dir=${SMS_DESKTOP_BUILD_DIR:-$root/build-desktop}
staged_port="$build_dir/sms-port-patched"
jobs=${JOBS:-$(nproc)}

# Ensure Homebrew LLVM (keg-only) is on PATH when clang/llvm-dwarfdump aren't in /usr/bin.
for llvm_bin in /home/linuxbrew/.linuxbrew/opt/llvm/bin /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin; do
  if [[ -x "$llvm_bin/clang++" ]]; then
    export PATH="$llvm_bin:$PATH"
    break
  fi
done

for tool in cmake ninja python3 gcc g++ clang clang++ objcopy patch; do
  command -v "$tool" > /dev/null || { echo "Missing required build tool: $tool" >&2; exit 1; }
done

if [[ -z ${SMS_PORT_ROOT:-} ]]; then
  git -C "$root" submodule update --init sms-port
fi
if [[ ! -d "$port_root/decomp/src" ]]; then
  git -C "$port_root" submodule update --init decomp
fi

mkdir -p "$build_dir"
python3 "$root/tools/stage-sms-port.py" "$port_root" "$root/patches/sms-port" "$staged_port"

cmake_args=(
  -G Ninja
  -S "$staged_port"
  -B "$build_dir"
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
  -DCMAKE_C_COMPILER=gcc
  -DCMAKE_CXX_COMPILER=g++
  -DSMS_ARCH=64
  -DSMS_ECLIPSE=ON
  -DSMS_GX_BUILD_TESTS=OFF
  -DSMS_BUNDLE_DISC=
  "-DECLIPSE_DS_COMPANION_DIR=${root}/companion"
)

# Linux hosts without system Mesa -dev headers can use sms-port's bundled Khronos GL/glcorearb.h.
if [[ ! -f /usr/include/GL/glcorearb.h && -f "$port_root/platform/gx/third_party/GL/glcorearb.h" ]]; then
  cmake_args+=("-DCMAKE_CXX_FLAGS=-isystem ${port_root}/platform/gx/third_party")
fi

# Allow reusing a shared eclipse-src checkout across builds when specified.
if [[ -n ${SMS_ECLIPSE_SRC_DIR:-} ]]; then
  cmake_args+=("-DSMS_ECLIPSE_SRC_DIR=${SMS_ECLIPSE_SRC_DIR}")
fi

cmake "${cmake_args[@]}"
cmake --build "$build_dir" --target sms sms_abi_check -j "$jobs"

sms_bin="$build_dir/sms"
echo "Built Linux 64-bit Eclipse DS binary: $sms_bin"

mode=${1:-}
case "$mode" in
  --run)
    iso=${2:?Usage: $0 --run <path-to-GMSE04.iso>}
    exec "$sms_bin" --dual-screen "$iso" "${@:3}"
    ;;
  --smoke)
    iso=${2:?Usage: $0 --smoke <path-to-GMSE04.iso> [seconds]}
    secs=${3:-10}
    [[ -f "$iso" ]] || { echo "FAIL: ISO not found: $iso" >&2; exit 1; }
    smoke_dir=$(mktemp -d)
    trap 'rm -rf "$smoke_dir"' EXIT
    log_file="$smoke_dir/smoke.log"
    run_cmd=("$sms_bin" --dual-screen "$iso")
    have_display=0
    if [[ -n ${DISPLAY:-} || -n ${WAYLAND_DISPLAY:-} ]]; then
      have_display=1
    elif command -v xvfb-run > /dev/null; then
      run_cmd=(xvfb-run -a -s "-screen 0 1280x720x24" "${run_cmd[@]}")
      have_display=1
    fi
    set +e
    SMS_SAVE_DIR="$smoke_dir/card-a" SMS_SETTINGS="$smoke_dir/settings.txt" SMS_AUDIO=0 \
      timeout --kill-after=5s --signal=TERM "${secs}s" "${run_cmd[@]}" > "$log_file" 2>&1
    rc=$?
    set -e
    cat "$log_file"
    # Exit code 124 (timeout), 130 (SIGINT), or 143 (SIGTERM) means the game stayed alive cleanly until stopped.
    if [[ $rc -ne 0 && $rc -ne 124 && $rc -ne 130 && $rc -ne 143 ]]; then
      echo "FAIL: Eclipse DS smoke run exited unexpectedly with code $rc" >&2
      exit 1
    fi
    grep -q "GMSE04" "$log_file" || { echo "FAIL: Smoke log did not report GMSE04 disc" >&2; exit 1; }
    grep -q "\[eclipse-ds\] live snapshot active:" "$log_file" || {
      echo "FAIL: Smoke log did not report live CompanionBridge snapshots" >&2
      exit 1
    }
    if [[ $have_display -eq 1 ]]; then
      grep -q "\[eclipse-ds\] companion window " "$log_file" || {
        echo "FAIL: Smoke log did not report secondary companion window initialization" >&2
        exit 1
      }
    fi
    echo "PASS: Linux 64-bit Eclipse DS dual-window smoke run completed cleanly (${secs}s, exit $rc)"
    ;;
  "")
    ;;
  *)
    echo "Unknown option: $mode" >&2
    exit 2
    ;;
esac

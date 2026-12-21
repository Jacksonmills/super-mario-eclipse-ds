#!/usr/bin/env bash
# Build, align (16 KiB) and sign the Super Mario Eclipse DS release APK into dist/.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
cd "$root"

expected_cert=${ECLIPSE_DS_CERT_SHA256:-}
keystore=${ECLIPSE_DS_KEYSTORE:-$HOME/.android/debug.keystore}
key_alias=${ECLIPSE_DS_KEY_ALIAS:-androiddebugkey}
export ECLIPSE_DS_KEYSTORE_PASS=${ECLIPSE_DS_KEYSTORE_PASS:-android}

sdk_root=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}
if [[ -z $sdk_root && -f $root/local.properties ]]; then
  sdk_root=$(sed -n 's/^sdk\.dir=//p' "$root/local.properties")
fi
if [[ -z $sdk_root ]]; then
  case $(uname -s) in Darwin) sdk_root=$HOME/Library/Android/sdk ;; *) sdk_root=$HOME/Android/Sdk ;; esac
fi
[[ -d "$sdk_root" ]] || { echo "Android SDK not found at $sdk_root; run ./build.sh once or set ANDROID_HOME." >&2; exit 1; }
export ANDROID_HOME="$sdk_root" ANDROID_SDK_ROOT="$sdk_root"
build_tools="$sdk_root/build-tools/36.0.0"
[[ -f "$keystore" ]] || { echo "Signing keystore not found: $keystore" >&2; exit 1; }

port_root=${SMS_PORT_ROOT:-$root/sms-port}
if [[ -z ${SMS_PORT_ROOT:-} ]]; then
  git submodule update --init sms-port
fi
if [[ -n $(git status --porcelain --untracked-files=no) ]] || ! git -C "$port_root" diff --quiet HEAD --; then
  echo 'Commit your changes first, so the APK names clean source revisions.' >&2; exit 1
fi

prop() { sed -n "s/^$1=//p" gradle.properties; }
version=$(prop smsAndroidVersion)
preview=${SMS_ANDROID_PREVIEW:-$(prop smsAndroidPreview)}
name=$version
[[ $preview == 0 ]] || name="$version-preview.$preview"

"$port_root/android/build-native.sh" --prepare
staged_port="$root/build-android/sms-port-patched"
python3 "$root/tools/stage-sms-port.py" "$port_root" "$root/patches/sms-port" "$staged_port"
gradle_args=("-PsmsPortRoot=$port_root" "-PsmsStagedPortRoot=$staged_port" "-PsmsAndroidPreview=$preview")
if [[ -n ${SMS_ECLIPSE_SRC_DIR:-} ]]; then
  gradle_args+=("-PsmsEclipseSrcDir=${SMS_ECLIPSE_SRC_DIR}")
fi
./gradlew :app:assembleRelease "${gradle_args[@]}" "${@}"

mkdir -p dist
file="super-mario-eclipse-ds-$name-arm64.apk"
apk="dist/$file"
"$build_tools/zipalign" -P 16 -f 4 "app/build/outputs/apk/release/app-release-unsigned.apk" "$apk.aligned"
"$build_tools/apksigner" sign --ks "$keystore" --ks-key-alias "$key_alias" \
  --ks-pass env:ECLIPSE_DS_KEYSTORE_PASS --key-pass env:ECLIPSE_DS_KEYSTORE_PASS --out "$apk" "$apk.aligned"
rm -f "$apk.aligned" "$apk.idsig"
if [[ -n "$expected_cert" ]]; then
  cert=$("$build_tools/apksigner" verify --print-certs "$apk" | sed -n 's/^Signer #1 certificate SHA-256 digest: //p')
  if [[ $cert != "$expected_cert" ]]; then
    rm -f "$apk"
    echo "Signed with certificate $cert, not expected $expected_cert." >&2; exit 1
  fi
fi
(cd dist && sha256sum "$file" > "$file.sha256")
"$root/tools/audit-apk.sh" "$apk"
echo "Built $apk"
cat "$apk.sha256"

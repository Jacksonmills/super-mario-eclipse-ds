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
[[ -n "$sdk_root" ]] || { echo 'Set ANDROID_HOME to your Android SDK.' >&2; exit 1; }
export ANDROID_HOME="$sdk_root" ANDROID_SDK_ROOT="$sdk_root"
build_tools="$sdk_root/build-tools/36.0.0"
[[ -f "$keystore" ]] || { echo "Signing keystore not found: $keystore" >&2; exit 1; }

git submodule update --init sms-port
if [[ -n $(git status --porcelain --untracked-files=no) ]] || ! git -C sms-port diff --quiet HEAD --; then
  echo 'Commit your changes first, so the APK names clean source revisions.' >&2; exit 1
fi

prop() { sed -n "s/^$1=//p" gradle.properties; }
version=$(prop smsAndroidVersion)
preview=${SMS_ANDROID_PREVIEW:-$(prop smsAndroidPreview)}
name=$version
[[ $preview == 0 ]] || name="$version-preview.$preview"

sms-port/android/build-native.sh --prepare
staged_port="$root/build-android/sms-port-patched"
python3 "$root/tools/stage-sms-port.py" "$root/sms-port" "$root/patches/sms-port" "$staged_port"
./gradlew :app:assembleRelease "-PsmsPortRoot=$root/sms-port" "-PsmsStagedPortRoot=$staged_port" "-PsmsAndroidPreview=$preview" "${@}"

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
echo "Built $apk"
cat "$apk.sha256"

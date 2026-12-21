#!/usr/bin/env bash
# Verify Super Mario Eclipse DS Android launcher identity, branding, isolation,
# and pure-Java host test suite.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

# 1. Core Gradle & launcher files present
for f in build.gradle settings.gradle gradle.properties gradlew build.sh app/build.gradle app/src/main/AndroidManifest.xml; do
  [[ -f "$f" ]] || fail "Missing required Android launcher file: $f"
done

# 2. Unique Android package ID and Super Mario Eclipse DS branding
grep -q "namespace 'dev.eclipseds.android'" app/build.gradle || fail "app/build.gradle namespace is not dev.eclipseds.android"
grep -q "applicationId 'dev.eclipseds.android'" app/build.gradle || fail "app/build.gradle applicationId is not dev.eclipseds.android"
grep -q "Super Mario Eclipse DS" app/build.gradle || fail "app/build.gradle is missing 'Super Mario Eclipse DS' app label"
grep -q "SMS_ECLIPSE=ON" app/build.gradle || fail "app/build.gradle does not enable -DSMS_ECLIPSE=ON"
grep -q "rootProject.name = 'SuperMarioEclipseDS'" settings.gradle || fail "settings.gradle rootProject.name is not SuperMarioEclipseDS"

# 3. No leftover upstream package ID or old branding in app/ and tests/
leftover=$(grep -rn --exclude="check-android-identity.sh" "dev\.chasem\.smslauncher" app/ tests/ 2>/dev/null || true)
[[ -z "$leftover" ]] || fail "Leftover dev.chasem.smslauncher references found:\n$leftover"
upstream_links=$(grep -rn --exclude="check-android-identity.sh" -E "chasem-dev/sms-android|discord\.gg/" app/src/main/java/ 2>/dev/null || true)
[[ -z "$upstream_links" ]] || fail "Upstream sms-android / Discord links found in launcher sources:\n$upstream_links"
grep -q "https://github.com/Jacksonmills/super-mario-eclipse-ds" app/src/main/java/dev/eclipseds/android/LauncherActivity.java || fail "LauncherActivity.java SOURCE URL does not point to super-mario-eclipse-ds"

# 3b. Companion EGL teardown must NEVER call eglTerminate() on shared EGL_DEFAULT_DISPLAY
if grep -v '^[[:space:]]*//' app/src/main/cpp/android_companion_egl.cpp | grep -q "eglTerminate("; then
  fail "android_companion_egl.cpp must NEVER call eglTerminate() on shared EGL_DEFAULT_DISPLAY"
fi

# 4. Rebranded Java sources exist under dev/eclipseds/android
for cls in LauncherActivity GameActivity ScreenSetupActivity CompanionPresentation CompanionNative DisplayResolver ScreenSetupStore EclipseDisc DiscImage DiscImporter SaveManager AppStorage Vcdiff ControllerMapping TexturePackLayout LanguagePack InputMonitorLog UpdateCheck BuildInfo; do
  [[ -f "app/src/main/java/dev/eclipseds/android/${cls}.java" ]] || fail "Missing rebranded Java class: ${cls}.java"
done
[[ ! -d "app/src/main/java/dev/chasem" ]] || fail "Old package directory app/src/main/java/dev/chasem still exists"

# 5. All pure-Java host tests pass (no Android SDK required)
for script in \
  tests/check-vcdiff.sh \
  tests/check-disc-import.sh \
  tests/check-gci-saves.sh \
  tests/check-screen-setup.sh \
  tests/check-controller-mapping.sh \
  tests/check-input-monitor.sh \
  tests/check-texture-pack.sh \
  tests/check-language-pack.sh \
  tests/check-update-check.sh; do
  [[ -f "$script" ]] || fail "Missing host test script: $script"
  bash "$script" || fail "Host test failed: $script"
done

echo "PASS: Android identity, branding, isolation, and all 9 pure-Java host tests passed"

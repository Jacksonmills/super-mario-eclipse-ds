#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
test_dir=$(mktemp -d)
trap 'rm -rf "$test_dir"' EXIT
"${JAVA_HOME:+$JAVA_HOME/bin/}javac" -Xlint:all -Werror -d "$test_dir" \
    app/src/main/java/dev/eclipseds/android/Vcdiff.java \
    app/src/main/java/dev/eclipseds/android/DiscImage.java \
    app/src/main/java/dev/eclipseds/android/DiscImporter.java \
    tests/DiscImportTest.java
"${JAVA_HOME:+$JAVA_HOME/bin/}java" -cp "$test_dir" dev.eclipseds.android.DiscImportTest

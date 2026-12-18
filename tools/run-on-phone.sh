#!/usr/bin/env bash
# Build the APK and install+launch it on the real phone (USB or Wi-Fi).
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-apk.sh" "$@"
pick_phone
adb install -r "$PROJECT_DIR/build/game.apk" >/dev/null
adb shell monkey -p "$PACKAGE" -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
echo "Installed and launched on phone."

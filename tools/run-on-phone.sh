#!/usr/bin/env bash
# Build the APK and install+launch it on the real phone (USB or Wi-Fi).
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-apk.sh" "$@"
# One install at a time when several worktrees ship at once (the later build wins the phone).
mkdir -p "$MAIN_DIR/Saved"
exec 9>"$MAIN_DIR/Saved/.phone.lock"
flock 9
pick_phone
# MIUI rejects plain `adb install`: goes through the phone's own package manager, its question about this game is answered.
"$PROJECT_DIR/tools/phone-install.sh" "$PROJECT_DIR/build/game.apk"
adb shell monkey -p "$PACKAGE" -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
echo "Installed and launched on phone."

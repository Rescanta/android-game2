#!/usr/bin/env bash
# Build + cook + package a self-contained arm64 APK (Shipping by default) into build/.
#   tools/build-apk.sh [Shipping|Development]
set -euo pipefail
source "$(dirname "$0")/env.sh"
CONFIG="${1:-Shipping}"
"$PROJECT_DIR/tools/stamp-build.sh"
"$RUNUAT" BuildCookRun -project="$UPROJECT" -platform=Android -cookflavor=ASTC \
	-clientconfig="$CONFIG" -build -cook -stage -pak -package -archive \
	-archivedirectory="$PROJECT_DIR/build" -nop4 -unattended -utf8output -nocompileeditor -WaitForUATMutex
APK=$(find "$PROJECT_DIR/build" -name "*.apk" ! -name "AFS_*" ! -name "game.apk" -newer "$UPROJECT" -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
[ -n "$APK" ] || { echo "No APK produced"; exit 1; }
# Without this flag the game can't read or write its saves (Config/DefaultEngine.ini, bUseExternalFilesDir).
"$ANDROID_HOME/build-tools/36.0.0/aapt2" dump xmltree --file AndroidManifest.xml "$APK" >"$PROJECT_DIR/build/manifest.txt"
grep -A1 '"com.epicgames.unreal.GameActivity.bUseExternalFilesDir"' "$PROJECT_DIR/build/manifest.txt" | grep -q '=true' \
	|| { echo "This APK could not keep saves (bUseExternalFilesDir is off)"; exit 1; }
cp "$APK" "$PROJECT_DIR/build/game.apk"
echo "APK: $PROJECT_DIR/build/game.apk"

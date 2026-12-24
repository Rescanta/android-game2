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
cp "$APK" "$PROJECT_DIR/build/game.apk"
echo "APK: $PROJECT_DIR/build/game.apk"

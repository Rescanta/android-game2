#!/usr/bin/env bash
# Build + cook + package a self-contained arm64 APK (Shipping by default) into build/.
#   tools/build-apk.sh [Shipping|Development]
set -euo pipefail
source "$(dirname "$0")/env.sh"
CONFIG="${1:-Shipping}"
"$PROJECT_DIR/tools/stamp-build.sh"
# Another worktree compiling at the very second the cooker asks for the Android SDK makes it find no Android at all: try again.
for TRY in 1 2 3 4; do
	OUT=$(mktemp)
	CODE=0
	"$RUNUAT" BuildCookRun -project="$UPROJECT" -platform=Android -cookflavor=ASTC \
		-clientconfig="$CONFIG" -build -cook -stage -pak -package -archive \
		-archivedirectory="$PROJECT_DIR/build" -nop4 -unattended -utf8output -nocompileeditor -WaitForUATMutex 2>&1 | tee "$OUT" || CODE=$?
	SDK_MISSED=$(grep -c "Failed to SetupSDK for platform 'Android'" "$OUT" || true)
	rm -f "$OUT"
	[ "$CODE" -ne 0 ] || break
	{ [ "$SDK_MISSED" -gt 0 ] && [ "$TRY" -lt 4 ]; } || exit "$CODE"
	echo "Android SDK check clashed with another build: trying again"
	sleep 20
done
APK=$(find "$PROJECT_DIR/build" -name "*.apk" ! -name "AFS_*" ! -name "game.apk" -newer "$UPROJECT" -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
[ -n "$APK" ] || { echo "No APK produced"; exit 1; }
# Without this flag the game can't read or write its saves (Config/DefaultEngine.ini, bUseExternalFilesDir).
"$ANDROID_HOME/build-tools/36.0.0/aapt2" dump xmltree --file AndroidManifest.xml "$APK" >"$PROJECT_DIR/build/manifest.txt"
grep -A1 '"com.epicgames.unreal.GameActivity.bUseExternalFilesDir"' "$PROJECT_DIR/build/manifest.txt" | grep -q '=true' \
	|| { echo "This APK could not keep saves (bUseExternalFilesDir is off)"; exit 1; }
cp "$APK" "$PROJECT_DIR/build/game.apk"
echo "APK: $PROJECT_DIR/build/game.apk"

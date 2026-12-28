#!/usr/bin/env bash
# Where does the time of a frame go? The game looks at fixed Lake views by itself, switches one thing at a time and logs it.
#   tools/fps-test.sh          on the real phone (TAKES THE PHONE OVER for ~4 min: only when the user says so).
#                              Needs a Development build on it: tools/build-apk.sh Development, then this script installs it.
#   tools/fps-test.sh --pc     offscreen on the PC (only to check that the test itself works)
# Put the normal game back afterwards: tools/run-on-phone.sh. (The Development build has its own saves: the user's stay as they are.)
set -euo pipefail
source "$(dirname "$0")/env.sh"
OUT="$PROJECT_DIR/Saved/fps-test-$(date +%m%d-%H%M).txt"
mkdir -p "$PROJECT_DIR/Saved"
ARGS="-lakeshots -fpstest"
if [ "${1:-}" = "--pc" ]; then
	"$PROJECT_DIR/tools/build-editor.sh"
	timeout 900 "$EDITOR_CMD" "$UPROJECT" /Game/Maps/Lake -game -RenderOffscreen -unattended -nosound -FeatureLevelES31 -mobileperf \
		-ResX=1120 -ResY=504 $ARGS -stdout -FullStdOutLogOutput 2>&1 | grep --line-buffered "\[fpstest\]" | tee "$OUT"
	exit
fi
exec 9>"$MAIN_DIR/Saved/.phone.lock"
flock 9
pick_phone
adb push "$PROJECT_DIR/build/game.apk" /data/local/tmp/game.apk >/dev/null
adb shell pm install -r /data/local/tmp/game.apk
adb shell rm -f /data/local/tmp/game.apk
adb logcat -c
adb shell am force-stop "$PACKAGE"
adb shell "am start -n $PACKAGE/com.epicgames.unreal.SplashActivity --es cmdline '/Game/Maps/Lake $ARGS'" >/dev/null
# Ends when the test is done, or when the game is gone (closed on the phone).
adb logcat -s UE 9>&- >"$OUT.log" 2>/dev/null &
READER=$!
trap 'kill $READER 2>/dev/null || true' EXIT
sleep 20
for _ in $(seq 170); do
	grep -q "\[fpstest\] done" "$OUT.log" && break
	adb shell pidof "$PACKAGE" >/dev/null || { echo "The game was closed before the test was done."; break; }
	sleep 5
done
sed -n 's/.*\[fpstest\]/[fpstest]/p' "$OUT.log" | tee "$OUT"
echo "$OUT"

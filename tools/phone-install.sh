#!/usr/bin/env bash
# Installs an APK on the real phone and answers the phone's own "install this app?" question (the user allowed that for this
# game, 28 Dec 2026). Taps ONLY that question's install button, and only if it names this game.
#   tools/phone-install.sh GAME.apk      (the caller holds Saved/.phone.lock and has picked the phone)
set -euo pipefail
source "$(dirname "$0")/env.sh"
[ -n "${ANDROID_SERIAL:-}" ] || pick_phone
APK="$1"
adb push "$APK" /data/local/tmp/game.apk >/dev/null
RESULT=$(mktemp)
adb shell pm install -r /data/local/tmp/game.apk >"$RESULT" 2>&1 &
PM=$!
while kill -0 $PM 2>/dev/null; do
	if adb shell dumpsys window 2>/dev/null | grep -q "mCurrentFocus=.*AdbInstallActivity"; then
		adb shell uiautomator dump /sdcard/install-question.xml >/dev/null 2>&1 || true
		SPOT=$(adb exec-out cat /sdcard/install-question.xml 2>/dev/null | python3 -c '
import re, sys
x = sys.stdin.read()
if "Guns &amp; Monsters" in x or "gunsandmonsters" in x:
    for n in re.findall(r"<node [^>]*>", x):
        a = dict(re.findall(r"([\w-]+)=\"([^\"]*)\"", n))
        if a.get("clickable") == "true" and re.match(r"(install|įdiegti|diegti|instaliuoti)\b", a.get("text", "").strip().lower()):
            l, t, r, b = map(int, re.findall(r"\d+", a["bounds"]))
            print((l + r) // 2, (t + b) // 2)
            break
' || true)
		adb shell rm -f /sdcard/install-question.xml
		if [ -n "$SPOT" ]; then
			# shellcheck disable=SC2086
			adb shell input tap $SPOT && echo "Answered the install question."
			sleep 3
		fi
	fi
	sleep 1
done
wait $PM || true
adb shell rm -f /data/local/tmp/game.apk
cat "$RESULT"
grep -q Success "$RESULT"

#!/usr/bin/env bash
# Screenshot the REAL phone, but only if the game is the app in front.
# Use only when the user asks.   tools/phone-screenshot.sh OUT.png
set -euo pipefail
source "$(dirname "$0")/env.sh"
pick_phone >/dev/null
game_in_focus || { echo "Game is not open on the phone; not taking a screenshot."; exit 2; }
adb exec-out screencap -p > "$1"
echo "Saved $1"

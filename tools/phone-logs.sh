#!/usr/bin/env bash
# Follow the game's log output (UE logs under the "UE" tag) from the connected phone.
set -euo pipefail
source "$(dirname "$0")/env.sh"
pick_phone
adb logcat -c
exec adb logcat -s UE

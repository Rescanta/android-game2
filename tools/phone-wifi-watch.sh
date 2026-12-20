#!/usr/bin/env bash
# One check (run every 30 s by the android-game2-phone-wifi timer, tools/install-phone-wifi-timer.sh): if the phone is
# plugged in over USB and ADB over Wi-Fi isn't on yet, switch it on (adb tcpip 5555 + connect) and remember its IP in
# Saved/phone-wifi-ip, so every tool works without the cable until the phone reboots. No-op otherwise.
set -uo pipefail
source "$(dirname "$0")/env.sh"
command -v adb >/dev/null || exit 0
adb start-server >/dev/null 2>&1
usb=$(_list_phones | grep -v -e ':' -e '_adb-tls' | head -1)
[ -n "$usb" ] || exit 0
ip=$(adb -s "$usb" shell ip -f inet addr show wlan0 2>/dev/null | awk '/inet /{print $2}' | cut -d/ -f1)
[ -n "$ip" ] || exit 0
mkdir -p "$MAIN_DIR/Saved"
echo "$ip" >"$MAIN_DIR/Saved/phone-wifi-ip"
adb devices | grep -q "^$ip:5555[[:space:]]*device" && exit 0
# Not while a phone install is running (switching adbd to TCP would cut it off).
exec 9>"$MAIN_DIR/Saved/.phone.lock"
flock -n 9 || exit 0
adb -s "$usb" tcpip 5555 >/dev/null 2>&1 && sleep 2 && timeout 5 adb connect "$ip:5555" >/dev/null 2>&1
adb devices | grep -q "^$ip:5555[[:space:]]*device" && echo "phone-wifi: ADB over Wi-Fi on at $ip:5555"

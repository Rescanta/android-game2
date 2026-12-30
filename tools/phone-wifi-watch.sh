#!/usr/bin/env bash
# One check (run every 30 s by the android-game2-phone-wifi timer, tools/install-phone-wifi-timer.sh, which installs a
# copy of this file outside the repo): while the phone is plugged in over USB, debugging over Wi-Fi is switched OFF (user's
# wish), both kinds: plain ADB over Wi-Fi (adb tcpip) and the phone's own "Wireless debugging". The phone's Wi-Fi itself
# stays on. Remembers the phone's IP in $MAIN_DIR/Saved/phone-wifi-ip (tells the usual phone from others when it is used
# over Wi-Fi again). No-op without a phone on USB. Self-contained (no env.sh): MAIN_DIR comes from the environment.
set -uo pipefail
export PATH="$HOME/Android/Sdk/platform-tools:$PATH"
MAIN_DIR="${MAIN_DIR:-$HOME/Code/android-game2}"
command -v adb >/dev/null || exit 0
adb start-server >/dev/null 2>&1
usb=$(adb devices | awk 'NR>1 && $2=="device" && $1 !~ /^emulator-/ && $1 !~ /:/ && $1 !~ /_adb-tls/ {print $1; exit}')
[ -n "$usb" ] || exit 0
# Not while a phone install is running (it may be going over Wi-Fi, and restarting adbd would cut it off).
mkdir -p "$MAIN_DIR/Saved"
exec 9>"$MAIN_DIR/Saved/.phone.lock"
flock -n 9 || exit 0
on_phone() { timeout 10 adb -s "$usb" shell "$@" 2>/dev/null </dev/null | tr -d '\r'; }
ip=$(on_phone ip -f inet addr show wlan0 | awk '/inet /{print $2; exit}' | cut -d/ -f1)
[ -z "$ip" ] || echo "$ip" >"$MAIN_DIR/Saved/phone-wifi-ip"
if [ "$(on_phone settings get global adb_wifi_enabled)" = 1 ]; then
	on_phone settings put global adb_wifi_enabled 0
	if [ "$(on_phone settings get global adb_wifi_enabled)" = 0 ]; then
		echo "phone-wifi: Wireless debugging switched off (phone is on USB)"
	else
		echo "phone-wifi: the phone refused to switch Wireless debugging off"
	fi
fi
port=$(on_phone getprop service.adb.tcp.port)
if [[ "$port" =~ ^[1-9][0-9]*$ ]]; then
	[ -z "$ip" ] || adb disconnect "$ip:$port" >/dev/null 2>&1
	timeout 10 adb -s "$usb" usb >/dev/null 2>&1 9>&- && echo "phone-wifi: ADB over Wi-Fi switched off (phone is on USB)"
	# adbd restarts: hold the lock until the phone is back on USB.
	sleep 2
	timeout 15 adb -s "$usb" wait-for-device >/dev/null 2>&1
fi
exit 0

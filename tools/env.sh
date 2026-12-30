#!/usr/bin/env bash
# Source me. Toolchain env for Unreal + Android, plus phone helpers.
export UE_ROOT="${UE_ROOT:-$HOME/UnrealEngine/UE_5.9}"
export JAVA_HOME="$HOME/.local/jdk/17" ANDROID_HOME="$HOME/Android/Sdk"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
export NDKROOT="$ANDROID_HOME/ndk/27.2.12479018" NDK_ROOT="$ANDROID_HOME/ndk/27.2.12479018"
# Own Gradle home: ~/.gradle/gradle.properties pins Java 11 for other (RuneLite) projects
export GRADLE_USER_HOME="$HOME/.gradle-unreal"
export PATH="$JAVA_HOME/bin:$ANDROID_HOME/platform-tools:$PATH"

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# The main checkout (on branch main). Differs from PROJECT_DIR inside a thread's git worktree; per-machine
# state shared by all worktrees (phone Wi-Fi IP, phone lock) lives in its Saved/.
MAIN_DIR="$(cd "$(dirname "$(git -C "$PROJECT_DIR" rev-parse --path-format=absolute --git-common-dir 2>/dev/null || echo "$PROJECT_DIR/.git")")" && pwd)"
PROJECT_NAME=AndroidGame2
UPROJECT="$PROJECT_DIR/$PROJECT_NAME.uproject"
PACKAGE=com.simpleGames99.gunsandmonsters
UBT_BUILD="$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh"
RUNUAT="$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh"
EDITOR_CMD="$UE_ROOT/Engine/Binaries/Linux/UnrealEditor-Cmd"
export PROJECT_DIR MAIN_DIR PROJECT_NAME UPROJECT PACKAGE UBT_BUILD RUNUAT EDITOR_CMD

# Real phones only (the emulator shows up as emulator-NNNN and is never picked).
_list_phones() { adb devices | awk 'NR>1 && $2=="device" && $1 !~ /^emulator-/ {print $1}'; }

# Serial of a running emulator, empty if none.
emulator_serial() { adb devices | awk 'NR>1 && $2=="device" && $1 ~ /^emulator-/ {print $1; exit}'; }

# Fail unless the game is the app currently in front on the phone (don't disturb other apps).
game_in_focus() {
	adb shell dumpsys window 2>/dev/null | grep -q "mCurrentFocus=.*$PACKAGE"
}

pick_phone() {
	adb start-server >/dev/null 2>&1
	local phones
	phones=$(_list_phones)
	local ipfile="$MAIN_DIR/Saved/phone-wifi-ip"
	local usual=""
	[ ! -s "$ipfile" ] || usual="$(cat "$ipfile"):5555"
	if [ -n "$usual" ] && ! echo "$phones" | grep -qxF "$usual"; then
		# Plain ADB over Wi-Fi (adb tcpip 5555, set up below while on USB; lasts until the phone reboots).
		timeout 5 adb connect "$usual" >/dev/null 2>&1 || true
		phones=$(_list_phones)
	fi
	if [ -z "$phones" ]; then
		# Wireless debugging re-advertises itself over mDNS; connect to whatever is there.
		for ep in $(adb mdns services 2>/dev/null | awk '/_adb-tls-connect/ {print $3}'); do
			adb connect "$ep" >/dev/null 2>&1 || true
		done
		sleep 1
		phones=$(_list_phones)
	fi
	if [ -z "$phones" ]; then
		echo "No phone found."
		echo " - USB: plug in, USB debugging on, accept the prompt"
		echo " - Wi-Fi: same network, Developer options > Wireless debugging ON"
		return 1
	fi
	# USB serials have no ':' and no '._adb-tls' suffix.
	ANDROID_SERIAL=$(echo "$phones" | grep -v -e ':' -e '_adb-tls' | head -1 || true)
	# Several over Wi-Fi: the usual test phone, not e.g. one that has the game from Google Play.
	[ -n "$ANDROID_SERIAL" ] || [ -z "$usual" ] || ANDROID_SERIAL=$(echo "$phones" | grep -xF "$usual" || true)
	[ -n "$ANDROID_SERIAL" ] || ANDROID_SERIAL=$(echo "$phones" | head -1)
	export ANDROID_SERIAL
	echo "Using phone: $ANDROID_SERIAL"
	# On USB: also switch on ADB over Wi-Fi, so the next runs work without the cable.
	if ! echo "$ANDROID_SERIAL" | grep -q -e ':' -e '_adb-tls'; then
		local ip
		ip=$(adb shell ip -f inet addr show wlan0 2>/dev/null | awk '/inet /{print $2}' | cut -d/ -f1)
		if [ -n "$ip" ]; then
			mkdir -p "$(dirname "$ipfile")"
			echo "$ip" >"$ipfile"
			if ! adb devices | grep -q "^$ip:5555"; then
				adb tcpip 5555 >/dev/null 2>&1 && sleep 2 && timeout 5 adb connect "$ip:5555" >/dev/null 2>&1 || true
				adb -s "$ANDROID_SERIAL" wait-for-device >/dev/null 2>&1
			fi
		fi
	fi
}

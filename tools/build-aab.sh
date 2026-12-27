#!/usr/bin/env bash
# The Google Play version (target AndroidGame2Store: day lock + payments, no cheat codes) as a signed App Bundle:
# build/guns-and-monsters-<version code>.aab, to upload in Play Console. Never touches the phone or the phone build.
#   tools/build-aab.sh            build it (the version code = number of commits, so it rises by itself)
#   tools/build-aab.sh --new-key  once, before the first upload: makes the upload key in $KEY_DIR
# BACK UP $KEY_DIR: every update must be signed with this key. It is never in git.
set -euo pipefail
source "$(dirname "$0")/env.sh"
# UE skips every file with "/." in its path when it puts a bundle together, and thread worktrees live under ~/.t3:
# build through a link without a dot.
if [[ "$PROJECT_DIR" == */.* ]]; then
	mkdir -p "$MAIN_DIR/Saved/store-build"
	LINK="$MAIN_DIR/Saved/store-build/$(basename "$PROJECT_DIR")"
	ln -sfn "$PROJECT_DIR" "$LINK"
	PROJECT_DIR="$LINK" UPROJECT="$LINK/$PROJECT_NAME.uproject"
fi
KEY_DIR="${GUNS_KEY_DIR:-$HOME/.android-keys/guns-and-monsters}"
KEY="$KEY_DIR/upload.jks" PASS="$KEY_DIR/password.txt"

if [ "${1:-}" = "--new-key" ]; then
	[ ! -e "$KEY" ] && [ ! -e "$PASS" ] || { echo "There is a key already: $KEY_DIR"; exit 1; }
	umask 077
	mkdir -p "$KEY_DIR"
	head -c 24 /dev/urandom | base64 | tr -dc 'A-Za-z0-9' >"$PASS"
	keytool -genkeypair -keystore "$KEY" -storetype PKCS12 -alias upload -keyalg RSA -keysize 4096 -validity 10950 \
		-storepass:file "$PASS" -dname "CN=Guns and Monsters, O=simpleGames99"
	echo "Upload key made: $KEY_DIR (back it up!)"
	exit 0
fi
[ -s "$KEY" ] && [ -s "$PASS" ] || { echo "No upload key in $KEY_DIR (first time: tools/build-aab.sh --new-key)"; exit 1; }

VERSION=$(git -C "$PROJECT_DIR" rev-list --count HEAD)
# Settings only this build has, in a git-ignored file that is gone again afterwards (it holds the key's password;
# not on the command line, which ends up in logs).
INI="$PROJECT_DIR/Config/UserEngine.ini"
[ ! -e "$INI" ] || { echo "$INI exists already: another store build running?"; exit 1; }
OUT="$PROJECT_DIR/build/store"
trap 'rm -f "$INI"' EXIT
(
	umask 077
	cat >"$INI" <<EOF
[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]
bEnableBundle=True
bBundleABISplit=True
bBundleLanguageSplit=False
bBundleDensitySplit=False
StoreVersion=$VERSION
VersionDisplayName=1.0.$VERSION
KeyStore=$KEY
KeyAlias=upload
KeyStorePassword=$(cat "$PASS")

; The file server is a developer tool (it also wants the background-sync and notification permissions)
[/Script/AndroidFileServerEditor.AndroidFileServerRuntimeSettings]
bEnablePlugin=False
EOF
)
"$PROJECT_DIR/tools/stamp-build.sh"
rm -rf "$OUT"
"$RUNUAT" BuildCookRun -project="$UPROJECT" -target=AndroidGame2Store -platform=Android -cookflavor=ASTC \
	-clientconfig=Shipping -distribution -build -cook -stage -pak -package -archive \
	-archivedirectory="$OUT" -nop4 -unattended -utf8output -nocompileeditor -WaitForUATMutex -ubtargs=-waitmutex
AAB=$(find "$OUT" -name "*.aab" | head -1)
[ -n "$AAB" ] || { echo "No AAB produced"; exit 1; }
cp "$AAB" "$PROJECT_DIR/build/guns-and-monsters-$VERSION.aab"
echo "AAB: $PROJECT_DIR/build/guns-and-monsters-$VERSION.aab (version $VERSION)"

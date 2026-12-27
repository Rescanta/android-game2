#!/usr/bin/env bash
# Checks a Google Play bundle before it is uploaded: tools/check-aab.sh [FILE.aab]   (default: the newest in build/)
set -euo pipefail
source "$(dirname "$0")/env.sh"
AAB="${1:-$(ls -t "$PROJECT_DIR"/build/*.aab | head -1)}"
KEY_DIR="${GUNS_KEY_DIR:-$HOME/.android-keys/guns-and-monsters}"
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
bad=0; check() { if [ "$2" = 1 ]; then echo "ok    $1"; else echo "WRONG $1"; bad=1; fi; }
unzip -q "$AAB" -d "$TMP/a"
M="$TMP/a/base/manifest/AndroidManifest.xml"
strings -n 5 "$M" >"$TMP/m"
echo "$AAB  ($(du -h "$AAB" | cut -f1))"
own=$(keytool -list -v -keystore "$KEY_DIR/upload.jks" -storepass:file "$KEY_DIR/password.txt" 2>/dev/null | grep -m1 'SHA256:' | tr -d ' \t')
got=$(keytool -printcert -jarfile "$AAB" 2>/dev/null | grep -m1 'SHA256:' | tr -d ' \t')
check "signed with the upload key" "$([ -n "$own" ] && [ "$own" = "$got" ] && echo 1)"
check "package name" "$(grep -q "$PACKAGE" "$TMP/m" && echo 1)"
check "payments permission" "$(grep -q com.android.vending.BILLING "$TMP/m" && echo 1)"
# python: protobuf manifest, "debuggable" must not be true
check "not debuggable" "$(python3 - "$M" <<'P'
import sys
d=open(sys.argv[1],'rb').read(); i=d.find(b'debuggable')
print(1 if i<0 or b'true' not in d[i:i+24] else 0)
P
)"
# python: the value stands right after the name; without it the game can't read or write its saves
check "saves work (bUseExternalFilesDir)" "$(python3 - "$M" <<'P'
import sys
d=open(sys.argv[1],'rb').read(); k=b'GameActivity.bUseExternalFilesDir'; i=d.find(k)
print(1 if i>=0 and b'true' in d[i+len(k):i+len(k)+70] else 0)
P
)"
check "key password not inside" "$(grep -rqaF -f "$KEY_DIR/password.txt" "$TMP/a" || echo 1)"
[ ! -s "$KEY_DIR/review-code.txt" ] || check "review code not inside" "$(python3 - "$KEY_DIR/review-code.txt" "$TMP/a" <<'P'
import sys,pathlib
c=open(sys.argv[1]).read().strip()
n=[c.encode(),c.encode('utf-16-le')]
print(0 if any(x in f.read_bytes() for f in pathlib.Path(sys.argv[2]).rglob('*') if f.is_file() for x in n) else 1)
P
)"
al=1
while read -r so; do
	while read -r a; do (( a >= 16384 )) || al=0; done < <(readelf -lW "$so" | awk '$1=="LOAD"{print strtonum($NF)}')
done < <(find "$TMP/a" -path '*arm64-v8a*' -name '*.so')
check "16 KB pages" "$al"
echo "Permissions:"; grep -aoE '(android|com)[A-Za-z0-9_.]*(permission|vending)\.[A-Z_]+' "$TMP/m" | sort -u | sed 's/^/  /'
exit $bad

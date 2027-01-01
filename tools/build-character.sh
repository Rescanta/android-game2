#!/usr/bin/env bash
# Procedural 3D multiplayer character: textures (PIL/numpy) + modular articulated meshes (headless Blender)
# -> imported into /Game/Character.   tools/build-character.sh [--preview]
set -euo pipefail
source "$(dirname "$0")/env.sh"
OUT="$PROJECT_DIR/SourceArt/Generated/Character"
rm -rf "$OUT/Meshes" "$OUT/Textures"
python3 "$PROJECT_DIR/tools/art/character.py"
BLOG="$(blender -b --factory-startup -P "$PROJECT_DIR/tools/art/character.py" -- "$@" 2>&1)" || true
grep "\[character\]" <<<"$BLOG" || true
grep -q "\[character\] DONE" <<<"$BLOG" || { echo "character Blender FAILED"; tail -25 <<<"$BLOG"; exit 1; }
if [ "${NO_BUILD:-0}" != "1" ]; then
	"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
fi
LOG="$PROJECT_DIR/Saved/Logs/build-character.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_character.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_character\]|LogPython: Error" "$LOG" | tail -30
grep -q "\[import_character\] DONE" "$LOG" || { echo "build-character FAILED (log: $LOG)"; exit 1; }
echo "Character built (log: $LOG)"

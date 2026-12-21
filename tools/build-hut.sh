#!/usr/bin/env bash
# The hut on chicken legs (World/ChickenHut): model it in Blender from code (tools/art/chicken_hut.py, headless) and
# import it into /Game/Hut (tools/art/import_hut.py, headless editor). Needs /Game/Lake (tools/build-content.sh).
#   tools/build-hut.sh [--preview]   (--preview also renders SourceArt/Generated/Hut/preview_*.png in Blender)
set -euo pipefail
source "$(dirname "$0")/env.sh"
OUT="$PROJECT_DIR/SourceArt/Generated/Hut"
rm -rf "$OUT/Meshes" "$OUT/Textures"
blender -b --factory-startup -P "$PROJECT_DIR/tools/art/chicken_hut.py" -- "$OUT" "$@" 2>&1 \
	| grep "\[chicken_hut\]" || { echo "chicken_hut FAILED"; exit 1; }
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-hut.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_hut.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_hut\]|Error" "$LOG" | grep -v "^.*Display: .*warning" | tail -30
grep -q "\[import_hut\] DONE" "$LOG" || { echo "build-hut FAILED (log: $LOG)"; exit 1; }
echo "Hut built (log: $LOG)"

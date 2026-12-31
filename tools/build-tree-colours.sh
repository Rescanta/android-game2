#!/usr/bin/env bash
# The Lake trees' six leaf colours (World/TreeColours.h): leaf + picture materials, without
# rebuilding all the other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
ART="$PROJECT_DIR/tools/art"
mkdir -p "$GEN/Meshes" "$GEN/Textures"
[ -f "$GEN/Textures/T_QT_Bark.png" ] || python3 "$ART/old_tree.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-tree-colours.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$ART/import_tree_colours.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_tree_colours\]|LogPython: Error" "$LOG" | tail -20
grep -q "\[import_tree_colours\] DONE" "$LOG" || { echo "build-tree-colours FAILED (log: $LOG)"; exit 1; }

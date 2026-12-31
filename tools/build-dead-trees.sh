#!/usr/bin/env bash
# The bare, dead trees in the Lake's fog, 3D ones and pictures (/Game/DeadTree),
# without rebuilding all the other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
ART="$PROJECT_DIR/tools/art"
mkdir -p "$GEN/Meshes" "$GEN/Textures"
[ -f "$GEN/Textures/T_QT_Bark.png" ] || python3 "$ART/old_tree.py"
rm -rf "$GEN/DeadTree"
blender -b --factory-startup -P "$ART/dead_trees.py" -- "$GEN/DeadTree" 2>&1 | grep "\[dead_trees\]" || { echo "dead_trees FAILED"; exit 1; }
python3 "$ART/dead_tree_pictures.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-dead-trees.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$ART/import_dead_trees.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_dead_trees\]|LogPython: Error" "$LOG" | tail -20
grep -q "\[import_dead_trees\] DONE" "$LOG" || { echo "build-dead-trees FAILED (log: $LOG)"; exit 1; }

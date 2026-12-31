#!/usr/bin/env bash
# The Lake trees' six leaf colours (World/TreeColours.h): leaf + picture materials and the tree pictures deep in the fog, without
# rebuilding all the other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
ART="$PROJECT_DIR/tools/art"
mkdir -p "$GEN/Meshes" "$GEN/Textures"
[ -f "$GEN/Textures/T_QT_Bark.png" ] || python3 "$ART/old_tree.py"
blender -b --factory-startup -P "$ART/tree_clumps.py" -- "$GEN/TreeClumps" 512 "$PROJECT_DIR/SourceArt/ThirdParty/quaternius" 2>&1 \
	| grep "\[tree_clumps\]" || { echo "tree_clumps FAILED"; exit 1; }
python3 "$ART/tree_atlas.py" "$GEN/TreeClumps" "$GEN/Textures/T_TreeClumps.png"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-tree-colours.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$ART/import_tree_colours.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_tree_colours\]|LogPython: Error" "$LOG" | tail -20
grep -q "\[import_tree_colours\] DONE" "$LOG" || { echo "build-tree-colours FAILED (log: $LOG)"; exit 1; }

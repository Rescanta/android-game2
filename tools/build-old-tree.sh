#!/usr/bin/env bash
# The old tree with the bark from the user's photo -> /Game/OldTree, and that bark on every other tree (their texture and
# their far-away pictures in /Game/Lake), without rebuilding all the other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
ART="$PROJECT_DIR/tools/art"
Q="$PROJECT_DIR/SourceArt/ThirdParty/quaternius"
mkdir -p "$GEN/Meshes" "$GEN/Textures"
python3 "$ART/old_tree.py"
python3 "$ART/tree_shapes.py" | tail -1
blender -b --factory-startup -P "$ART/tree_clumps.py" -- "$GEN/TreeClumps" 512 "$Q" 2>&1 | grep "\[tree_clumps\]"
python3 "$ART/tree_atlas.py" "$GEN/TreeClumps" "$GEN/Textures/T_TreeClumps.png"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-old-tree.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_old_tree.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_old_tree\]|Error" "$LOG" | grep -v "^.*Display: .*warning" | tail -20
grep -q "\[import_old_tree\] DONE" "$LOG" || { echo "build-old-tree FAILED (log: $LOG)"; exit 1; }
"$PROJECT_DIR/tools/build-tree-views.sh"  # its pictures and simpler versions

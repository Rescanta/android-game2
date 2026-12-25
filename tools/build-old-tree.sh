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
(cd "$ART" && python3 -c 'import gen_art; gen_art.mesh_tree_card(15).write("SM_TreeCard_15")')
blender -b --factory-startup -P "$ART/tree_cards.py" -- "$GEN/TreeCards" 512 "$Q"/Pine_{1,2,3,4,5}.glb "$Q"/Tree_{1,2,3,4,5}.glb \
	"$Q"/TwistedTree_{1,2,3,4,5}.glb "$GEN/OldTree/Meshes/SM_OldTree.gltf" 2>&1 | grep "\[tree_cards\]"
blender -b --factory-startup -P "$ART/tree_clumps.py" -- "$GEN/TreeClumps" 512 "$Q" 2>&1 | grep "\[tree_clumps\]"
python3 "$ART/tree_atlas.py" "$GEN/TreeCards" "$GEN/Textures/T_TreeCards.png"
python3 "$ART/tree_atlas.py" --clumps "$GEN/TreeClumps" "$GEN/Textures/T_TreeClumps.png"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-old-tree.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_old_tree.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_old_tree\]|Error" "$LOG" | grep -v "^.*Display: .*warning" | tail -20
grep -q "\[import_old_tree\] DONE" "$LOG" || { echo "build-old-tree FAILED (log: $LOG)"; exit 1; }

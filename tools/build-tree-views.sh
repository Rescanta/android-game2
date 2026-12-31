#!/usr/bin/env bash
# How the trees look further away: their pictures from 8 sides (T_TreeViews*, SM_TreeCard_*, M_TreeView), the simpler versions of
# their 3D models that keep every leaf, and the leaves' material; without rebuilding all the other content. Headless.
#   tools/build-tree-views.sh [--pictures-only]      (only makes the files in SourceArt/Generated, for build-content.sh)
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
ART="$PROJECT_DIR/tools/art"
Q="$PROJECT_DIR/SourceArt/ThirdParty/quaternius"
mkdir -p "$GEN/Meshes" "$GEN/Textures"
python3 "$ART/thirdparty_trees.py" | tail -1
[ -f "$GEN/OldTree/Meshes/SM_OldTree.gltf" ] && [ -f "$GEN/Textures/T_QT_Bark.png" ] || python3 "$ART/old_tree.py"
blender -b --factory-startup -P "$ART/tree_lods.py" -- "$GEN/TreeLods" "$GEN"/Meshes/SM_QT_*.gltf "$GEN/OldTree/Meshes/SM_OldTree.gltf" 2>&1 \
	| grep "\[tree_lods\]" || { echo "tree_lods FAILED"; exit 1; }
# (The order is FTreeImpostorRules::PictureFor's.)
rm -rf "$GEN/TreeViews"
blender -b --factory-startup -P "$ART/tree_views.py" -- "$GEN/TreeViews" 256 "$Q"/Pine_{1,2,3,4,5}.glb "$Q"/Tree_{1,2,3,4,5}.glb \
	"$Q"/TwistedTree_{1,2,3,4,5}.glb "$GEN/OldTree/Meshes/SM_OldTree.gltf" 2>&1 | grep "\[tree_views\]" || { echo "tree_views FAILED"; exit 1; }
python3 "$ART/tree_views_pack.py" "$GEN/TreeViews"
python3 "$ART/tree_far.py" | tail -1  # the simple 3D models the Lake shows instead of pictures
[ "${1:-}" = "--pictures-only" ] && exit 0
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-tree-views.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$ART/import_tree_views.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_tree_views\]|\[build_content\]|Error" "$LOG" | grep -v "Display: .*warning" | tail -30
grep -q "\[import_tree_views\] DONE" "$LOG" || { echo "build-tree-views FAILED (log: $LOG)"; exit 1; }

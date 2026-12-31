#!/usr/bin/env bash
# The Lake's simple 3D trees outside the fog for further away (100 triangles each), without rebuilding all the other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
ART="$PROJECT_DIR/tools/art"
mkdir -p "$GEN/Meshes" "$GEN/Textures"
python3 "$ART/thirdparty_trees.py" | tail -1
[ -f "$GEN/OldTree/Meshes/SM_OldTree.gltf" ] || python3 "$ART/old_tree.py"
python3 "$ART/tree_far.py" | tail -1
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-tree-far.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$ART/import_tree_far.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_tree_far\]|LogPython: Error" "$LOG" | tail -30
grep -q "\[import_tree_far\] DONE" "$LOG" || { echo "build-tree-far FAILED (log: $LOG)"; exit 1; }

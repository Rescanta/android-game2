#!/usr/bin/env bash
# The user's photos on the Lake map (ground under the grass T_Grass, footpath ground T_Path, sky T_LakeSky, house wall T_Brick) and their materials, without rebuilding all the other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/lake_grass.py"
python3 "$PROJECT_DIR/tools/art/path_texture.py"
python3 "$PROJECT_DIR/tools/art/sky_texture.py"
python3 "$PROJECT_DIR/tools/art/house_stone.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-lake-photos.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_lake_photos.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_lake_photos\]|Error" "$LOG" | tail -20
grep -q "\[import_lake_photos\] DONE" "$LOG" || { echo "build-lake-photos FAILED (log: $LOG)"; exit 1; }

#!/usr/bin/env bash
# The Lake's water on missions 8-14 (T_WaterPhoto + M_WaterPhoto, the user's photo), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/lake_water.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-lake-water.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_lake_water.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_lake_water\]|Error" "$LOG" | tail -20
grep -q "\[import_lake_water\] DONE" "$LOG" || { echo "build-lake-water FAILED (log: $LOG)"; exit 1; }

#!/usr/bin/env bash
# The Lake map castle's mossy stone wall photo (T_LakeCastleStone) and material (M_LakeCastleStone), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/lake_castle_wall.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-lake-castle.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_lake_castle.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_lake_castle\]|Error" "$LOG" | tail -20
grep -q "\[import_lake_castle\] DONE" "$LOG" || { echo "build-lake-castle FAILED (log: $LOG)"; exit 1; }

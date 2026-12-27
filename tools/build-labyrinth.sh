#!/usr/bin/env bash
# Labyrinth mode: the stone wall photo (T_LabyrinthWall + MI_LabyrinthWall), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/labyrinth_wall.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-labyrinth.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_labyrinth.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_labyrinth\]|Error" "$LOG" | tail -20
grep -q "\[import_labyrinth\] DONE" "$LOG" || { echo "build-labyrinth FAILED (log: $LOG)"; exit 1; }

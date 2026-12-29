#!/usr/bin/env bash
# The flat 2D grass (T_GrassCard settings + M_GrassFar), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-grass-card.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_grass_card.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_grass_card\]|Error" "$LOG" | tail -20
grep -q "\[import_grass_card\] DONE" "$LOG" || { echo "build-grass-card FAILED (log: $LOG)"; exit 1; }

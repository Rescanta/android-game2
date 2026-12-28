#!/usr/bin/env bash
# The simple grass tufts further away (SM_GrassTuftFar_<n>), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/gen_art.py" >/dev/null
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-grass-tufts.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_grass_tufts.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_grass_tufts\]|Error" "$LOG" | tail -20
grep -q "\[import_grass_tufts\] DONE" "$LOG" || { echo "build-grass-tufts FAILED (log: $LOG)"; exit 1; }

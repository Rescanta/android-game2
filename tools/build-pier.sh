#!/usr/bin/env bash
# The Lake pier's deck (T_PierDeck + MI_PierDeck), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/pier_deck.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-pier.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_pier.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_pier\]|Error" "$LOG" | tail -20
grep -q "\[import_pier\] DONE" "$LOG" || { echo "build-pier FAILED (log: $LOG)"; exit 1; }

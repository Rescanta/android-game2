#!/usr/bin/env bash
# Castle Defence: the stairs' photo stone (T_CastleStairStone) and the fire breathers' flames (T_Flame), with their materials, without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/castle_stair_stone.py"
python3 "$PROJECT_DIR/tools/art/flame_texture.py"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-castle-extras.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_castle_extras.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_castle_extras\]|Error" "$LOG" | tail -20
grep -q "\[import_castle_extras\] DONE" "$LOG" || { echo "build-castle-extras FAILED (log: $LOG)"; exit 1; }

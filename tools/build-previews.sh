#!/usr/bin/env bash
# SURVIVAL map pictures (the map-choice cards): SourceArt/MapPreviews/T_Map*.jpg (offscreen renders from
# tools/shots.sh, cropped to 16:9) -> headless editor import into /Game/UI (tools/art/import_previews.py).
# Never shows a window. To re-render: SHOTS_MAP="/Game/Maps/Lake?Survival" tools/shots.sh (and ?Survival2),
# then crop a shot to 768x432 into SourceArt/MapPreviews/.
set -euo pipefail
source "$(dirname "$0")/env.sh"
LOG="$PROJECT_DIR/Saved/Logs/build-previews.log"
mkdir -p "$(dirname "$LOG")"
"$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry -ExecutePythonScript="$PROJECT_DIR/tools/art/import_previews.py" \
	-nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_previews\]|Error" "$LOG" | tail -10
grep -q "\[import_previews\] DONE" "$LOG" || { echo "build-previews FAILED (log: $LOG)"; exit 1; }

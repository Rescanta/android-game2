#!/usr/bin/env bash
# Regenerate the procedural art and (re)build /Game/Lake + the Lake map, headless (no window).
#   tools/build-content.sh
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/gen_art.py"
"$PROJECT_DIR/tools/build-tree-views.sh" --pictures-only
Q="$PROJECT_DIR/SourceArt/ThirdParty/quaternius"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-content.log"
mkdir -p "$(dirname "$LOG")"
# Full editor (editor subsystems + material compiler need it), on a private virtual display (xvfb-run) and
# rendering offscreen, so nothing ever appears on the user's screen. Starts on the engine's empty Entry map
# so the Lake map is free to be rebuilt.
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/build_content.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[build_content\]|Error|LogLakeWorld" "$LOG" | grep -v "^.*Display: .*warning" | tail -40
grep -q "\[build_content\] DONE" "$LOG" || { echo "build-content FAILED (log: $LOG)"; exit 1; }
echo "Content built (log: $LOG)"

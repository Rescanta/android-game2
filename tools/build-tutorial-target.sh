#!/usr/bin/env bash
# The tutorial's flat shooting targets: the spear creature's picture rendered in Blender, sawn out of a board (tools/art/tutorial_target.py),
# imported into /Game/Tutorial.   Never shows a window.
set -euo pipefail
source "$(dirname "$0")/env.sh"
GEN="$PROJECT_DIR/SourceArt/Generated"
mkdir -p "$GEN" "$PROJECT_DIR/Saved/Logs"
LOG="$PROJECT_DIR/Saved/Logs/build-tutorial-target.log"
blender -b --factory-startup -P "$PROJECT_DIR/tools/art/tutorial_target.py" -- "$GEN/tutorial_target_raw.png" >"$LOG" 2>&1 || true
grep -q "\[tutorial_target\] RENDERED" "$LOG" || { echo "tutorial target: Blender FAILED"; tail -20 "$LOG"; exit 1; }
python3 "$PROJECT_DIR/tools/art/tutorial_target.py" "$GEN/tutorial_target_raw.png" "$GEN/T_TutorialTarget.png"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_tutorial_target.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_tutorial_target\]|LogPython: Error" "$LOG" | tail -20
grep -q "\[import_tutorial_target\] DONE" "$LOG" || { echo "build-tutorial-target FAILED (log: $LOG)"; exit 1; }

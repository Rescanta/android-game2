#!/usr/bin/env bash
# The castle gardens' mossy boulders: textured from the user's wall photo, modelled + baked in Blender (tools/art/boulder.py,
# headless), imported into /Game/Boulder.   tools/build-boulder.sh [--preview]   (SourceArt/Generated/Boulder/preview.png)
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/boulder.py"
BLOG="$(blender -b --factory-startup -P "$PROJECT_DIR/tools/art/boulder.py" -- "$@" 2>&1)" || true
grep "\[boulder\]" <<<"$BLOG" || true
grep -q "\[boulder\] DONE" <<<"$BLOG" || { echo "boulder FAILED"; tail -20 <<<"$BLOG"; exit 1; }
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-boulder.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_boulder.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_boulder\]|LogPython: Error" "$LOG" | tail -20
grep -q "\[import_boulder\] DONE" "$LOG" || { echo "build-boulder FAILED (log: $LOG)"; exit 1; }

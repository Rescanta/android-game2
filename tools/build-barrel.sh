#!/usr/bin/env bash
# Explosive red 200 l steel drum: textured from SourceArt/Reference/red_barrel.jpg, modelled + baked in Blender
# (tools/art/barrel.py, headless), imported into /Game/Barrel.   tools/build-barrel.sh [--preview]
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/barrel.py"
BLOG="$(blender -b --factory-startup -P "$PROJECT_DIR/tools/art/barrel.py" -- "$@" 2>&1)" || true
grep "\[barrel\]" <<<"$BLOG" || true
grep -q "\[barrel\] DONE" <<<"$BLOG" || { echo "barrel FAILED"; tail -20 <<<"$BLOG"; exit 1; }
if [ "${NO_BUILD:-0}" != "1" ]; then
	"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
fi
LOG="$PROJECT_DIR/Saved/Logs/build-barrel.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_barrel.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_barrel\]|LogPython: Error" "$LOG" | tail -20
grep -q "\[import_barrel\] DONE" "$LOG" || { echo "build-barrel FAILED (log: $LOG)"; exit 1; }

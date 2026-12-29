#!/usr/bin/env bash
# The far-away picture of the spear creature (T_SpearSprite), without rebuilding all other content. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
mkdir -p "$PROJECT_DIR/SourceArt/Generated/Textures"
blender -b --factory-startup -P "$PROJECT_DIR/tools/art/creature_sprite.py" -- "$PROJECT_DIR/SourceArt/Meshy/Swampling/Swampling.fbx" \
	"$PROJECT_DIR/SourceArt/Meshy/Swampling/T_Swampling.png" "$PROJECT_DIR/SourceArt/Generated/Textures/T_SpearSprite.png" 512 2>&1 \
	| grep "\[creature_sprite\]" || { echo "creature_sprite FAILED"; exit 1; }
LOG="$PROJECT_DIR/Saved/Logs/build-sprite.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_sprite.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_sprite\]|Error" "$LOG" | tail -20
grep -q "\[import_sprite\] DONE" "$LOG" || { echo "build-sprite FAILED (log: $LOG)"; exit 1; }

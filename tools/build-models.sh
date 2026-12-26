#!/usr/bin/env bash
# Import the user's Meshy models (SourceArt/Meshy/<Name>/) into /Game/Models, headless (no window).
#   tools/build-models.sh            (all models)
#   MODELS="Shadow" tools/build-models.sh   (only those; the rest stay as they are)
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
# Clean each FBX in Blender first (whole-frame 60 fps animation), into SourceArt/Generated/Meshy/.
mkdir -p "$PROJECT_DIR/SourceArt/Generated/Meshy"
for dir in "$PROJECT_DIR"/SourceArt/Meshy/*/; do
	name=$(basename "$dir")
	[ -f "$dir/$name.fbx" ] || continue
	if [ -n "${MODELS:-}" ] && [[ " $MODELS " != *" $name "* ]]; then continue; fi
	# <Name>_anims*.fbx: more clips for the same skeleton (only their motion is used, see meshy_prep.py).
	extras=()
	for f in "$dir/${name}"_anims*.fbx; do [ -f "$f" ] && extras+=("$f"); done
	blender -b --factory-startup -P "$PROJECT_DIR/tools/art/meshy_prep.py" -- "$dir/$name.fbx" \
		"$PROJECT_DIR/SourceArt/Generated/Meshy/$name.fbx" "${extras[@]}" 2>&1 | grep "\[meshy_prep\]" || { echo "meshy_prep failed: $name"; exit 1; }
done
# Firewing (the castle's black fire breather): made from the Grimwing.
if [ -z "${MODELS:-}" ] || [[ " $MODELS " == *" Firewing "* ]]; then
	blender -b --factory-startup -P "$PROJECT_DIR/tools/art/meshy_prep.py" -- "$PROJECT_DIR/SourceArt/Meshy/Grimwing/Grimwing.fbx" \
		"$PROJECT_DIR/SourceArt/Generated/Meshy/Firewing.fbx" 2>&1 | grep "\[meshy_prep\]" || { echo "meshy_prep failed: Firewing"; exit 1; }
fi
LOG="$PROJECT_DIR/Saved/Logs/build-models.log"
mkdir -p "$(dirname "$LOG")"
# Full editor (material compiler, importers), on a private virtual display and rendering offscreen.
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/import_models.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_models\]|Error" "$LOG" | grep -v "^.*Display: .*warning" | tail -40
grep -q "\[import_models\] DONE" "$LOG" || { echo "build-models FAILED (log: $LOG)"; exit 1; }
echo "Models built (log: $LOG)"

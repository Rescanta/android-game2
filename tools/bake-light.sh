#!/usr/bin/env bash
# Works out the torch light of the maps with rooms (World/BakedLight.h) -> Content/BakedLight/*.bakedlight. Headless, no window.
# Needed after moving a wall or a torch in one of them (test World.BakedLight says so).
#   tools/bake-light.sh [GrandCastle|Labyrinth|CastleLower|LakeCastle ...]   (default: all)
#   tools/bake-light.sh --materials                                          only the materials' torch-lit versions
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
mkdir -p "$PROJECT_DIR/Saved/Logs"
if [ "${1:-}" = "--materials" ]; then
	LOG="$PROJECT_DIR/Saved/Logs/import-baked-light.log"
	env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
		-ExecutePythonScript="$PROJECT_DIR/tools/art/import_baked_light.py" \
		-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
	grep -E "\[import_baked_light\]|\[build_content\]|Error" "$LOG" | tail -20
	grep -q "\[import_baked_light\] DONE" "$LOG" || { echo "FAILED (log: $LOG)"; exit 1; }
	exit 0
fi
[ $# -gt 0 ] || set -- GrandCastle Labyrinth CastleLower LakeCastle
for NAME in "$@"; do
	case "$NAME" in
		GrandCastle) URL="/Game/Maps/Lake?GrandCastle" ;;
		Labyrinth) URL="/Game/Maps/Lake?Labyrinth" ;;
		CastleLower) URL="/Game/Maps/Lake?Castle" ;;
		LakeCastle) URL="/Game/Maps/Lake" ;;
		*) echo "No such place: $NAME"; exit 1 ;;
	esac
	LOG="$PROJECT_DIR/Saved/Logs/bake-$NAME.log"
	timeout 3000 "$EDITOR_CMD" "$UPROJECT" "$URL" -game -bakelight -nullrhi -unattended -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
	grep -E "LogBakedLight: Display|LogTorchlight: Display" "$LOG" | sed 's/^.*Display: //' || true
	grep -q "Baked light saved" "$LOG" || { echo "$NAME FAILED (log: $LOG)"; exit 1; }
done
ls -l "$PROJECT_DIR"/Content/BakedLight

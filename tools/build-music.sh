#!/usr/bin/env bash
# Background music: generates the Sega-style instrumental loops (tools/art/gen_sega_music.py) -> headless
# editor import into /Game/Audio (tools/art/import_music.py). Never shows a window.
# TRACKS="S_Sega_Fog S_Sega_Ruins" tools/build-music.sh makes and re-imports only the named ones.
set -euo pipefail
source "$(dirname "$0")/env.sh"
OUT="$PROJECT_DIR/SourceArt/Generated/Music"
mkdir -p "$OUT"
rm -f "$OUT"/*.wav
python3 "$PROJECT_DIR/tools/art/gen_sega_music.py" "$OUT" ${TRACKS:-}
LOG="$PROJECT_DIR/Saved/Logs/build-music.log"
mkdir -p "$(dirname "$LOG")"
"$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry -ExecutePythonScript="$PROJECT_DIR/tools/art/import_music.py" \
	-nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_music\]|Error" "$LOG" | tail -15
grep -q "\[import_music\] DONE" "$LOG" || { echo "build-music FAILED (log: $LOG)"; exit 1; }

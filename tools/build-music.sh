#!/usr/bin/env bash
# Background music: SourceArt/Music/*.ogg (public-domain recordings, see CLAUDE.md) -> WAV (ffmpeg) -> headless
# editor import into /Game/Audio (tools/art/import_music.py). Never shows a window.
set -euo pipefail
source "$(dirname "$0")/env.sh"
OUT="$PROJECT_DIR/SourceArt/Generated/Music"
mkdir -p "$OUT"
for f in "$PROJECT_DIR"/SourceArt/Music/*.ogg; do
	name=$(basename "$f" .ogg)
	# Mono 32 kHz is plenty for music under the game (and halves the size on the phone).
	ffmpeg -v error -y -i "$f" -ac 1 -ar 32000 -c:a pcm_s16le "$OUT/S_$name.wav"
done
LOG="$PROJECT_DIR/Saved/Logs/build-music.log"
mkdir -p "$(dirname "$LOG")"
"$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry -ExecutePythonScript="$PROJECT_DIR/tools/art/import_music.py" \
	-nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[import_music\]|Error" "$LOG" | tail -10
grep -q "\[import_music\] DONE" "$LOG" || { echo "build-music FAILED (log: $LOG)"; exit 1; }

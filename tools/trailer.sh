#!/usr/bin/env bash
# Records the scenes of the store video offscreen (no window): the game plays itself (Game/TrailerDirector), 30 frames
# per second of game -> Saved/Videos/trailer/<scene>.mp4. tools/art/trailer.py then cuts them together.
#   tools/trailer.sh [scene ...]     scenes: spears giant rocket night hut boss castle ruins   (FRAMES=180)
#   ("banner" = store/banner_giant.png: run the same command with -touchui -ResX=2048 -ResY=1000, frame 12)
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
OUT="$PROJECT_DIR/Saved/Videos/trailer"
mkdir -p "$OUT" "$PROJECT_DIR/Saved/Logs"
[ $# -gt 0 ] || set -- spears giant rocket night hut boss castle ruins
for S in "$@"; do
	MAP=/Game/Maps/Lake
	case $S in castle) MAP+="?Castle" ;; ruins) MAP+="?Survival2" ;; esac
	DIR="$PROJECT_DIR/Saved/Screenshots/LinuxEditor/trailer_$S"
	rm -rf "$DIR"
	LOG="$PROJECT_DIR/Saved/Logs/trailer_$S.log"
	env -u WAYLAND_DISPLAY timeout 1500 xvfb-run -a -s "-screen 0 1920x1080x24" "$EDITOR_CMD" "$UPROJECT" "$MAP" -game \
		-lakeshots -storebuild -trailer="$S" -trailerframes="${FRAMES:-180}" -RenderOffscreen -FeatureLevelES31 -ResX=1920 -ResY=1080 \
		-Windowed -unattended -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
	N=$(find "$DIR" -name "f_*.png" 2>/dev/null | wc -l)
	[ "$N" -gt 0 ] || { echo "$S: no frames (log: $LOG)"; continue; }
	ffmpeg -loglevel error -y -framerate 30 -i "$DIR/f_%05d.png" -c:v libopenh264 -pix_fmt yuv420p -b:v 25M "$OUT/$S.mp4"
	rm -rf "$DIR"
	echo "$S: $N frames -> $OUT/$S.mp4"
done

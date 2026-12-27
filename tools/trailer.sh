#!/usr/bin/env bash
# Records the scenes of the store video offscreen (no window): the game plays itself (Game/TrailerDirector), 30 frames
# per second of game -> Saved/Videos/trailer/<scene>.mp4. tools/art/trailer.py then cuts them together.
#   tools/trailer.sh [scene ...]     scenes: spears giant rocket night hut boss castle fire ruins   (FRAMES=180, KEEP=1 keeps the frames as pictures)
#   banner / banner_mg / banner_wide: the giant close up with the touch buttons, for store_graphics.py (KEEP=1 FRAMES=14)
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
OUT="$PROJECT_DIR/Saved/Videos/trailer"
mkdir -p "$OUT" "$PROJECT_DIR/Saved/Logs"
[ $# -gt 0 ] || set -- spears giant rocket night hut boss castle fire ruins
for S in "$@"; do
	MAP=/Game/Maps/Lake
	SIZE="-ResX=1920 -ResY=1080"
	SCENE=$S
	case $S in banner) SIZE+=" -touchui" ;; banner_wide) SIZE="-ResX=2048 -ResY=1000 -touchui"; SCENE=banner ;; esac
	case $S in banner_mg) SIZE+=" -touchui -bannerweapon=13"; SCENE=banner ;; esac # with the machine gun
	case $S in castle|fire) MAP+="?Castle" ;; ruins) MAP+="?Survival2" ;; esac
	DIR="$PROJECT_DIR/Saved/Screenshots/LinuxEditor/trailer_$SCENE"
	rm -rf "$DIR"
	LOG="$PROJECT_DIR/Saved/Logs/trailer_$S.log"
	env -u WAYLAND_DISPLAY timeout 1500 xvfb-run -a -s "-screen 0 2560x1440x24" "$EDITOR_CMD" "$UPROJECT" "$MAP" -game \
		-lakeshots -storebuild -trailer="$SCENE" -trailerframes="${FRAMES:-180}" -RenderOffscreen -FeatureLevelES31 $SIZE \
		-Windowed -unattended -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
	N=$(find "$DIR" -name "f_*.png" 2>/dev/null | wc -l)
	[ "$N" -gt 0 ] || { echo "$S: no frames (log: $LOG)"; continue; }
	ffmpeg -loglevel error -y -framerate 30 -i "$DIR/f_%05d.png" -c:v libopenh264 -pix_fmt yuv420p -b:v 25M "$OUT/$S.mp4"
	KEPT="$PROJECT_DIR/Saved/StoreFrames/$S" # (Saved/Screenshots is emptied by tools/shots.sh)
	rm -rf "$KEPT"
	if [ -n "${KEEP:-}" ]; then mkdir -p "${KEPT%/*}" && mv "$DIR" "$KEPT"; else rm -rf "$DIR"; fi
	echo "$S: $N frames -> $OUT/$S.mp4"
done

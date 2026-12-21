#!/usr/bin/env bash
# Offscreen video of the hut on chicken legs walking off its stair: renders frames under a private virtual display
# (no window), then ffmpeg -> Saved/Videos/hut_walk.mp4.
#   tools/hut-video.sh [extra game args, e.g. -hutvideoframes=60]
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
FRAMES="$PROJECT_DIR/Saved/Screenshots/LinuxEditor/hutvideo"
rm -rf "$FRAMES"
LOG="$PROJECT_DIR/Saved/Logs/hut-video.log"
OUT="$PROJECT_DIR/Saved/Videos/hut_walk.mp4"
mkdir -p "$(dirname "$LOG")" "$(dirname "$OUT")"
env -u WAYLAND_DISPLAY timeout 3600 xvfb-run -a -s "-screen 0 1920x1080x24" "$EDITOR_CMD" "$UPROJECT" /Game/Maps/Lake -game \
	-lakeshots -hutvideo -RenderOffscreen -FeatureLevelES31 -ResX=1600 -ResY=720 -Windowed -unattended -nosplash -nosound \
	-stdout -FullStdOutLogOutput "$@" >"$LOG" 2>&1 || true
grep -E "\[hutvideo\]|Error" "$LOG" | tail -5 || true
N=$(find "$FRAMES" -name "f_*.png" 2>/dev/null | wc -l)
[ "$N" -gt 0 ] || { echo "no frames (log: $LOG)"; exit 1; }
ffmpeg -loglevel error -y -framerate 30 -i "$FRAMES/f_%05d.png" -c:v libopenh264 -pix_fmt yuv420p -b:v 10M -movflags +faststart "$OUT"
echo "$N frames -> $OUT"

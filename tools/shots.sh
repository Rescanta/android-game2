#!/usr/bin/env bash
# Offscreen visual check: runs the game (mobile renderer) on a private virtual display, takes the
# -lakeshots screenshot set into Saved/Screenshots/, and quits. Never shows a window.
#   tools/shots.sh [extra args]     (SHOTS_MAP="/Game/Maps/Lake?Survival" for the survival field;
#   SHOTS_W=1920 SHOTS_H=1080 for the picture size; SHOTS_CVARS="r.X=1,r.Y=2" for more console variables)
# (UseSpecializationConstants=0: with the engine's default the PC draws NO point lights at all in the mobile renderer;
# the phone does, so without this the pictures lie about every lamp and torch.)
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
OUT="$PROJECT_DIR/Saved/Screenshots"
rm -f "$OUT"/*.png "$OUT"/LinuxEditor/*.png 2>/dev/null || true
LOG="$PROJECT_DIR/Saved/Logs/shots.log"
mkdir -p "$(dirname "$LOG")"
env -u WAYLAND_DISPLAY timeout 900 xvfb-run -a -s "-screen 0 1920x1080x24" "$EDITOR_CMD" "$UPROJECT" "${SHOTS_MAP:-/Game/Maps/Lake}" -game \
	-lakeshots -RenderOffscreen -FeatureLevelES31 -ResX="${SHOTS_W:-1600}" -ResY="${SHOTS_H:-720}" -Windowed -unattended -nosplash -nosound \
	-stdout -FullStdOutLogOutput -dpcvars="r.LightGridInjection.UseSpecializationConstants=0${SHOTS_CVARS:+,$SHOTS_CVARS}" "$@" >"$LOG" 2>&1 || true
grep -E "LogLakeWorld|Error" "$LOG" | tail -8 || true
find "$OUT" -name "*.png" | sort

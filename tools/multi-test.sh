#!/usr/bin/env bash
# Two copies of the game play MULTIPLAYER against each other on this PC (headless): one hosts, the other joins, both play by
# themselves (-mpbot, AFPSPlayerController::TickBot). Both logs must tell the same: every 5 s a line with what the HUD says and
# where this copy sees everybody (Saved/mp/<MAP>-host.log, -client.log; deaths, kills, days, wins).
#   tools/multi-test.sh MAP [SECONDS]     MAP: CastleDefence, Labyrinth2 (maze 2), Ruins, GrandCastle ... (MultiRules::Get)
#   PICTURES=1          rendered offscreen; 3 pictures each: Saved_mphost/ and Saved_mpclient/Screenshots/mp_*.png
#   EXTRA="-mpday=3"    Castle Defence straight from that day; -mpidle: the host can't be hurt and the joined one only stands there
#                       (gets caught, thrown off, comes back); -mpshotsat=52: when the pictures are taken (s)
set -euo pipefail
source "$(dirname "$0")/env.sh"
MAP="${1:?which map?}"
SECONDS_LONG="${2:-150}"
PORT="${PORT:-7799}" # (not the game's own 7777: another thread may be testing too)
HOW=(-nullrhi)
RUN=()
if [ -n "${PICTURES:-}" ]; then
	HOW=(-RenderOffscreen -FeatureLevelES31 -ResX=1200 -ResY=540 -ForceRes)
	RUN=(env -u WAYLAND_DISPLAY xvfb-run -a)
fi
mkdir -p "$PROJECT_DIR/Saved/mp"
play() {
	nice -n 15 timeout -s INT -k 20 "$SECONDS_LONG" "${RUN[@]}" "$EDITOR_CMD" "$UPROJECT" "$1" -game "${HOW[@]}" -port="$PORT" -unattended -nosound -nosplash -mpbot \
		-saveddirsuffix="mp$2" "-abslog=$PROJECT_DIR/Saved/mp/$MAP-$2.log" ${EXTRA:-} >/dev/null 2>&1 || true
}
play "/Game/Maps/Lake?listen?NewGame?Survival?Multi?Public?MultiMap=$MAP" host &
sleep 25
play "127.0.0.1:$PORT?Survival?Multi" client &
wait
for WHO in host client; do
	echo "== $WHO"
	grep -aE "LogMultiGame|Multiplayer bot [0-9]*0 s|PLAY AGAIN|escaped in|Ensure condition|Fatal error" "$PROJECT_DIR/Saved/mp/$MAP-$WHO.log" | sed -E 's/ \| (enemy|dead|Ally)[^|]*//g' | cut -c12-320 | tail -25
done

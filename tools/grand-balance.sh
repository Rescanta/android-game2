#!/usr/bin/env bash
# How long people of four skills survive in the GRAND CASTLE and how much they score: a computer player with a human's
# reaction time and aim plays whole games headless (Tests/GrandSurvivalBot.h), several at once.
#   tools/grand-balance.sh [SKILLS] [FLOORS] [SEEDS]     e.g. 0,1,2,3 1,4 3   (skills: 0 beginner .. 3 expert;
# floors: 1 .. 5, 6 the roof, 0 = starts on floor 1 and goes one up every 2 minutes)
set -euo pipefail
# Never the whole computer (user's wish): one game a core, only on the cores tools/gentle.sh finds free.
if [ -z "${GENTLE_CORES:-}" ]; then exec "$(dirname "$0")/gentle.sh" "$0" "$@"; fi
source "$(dirname "$0")/env.sh"
# (A game takes 3.7 GB of memory: 10 GB stay free for everything else.)
ROOM=$(awk '/MemAvailable/ { n = int(($2 / 1048576 - 10) / 3.7); print (n < 1 ? 1 : n) }' /proc/meminfo)
[ "$ROOM" -lt "$GENTLE_CORES" ] && GENTLE_CORES="$ROOM"
SKILLS="${1:-0,1,2,3}"
FLOORS="${2:-1}"
SEEDS="${3:-2}"
OUT="$PROJECT_DIR/Saved/grand-balance"
mkdir -p "$OUT"
rm -f "$OUT"/*.log
for S in $(seq 1 "$SEEDS"); do
for F in ${FLOORS//,/ }; do
	for K in ${SKILLS//,/ }; do
		while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-$GENTLE_CORES}" ]; do sleep 1; done
		"$EDITOR_CMD" "$UPROJECT" -nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput -grandbalance "-grandskills=$K" "-grandfloors=$F" "-grandseed=$S" "-abslog=$OUT/run-$F-$K-$S.log" \
			-ExecCmds="Automation RunTests AndroidGame2.GrandSurvival.Balance; Quit" -TestExit="Automation Test Queue Empty" ${EXTRA:-} >"$OUT/$F-$K-$S.log" 2>&1 &
	done
done
done
wait
grep -h "GB .*DIED" "$OUT"/[0-9]*.log | sed 's/.*GB /  /'

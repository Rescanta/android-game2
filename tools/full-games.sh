#!/usr/bin/env bash
# The computer plays whole Lake games (14 missions, shop, special items, saves, PLAY DAY 1) headless to find bugs; each game is another
# set-up (Setups in Tests/FullGameTests.cpp). What is wrong is listed at the end ("BUG"); all logs in Saved/full-games.
#   tools/full-games.sh [GAMES] [SEED]      e.g. 1,2,3,4,5 1
set -euo pipefail
if [ -z "${GENTLE_CORES:-}" ]; then exec "$(dirname "$0")/gentle.sh" "$0" "$@"; fi
source "$(dirname "$0")/env.sh"
GAMES="${1:-1,2,3,4,5}"
SEED="${2:-1}"
# (About 4 GB a game: 10 GB stay free for everything else.)
ROOM=$(awk '/MemAvailable/ { n = int(($2 / 1048576 - 10) / 4); print (n < 1 ? 1 : n) }' /proc/meminfo)
[ "$ROOM" -lt "$GENTLE_CORES" ] && GENTLE_CORES="$ROOM"
OUT="$PROJECT_DIR/Saved/full-games"
mkdir -p "$OUT"
for N in ${GAMES//,/ }; do
	while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-$GENTLE_CORES}" ]; do sleep 1; done
	# (Its own folder for saves and settings: they must not write over each other's, nor over anybody's records.)
	"$EDITOR_CMD" "$UPROJECT" -nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput "-userdir=$OUT/user-$N" "-fullgame=$N" "-fullseed=$SEED" "-abslog=$OUT/run-$N.log" \
		-ExecCmds="Automation RunTests AndroidGame2.Level.FullGames; Quit" -TestExit="Automation Test Queue Empty" ${EXTRA:-} >"$OUT/$N.log" 2>&1 &
done
wait
for N in ${GAMES//,/ }; do
	echo "== game $N"
	grep -hE "FULLGAME (GAME|BUG|VICTORY|SECOND)|Ensure condition|Fatal error|Assertion failed" "$OUT/$N.log" | sed 's/.*FULLGAME /  /' || true
done

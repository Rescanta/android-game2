#!/usr/bin/env bash
# Runs something heavy (tests, builds, shots, measurements) without taking the whole computer: looks how busy it is now, then
# lets the command have only what is free minus LEAVE percent of all cores (default 30), at the lowest priority.
#   tools/gentle.sh tools/test.sh        LEAVE=50 tools/gentle.sh tools/ship.sh
set -euo pipefail
LEAVE="${LEAVE:-30}"
CORES="$(nproc)"
IDLE="$(LC_ALL=C vmstat 1 4 | tail -n 2 | awk '{ s += $15 } END { printf "%d", s / NR }')"
SHARE=$((IDLE - LEAVE))
[ "$SHARE" -ge 15 ] || SHARE=15 # (it must get on somehow)
QUOTA=$((SHARE * CORES))
echo "gentle: ${IDLE}% of the CPU is free, using at most ${SHARE}% ($((QUOTA / 100)) of $CORES cores)" >&2
export GENTLE_CORES=$((QUOTA / 100 > 0 ? QUOTA / 100 : 1))
exec systemd-run --user --scope --quiet -p CPUQuota="${QUOTA}%" nice -n 19 ionice -c 3 "$@"

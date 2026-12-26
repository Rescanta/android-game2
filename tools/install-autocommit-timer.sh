#!/usr/bin/env bash
# Install (or refresh) a systemd user timer that runs tools/autocommit.sh every 10 min.
# Remove with: systemctl --user disable --now android-game2-autocommit.timer
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
MAIN_DIR="$(dirname "$(git -C "$DIR" rev-parse --path-format=absolute --git-common-dir)")"
UNIT="$HOME/.config/systemd/user"
mkdir -p "$UNIT"
# A copy outside the repo, so the timer keeps working whatever branch / worktree is checked out.
BIN="$HOME/.local/share/android-game2"
mkdir -p "$BIN"
install -m 755 "$DIR/tools/autocommit.sh" "$BIN/autocommit.sh"
cat >"$UNIT/android-game2-autocommit.service" <<UNIT
[Unit]
Description=Commit forgotten work in android-game2 worktrees

[Service]
Type=oneshot
Environment=PATH=$HOME/.local/bin:/usr/local/bin:/usr/bin:/bin
Environment=MAIN_DIR=$MAIN_DIR
ExecStart=$BIN/autocommit.sh
Nice=10
UNIT
cat >"$UNIT/android-game2-autocommit.timer" <<UNIT
[Unit]
Description=Periodic android-game2 auto-commit

[Timer]
OnBootSec=5min
OnUnitActiveSec=10min

[Install]
WantedBy=timers.target
UNIT
systemctl --user daemon-reload
systemctl --user enable --now android-game2-autocommit.timer
systemctl --user list-timers android-game2-autocommit.timer --no-pager

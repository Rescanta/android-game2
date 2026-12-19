#!/usr/bin/env bash
# Install (or refresh) a systemd user timer that runs tools/cleanup-worktrees.sh every 3 hours
# (and 15 min after boot). Remove with: systemctl --user disable --now android-game2-cleanup.timer
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
MAIN_DIR="$(dirname "$(git -C "$DIR" rev-parse --path-format=absolute --git-common-dir)")"
UNIT="$HOME/.config/systemd/user"
mkdir -p "$UNIT"
cat >"$UNIT/android-game2-cleanup.service" <<UNIT
[Unit]
Description=Remove finished android-game2 worktrees and merged temporary branches

[Service]
Type=oneshot
Environment=PATH=$HOME/.local/bin:/usr/local/bin:/usr/bin:/bin
ExecStart=$MAIN_DIR/tools/cleanup-worktrees.sh
Nice=10
UNIT
cat >"$UNIT/android-game2-cleanup.timer" <<UNIT
[Unit]
Description=Periodic android-game2 worktree clean-up

[Timer]
OnBootSec=15min
OnUnitActiveSec=3h
Persistent=true

[Install]
WantedBy=timers.target
UNIT
systemctl --user daemon-reload
systemctl --user enable --now android-game2-cleanup.timer
systemctl --user list-timers android-game2-cleanup.timer --no-pager

#!/usr/bin/env bash
# Install (or refresh) a systemd user timer that runs tools/phone-wifi-watch.sh every 30 s: plugging the phone in
# over USB switches debugging over Wi-Fi off by itself. Remove with: systemctl --user disable --now android-game2-phone-wifi.timer
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
MAIN_DIR="$(dirname "$(git -C "$DIR" rev-parse --path-format=absolute --git-common-dir)")"
UNIT="$HOME/.config/systemd/user"
mkdir -p "$UNIT"
# A copy outside the repo, so the timer keeps working whatever branch / worktree is checked out.
BIN="$HOME/.local/share/android-game2"
mkdir -p "$BIN"
install -m 755 "$DIR/tools/phone-wifi-watch.sh" "$BIN/phone-wifi-watch.sh"
cat >"$UNIT/android-game2-phone-wifi.service" <<UNIT
[Unit]
Description=Switch debugging over Wi-Fi off while the phone is plugged in over USB

[Service]
Type=oneshot
Environment=PATH=$HOME/.local/bin:/usr/local/bin:/usr/bin:/bin
Environment=MAIN_DIR=$MAIN_DIR
ExecStart=$BIN/phone-wifi-watch.sh
UNIT
cat >"$UNIT/android-game2-phone-wifi.timer" <<UNIT
[Unit]
Description=Check every 30 s for the phone on USB (android-game2)

[Timer]
OnBootSec=1min
OnUnitActiveSec=30s
AccuracySec=5s

[Install]
WantedBy=timers.target
UNIT
systemctl --user daemon-reload
systemctl --user enable --now android-game2-phone-wifi.timer
systemctl --user list-timers android-game2-phone-wifi.timer --no-pager

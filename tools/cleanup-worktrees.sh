#!/usr/bin/env bash
# Remove finished thread worktrees and temporary branches. Runs every few hours from a systemd user timer
# (tools/install-cleanup-timer.sh) and after tools/ship.sh.
#   tools/cleanup-worktrees.sh [--dry-run] [--quiet]
# Never touches the main checkout, main/dev, locked worktrees, worktrees with uncommitted or untracked
# (non-ignored) files, or worktrees a running process (e.g. an agent) is in. Of the rest, once idle
# (no git activity) for IDLE_HOURS (default 6):
#   - branch fully merged into dev  -> worktree removed, branch deleted
#   - unmerged, idle STALE_DAYS (default 14) -> worktree removed (frees its ~4 GB of builds), branch KEPT
# Local branches merged into dev that no worktree uses are deleted too.
set -uo pipefail
DRY=false QUIET=false
for a in "$@"; do
	case "$a" in --dry-run) DRY=true ;; --quiet) QUIET=true ;; *) echo "unknown option $a" >&2; exit 2 ;; esac
done
IDLE_HOURS=${IDLE_HOURS:-6}
STALE_DAYS=${STALE_DAYS:-14}
cd "$(dirname "$0")/.." || exit 1
COMMON=$(git rev-parse --path-format=absolute --git-common-dir) || exit 1
MAIN_DIR=$(dirname "$COMMON")
cd "$MAIN_DIR" || exit 1
now=$(date +%s)

say() { $QUIET || echo "$@"; }
run() { if $DRY; then say "  (dry run) $*"; else "$@"; fi; }

git worktree prune

# Directories some running process has as its working directory.
busy_dirs=$(for c in /proc/[0-9]*/cwd; do readlink "$c" 2>/dev/null; done | sort -u)
is_busy() { printf '%s\n' "$busy_dirs" | awk -v p="$1" '$0 == p || index($0, p "/") == 1 {f=1} END {exit !f}'; }

# Seconds since the worktree last saw git activity (HEAD move, commit, staging).
idle_secs() {
	local gd latest=0 t f
	gd=$(git -C "$1" rev-parse --path-format=absolute --git-dir 2>/dev/null) || { echo 0; return; }
	for f in "$gd/HEAD" "$gd/index" "$gd/logs/HEAD"; do
		[ -e "$f" ] && t=$(stat -c %Y "$f") && [ "$t" -gt "$latest" ] && latest=$t
	done
	echo $((now - latest))
}

git worktree list --porcelain | awk '
	/^worktree /{p=substr($0,10); b=""; l=0}
	/^branch /{b=substr($0,19)}
	/^locked/{l=1}
	/^$/{if (p!="") print p "\t" b "\t" l; p=""}
	END{if (p!="") print p "\t" b "\t" l}' |
while IFS=$'\t' read -r path branch locked; do
	[ "$path" = "$MAIN_DIR" ] && continue
	[ "$locked" = 1 ] && { say "keep $path: locked"; continue; }
	[ "$branch" = main ] || [ "$branch" = dev ] && { say "keep $path: has $branch"; continue; }
	if [ ! -d "$path" ]; then continue; fi
	if [ -n "$(git -C "$path" status --porcelain 2>/dev/null | head -1)" ]; then
		say "keep $path: uncommitted changes"; continue
	fi
	if is_busy "$path"; then say "keep $path: in use"; continue; fi
	idle=$(idle_secs "$path")
	if [ "$idle" -lt $((IDLE_HOURS * 3600)) ]; then
		say "keep $path: active $((idle / 60)) min ago"; continue
	fi
	tip=$(git -C "$path" rev-parse HEAD)
	if git merge-base --is-ancestor "$tip" dev; then
		say "remove $path (${branch:-detached}, merged into dev)"
		run git worktree remove --force "$path"
		[ -n "$branch" ] && run git branch -D "$branch" >/dev/null
	elif [ "$idle" -ge $((STALE_DAYS * 86400)) ]; then
		say "remove $path (unmerged, idle $((idle / 86400)) days; branch ${branch:-?} kept)"
		run git worktree remove --force "$path"
	else
		say "keep $path: ${branch:-detached} not merged into dev yet"
	fi
done

# Temporary branches already merged into dev and not checked out anywhere.
used=$(git worktree list --porcelain | awk '/^branch /{print substr($0,19)}')
git for-each-ref --format='%(refname:short)' --merged dev refs/heads/ | while read -r b; do
	case "$b" in main | dev) continue ;; esac
	printf '%s\n' "$used" | grep -qxF "$b" && continue
	say "delete branch $b (merged into dev)"
	run git branch -d "$b" >/dev/null
done
git worktree prune
exit 0

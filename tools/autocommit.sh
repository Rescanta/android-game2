#!/usr/bin/env bash
# Save forgotten work: commit whatever is uncommitted in every worktree on a work branch, once nothing in it
# has changed for QUIET_MIN minutes (default 30). Runs from a systemd user timer (tools/install-autocommit-timer.sh).
#   tools/autocommit.sh [--dry-run]
# Local only: never pushes, never touches main/dev, detached or locked worktrees, or a merge/rebase in progress.
# Tests are skipped (unfinished work must be saved too), so the subject starts with "WIP: " and tools/ship.sh
# runs the tests before it lands such a commit.
set -uo pipefail
DRY=false
case "${1:-}" in "") ;; --dry-run) DRY=true ;; *) echo "unknown option $1" >&2; exit 2 ;; esac
QUIET_MIN=${QUIET_MIN:-30}
cd "${MAIN_DIR:-$(dirname "$0")/..}" || exit 1
export GIT_OPTIONAL_LOCKS=0   # only look: never hold index.lock while an agent uses git
now=$(date +%s)
failed=0

# Newest change among the uncommitted files (for a deleted file: its nearest existing folder) and the last commit or
# checkout. Not the index: any `git diff` or status check (T3 Code does them) refreshes it.
last_change() {
	local latest=0 t f gd=$1
	{
		printf '%s\0' "$gd/HEAD" "$gd/logs/HEAD"
		git diff-index --name-only -z HEAD
		git ls-files --others --exclude-standard -z
	} | {
		while IFS= read -r -d '' f; do
			while [ ! -e "$f" ] && [ ! -L "$f" ]; do f=$(dirname "$f"); done
			t=$(stat -c %Y -- "$f") && [ "$t" -gt "$latest" ] && latest=$t
		done
		echo "$latest"
	}
}

while IFS=$'\t' read -r path branch locked; do
	case "$branch" in "" | main | dev) continue ;; esac
	[ "$locked" = 1 ] && continue
	cd "$path" 2>/dev/null || continue
	[ -n "$(git status --porcelain | head -1)" ] || continue
	gd=$(git rev-parse --path-format=absolute --git-dir) || continue
	for s in MERGE_HEAD CHERRY_PICK_HEAD REVERT_HEAD rebase-merge rebase-apply BISECT_LOG index.lock; do
		[ -e "$gd/$s" ] && { echo "skip $path: $s present"; continue 2; }
	done
	idle=$(((now - $(last_change "$gd")) / 60))
	[ "$idle" -lt "$QUIET_MIN" ] && { echo "wait $path: changed $idle min ago"; continue; }
	name=${branch##*/}
	if $DRY; then echo "would commit $path ($branch)"; continue; fi
	if git add -A && git commit --quiet --no-verify -m "WIP: ${name//-/ }"; then
		echo "committed $path ($branch): $(git rev-parse --short HEAD)"
	else
		echo "FAILED to commit $path ($branch)" >&2
		failed=1
	fi
done < <(git worktree list --porcelain | awk '
	/^worktree /{p=substr($0,10); b=""; l=0}
	/^branch /{b=substr($0,19)}
	/^locked/{l=1}
	/^$/{if (p!="") print p "\t" b "\t" l; p=""}
	END{if (p!="") print p "\t" b "\t" l}')
exit $failed

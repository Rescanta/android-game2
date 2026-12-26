#!/usr/bin/env bash
# Land a thread's work: run from its worktree branch (or any branch other than main/dev) when the task
# is done and committed.
#   tools/ship.sh            merge dev in, test, move dev here, push dev, phone, then merge dev into main
#   tools/ship.sh --no-phone stop after dev (main = what is on the phone, so it is not touched)
# On a merge conflict it stops: resolve, `git commit`, run it again. If another thread landed on dev in
# the meantime it merges that too and retries.
set -euo pipefail
source "$(dirname "$0")/env.sh"
cd "$PROJECT_DIR"
PHONE=true
[ "${1:-}" = "--no-phone" ] && PHONE=false

branch=$(git branch --show-current)
case "$branch" in
	main | dev | "") echo "ship: run from a work branch (now: '${branch:-detached}'), not main/dev." >&2; exit 1 ;;
esac
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
	echo "ship: commit or stash your changes first." >&2
	exit 1
fi

# Where a branch is checked out (empty if nowhere).
checkout_of() {
	git worktree list --porcelain | awk -v ref="refs/heads/$1" '/^worktree /{p=substr($0,10)} $0=="branch " ref {print p}'
}
# Move branch $1 forward to commit $2 (fast-forward only), also updating its checkout if it has one.
fast_forward() {
	local name=$1 to wt old
	to=$(git rev-parse "$2")
	old=$(git rev-parse "refs/heads/$name")
	git merge-base --is-ancestor "$old" "$to" || return 1
	wt=$(checkout_of "$name")
	if [ -n "$wt" ]; then
		git -C "$wt" merge --ff-only --quiet "$to"
	else
		git update-ref "refs/heads/$name" "$to" "$old"
	fi
}

# Auto-saved commits (tools/autocommit.sh) skipped the pre-commit tests.
if git log --format=%s dev..HEAD | grep '^WIP: ' >/dev/null; then
	echo "ship: branch has auto-saved WIP commits, running tests..."
	"$PROJECT_DIR/tools/test.sh"
fi

for attempt in 1 2 3; do
	before=$(git rev-parse HEAD)
	# Fixed message: the default one names the thread branch (t3code/...), which would land in dev/main history.
	if ! git merge --quiet -m "Merge latest dev" dev; then
		echo "ship: merge conflict with dev. Resolve it, git commit --no-edit, then run tools/ship.sh again." >&2
		exit 1
	fi
	# Others' work came in: the combination must still pass (the pre-commit hook doesn't run on merges).
	if [ "$before" != "$(git rev-parse HEAD)" ]; then
		if ! git diff --quiet "$before" HEAD -- Source Config Plugins '*.uproject'; then
			echo "ship: dev merged in, running tests..."
			"$PROJECT_DIR/tools/test.sh"
		fi
	fi
	if fast_forward dev HEAD; then break; fi
	echo "ship: dev moved meanwhile, merging again..."
	[ $attempt -lt 3 ] || { echo "ship: dev keeps moving, try again." >&2; exit 1; }
done
git push --quiet origin dev
echo "ship: dev = $(git rev-parse --short HEAD), pushed."

if $PHONE; then
	"$PROJECT_DIR/tools/run-on-phone.sh"
	# main = what runs on the phone. It only ever receives dev, so this is normally a fast-forward.
	if ! fast_forward main HEAD; then
		wt=$(checkout_of main)
		[ -n "$wt" ] || { echo "ship: main has commits dev lacks and no checkout to merge in." >&2; exit 1; }
		git -C "$wt" merge --no-edit --quiet "$(git rev-parse HEAD)"
	fi
	git push --quiet origin main
	echo "ship: main = $(git rev-parse --short main), pushed."
fi

# This worktree is now merged; the periodic clean-up removes it once it has been idle a while.
"$PROJECT_DIR/tools/cleanup-worktrees.sh" --quiet || true

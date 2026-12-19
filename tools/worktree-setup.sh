#!/usr/bin/env bash
# Prepare a fresh git worktree for a parallel thread (T3 Code runs this when it creates one:
# project script "Set up worktree", runOnWorktreeCreate).
#   tools/worktree-setup.sh [worktree]   (default: $T3CODE_WORKTREE_PATH, then the cwd)
# Binaries/Intermediate are per checkout, so the first tools/test.sh in a new worktree compiles the
# game module from scratch (the engine itself is prebuilt and shared).
set -euo pipefail
TARGET="${1:-${T3CODE_WORKTREE_PATH:-$PWD}}"
cd "$TARGET"
# Unreal assets are Git LFS: make sure they are real files, not pointers (objects are shared, so no download
# unless something is missing).
if command -v git-lfs >/dev/null 2>&1; then
	git lfs pull >/dev/null 2>&1 || git lfs checkout >/dev/null 2>&1 || true
fi
mkdir -p Saved/Logs
echo "Worktree ready: $TARGET (branch $(git branch --show-current || echo detached))"
echo "Finish with tools/ship.sh (merge dev in, test, phone, update dev + main)."

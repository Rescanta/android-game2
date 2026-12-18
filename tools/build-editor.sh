#!/usr/bin/env bash
# Compile the project's C++ for the Linux editor (needed before tests / opening the editor).
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/stamp-build.sh"
"$UBT_BUILD" "${PROJECT_NAME}Editor" Linux Development -project="$UPROJECT" -waitmutex

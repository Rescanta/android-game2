#!/usr/bin/env bash
# Open the Unreal Editor on this project (for the USER; opens a window, Claude never runs it).
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh"
exec env __NV_PRIME_RENDER_OFFLOAD=1 __VK_LAYER_NV_optimus=NVIDIA_only \
	"$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" "$UPROJECT" "$@"

#!/usr/bin/env bash
# Play the game in a window on this PC (for the USER; opens a window, Claude never runs it).
# Mouse+keyboard or gamepad; pass -touchui to try the phone's touch controls with the mouse.
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh"
exec env __NV_PRIME_RENDER_OFFLOAD=1 __VK_LAYER_NV_optimus=NVIDIA_only \
	"$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" "$UPROJECT" /Game/Maps/Lake -game -windowed -ResX=1600 -ResY=720 "$@"

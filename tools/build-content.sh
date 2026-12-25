#!/usr/bin/env bash
# Regenerate the procedural art and (re)build /Game/Lake + the Lake map, headless (no window).
#   tools/build-content.sh
set -euo pipefail
source "$(dirname "$0")/env.sh"
python3 "$PROJECT_DIR/tools/art/gen_art.py"
# Flat pictures of the downloaded trees for the fog round the map (Blender, headless).
Q="$PROJECT_DIR/SourceArt/ThirdParty/quaternius"
CARDS="$PROJECT_DIR/SourceArt/Generated/TreeCards"
blender -b --factory-startup -P "$PROJECT_DIR/tools/art/tree_cards.py" -- "$CARDS" 512 \
	"$Q"/Pine_{1,2,3,4,5}.glb "$Q"/Tree_{1,2,3,4,5}.glb "$Q"/TwistedTree_{1,2,3,4,5}.glb \
	"$PROJECT_DIR/SourceArt/Generated/OldTree/Meshes/SM_OldTree.gltf" 2>&1 | grep "\[tree_cards\]" || { echo "tree_cards FAILED"; exit 1; }
# Pictures of dense clumps of 5 trees for deep in the fog (a few repeated clump pictures, T_TreeClumps).
CLUMPS="$PROJECT_DIR/SourceArt/Generated/TreeClumps"
blender -b --factory-startup -P "$PROJECT_DIR/tools/art/tree_clumps.py" -- "$CLUMPS" 512 "$Q" 2>&1 \
	| grep "\[tree_clumps\]" || { echo "tree_clumps FAILED"; exit 1; }
# The spear creature (the user's Meshy model) as a flat running picture for far away.
blender -b --factory-startup -P "$PROJECT_DIR/tools/art/creature_sprite.py" -- "$PROJECT_DIR/SourceArt/Meshy/Swampling/Swampling.fbx" \
	"$PROJECT_DIR/SourceArt/Meshy/Swampling/T_Swampling.png" "$PROJECT_DIR/SourceArt/Generated/Textures/T_SpearSprite.png" 256 2>&1 \
	| grep "\[creature_sprite\]" || { echo "creature_sprite FAILED"; exit 1; }
python3 "$PROJECT_DIR/tools/art/tree_atlas.py" "$CARDS" "$PROJECT_DIR/SourceArt/Generated/Textures/T_TreeCards.png"
python3 "$PROJECT_DIR/tools/art/tree_atlas.py" --clumps "$CLUMPS" "$PROJECT_DIR/SourceArt/Generated/Textures/T_TreeClumps.png"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/build-content.log"
mkdir -p "$(dirname "$LOG")"
# Full editor (editor subsystems + material compiler need it), on a private virtual display (xvfb-run) and
# rendering offscreen, so nothing ever appears on the user's screen. Starts on the engine's empty Entry map
# so the Lake map is free to be rebuilt.
env -u WAYLAND_DISPLAY xvfb-run -a "$EDITOR_CMD" "$UPROJECT" /Engine/Maps/Entry \
	-ExecutePythonScript="$PROJECT_DIR/tools/art/build_content.py" \
	-RenderOffscreen -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput >"$LOG" 2>&1 || true
grep -E "\[build_content\]|Error|LogLakeWorld" "$LOG" | grep -v "^.*Display: .*warning" | tail -40
grep -q "\[build_content\] DONE" "$LOG" || { echo "build-content FAILED (log: $LOG)"; exit 1; }
echo "Content built (log: $LOG)"

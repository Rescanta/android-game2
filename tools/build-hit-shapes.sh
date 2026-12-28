#!/usr/bin/env bash
# Where bullets hit the 3D models (Enemy/CreatureShape.h): measured from the models again into Enemy/CreatureShapes.inl.
# Needed after a model was imported anew (tools/build-models.sh); test Enemy.HitShape says so. Headless.
set -euo pipefail
source "$(dirname "$0")/env.sh"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
"$EDITOR_CMD" "$UPROJECT" -writehitshapes -nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput \
	-ExecCmds="Automation RunTests AndroidGame2.Enemy.HitShape; Quit" -TestExit="Automation Test Queue Empty" 2>&1 | grep "LogTemp: Display: HitShape"

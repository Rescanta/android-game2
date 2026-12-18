#!/usr/bin/env bash
# Build, then run the project's automation tests headless (no window: -nullrhi -unattended).
#   tools/test.sh [TestFilter]   (default: the project's own tests, "AndroidGame2.")
set -euo pipefail
source "$(dirname "$0")/env.sh"
FILTER="${1:-$PROJECT_NAME.}"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/tests.log"
mkdir -p "$(dirname "$LOG")"
"$EDITOR_CMD" "$UPROJECT" -nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput \
	-ExecCmds="Automation RunTests $FILTER; Quit" -TestExit="Automation Test Queue Empty" \
	>"$LOG" 2>&1 || true
grep -E "Test Completed\. Result=|TEST COMPLETE" "$LOG" | sed -E "s/^.*(Display: )?(Test Completed)/\2/" || true
passed=$(grep -c "Test Completed. Result={Success}" "$LOG" || true)
failed=$(grep -cE "Test Completed. Result=\{(Fail|Error)" "$LOG" || true)
echo "Tests: $passed passed, $failed failed (log: $LOG)"
[ "$failed" -eq 0 ] && [ "$passed" -gt 0 ]

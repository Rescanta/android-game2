#!/usr/bin/env bash
# Build, then run the project's automation tests headless (no window: -nullrhi -unattended).
#   tools/test.sh [TestFilter]   (default: the project's own tests, "AndroidGame2.")
set -euo pipefail
source "$(dirname "$0")/env.sh"
FILTER="${1:-$PROJECT_NAME.}"
"$PROJECT_DIR/tools/build-editor.sh" >/dev/null
LOG="$PROJECT_DIR/Saved/Logs/tests.log"
mkdir -p "$(dirname "$LOG")"
# (LogHttpConnection: the editor's own web server on port 8000 logs an error whenever something else on the PC drops a
# connection to it, and an error logged while a test runs fails that test.)
"$EDITOR_CMD" "$UPROJECT" -LogCmds="LogHttpConnection off, LogHttpConnectionResponseWriteContext off" -nullrhi -unattended -nopause -nosplash -nosound -stdout -FullStdOutLogOutput \
	-ExecCmds="Automation RunTests $FILTER; Quit" -TestExit="Automation Test Queue Empty" \
	>"$LOG" 2>&1 || true
grep -E "Test Completed\. Result=|TEST COMPLETE" "$LOG" | sed -E "s/^.*(Display: )?(Test Completed)/\2/" || true
passed=$(grep -c "Test Completed. Result={Success}" "$LOG" || true)
failed=$(grep -cE "Test Completed. Result=\{(Fail|Error)" "$LOG" || true)
echo "Tests: $passed passed, $failed failed (log: $LOG)"
# A crash ends the run early without any test "failing": every test that was found must also have finished.
found=$(grep -oE "Found [0-9]+ automation tests" "$LOG" | grep -oE "[0-9]+" | head -1 || true)
if [ "${found:-0}" -ne $((passed + failed)) ]; then
	echo "Tests: only $((passed + failed)) of ${found:-0} finished, the run crashed in: $(grep "Test Started" "$LOG" | tail -1 | sed -E 's/.*Path=//')"
	exit 1
fi
[ "$failed" -eq 0 ] && [ "$passed" -gt 0 ]

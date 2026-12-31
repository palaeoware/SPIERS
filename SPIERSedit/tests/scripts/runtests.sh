#!/bin/bash
#------------------------------------------------------------------------------------------------
# Runs tst_editcore once and prints what failed.
#
# Usage: runtests.sh NAME [tst_editcore arguments...]
#   NAME   names the result files: $SPIERS_BUILD_DIR/logs/NAME-<Suite>.txt, one per suite
#   any other arguments go to tst_editcore: --suite Editing, --benchmarks, a test function name,
#   -iterations 10, ...
#
# Environment variables of the tests themselves pass through, for example:
#   SPIERS_CACHE_COMPRESSION=1 runtests.sh cc
#   SPIERS_TEST_WRITE_DELAY_MS=20 SPIERS_TEST_CACHE_MB=0 runtests.sh slow
#   SPIERS_STRESS_ROUNDS=10 runtests.sh soak --suite Concurrency
#   SPIERS_REALDATA_DIR=D:/datasets QTEST_FUNCTION_TIMEOUT=3600000 runtests.sh real --suite RealData
#
# Prints "exit=N" (0: every test passed; otherwise the number of failures, or 3 if the program
# called exit()), then the FAIL, XPASS and SKIP lines with their details and each suite's totals.
# SPIERS_TEST_TIMEOUT (seconds, default 1500) stops a run that hangs, if `timeout` is available.
#------------------------------------------------------------------------------------------------

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

if [ $# -lt 1 ]; then
    echo "usage: runtests.sh NAME [tst_editcore arguments...]"
    exit 2
fi
NAME=$1
shift

LOGS="$SPIERS_BUILD_DIR/logs"
mkdir -p "$LOGS"
rm -f "$LOGS/$NAME"-*.txt

EXE="$EDITCORE_BIN/$(spiers_exe tst_editcore)"
if [ ! -x "$EXE" ]; then
    echo "no test program at $EXE: run build.sh first"
    exit 2
fi

OUT="$LOGS/$NAME.txt"
if [ "$SPIERS_WINDOWS" = 1 ]; then
    OUT="$(cygpath -w "$OUT")"
fi

cd "$EDITCORE_BIN" || exit 2
if command -v timeout > /dev/null 2>&1; then
    timeout "${SPIERS_TEST_TIMEOUT:-1500}" "$EXE" "$@" -o "$OUT,txt"
else
    "$EXE" "$@" -o "$OUT,txt"
fi
RC=$?
echo "exit=$RC"
for file in "$LOGS/$NAME"-*.txt; do
    [ -f "$file" ] || continue
    grep -E "^(FAIL|XPASS|SKIP|Totals)|^   (Actual|Expected)|^   Loc:|returned FALSE|Compared" "$file" | head -40
done
exit $RC

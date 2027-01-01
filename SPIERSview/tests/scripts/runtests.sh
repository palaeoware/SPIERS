#!/bin/bash
#------------------------------------------------------------------------------------------------
# Runs the SPIERSview test programs once.
#
# Usage: runtests.sh NAME [viewcore|unit|all] [tst_viewcore arguments]
#   NAME      names the log files: $SPIERS_BUILD_DIR/logs/NAME-*.txt
#   viewcore  tst_viewcore only; further arguments go to it (a row: scenario:open_shapes)
#   unit      tst_surfacing, tst_surfacepatches, tst_sliceupdates, tst_spvfilecheck and tst_projectunit
#   all       both (default)
#
# Prints "viewcore=N" and "unit=N" (0 is success), the FAIL lines with their details, and the
# totals. tst_viewcore opens real windows (it needs OpenGL 4.1): leave the machine alone meanwhile.
# Environment: SPIERS_UPDATE_GOLDEN=1, SPIERS_TEST_KEEP_FILES=1 (see tests/viewcore/tst_viewcore.h).
#------------------------------------------------------------------------------------------------

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

NAME=${1:-run}
shift
WHAT=all
case "$1" in
    viewcore|unit|all) WHAT=$1; shift ;;
esac

LOGS="$SPIERS_BUILD_DIR/logs"
mkdir -p "$LOGS"
TIMEOUT=${SPIERS_TEST_TIMEOUT:-1500}
RC=0

# Prints a result file's failures and totals
report()
{
    grep -E -A4 "^FAIL!" "$1" | grep -E "FAIL!|expected|actual|Loc:" | head -40
    grep -E "^Totals" "$1"
}

if [ "$WHAT" = viewcore ] || [ "$WHAT" = all ]; then
    OUT="$LOGS/$NAME-viewcore.txt"
    rm -f "$OUT"
    (cd "$VIEWCORE_BIN" && timeout "$TIMEOUT" ./tst_viewcore "$@" -o "$(cygpath -m "$OUT" 2>/dev/null || echo "$OUT"),txt" > "$LOGS/$NAME-viewcore-console.txt" 2>&1)
    rc=$?
    echo "viewcore=$rc"
    [ -f "$OUT" ] && report "$OUT"
    [ $rc = 0 ] || RC=1
fi

if [ "$WHAT" = unit ] || [ "$WHAT" = all ]; then
    unitrc=0
    for test in $VIEW_UNIT_TESTS; do
        OUT="$LOGS/$NAME-$test.txt"
        rm -f "$OUT"
        (cd "$VIEW_TESTS_BUILD/$test/bin" && timeout "$TIMEOUT" ./tst_$test -o "$(cygpath -m "$OUT" 2>/dev/null || echo "$OUT"),txt" > /dev/null 2>&1)
        rc=$?
        [ -f "$OUT" ] && report "$OUT" | sed "s/^Totals/tst_$test: Totals/"
        [ $rc = 0 ] || unitrc=1
    done
    echo "unit=$unitrc"
    [ $unitrc = 0 ] || RC=1
fi
exit $RC

#!/bin/bash
#------------------------------------------------------------------------------------------------
# Builds the SPIERSview test programs and/or the application in shadow build folders.
#
# Usage: build.sh [tests|app|all] [--qmake]
#   tests    every program of SPIERSview/tests/tests.pro, in $SPIERS_BUILD_DIR/viewtests (default)
#   app      SPIERSview64 (release), in $SPIERS_BUILD_DIR/view
#   all      both
#   --qmake  run qmake again first (needed after adding, removing or renaming files);
#            qmake also runs when the folder has no Makefile yet
#
# Prints "build-viewtests=N" / "build-viewapp=N" (0 is success) and the first compile errors.
# Full logs: $SPIERS_BUILD_DIR/logs/build-view*.log. Settings: see common.sh.
#------------------------------------------------------------------------------------------------

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

WHAT=tests
RUN_QMAKE=0
for arg in "$@"; do
    case "$arg" in
        tests|app|all) WHAT=$arg ;;
        --qmake) RUN_QMAKE=1 ;;
        *) echo "unknown argument: $arg"; exit 2 ;;
    esac
done

mkdir -p "$SPIERS_BUILD_DIR/logs"

# build_one NAME FOLDER PRO_FILE [make targets...]
build_one()
{
    local name=$1 folder=$2 pro=$3
    shift 3
    local log="$SPIERS_BUILD_DIR/logs/build-$name.log"
    mkdir -p "$folder"
    (
        cd "$folder" || exit 1
        if [ "$RUN_QMAKE" = 1 ] || [ ! -f Makefile ]; then
            if [ "$SPIERS_WINDOWS" = 1 ]; then
                spiers_build_cmd qmake "$(cygpath -w "$pro")" CONFIG+=release || exit 1
            else
                "$SPIERS_QMAKE" "$pro" CONFIG+=release || exit 1
            fi
        fi
        spiers_make "$@"
    ) > "$log" 2>&1
    local rc=$?
    echo "build-$name=$rc"
    grep -E ": (fatal )?error|Invalid signal/slot" "$log" | sort -u | head -20
    return $rc
}

RC=0
if [ "$WHAT" = tests ] || [ "$WHAT" = all ]; then
    build_one viewtests "$VIEW_TESTS_BUILD" "$SPIERS_ROOT/SPIERSview/tests/tests.pro" || RC=1
fi
if [ "$WHAT" = app ] || [ "$WHAT" = all ]; then
    build_one viewapp "$VIEW_APP_BUILD" "$SPIERS_ROOT/SPIERSview/SPIERSview.pro" release || RC=1
fi
exit $RC

#!/bin/bash
#------------------------------------------------------------------------------------------------
# Builds the SPIERSedit test programs and/or the application in shadow build folders.
#
# Usage: build.sh [tests|app|all] [--qmake] [--hiding-warnings]
#   tests              tst_projectunit and tst_editcore, in $SPIERS_BUILD_DIR/tests (default)
#   app                SPIERSedit64 (release), in $SPIERS_BUILD_DIR/edit
#   all                both
#   --qmake            run qmake again first (needed after adding, removing or renaming files);
#                      qmake also runs when the folder has no Makefile yet
#   --hiding-warnings  MSVC only: turn on the warnings for a name hiding another (C4456-C4459)
#                      and touch the files changed since HEAD so they recompile with them
#
# Prints "build-tests=N" / "build-app=N" (0 is success) and the first compile errors.
# Full logs: $SPIERS_BUILD_DIR/logs/build-*.log. Settings: see common.sh.
#------------------------------------------------------------------------------------------------

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

WHAT=tests
RUN_QMAKE=0
for arg in "$@"; do
    case "$arg" in
        tests|app|all) WHAT=$arg ;;
        --qmake) RUN_QMAKE=1 ;;
        --hiding-warnings)
            export _CL_="/w14456 /w14457 /w14458 /w14459"
            (cd "$SPIERS_ROOT" && { git diff --name-only HEAD; git ls-files --others --exclude-standard; } \
                | grep -E "^SPIERSedit/.*\.(cpp|h)$" | while read -r file; do touch "$file"; done) ;;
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
                spiers_build_cmd qmake "$(cygpath -w "$pro")" || exit 1
            else
                "$SPIERS_QMAKE" "$pro" || exit 1
            fi
        fi
        spiers_make "$@"
    ) > "$log" 2>&1
    local rc=$?
    echo "build-$name=$rc"
    grep -E ": (fatal )?error|warning C445[6-9]|Invalid signal/slot" "$log" | sort -u | head -20
    return $rc
}

RC=0
if [ "$WHAT" = tests ] || [ "$WHAT" = all ]; then
    build_one tests "$TESTS_BUILD" "$SPIERS_ROOT/SPIERSedit/tests/tests.pro" || RC=1
fi
if [ "$WHAT" = app ] || [ "$WHAT" = all ]; then
    build_one app "$APP_BUILD" "$SPIERS_ROOT/SPIERSedit/SPIERSedit.pro" release || RC=1
fi
exit $RC

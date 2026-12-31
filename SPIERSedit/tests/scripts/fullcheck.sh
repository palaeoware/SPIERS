#!/bin/bash
#------------------------------------------------------------------------------------------------
# The full check of .claude/rules/spiersedit-testing.md: run it after every change, and commit
# only when everything passes. Takes about 15 minutes on an 16-thread machine.
#
# Usage: fullcheck.sh NAME [--qmake]
#   NAME     names the logs and result files in $SPIERS_BUILD_DIR/logs (for example a short
#            word for the change being checked)
#   --qmake  run qmake again first (after adding, removing or renaming files)
#
# Steps, each printing one summary line (0 is success):
#   build-tests    builds tst_projectunit and tst_editcore
#   guard          no project lookup (requireProject(), currentProject()) outside gui/
#   slots          every on_<object>_<signal>() slot names an object in a form (needs Python 3)
#   unit           tst_projectunit
#   NAME1, NAME2   tst_editcore twice (catches order and timing effects)
#   NAMEcc         tst_editcore with SPIERS_CACHE_COMPRESSION=1
#   NAMEslow       tst_editcore with every slice write slowed and a one-slice cache
#   NAMEsoak       the Concurrency suite with SPIERS_STRESS_ROUNDS=10
#   build-app      builds the application (release)
#   benchmarks     the Benchmarks suite twice: msecs per iteration of each benchmark, in order
#   eol            changed files that are not LF (must list nothing)
# Set SPIERS_SKIP_BENCHMARKS=1 to leave the benchmarks out. Settings: see common.sh.
#
# A clean run shows build-tests=0, guard=0, slots=0, unit=0, five exit=0 lines, build-app=0 and eol=0,
# with no FAIL lines. Golden files must not change: `git status` afterwards shows only your edits.
#------------------------------------------------------------------------------------------------

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

if [ $# -lt 1 ]; then
    echo "usage: fullcheck.sh NAME [--qmake]"
    exit 2
fi
NAME=$1
shift
LOGS="$SPIERS_BUILD_DIR/logs"
mkdir -p "$LOGS"
FAILED=0

# 1. Build the test programs
"$SCRIPTS_DIR/build.sh" tests "$@" || exit 1

# 2. Pass the project in: no lookup outside gui/ (projectmanager's own definitions excepted)
LOOKUPS=$(cd "$SPIERS_ROOT/SPIERSedit/src" && grep -rn "requireProject()\|currentProject()" app io processing undo ml project \
    | grep -v ":[0-9]*: *\(//\|\*\)" | grep -v "^project/projectmanager\.\(h\|cpp\):")
if [ -n "$LOOKUPS" ]; then
    echo "guard=1"
    echo "$LOOKUPS" | head
    FAILED=1
else
    echo "guard=0"
fi

# 2b. Every automatic slot on_<object>_<signal>() still names an object in a form (a renamed object
# disconnects its slot silently)
SLOTS=$("$SPIERS_PYTHON" "$SPIERS_ROOT/tools/refactor/check_slot_names.py" "$SPIERS_ROOT/SPIERSedit/src" "$SPIERS_ROOT/SPIERSedit/ui" 2>&1)
SLOTS_RC=$?
echo "slots=$SLOTS_RC"
if [ $SLOTS_RC -ne 0 ]; then
    echo "$SLOTS" | grep -v "^note:"
    FAILED=1
fi

# 3. Unit tests
(
    cd "$UNIT_BIN" || exit 2
    UNIT_OUT="$LOGS/$NAME-unit.txt"
    [ "$SPIERS_WINDOWS" = 1 ] && UNIT_OUT="$(cygpath -w "$UNIT_OUT")"
    "./$(spiers_exe tst_projectunit)" -o "$UNIT_OUT,txt"
    RC=$?
    echo "unit=$RC"
    grep -E "^FAIL|^XPASS|^Totals" "$LOGS/$NAME-unit.txt"
    exit $RC
) || FAILED=1

# 4. tst_editcore under every condition. Only failures and the exit codes are shown.
run_suite()
{
    "$SCRIPTS_DIR/runtests.sh" "$@" 2>&1 | grep -E "^FAIL|^XPASS|^exit|returned FALSE|^   (Actual|Expected)|^   Loc:" | cut -c1-200
    return "${PIPESTATUS[0]}"
}
run_suite "${NAME}1" || FAILED=1
run_suite "${NAME}2" || FAILED=1
SPIERS_CACHE_COMPRESSION=1 run_suite "${NAME}cc" || FAILED=1
SPIERS_TEST_WRITE_DELAY_MS=20 SPIERS_TEST_CACHE_MB=0 run_suite "${NAME}slow" || FAILED=1
SPIERS_STRESS_ROUNDS=10 run_suite "${NAME}soak" --suite Concurrency || FAILED=1

# 5. The application itself
"$SCRIPTS_DIR/build.sh" app "$@" || FAILED=1

# 6. Benchmarks: compare with an earlier run on the same machine; they swing with its load
if [ "$SPIERS_SKIP_BENCHMARKS" != 1 ]; then
    for round in 1 2; do
        "$SCRIPTS_DIR/runtests.sh" "${NAME}bench$round" --suite Benchmarks -iterations 20 > /dev/null 2>&1
        printf "benchmarks%s: " "$round"
        grep -o "[0-9.]* msecs per" "$LOGS/${NAME}bench$round-Benchmarks.txt" | cut -d' ' -f1 | tr '\n' ' '
        echo
    done
fi

# 7. Line ends of the files changed since HEAD (and new ones): every source is LF. With
# core.autocrlf=true git converts CRLF on commit, so the working copy is not checked.
NOT_LF=""
if [ "$(cd "$SPIERS_ROOT" && git config --get core.autocrlf)" != true ]; then
    NOT_LF=$(cd "$SPIERS_ROOT" && { git diff --name-only HEAD; git ls-files --others --exclude-standard; } | sort -u \
        | while read -r file; do
              [ -f "$file" ] && [ "$(tr -cd '\r' < "$file" | wc -c)" -gt 0 ] && echo "$file"
          done)
fi
if [ -n "$NOT_LF" ]; then
    echo "eol=1"
    echo "$NOT_LF"
    FAILED=1
else
    echo "eol=0"
fi

exit $FAILED

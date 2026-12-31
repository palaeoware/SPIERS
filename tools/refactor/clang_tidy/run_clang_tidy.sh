#!/bin/bash
#------------------------------------------------------------------------------------------------
# Runs clang-tidy's naming check over source files in parallel and saves its suggested fixes, one
# YAML file per source file, for merge_fixes.py. Changes no source file.
#
# Usage: run_clang_tidy.sh DB_DIR FIXES_DIR PATH...
#   DB_DIR     folder holding compile_commands.json (make_compile_commands.py)
#   FIXES_DIR  where the YAML files go (emptied first)
#   PATH       .cpp files or folders of them; headers are checked through the files that include them
#
# Prints how many files have suggestions. If clang-tidy fails on any file (not found, or the file does
# not compile with the database's options), it says so, shows the first log and exits 1: a failed run
# also saves no suggestions and would otherwise look like a clean one. Logs: FIXES_DIR/logs.
#
# Environment:
#   CLANG_TIDY           clang-tidy to run [Windows: the one installed with Visual Studio 2022's
#                        C++ Clang tools; elsewhere clang-tidy on PATH]
#   TIDY_HEADER_FILTER   regular expression of the headers to check as well [SPIERS[a-z]*.src];
#                        on Windows it must match backslash paths, hence '.' rather than '/'
#   TIDY_CONFIG          the configuration [naming.clang-tidy beside this script]
#   SPIERS_JOBS and the Windows settings of SPIERSedit/tests/scripts/common.sh (vcvars64.bat is
#   called first on Windows, so clang-cl finds the MSVC headers)
#------------------------------------------------------------------------------------------------

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$HERE/../../../SPIERSedit/tests/scripts/common.sh"

if [ $# -lt 3 ]; then
    echo "usage: run_clang_tidy.sh DB_DIR FIXES_DIR PATH..."
    exit 2
fi
DB_DIR=$1
FIXES_DIR=$2
shift 2

if [ -z "$CLANG_TIDY" ]; then
    if [ "$SPIERS_WINDOWS" = 1 ]; then
        CLANG_TIDY="C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/Llvm/x64/bin/clang-tidy.exe"
    else
        CLANG_TIDY=clang-tidy
    fi
fi
TIDY_HEADER_FILTER="${TIDY_HEADER_FILTER:-SPIERS[a-z]*.src}"
TIDY_CONFIG="${TIDY_CONFIG:-$HERE/naming.clang-tidy}"

rm -rf "$FIXES_DIR"
mkdir -p "$FIXES_DIR/logs"
export CLANG_TIDY TIDY_HEADER_FILTER TIDY_CONFIG DB_DIR FIXES_DIR

tidy_one()
{
    local file=$1
    local name
    name="$(echo "$file" | tr '/\\:' '___')"
    if [ "$SPIERS_WINDOWS" = 1 ]; then
        spiers_build_cmd "$(cygpath -w "$CLANG_TIDY")" -p "$(cygpath -w "$DB_DIR")" \
            --config-file="$(cygpath -w "$TIDY_CONFIG")" --header-filter="$TIDY_HEADER_FILTER" \
            --export-fixes="$(cygpath -w "$FIXES_DIR/$name.yaml")" "$(cygpath -w "$file")"
    else
        "$CLANG_TIDY" -p "$DB_DIR" --config-file="$TIDY_CONFIG" --header-filter="$TIDY_HEADER_FILTER" \
            --export-fixes="$FIXES_DIR/$name.yaml" "$file"
    fi > "$FIXES_DIR/logs/$name.log" 2>&1
    local rc=$?
    if [ $rc -ne 0 ]; then
        echo "FAILED $rc $file"
    else
        echo "ok $file"
    fi
}
export -f tidy_one spiers_build_cmd
export SCRIPTS_DIR SPIERS_WINDOWS

FILES=$(for path in "$@"; do
    if [ -d "$path" ]; then find "$path" -name "*.cpp"; else echo "$path"; fi
done | sort -u)
COUNT=$(echo "$FILES" | grep -c .)
echo "$COUNT files, $SPIERS_JOBS at a time"
echo "$FILES" | xargs -P "$SPIERS_JOBS" -I{} bash -c 'tidy_one "$1"' _ {} > "$FIXES_DIR/logs/results.txt"
echo "fixes in $FIXES_DIR: $(ls "$FIXES_DIR" | grep -c yaml) files with suggestions"
# A clang-tidy that cannot run or cannot compile a file also saves no fixes: say so, never report "0" quietly
FAILED=$(grep -c "^FAILED" "$FIXES_DIR/logs/results.txt")
if [ "$FAILED" -gt 0 ]; then
    echo "clang-tidy FAILED on $FAILED of $COUNT files (their suggestions are missing); logs in $FIXES_DIR/logs. First:"
    FIRST=$(grep -m1 "^FAILED" "$FIXES_DIR/logs/results.txt" | cut -d' ' -f3-)
    echo "== $FIRST"
    tail -15 "$FIXES_DIR/logs/$(echo "$FIRST" | tr '/\\:' '___').log"
    exit 1
fi

#!/bin/bash
#------------------------------------------------------------------------------------------------
# Shared settings for the SPIERSedit test scripts. Sourced by build.sh, runtests.sh and
# fullcheck.sh; not run on its own.
#
# Everything can be overridden from the environment (defaults in brackets):
#   SPIERS_BUILD_DIR  shadow build folder, outside the source tree [$HOME/spiers-build]
#                     tests are built in $SPIERS_BUILD_DIR/tests, the application in .../edit
#   SPIERS_JOBS       parallel compile jobs [number of processors]
#   QTDIR             Qt kit folder, the one holding bin/qmake [qmake found on PATH]
#   SPIERS_QMAKE      qmake to run on Linux and macOS [QTDIR/bin/qmake, else qmake6 or qmake on PATH;
#                     Ubuntu's qt6-base-dev installs Qt 6's as qmake6]
#   SPIERS_PYTHON     Python 3 for the slot check [python on Windows, python3 elsewhere]
# Windows (Git Bash) only, passed on to qtenv.bat:
#   SPIERS_VCVARS     vcvars64.bat of Visual Studio [VS 2022 Community]
#   SPIERS_JOM_DIR    folder holding jom.exe [C:/Qt/Tools/QtCreator/bin/jom]; nmake if missing
#   OPENCV_DIR        OpenCV folder (holding build/) [C:/opencv/opencv]
#------------------------------------------------------------------------------------------------

SCRIPTS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SPIERS_ROOT="$(cd "$SCRIPTS_DIR/../../.." && pwd)"
SPIERS_BUILD_DIR="${SPIERS_BUILD_DIR:-$HOME/spiers-build}"
TESTS_BUILD="$SPIERS_BUILD_DIR/tests"
APP_BUILD="$SPIERS_BUILD_DIR/edit"
EDITCORE_BIN="$TESTS_BUILD/editcore/bin"
UNIT_BIN="$TESTS_BUILD/projectunit/bin"

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) SPIERS_WINDOWS=1 ;;
    *) SPIERS_WINDOWS=0 ;;
esac

# Python 3 for the checks in tools/refactor (python on Windows, python3 elsewhere)
if [ -z "$SPIERS_PYTHON" ]; then
    if [ "$SPIERS_WINDOWS" = 1 ]; then SPIERS_PYTHON=python; else SPIERS_PYTHON=python3; fi
fi

if [ -z "$SPIERS_JOBS" ]; then
    SPIERS_JOBS="$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"
fi

if [ "$SPIERS_WINDOWS" = 1 ]; then
    export OPENCV_DIR="${OPENCV_DIR:-C:/opencv/opencv}"
    export QTDIR="${QTDIR:-C:/Qt/6.12.1/msvc2022_64}"
    # The test programs need the Qt and OpenCV DLLs on PATH
    PATH="$(cygpath -u "$QTDIR")/bin:$(cygpath -u "$OPENCV_DIR")/build/x64/vc16/bin:$PATH"
    export PATH
elif [ -n "$QTDIR" ]; then
    PATH="$QTDIR/bin:$PATH"
    export PATH
fi
if [ "$SPIERS_WINDOWS" != 1 ] && [ -z "$SPIERS_QMAKE" ]; then
    if [ -n "$QTDIR" ] && [ -x "$QTDIR/bin/qmake" ]; then
        SPIERS_QMAKE="$QTDIR/bin/qmake"
    else
        SPIERS_QMAKE="$(command -v qmake6 || command -v qmake || echo qmake)"
    fi
fi

# Run a build command (qmake, jom, make) with the compiler set up: on Windows through
# qtenv.bat, which calls vcvars64.bat first.
spiers_build_cmd()
{
    if [ "$SPIERS_WINDOWS" = 1 ]; then
        cmd //c "$(cygpath -w "$SCRIPTS_DIR/qtenv.bat")" "$@"
    else
        "$@"
    fi
}

# The make tool: jom (or nmake) on Windows, make elsewhere.
spiers_make()
{
    if [ "$SPIERS_WINDOWS" = 1 ]; then
        spiers_build_cmd spiersmake "$SPIERS_JOBS" "$@"
    else
        make -j "$SPIERS_JOBS" "$@"
    fi
}

spiers_exe()
{
    if [ "$SPIERS_WINDOWS" = 1 ]; then echo "$1.exe"; else echo "$1"; fi
}

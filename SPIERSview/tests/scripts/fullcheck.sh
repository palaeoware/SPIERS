#!/bin/bash
#------------------------------------------------------------------------------------------------
# The full check of a SPIERSview change: build the test programs and the application, run the
# unit tests, tst_viewcore twice (order and timing effects), check that only gui/ looks the
# project up, and check line ends.
#
# Usage: fullcheck.sh NAME [--qmake]
# A clean run prints build-viewtests=0, unit=0, viewcore=0 twice, build-viewapp=0, guard=0, glguard=0, windowguard=0 and eol=0.
# Afterwards `git status` must show only your own edits: a changed golden file is a failure too.
#------------------------------------------------------------------------------------------------

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

NAME=${1:-check}
QMAKE_ARG=""
[ "$2" = "--qmake" ] && QMAKE_ARG="--qmake"
S="$VIEW_SCRIPTS_DIR"
RC=0

"$S/build.sh" tests $QMAKE_ARG || exit 1
"$S/runtests.sh" "$NAME" unit || RC=1
"$S/runtests.sh" "${NAME}1" viewcore || RC=1
"$S/runtests.sh" "${NAME}2" viewcore || RC=1
"$S/build.sh" app $QMAKE_ARG || RC=1

# Pass the project in: code outside gui/ takes a Project & and never looks the project up
# (projectmanager.h defines the lookup; comments are skipped)
GUARD=$(cd "$SPIERS_ROOT/SPIERSview/src" && grep -rn "requireProject()\|ProjectManager::current()" app io project surfacing \
    | grep -v ":[0-9]*: *\(//\|\*\)" | grep -v "^project/projectmanager\.\(h\|cpp\):")
if [ -n "$GUARD" ]; then
    echo "guard=1"
    echo "$GUARD"
    RC=1
else
    echo "guard=0"
fi

# The model needs no OpenGL context: only the view (gui/) touches the graphics card (SurfaceUploads)
GLGUARD=$(cd "$SPIERS_ROOT/SPIERSview/src" && grep -rn "QOpenGL\|QtOpenGL\|makeCurrent\|GLfloat\|GLuint" io project surfacing \
    | grep -v ":[0-9]*: *\(//\|\*\)")
if [ -n "$GLGUARD" ]; then
    echo "glguard=1"
    echo "$GLGUARD"
    RC=1
else
    echo "glguard=0"
fi

# The model does not reach the window: progress, questions, failures and refreshes go through WorkProgress,
# failurereport and ProjectListener. One exception until it is decided: the VAXML download's bar (NetModule
# in SPIERScommon takes a QProgressBar).
WINGUARD=$(cd "$SPIERS_ROOT/SPIERSview/src" && grep -rn "mainWindow\|QMessageBox\|processEvents\|ui_mainwindow\|#include \"gui/" io project surfacing \
    | grep -v ":[0-9]*: *\(//\|\*\)" \
    | grep -v "^io/vaxml\.cpp:[0-9]*:\(.*ProgBarSpecific\|#include \"gui/mainwindow/mainwindow\.h\"\|#include \"ui_mainwindow\.h\"\)")
if [ -n "$WINGUARD" ]; then
    echo "windowguard=1"
    echo "$WINGUARD"
    RC=1
else
    echo "windowguard=0"
fi

# Line ends of the files changed since HEAD (and new ones): every source is LF. Test data keeps its
# bytes (SPIERSview/tests/data/.gitattributes), and with core.autocrlf=true git converts CRLF on commit.
NOT_LF=""
if [ "$(cd "$SPIERS_ROOT" && git config --get core.autocrlf)" != true ]; then
    NOT_LF=$(cd "$SPIERS_ROOT" && { git diff --name-only HEAD; git ls-files --others --exclude-standard; } | sort -u \
        | grep -v "^SPIERSview/tests/data/" | while read -r file; do
              [ -f "$file" ] && [ "$(tr -cd '\r' < "$file" | wc -c)" -gt 0 ] && echo "$file"
          done)
fi
if [ -n "$NOT_LF" ]; then
    echo "eol=1"
    echo "$NOT_LF"
    RC=1
else
    echo "eol=0"
fi
exit $RC

#!/bin/bash
#------------------------------------------------------------------------------------------------
# Shared settings for the SPIERSview test scripts. Sourced by build.sh, runtests.sh and
# fullcheck.sh; not run on its own.
#
# The compiler, Qt and build folder settings are SPIERSedit's (SPIERSedit/tests/scripts/common.sh,
# which lists what can be overridden: SPIERS_BUILD_DIR, SPIERS_JOBS, QTDIR, ...). SPIERSview's
# test programs are built in $SPIERS_BUILD_DIR/viewtests, the application in .../view.
#------------------------------------------------------------------------------------------------

VIEW_SCRIPTS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$VIEW_SCRIPTS_DIR/../../../SPIERSedit/tests/scripts/common.sh"

VIEW_TESTS_BUILD="$SPIERS_BUILD_DIR/viewtests"
VIEW_APP_BUILD="$SPIERS_BUILD_DIR/view"
VIEWCORE_BIN="$VIEW_TESTS_BUILD/viewcore/bin"
VIEW_UNIT_TESTS="surfacing surfacepatches sliceupdates spvfilecheck projectunit"

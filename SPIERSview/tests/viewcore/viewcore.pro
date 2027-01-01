#------------------------------------------------------------------------------------------------
# SPIERSview characterisation tests
#
# Builds every SPIERSview source (through spiersviewsources.pri, so exactly what the application
# builds, minus main.cpp) together with the test harness and scenarios.
#
# The test program's main() is in viewcoremain.cpp: no source here may share a file name with a
# SPIERSview or SPIERScommon source. The MSVC makefiles find a source by name in each source folder,
# so a second main.cpp could build src/app/main.cpp instead.
#------------------------------------------------------------------------------------------------

TARGET = tst_viewcore

TEMPLATE = app

QT += testlib

CONFIG += qt \
    console \
    testcase \
    no_testcase_installs \
    warn_on \
    thread \
    sdk_no_version_check

CONFIG -= app_bundle

UI_DIR += ui

DESTDIR += bin

MOC_DIR += build

OBJECTS_DIR += build

include(../../spiersviewsources.pri)

# Golden files are read from (and, with SPIERS_UPDATE_GOLDEN=1, written to) the source tree; the
# files opened come from tests/data
DEFINES += SPIERS_VIEW_GOLDEN_DIR=\\\"$$PWD/golden\\\" \
    SPIERS_VIEW_DATA_DIR=\\\"$$PWD/../data\\\"

INCLUDEPATH += $$PWD

HEADERS += \
    viewdialogresponder.h \
    viewgolden.h \
    viewscenarios.h \
    viewstatedump.h \
    tst_viewcore.h

SOURCES += \
    viewcoremain.cpp \
    viewdialogresponder.cpp \
    viewgolden.cpp \
    viewscenarios.cpp \
    viewstatedump.cpp \
    tst_viewcore.cpp

DISTFILES += \
    golden/*.txt

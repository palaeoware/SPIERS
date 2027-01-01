#------------------------------------------------------------------------------------------------
# SPIERSedit characterisation tests
#
# Builds every SPIERSedit source (through spierseditsources.pri, so exactly what the application
# builds, minus main.cpp) together with the test harness and suites.
#
# The test program's main() is in editcoremain.cpp: no source here may share a file name with a
# SPIERSedit source. The MSVC makefiles find a source by name in each source folder, so a second
# main.cpp can build src/app/main.cpp instead (the application, taking -o as a file to open).
#------------------------------------------------------------------------------------------------

TARGET = tst_editcore

TEMPLATE = app

QT += testlib gui-private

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

include(../../spierseditsources.pri)

# Golden files are read from (and, with SPIERS_UPDATE_GOLDEN=1, written to) the source tree
DEFINES += SPIERS_GOLDEN_DIR=\\\"$$PWD/golden\\\"

INCLUDEPATH += $$PWD

HEADERS += \
    editcoretests.h \
    exclusivefilelock.h \
    statedump.h \
    syntheticdataset.h \
    testharness.h

SOURCES += \
    editcoremain.cpp \
    exclusivefilelock.cpp \
    statedump.cpp \
    syntheticdataset.cpp \
    testharness.cpp \
    tst_benchmarks.cpp \
    tst_concurrency.cpp \
    tst_datasetcheck.cpp \
    tst_editing.cpp \
    tst_export.cpp \
    tst_failures.cpp \
    tst_generation.cpp \
    tst_livelink.cpp \
    tst_projectlifecycle.cpp \
    tst_realdata.cpp \
    tst_spefile.cpp

DISTFILES += \
    golden/*.txt

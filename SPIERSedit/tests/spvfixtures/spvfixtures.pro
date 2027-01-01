#------------------------------------------------------------------------------------------------
# make_spv_fixtures: writes the SPV files SPIERSview's tests open
#
# Builds small projects in memory, with masks and segments of known shapes, and writes them with
# SPIERSedit's own SPV writer (OutputModel and SliceComposer, as File > Export to SPIERSview does).
# The files are committed under SPIERSview/tests/data/spv; the tests read them as they are and
# never run this program. Run it only to add a fixture or when SPIERSedit's SPV output changes on
# purpose, then update SPIERSview's golden files in the same commit. See SPIERSview/tests/data/README.md.
#------------------------------------------------------------------------------------------------

TARGET = make_spv_fixtures

TEMPLATE = app

QT += core \
    concurrent \
    gui

CONFIG += qt \
    console \
    warn_on \
    thread \
    c++17 \
    sdk_no_version_check

CONFIG -= app_bundle

DESTDIR = bin

MOC_DIR = build

OBJECTS_DIR = build

INCLUDEPATH += $$PWD/../../src

# Where the files go when no folder is given on the command line
DEFINES += SPIERS_SPV_FIXTURES_DIR=\\\"$$PWD/../../../SPIERSview/tests/data/spv\\\"

HEADERS += \
    ../../src/app/appsettings.h \
    ../../src/app/failurereport.h \
    ../../src/app/guistate.h \
    ../../src/app/logging.h \
    ../../src/io/outputmodel.h \
    ../../src/io/slicecomposer.h \
    ../../src/io/spe/spedata.h \
    ../../src/io/spe/speformat.h \
    ../../src/processing/curveoutput.h \
    ../../src/project/composedslice.h \
    ../../src/project/curve.h \
    ../../src/project/mask.h \
    ../../src/project/outputobject.h \
    ../../src/project/pointlist.h \
    ../../src/project/project.h \
    ../../src/project/projectmanager.h \
    ../../src/project/segment.h \
    ../../src/project/slicecache.h \
    ../../src/project/slicewriter.h \
    ../../src/undo/projectundohistory.h

SOURCES += \
    ../../src/app/appsettings.cpp \
    ../../src/app/failurereport.cpp \
    ../../src/app/guistate.cpp \
    ../../src/app/logging.cpp \
    ../../src/io/outputmodel.cpp \
    ../../src/io/slicecomposer.cpp \
    ../../src/io/spe/speformat.cpp \
    ../../src/processing/curveoutput.cpp \
    ../../src/project/curve.cpp \
    ../../src/project/mask.cpp \
    ../../src/project/outputobject.cpp \
    ../../src/project/project.cpp \
    ../../src/project/projectmanager.cpp \
    ../../src/project/segment.cpp \
    ../../src/project/slicecache.cpp \
    ../../src/project/slicewriter.cpp \
    ../../src/undo/projectundohistory.cpp \
    spvfixturesmain.cpp

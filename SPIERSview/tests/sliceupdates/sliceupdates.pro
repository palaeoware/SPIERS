TARGET = tst_sliceupdates
TEMPLATE = app

QT = core concurrent testlib
QT -= gui widgets
CONFIG += qt console testcase no_testcase_installs warn_on thread c++17
CONFIG -= app_bundle

DESTDIR = bin
MOC_DIR = build
OBJECTS_DIR = build

INCLUDEPATH += $$PWD/../../src

HEADERS += ../../src/marchingcubestables.h \
    ../../src/meshdata.h \
    ../../src/slicesurfacer.h \
    ../../src/surfacepatches.h

SOURCES += ../../src/marchingcubestables.cpp \
    ../../src/slicesurfacer.cpp \
    ../../src/surfacepatches.cpp \
    tst_sliceupdates.cpp

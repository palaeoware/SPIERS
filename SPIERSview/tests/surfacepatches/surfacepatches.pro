TARGET = tst_surfacepatches
TEMPLATE = app

QT = core concurrent testlib
QT -= gui widgets
CONFIG += qt console testcase no_testcase_installs warn_on thread c++17
CONFIG -= app_bundle

DESTDIR = bin
MOC_DIR = build
OBJECTS_DIR = build

INCLUDEPATH += $$PWD/../../src

HEADERS += ../../src/surfacing/surfacelayout.h \
    ../../src/surfacing/surfacepatches.h

SOURCES += ../../src/surfacing/surfacelayout.cpp \
    ../../src/surfacing/surfacepatches.cpp \
    tst_surfacepatches.cpp

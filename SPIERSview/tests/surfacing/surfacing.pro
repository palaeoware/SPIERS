TARGET = tst_surfacing
TEMPLATE = app

QT = core concurrent testlib
QT -= gui widgets
CONFIG += qt console testcase no_testcase_installs warn_on thread c++17
CONFIG -= app_bundle

DESTDIR = bin
MOC_DIR = build
OBJECTS_DIR = build

INCLUDEPATH += $$PWD/../../src

HEADERS += ../../src/surfacing/slicesurfacer.h \
    ../../src/surfacing/marchingcubestables.h

SOURCES += ../../src/surfacing/slicesurfacer.cpp \
    ../../src/surfacing/marchingcubestables.cpp \
    tst_surfacing.cpp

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

HEADERS += ../../src/slicesurfacer.h \
    ../../src/marchingcubestables.h

SOURCES += ../../src/slicesurfacer.cpp \
    ../../src/marchingcubestables.cpp \
    tst_surfacing.cpp

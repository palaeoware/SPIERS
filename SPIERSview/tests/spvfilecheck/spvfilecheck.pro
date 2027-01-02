TARGET = tst_spvfilecheck
TEMPLATE = app

QT = core testlib
QT -= gui widgets
CONFIG += qt console testcase no_testcase_installs warn_on thread c++17
CONFIG -= app_bundle

DESTDIR = bin
MOC_DIR = build
OBJECTS_DIR = build

INCLUDEPATH += $$PWD/../../src

HEADERS += ../../src/io/filenameinside.h \
    ../../src/io/spvfilecheck.h

SOURCES += ../../src/io/filenameinside.cpp \
    ../../src/io/spvfilecheck.cpp \
    tst_spvfilecheck.cpp

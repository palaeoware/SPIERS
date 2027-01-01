TARGET = tst_projectunit
TEMPLATE = app

# Unit tests of Project and ProjectManager: no window, no OpenGL (about a second)
QT = core testlib
QT -= gui widgets
CONFIG += qt console testcase no_testcase_installs warn_on thread c++17
CONFIG -= app_bundle

DESTDIR = bin
MOC_DIR = build
OBJECTS_DIR = build

INCLUDEPATH += $$PWD/../../src

HEADERS += ../../src/project/project.h \
    ../../src/project/projectmanager.h

SOURCES += ../../src/project/project.cpp \
    ../../src/project/projectmanager.cpp \
    tst_projectunit.cpp

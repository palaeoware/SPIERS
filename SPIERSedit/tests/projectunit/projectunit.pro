#------------------------------------------------------------------------------------------------
# Unit tests for SPIERSedit's Project and ProjectManager classes
#------------------------------------------------------------------------------------------------

TARGET = tst_projectunit

TEMPLATE = app

QT += core \
    concurrent \
    gui \
    testlib



CONFIG += qt \
    console \
    testcase \
    no_testcase_installs \
    warn_on \
    thread \
    sdk_no_version_check

CONFIG -= app_bundle

DESTDIR += bin

MOC_DIR += build

OBJECTS_DIR += build

INCLUDEPATH += $$PWD/../../src

HEADERS += \
    ../../src/appsettings.h \
    ../../src/curve.h \
    ../../src/mask.h \
    ../../src/outputobject.h \
    ../../src/segment.h \
    ../../src/guistate.h \
    ../../src/project.h \
    ../../src/projectmanager.h \
    ../../src/pointlist.h \
    ../../src/projectundohistory.h \
    ../../src/slicecache.h \
    ../../src/slicewriter.h

SOURCES += \
    ../../src/appsettings.cpp \
    ../../src/curve.cpp \
    ../../src/mask.cpp \
    ../../src/outputobject.cpp \
    ../../src/segment.cpp \
    ../../src/guistate.cpp \
    ../../src/project.cpp \
    ../../src/projectmanager.cpp \
    ../../src/projectundohistory.cpp \
    ../../src/slicecache.cpp \
    ../../src/slicewriter.cpp \
    tst_projectunit.cpp

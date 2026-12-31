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
    ../../src/app/appsettings.h \
    ../../src/app/failurereport.h \
    ../../src/app/logging.h \
    ../../src/project/composedslice.h \
    ../../src/project/curve.h \
    ../../src/project/mask.h \
    ../../src/project/outputobject.h \
    ../../src/project/segment.h \
    ../../src/app/guistate.h \
    ../../src/project/project.h \
    ../../src/project/projectmanager.h \
    ../../src/project/pointlist.h \
    ../../src/io/spe/spedata.h \
    ../../src/io/spe/speformat.h \
    ../../src/undo/projectundohistory.h \
    ../../src/project/slicecache.h \
    ../../src/project/slicewriter.h

SOURCES += \
    ../../src/app/appsettings.cpp \
    ../../src/app/failurereport.cpp \
    ../../src/app/logging.cpp \
    ../../src/project/curve.cpp \
    ../../src/project/mask.cpp \
    ../../src/project/outputobject.cpp \
    ../../src/project/segment.cpp \
    ../../src/app/guistate.cpp \
    ../../src/project/project.cpp \
    ../../src/project/projectmanager.cpp \
    ../../src/undo/projectundohistory.cpp \
    ../../src/project/slicecache.cpp \
    ../../src/project/slicewriter.cpp \
    ../../src/io/spe/speformat.cpp \
    tst_projectunit.cpp

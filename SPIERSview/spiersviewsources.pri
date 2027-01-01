#------------------------------------------------------------------------------------------------
# SPIERSview shared sources
#
# Every source file, form and resource of SPIERSview except src/main.cpp. Included by SPIERSview.pro
# (the application) and by tests/viewcore/viewcore.pro (the Qt Test harness), so both build exactly the
# same code. Add new SPIERSview files here, not to the .pro.
#------------------------------------------------------------------------------------------------

QT += network \
    xml \
    gui \
    core \
    widgets \
    opengl \
    openglwidgets \
    concurrent

RESOURCES += $$PWD/view.qrc \
    $$PWD/../SPIERScommon/commonresources.qrc

# Load the SPIERS version number
include($$PWD/../version.pri)

# SPIERSview's folder (main.cpp includes ../SPIERScommon/src/... from it), its sources, and zlib's headers
INCLUDEPATH += $$PWD \
    $$PWD/src \
    $$PWD/src/zlib

SOURCES += \
    $$PWD/src/mainwindow.cpp \
    $$PWD/../SPIERScommon/src/customstyletheme.cpp \
    $$PWD/../SPIERScommon/src/colourswatchlabel.cpp \
    $$PWD/../SPIERScommon/src/themeselectorwidget.cpp \
    $$PWD/src/globals.cpp \
    $$PWD/src/meshfilters.cpp \
    $$PWD/src/positionclickhandler.cpp \
    $$PWD/src/scalegridoverlay.cpp \
    $$PWD/src/spvfilecheck.cpp \
    $$PWD/src/spvreader.cpp \
    $$PWD/src/livelink.cpp \
    $$PWD/src/svobject.cpp \
    $$PWD/src/spv.cpp \
    $$PWD/src/blenderbridge.cpp \
    $$PWD/src/compressedslice.cpp \
    $$PWD/src/fbxexporter.cpp \
    $$PWD/src/marchingcubes.cpp \
    $$PWD/src/marchingcubestables.cpp \
    $$PWD/src/slicesurfacer.cpp \
    $$PWD/src/surfacebuffers.cpp \
    $$PWD/src/surfacepatches.cpp \
    $$PWD/src/dataconnectivityfilter.cpp \
    $$PWD/src/objexporter.cpp \
    $$PWD/src/movetogroup.cpp \
    $$PWD/src/vaxml.cpp \
    $$PWD/src/quickhelpbox.cpp \
    $$PWD/src/aboutdialog.cpp \
    $$PWD/src/gl3widget.cpp \
    $$PWD/../SPIERScommon/src/netmodule.cpp \
    $$PWD/../SPIERScommon/src/linkchannel.cpp \
    $$PWD/../SPIERScommon/src/linkmessages.cpp \
    $$PWD/../SPIERScommon/src/updatedialog.cpp \
    $$PWD/../SPIERScommon/src/semanticversion.cpp \
    $$PWD/../SPIERScommon/src/prereleasecomponent.cpp \
    $$PWD/../SPIERScommon/src/crashdetector.cpp \
    $$PWD/src/vaxmlgroup.cpp \
    $$PWD/src/vaxmlobject.cpp \
    $$PWD/src/isosurface.cpp \
    $$PWD/src/scalarfieldlayer.cpp \
    $$PWD/src/fullscreenwindow.cpp \
    $$PWD/src/spvwriter.cpp \
    $$PWD/src/staticfunctions.cpp \
    $$PWD/src/settingsimpl.cpp \
    $$PWD/src/zlib/adler32.c \
    $$PWD/src/zlib/compress.c \
    $$PWD/src/zlib/crc32.c \
    $$PWD/src/zlib/deflate.c \
    $$PWD/src/zlib/infback.c \
    $$PWD/src/zlib/inffast.c \
    $$PWD/src/zlib/inflate.c \
    $$PWD/src/zlib/inftrees.c \
    $$PWD/src/zlib/trees.c \
    $$PWD/src/zlib/uncompr.c \
    $$PWD/src/zlib/zutil.c

HEADERS += \
    $$PWD/src/mainwindow.h \
    $$PWD/../SPIERScommon/src/customstyletheme.h \
    $$PWD/../SPIERScommon/src/colourswatchlabel.h \
    $$PWD/../SPIERScommon/src/themeselectorwidget.h \
    $$PWD/src/globals.h \
    $$PWD/src/meshdata.h \
    $$PWD/src/meshfilters.h \
    $$PWD/src/positionclickhandler.h \
    $$PWD/src/scalegridoverlay.h \
    $$PWD/src/spvfilecheck.h \
    $$PWD/src/spvreader.h \
    $$PWD/src/livelink.h \
    $$PWD/src/svobject.h \
    $$PWD/src/spv.h \
    $$PWD/src/blenderbridge.h \
    $$PWD/src/compressedslice.h \
    $$PWD/src/fbxexporter.h \
    $$PWD/src/marchingcubes.h \
    $$PWD/src/marchingcubestables.h \
    $$PWD/src/slicesurfacer.h \
    $$PWD/src/surfacebuffers.h \
    $$PWD/src/surfacepatches.h \
    $$PWD/src/dataconnectivityfilter.h \
    $$PWD/src/objexporter.h \
    $$PWD/src/movetogroup.h \
    $$PWD/src/vaxml.h \
    $$PWD/src/quickhelpbox.h \
    $$PWD/src/aboutdialog.h \
    $$PWD/src/gl3widget.h \
    $$PWD/src/main.h \
    $$PWD/../SPIERScommon/src/netmodule.h \
    $$PWD/../SPIERScommon/src/linkchannel.h \
    $$PWD/../SPIERScommon/src/linkmessages.h \
    $$PWD/../SPIERScommon/src/updatedialog.h \
    $$PWD/../SPIERScommon/src/semanticversion.h \
    $$PWD/../SPIERScommon/src/prereleasecomponent.h \
    $$PWD/../SPIERScommon/src/crashdetector.h \
    $$PWD/src/vaxmlgroup.h \
    $$PWD/src/vaxmlobject.h \
    $$PWD/src/isosurface.h \
    $$PWD/src/scalarfieldlayer.h \
    $$PWD/src/fullscreenwindow.h \
    $$PWD/src/spvwriter.h \
    $$PWD/src/staticfunctions.h \
    $$PWD/src/settingsimpl.h \
    $$PWD/src/zlib/crc32.h \
    $$PWD/src/zlib/deflate.h \
    $$PWD/src/zlib/gzguts.h \
    $$PWD/src/zlib/inffast.h \
    $$PWD/src/zlib/inffixed.h \
    $$PWD/src/zlib/inflate.h \
    $$PWD/src/zlib/inftrees.h \
    $$PWD/src/zlib/trees.h \
    $$PWD/src/zlib/zconf.h \
    $$PWD/src/zlib/zlib.h \
    $$PWD/src/zlib/zutil.h

FORMS += \
    $$PWD/ui/mainwindow.ui \
    $$PWD/ui/movetogroup.ui \
    $$PWD/ui/quickhelpbox.ui \
    $$PWD/ui/aboutdialog.ui \
    $$PWD/ui/settings.ui

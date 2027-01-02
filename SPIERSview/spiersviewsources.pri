#------------------------------------------------------------------------------------------------
# SPIERSview shared sources
#
# Every source file, form and resource of SPIERSview except src/app/main.cpp. Included by SPIERSview.pro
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
    $$PWD/src/gui/mainwindow/mainwindow.cpp \
    $$PWD/../SPIERScommon/src/customstyletheme.cpp \
    $$PWD/../SPIERScommon/src/colourswatchlabel.cpp \
    $$PWD/../SPIERScommon/src/themeselectorwidget.cpp \
    $$PWD/src/app/failurereport.cpp \
    $$PWD/src/app/globals.cpp \
    $$PWD/src/surfacing/meshfilters.cpp \
    $$PWD/src/gui/views/positionclickhandler.cpp \
    $$PWD/src/gui/views/scalegridoverlay.cpp \
    $$PWD/src/io/filenameinside.cpp \
    $$PWD/src/io/spvfilecheck.cpp \
    $$PWD/src/io/spvreader.cpp \
    $$PWD/src/gui/mainwindow/livelink.cpp \
    $$PWD/src/project/svobject.cpp \
    $$PWD/src/project/spv.cpp \
    $$PWD/src/project/project.cpp \
    $$PWD/src/project/projectmanager.cpp \
    $$PWD/src/io/blenderbridge.cpp \
    $$PWD/src/project/compressedslice.cpp \
    $$PWD/src/io/fbxexporter.cpp \
    $$PWD/src/surfacing/marchingcubes.cpp \
    $$PWD/src/surfacing/marchingcubestables.cpp \
    $$PWD/src/surfacing/slicesurfacer.cpp \
    $$PWD/src/gui/views/surfacebuffers.cpp \
    $$PWD/src/surfacing/surfacelayout.cpp \
    $$PWD/src/surfacing/surfacepatches.cpp \
    $$PWD/src/surfacing/dataconnectivityfilter.cpp \
    $$PWD/src/io/objexporter.cpp \
    $$PWD/src/gui/dialogs/movetogroup.cpp \
    $$PWD/src/io/vaxml.cpp \
    $$PWD/src/gui/dialogs/quickhelpbox.cpp \
    $$PWD/src/gui/dialogs/aboutdialog.cpp \
    $$PWD/src/gui/views/gl3widget.cpp \
    $$PWD/../SPIERScommon/src/netmodule.cpp \
    $$PWD/../SPIERScommon/src/linkchannel.cpp \
    $$PWD/../SPIERScommon/src/linkmessages.cpp \
    $$PWD/../SPIERScommon/src/updatedialog.cpp \
    $$PWD/../SPIERScommon/src/semanticversion.cpp \
    $$PWD/../SPIERScommon/src/prereleasecomponent.cpp \
    $$PWD/../SPIERScommon/src/crashdetector.cpp \
    $$PWD/src/io/vaxmlgroup.cpp \
    $$PWD/src/io/vaxmlobject.cpp \
    $$PWD/src/surfacing/isosurface.cpp \
    $$PWD/src/surfacing/scalarfieldlayer.cpp \
    $$PWD/src/gui/views/fullscreenwindow.cpp \
    $$PWD/src/io/spvwriter.cpp \
    $$PWD/src/app/staticfunctions.cpp \
    $$PWD/src/gui/dialogs/settingsimpl.cpp \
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
    $$PWD/src/gui/mainwindow/mainwindow.h \
    $$PWD/../SPIERScommon/src/customstyletheme.h \
    $$PWD/../SPIERScommon/src/colourswatchlabel.h \
    $$PWD/../SPIERScommon/src/themeselectorwidget.h \
    $$PWD/src/app/failurereport.h \
    $$PWD/src/app/globals.h \
    $$PWD/src/project/meshdata.h \
    $$PWD/src/surfacing/meshfilters.h \
    $$PWD/src/gui/views/positionclickhandler.h \
    $$PWD/src/gui/views/scalegridoverlay.h \
    $$PWD/src/io/filenameinside.h \
    $$PWD/src/io/spvfilecheck.h \
    $$PWD/src/io/spvreader.h \
    $$PWD/src/gui/mainwindow/livelink.h \
    $$PWD/src/project/svobject.h \
    $$PWD/src/project/spv.h \
    $$PWD/src/project/project.h \
    $$PWD/src/project/projectmanager.h \
    $$PWD/src/io/blenderbridge.h \
    $$PWD/src/project/compressedslice.h \
    $$PWD/src/io/fbxexporter.h \
    $$PWD/src/surfacing/marchingcubes.h \
    $$PWD/src/surfacing/marchingcubestables.h \
    $$PWD/src/surfacing/slicesurfacer.h \
    $$PWD/src/gui/views/surfacebuffers.h \
    $$PWD/src/surfacing/surfacelayout.h \
    $$PWD/src/surfacing/surfacepatches.h \
    $$PWD/src/surfacing/dataconnectivityfilter.h \
    $$PWD/src/io/objexporter.h \
    $$PWD/src/gui/dialogs/movetogroup.h \
    $$PWD/src/io/vaxml.h \
    $$PWD/src/gui/dialogs/quickhelpbox.h \
    $$PWD/src/gui/dialogs/aboutdialog.h \
    $$PWD/src/gui/views/gl3widget.h \
    $$PWD/src/project/projectlistener.h \
    $$PWD/src/project/surfaceuploads.h \
    $$PWD/src/gui/views/viewstate.h \
    $$PWD/src/app/main.h \
    $$PWD/../SPIERScommon/src/netmodule.h \
    $$PWD/../SPIERScommon/src/linkchannel.h \
    $$PWD/../SPIERScommon/src/linkmessages.h \
    $$PWD/../SPIERScommon/src/updatedialog.h \
    $$PWD/../SPIERScommon/src/semanticversion.h \
    $$PWD/../SPIERScommon/src/prereleasecomponent.h \
    $$PWD/../SPIERScommon/src/crashdetector.h \
    $$PWD/src/io/vaxmlgroup.h \
    $$PWD/src/io/vaxmlobject.h \
    $$PWD/src/surfacing/isosurface.h \
    $$PWD/src/surfacing/scalarfieldlayer.h \
    $$PWD/src/gui/views/fullscreenwindow.h \
    $$PWD/src/io/spvwriter.h \
    $$PWD/src/app/staticfunctions.h \
    $$PWD/src/app/workprogress.h \
    $$PWD/src/gui/dialogs/settingsimpl.h \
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

#------------------------------------------------------------------------------------------------
# SPIERSedit shared sources
#
# Every source file, form, resource and third-party dependency of SPIERSedit except main.cpp.
# Included by SPIERSedit.pro (the application) and by tests/editcore/editcore.pro (the Qt Test
# harness), so both build exactly the same code. Add new SPIERSedit files here, not to the .pro.
#------------------------------------------------------------------------------------------------

QT += core \
    gui \
    network \
    widgets \
    opengl \
    openglwidgets \
    concurrent

RESOURCES += $$PWD/SPIERSedit.qrc \
    $$PWD/../SPIERScommon/commonresources.qrc

INCLUDEPATH += $$PWD \
    $$PWD/src

# Load the SPIERS version number
include($$PWD/../version.pri)

FORMS += \
    $$PWD/ui/newprojectdialog.ui \
    $$PWD/ui/mainwindow.ui \
    $$PWD/ui/copying.ui \
    $$PWD/ui/mladdfeature.ui \
    $$PWD/ui/more.ui \
    $$PWD/ui/outputsettings.ui \
    $$PWD/ui/contrast.ui \
    $$PWD/ui/deletemask.ui \
    $$PWD/ui/settings.ui \
    $$PWD/ui/selectsegment.ui \
    $$PWD/ui/curveresize.ui \
    $$PWD/ui/slicespacing.ui \
    $$PWD/ui/distribute.ui \
    $$PWD/ui/resample.ui \
    $$PWD/ui/about.ui \
    $$PWD/ui/maskspanel.ui \
    $$PWD/ui/segmentspanel.ui \
    $$PWD/ui/curvespanel.ui \
    $$PWD/ui/outputobjectspanel.ui \
    $$PWD/ui/generationpanel.ui

HEADERS += \
    $$PWD/src/display.h \
    $$PWD/src/beamhardening.h \
    $$PWD/src/beamhardeningcentericon.h \
    $$PWD/src/paintbrush.h \
    $$PWD/src/bytearray2d.h \
    $$PWD/src/curves.h \
    $$PWD/src/fileio.h \
    $$PWD/src/sourceimagenormalizer.h \
    $$PWD/src/generatetestdata.h \
    $$PWD/src/globals.h \
    $$PWD/src/curve.h \
    $$PWD/src/mask.h \
    $$PWD/src/outputobject.h \
    $$PWD/src/segment.h \
    $$PWD/src/newprojectdialog.h \
    $$PWD/src/labelledpoint.h \
    $$PWD/src/mainwindow.h \
    $$PWD/src/mlcachedaccess.h \
    $$PWD/src/mlcachedslice.h \
    $$PWD/src/mlfeature.h \
    $$PWD/src/mlfeaturecontrast.h \
    $$PWD/src/mlfeaturedifferenceofgaussians.h \
    $$PWD/src/mlfeaturegaussian.h \
    $$PWD/src/mlfeaturegradient.h \
    $$PWD/src/mlfeaturegradientcomponent.h \
    $$PWD/src/mlfeaturehessian.h \
    $$PWD/src/mlfeatureintensity.h \
    $$PWD/src/mlfeaturelog.h \
    $$PWD/src/mlfeaturepresets.h \
    $$PWD/src/mlfeaturesquareintensity.h \
    $$PWD/src/mlfeaturetensorcoherencelocal.h \
    $$PWD/src/mlfeaturetensorcoherencewide.h \
    $$PWD/src/mlfeaturetensorcomponentlocal.h \
    $$PWD/src/mlfeaturetensorcomponentwide.h \
    $$PWD/src/mlfeaturetensordeterminantlocal.h \
    $$PWD/src/mlfeaturetensordeterminantwide.h \
    $$PWD/src/mlfeaturetensortracelocal.h \
    $$PWD/src/mlfeaturetensortracewide.h \
    $$PWD/src/mlfeatureuimanager.h \
    $$PWD/src/mlfeaturevariance.h \
    $$PWD/src/mlfileio.h \
    $$PWD/src/mlinterface.h \
    $$PWD/src/mlparallelforest.h \
    $$PWD/src/mlroislice.h \
    $$PWD/src/mlsegmentvalues.h \
    $$PWD/src/mlupdateblockingdialog.h \
    $$PWD/src/slicescene.h \
    $$PWD/src/progressdialog.h \
    $$PWD/src/exportspv.h \
    $$PWD/src/moredialog.h \
    $$PWD/src/undo.h \
    $$PWD/src/contrastdialog.h \
    $$PWD/src/deletemaskdialog.h \
    $$PWD/src/settingsdialog.h \
    $$PWD/src/histogramview.h \
    $$PWD/src/selectsegmentdialog.h \
    $$PWD/src/curveresizedialog.h \
    $$PWD/src/output.h \
    $$PWD/src/exportdxf.h \
    $$PWD/src/info.h \
    $$PWD/src/slicespacingdialog.h \
    $$PWD/src/rangehistogramscene.h \
    $$PWD/src/rangehistogramview.h \
    $$PWD/src/distributesegmentsdialog.h \
    $$PWD/src/resampledialog.h \
    $$PWD/src/aboutdialog.h \
    $$PWD/src/keysafespinbox.h \
    $$PWD/src/panelscrollarea.h \
    $$PWD/src/slowworkprogress.h \
    $$PWD/src/actionicons.h \
    $$PWD/src/threedstroke.h \
    $$PWD/src/undohistorypanel.h \
    $$PWD/src/maskspanel.h \
    $$PWD/src/segmentspanel.h \
    $$PWD/src/curvespanel.h \
    $$PWD/src/outputobjectspanel.h \
    $$PWD/src/generationpanel.h \
    $$PWD/src/sliceview.h \
    $$PWD/src/previewwidget.h \
    $$PWD/src/project.h \
    $$PWD/src/slicecache.h \
    $$PWD/src/slicewriter.h \
    $$PWD/src/projectmanager.h \
    $$PWD/src/pointlist.h \
    $$PWD/src/projectundohistory.h \
    $$PWD/src/appsettings.h \
    $$PWD/src/guistate.h \
    $$PWD/../SPIERScommon/src/customstyletheme.h \
    $$PWD/../SPIERScommon/src/advancedpreferencesdialog.h \
    $$PWD/../SPIERScommon/src/colourswatchlabel.h \
    $$PWD/../SPIERScommon/src/themeselectorwidget.h \
    $$PWD/../SPIERScommon/src/netmodule.h \
    $$PWD/../SPIERScommon/src/updatedialog.h \
    $$PWD/../SPIERScommon/src/semanticversion.h \
    $$PWD/../SPIERScommon/src/prereleasecomponent.h \
    $$PWD/../SPIERScommon/src/crashdetector.h \
    $$PWD/src/mladdfeature.h

SOURCES += \
    $$PWD/src/display.cpp \
    $$PWD/src/beamhardening.cpp \
    $$PWD/src/beamhardeningcentericon.cpp \
    $$PWD/src/paintbrush.cpp \
    $$PWD/src/bytearray2d.cpp \
    $$PWD/src/curves.cpp \
    $$PWD/src/fileio.cpp \
    $$PWD/src/generatetestdata.cpp \
    $$PWD/src/globals.cpp \
    $$PWD/src/curve.cpp \
    $$PWD/src/mask.cpp \
    $$PWD/src/outputobject.cpp \
    $$PWD/src/segment.cpp \
    $$PWD/src/newprojectdialog.cpp \
    $$PWD/src/labelledpoint.cpp \
    $$PWD/src/mainwindow.cpp \
    $$PWD/src/mlcachedaccess.cpp \
    $$PWD/src/mlcachedslice.cpp \
    $$PWD/src/mlfeature.cpp \
    $$PWD/src/mlfeaturecontrast.cpp \
    $$PWD/src/mlfeaturedifferenceofgaussians.cpp \
    $$PWD/src/mlfeaturegaussian.cpp \
    $$PWD/src/mlfeaturegradient.cpp \
    $$PWD/src/mlfeaturegradientcomponent.cpp \
    $$PWD/src/mlfeaturehessian.cpp \
    $$PWD/src/mlfeatureintensity.cpp \
    $$PWD/src/mlfeaturelog.cpp \
    $$PWD/src/mlfeaturepresets.cpp \
    $$PWD/src/mlfeaturesquareintensity.cpp \
    $$PWD/src/mlfeaturetensorcoherencelocal.cpp \
    $$PWD/src/mlfeaturetensorcoherencewide.cpp \
    $$PWD/src/mlfeaturetensorcomponentlocal.cpp \
    $$PWD/src/mlfeaturetensorcomponentwide.cpp \
    $$PWD/src/mlfeaturetensordeterminantlocal.cpp \
    $$PWD/src/mlfeaturetensordeterminantwide.cpp \
    $$PWD/src/mlfeaturetensortracelocal.cpp \
    $$PWD/src/mlfeaturetensortracewide.cpp \
    $$PWD/src/mlfeatureuimanager.cpp \
    $$PWD/src/mlfeaturevariance.cpp \
    $$PWD/src/mlfileio.cpp \
    $$PWD/src/mlinterface.cpp \
    $$PWD/src/mlparallelforest.cpp \
    $$PWD/src/mlroislice.cpp \
    $$PWD/src/mlsegmentvalues.cpp \
    $$PWD/src/mlupdateblockingdialog.cpp \
    $$PWD/src/slicescene.cpp \
    $$PWD/src/progressdialog.cpp \
    $$PWD/src/exportspv.cpp \
    $$PWD/src/moredialog.cpp \
    $$PWD/src/undo.cpp \
    $$PWD/src/contrastdialog.cpp \
    $$PWD/src/mainwindowbrush.cpp \
    $$PWD/src/mainwindowcurves.cpp \
    $$PWD/src/mainwindowfile.cpp \
    $$PWD/src/mainwindowgeneration.cpp \
    $$PWD/src/mainwindowmasks.cpp \
    $$PWD/src/mainwindowoutput.cpp \
    $$PWD/src/mainwindowsegments.cpp \
    $$PWD/src/mainwindowview.cpp \
    $$PWD/src/deletemaskdialog.cpp \
    $$PWD/src/settingsdialog.cpp \
    $$PWD/src/histogramview.cpp \
    $$PWD/src/selectsegmentdialog.cpp \
    $$PWD/src/curveresizedialog.cpp \
    $$PWD/src/output.cpp \
    $$PWD/src/exportdxf.cpp \
    $$PWD/src/info.cpp \
    $$PWD/src/slicespacingdialog.cpp \
    $$PWD/src/rangehistogramscene.cpp \
    $$PWD/src/rangehistogramview.cpp \
    $$PWD/src/distributesegmentsdialog.cpp \
    $$PWD/src/resampledialog.cpp \
    $$PWD/src/aboutdialog.cpp \
    $$PWD/src/keysafespinbox.cpp \
    $$PWD/src/panelscrollarea.cpp \
    $$PWD/src/slowworkprogress.cpp \
    $$PWD/src/actionicons.cpp \
    $$PWD/src/threedstroke.cpp \
    $$PWD/src/undohistorypanel.cpp \
    $$PWD/src/maskspanel.cpp \
    $$PWD/src/segmentspanel.cpp \
    $$PWD/src/curvespanel.cpp \
    $$PWD/src/outputobjectspanel.cpp \
    $$PWD/src/generationpanel.cpp \
    $$PWD/src/sliceview.cpp \
    $$PWD/src/previewwidget.cpp \
    $$PWD/src/project.cpp \
    $$PWD/src/slicecache.cpp \
    $$PWD/src/slicewriter.cpp \
    $$PWD/src/projectmanager.cpp \
    $$PWD/src/projectundohistory.cpp \
    $$PWD/src/appsettings.cpp \
    $$PWD/src/guistate.cpp \
    $$PWD/../SPIERScommon/src/customstyletheme.cpp \
    $$PWD/../SPIERScommon/src/advancedpreferencesdialog.cpp \
    $$PWD/../SPIERScommon/src/colourswatchlabel.cpp \
    $$PWD/../SPIERScommon/src/themeselectorwidget.cpp \
    $$PWD/../SPIERScommon/src/netmodule.cpp \
    $$PWD/../SPIERScommon/src/updatedialog.cpp \
    $$PWD/../SPIERScommon/src/semanticversion.cpp \
    $$PWD/../SPIERScommon/src/prereleasecomponent.cpp \
    $$PWD/../SPIERScommon/src/crashdetector.cpp \
    $$PWD/src/mladdfeature.cpp

win32 {
    # Auto-detect OpenCV installation directory if not already set externally
    isEmpty(OPENCV_DIR) {
        USER_PROFILE = $$(USERPROFILE)
        OPENCV_CANDIDATE_DIRS = \
            C:/opencv/opencv \
            C:/opencv \
            C:/tools/opencv \
            C:/local/opencv \
            $$USER_PROFILE/Downloads/opencv/opencv \
            $$USER_PROFILE/Downloads/opencv \
            $$USER_PROFILE/Documents/opencv/opencv \
            $$USER_PROFILE/Documents/opencv
        for(dir, OPENCV_CANDIDATE_DIRS) {
            exists($$dir/build/include) {
                isEmpty(OPENCV_DIR): OPENCV_DIR = $$dir
            }
        }
    }
    isEmpty(OPENCV_DIR): error("OpenCV not found. Install it or set OPENCV_DIR (e.g. qmake OPENCV_DIR=C:/my/opencv).")

    INCLUDEPATH += $$OPENCV_DIR/build/include
    LIBS += -L$$OPENCV_DIR/build/x64/vc16/lib

    # Auto-detect OpenCV version by globbing for the release lib (4-digit version, no trailing 'd')
    OPENCV_RELEASE_LIBS = $$files($$OPENCV_DIR/build/x64/vc16/lib/opencv_world????.lib)
    isEmpty(OPENCV_RELEASE_LIBS): error("No opencv_world lib found in $$OPENCV_DIR/build/x64/vc16/lib/")
    OPENCV_LIB_FILE = $$first(OPENCV_RELEASE_LIBS)
    OPENCV_LIB_NAME = $$basename(OPENCV_LIB_FILE)
    OPENCV_LIB_NAME = $$replace(OPENCV_LIB_NAME, \.lib, )

    CONFIG(debug, debug|release) {
        LIBS += -l$${OPENCV_LIB_NAME}d
        OPENCV_DLL_NAME = $${OPENCV_LIB_NAME}d.dll
    } else {
        LIBS += -l$$OPENCV_LIB_NAME
        OPENCV_DLL_NAME = $${OPENCV_LIB_NAME}.dll
    }

    # Copy OpenCV DLL to the build output directory so the app runs from Qt Creator
    OPENCV_DLL_SRC = $$shell_quote($$shell_path($$OPENCV_DIR/build/x64/vc16/bin/$$OPENCV_DLL_NAME))
    OPENCV_DLL_DST = $$shell_quote($$shell_path($$OUT_PWD/bin/))
    QMAKE_POST_LINK += xcopy /y /i /q $$OPENCV_DLL_SRC $$OPENCV_DLL_DST
}

# MacOS common build here
macx {
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 13.0
    QMAKE_APPLE_DEVICE_ARCHS = arm64 x86_64

    # OpenCV location: pass it to qmake (qmake OPENCV_DIR=/path/to/OpenCV), or put it in one of these folders.
    # It must be a universal (arm64 + x86_64) build with the opencv_world library.
    isEmpty(OPENCV_DIR) {
        OPENCV_CANDIDATE_DIRS = \
            $$(HOME)/Documents/Programing/OpenCV \
            $$(HOME)/Documents/OpenCV \
            $$(HOME)/opencv \
            /usr/local/opencv \
            /opt/opencv
        for(dir, OPENCV_CANDIDATE_DIRS) {
            exists($$dir/include/opencv4) {
                isEmpty(OPENCV_DIR): OPENCV_DIR = $$dir
            }
        }
    }
    isEmpty(OPENCV_DIR): error("OpenCV not found. Install it or set OPENCV_DIR (e.g. qmake OPENCV_DIR=/my/OpenCV).")

    INCLUDEPATH += $$OPENCV_DIR/include/opencv4
    LIBS += -L$$OPENCV_DIR/lib \
            -lopencv_world
    QMAKE_RPATHDIR += $$OPENCV_DIR/lib

}

# Unix/Linux common build here
unix:!macx {
    #Needed to make binaries launchable from file in Ubuntu - GCC default link flag -pie on newer Ubuntu versions this so otherwise recognised as shared library
    QMAKE_LFLAGS += -no-pie

    # Open CV installed using: sudo apt install libopencv-dev
    # Location shown by:  dpkg -L libopencv-dev
    OPENCV_DIR = /usr/lib/x86_64-linux-gnu/
    INCLUDEPATH += /usr/include/opencv4/

    LIBS += -L$$OPENCV_DIR/lib \
    -lopencv_core \
    -lopencv_imgproc \
    -lopencv_imgcodecs \
    -lopencv_highgui \
    -lopencv_ml
}


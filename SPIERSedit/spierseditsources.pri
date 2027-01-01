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

# AllowSetForegroundWindow(), for the live link to SPIERSview
win32: LIBS += -luser32

INCLUDEPATH += $$PWD \
    $$PWD/src

# zlib, for the dataset check to decompress masks and locks files in pieces (io/datasetcheck.cpp).
# A separate zlib if one is found, else the copy inside Qt Core, else qUncompress() (slower, whole files).
# Only the Windows route (ZLIB_DIR, then Qt's copy) has been built so far.
SPIERS_ZLIB_FOUND = 0
win32 {
    isEmpty(ZLIB_DIR): ZLIB_DIR = $$(ZLIB_DIR)
    !isEmpty(ZLIB_DIR):exists($$ZLIB_DIR/include/zlib.h) {
        INCLUDEPATH += $$ZLIB_DIR/include
        LIBS += -L$$ZLIB_DIR/lib -lzlib
        DEFINES += SPIERS_ZLIB_SYSTEM
        SPIERS_ZLIB_FOUND = 1
    }
}
macx {
    LIBS += -lz
    DEFINES += SPIERS_ZLIB_SYSTEM
    SPIERS_ZLIB_FOUND = 1
}
unix:!macx {
    packagesExist(zlib) {
        CONFIG += link_pkgconfig
        PKGCONFIG += zlib
        DEFINES += SPIERS_ZLIB_SYSTEM
        SPIERS_ZLIB_FOUND = 1
    }
}
equals(SPIERS_ZLIB_FOUND, 0):qtHaveModule(zlib-private) {
    QT += zlib-private
    DEFINES += SPIERS_ZLIB_QT
}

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
    $$PWD/ui/maintoolboxpanel.ui \
    $$PWD/ui/maskspanel.ui \
    $$PWD/ui/segmentspanel.ui \
    $$PWD/ui/curvespanel.ui \
    $$PWD/ui/outputobjectspanel.ui \
    $$PWD/ui/outputsettingspanel.ui \
    $$PWD/ui/generationpanel.ui

HEADERS += \
    $$PWD/src/processing/display.h \
    $$PWD/src/processing/generation.h \
    $$PWD/src/processing/maskcopy.h \
    $$PWD/src/processing/generationmethod.h \
    $$PWD/src/ml/mlprogress.h \
    $$PWD/src/processing/beamhardening.h \
    $$PWD/src/gui/views/beamhardeningcentericon.h \
    $$PWD/src/gui/views/paintbrush.h \
    $$PWD/src/project/bytearray2d.h \
    $$PWD/src/processing/curves.h \
    $$PWD/src/io/datasetcheck.h \
    $$PWD/src/processing/curveoutput.h \
    $$PWD/src/io/datasetcopy.h \
    $$PWD/src/io/fileio.h \
    $$PWD/src/io/slices/greyfiles.h \
    $$PWD/src/io/slices/lockfiles.h \
    $$PWD/src/io/slices/maskfiles.h \
    $$PWD/src/io/slices/slicefiles.h \
    $$PWD/src/io/slices/slicefileshared.h \
    $$PWD/src/io/slices/workingfileread.h \
    $$PWD/src/io/slices/sourceimagefiles.h \
    $$PWD/src/io/slices/workingbytefiles.h \
    $$PWD/src/io/slices/workingfilepaths.h \
    $$PWD/src/io/sourceimagenormalizer.h \
    $$PWD/src/io/spe/legacysettings.h \
    $$PWD/src/io/spe/spedata.h \
    $$PWD/src/io/spe/speformat.h \
    $$PWD/src/io/spe/speproject.h \
    $$PWD/src/gui/dialogs/generatetestdata.h \
    $$PWD/src/app/globals.h \
    $$PWD/src/project/curve.h \
    $$PWD/src/project/mask.h \
    $$PWD/src/project/outputobject.h \
    $$PWD/src/project/composedslice.h \
    $$PWD/src/project/segment.h \
    $$PWD/src/gui/dialogs/newprojectdialog.h \
    $$PWD/src/project/labelledpoint.h \
    $$PWD/src/gui/mainwindow/mainwindow.h \
    $$PWD/src/ml/mlcachedaccess.h \
    $$PWD/src/ml/mlcachedslice.h \
    $$PWD/src/ml/features/mlfeature.h \
    $$PWD/src/ml/features/mlfeaturecontrast.h \
    $$PWD/src/ml/features/mlfeaturedifferenceofgaussians.h \
    $$PWD/src/ml/features/mlfeaturegaussian.h \
    $$PWD/src/ml/features/mlfeaturegradient.h \
    $$PWD/src/ml/features/mlfeaturegradientcomponent.h \
    $$PWD/src/ml/features/mlfeaturehessian.h \
    $$PWD/src/ml/features/mlfeatureintensity.h \
    $$PWD/src/ml/features/mlfeaturelog.h \
    $$PWD/src/ml/mlfeaturepresets.h \
    $$PWD/src/ml/features/mlfeaturesquareintensity.h \
    $$PWD/src/ml/features/mlfeaturetensorcoherencelocal.h \
    $$PWD/src/ml/features/mlfeaturetensorcoherencewide.h \
    $$PWD/src/ml/features/mlfeaturetensorcomponentlocal.h \
    $$PWD/src/ml/features/mlfeaturetensorcomponentwide.h \
    $$PWD/src/ml/features/mlfeaturetensordeterminantlocal.h \
    $$PWD/src/ml/features/mlfeaturetensordeterminantwide.h \
    $$PWD/src/ml/features/mlfeaturetensortracelocal.h \
    $$PWD/src/ml/features/mlfeaturetensortracewide.h \
    $$PWD/src/gui/panels/mlfeatureuimanager.h \
    $$PWD/src/ml/features/mlfeaturevariance.h \
    $$PWD/src/ml/mlfileio.h \
    $$PWD/src/ml/mlinterface.h \
    $$PWD/src/ml/mlinterfacelistener.h \
    $$PWD/src/ml/mlparallelforest.h \
    $$PWD/src/ml/mlroislice.h \
    $$PWD/src/ml/mlsegmentvalues.h \
    $$PWD/src/gui/dialogs/mlupdateblockingdialog.h \
    $$PWD/src/gui/views/slicescene.h \
    $$PWD/src/gui/dialogs/progressdialog.h \
    $$PWD/src/io/exportspv.h \
    $$PWD/src/gui/mainwindow/livelink.h \
    $$PWD/../SPIERScommon/src/linkchannel.h \
    $$PWD/../SPIERScommon/src/linkmessages.h \
    $$PWD/src/io/outputmodel.h \
    $$PWD/src/io/slicecomposer.h \
    $$PWD/src/io/exportprogress.h \
    $$PWD/src/gui/dialogs/exportspvdialog.h \
    $$PWD/src/gui/dialogs/datasetcheckdialog.h \
    $$PWD/src/gui/dialogs/moredialog.h \
    $$PWD/src/undo/undo.h \
    $$PWD/src/gui/dialogs/contrastdialog.h \
    $$PWD/src/gui/dialogs/deletemaskdialog.h \
    $$PWD/src/gui/dialogs/settingsdialog.h \
    $$PWD/src/gui/views/histogramview.h \
    $$PWD/src/gui/dialogs/selectsegmentdialog.h \
    $$PWD/src/gui/dialogs/curveresizedialog.h \
    $$PWD/src/io/output.h \
    $$PWD/src/io/recompression.h \
    $$PWD/src/io/segmentfiles.h \
    $$PWD/src/gui/dialogs/exportdxfdialog.h \
    $$PWD/src/gui/mainwindow/info.h \
    $$PWD/src/gui/dialogs/slicespacingdialog.h \
    $$PWD/src/gui/views/rangehistogramscene.h \
    $$PWD/src/gui/views/rangehistogramview.h \
    $$PWD/src/gui/dialogs/distributesegmentsdialog.h \
    $$PWD/src/gui/dialogs/resampledialog.h \
    $$PWD/src/gui/dialogs/aboutdialog.h \
    $$PWD/src/gui/widgets/keysafespinbox.h \
    $$PWD/src/gui/widgets/namecolumnfitter.h \
    $$PWD/src/gui/panels/panelscrollarea.h \
    $$PWD/src/gui/dialogs/slowworkprogress.h \
    $$PWD/src/gui/widgets/actionicons.h \
    $$PWD/src/undo/slicechangerecorder.h \
    $$PWD/src/undo/threedstroke.h \
    $$PWD/src/gui/views/threedstrokepainter.h \
    $$PWD/src/gui/panels/undohistorypanel.h \
    $$PWD/src/gui/panels/maintoolboxpanel.h \
    $$PWD/src/gui/panels/maskspanel.h \
    $$PWD/src/gui/panels/segmentspanel.h \
    $$PWD/src/gui/panels/curvespanel.h \
    $$PWD/src/gui/panels/outputobjectspanel.h \
    $$PWD/src/gui/panels/outputsettingspanel.h \
    $$PWD/src/gui/panels/generationpanel.h \
    $$PWD/src/gui/views/sliceview.h \
    $$PWD/src/gui/views/curvemarkers.h \
    $$PWD/src/gui/views/sliceimage.h \
    $$PWD/src/gui/mainwindow/commandstep.h \
    $$PWD/src/gui/views/previewwidget.h \
    $$PWD/src/project/project.h \
    $$PWD/src/project/slicecache.h \
    $$PWD/src/project/slicewriter.h \
    $$PWD/src/project/projectmanager.h \
    $$PWD/src/project/pointlist.h \
    $$PWD/src/undo/projectundohistory.h \
    $$PWD/src/app/appsettings.h \
    $$PWD/src/app/failurereport.h \
    $$PWD/src/app/logging.h \
    $$PWD/src/app/guistate.h \
    $$PWD/src/app/workprogress.h \
    $$PWD/../SPIERScommon/src/customstyletheme.h \
    $$PWD/../SPIERScommon/src/advancedpreferencesdialog.h \
    $$PWD/../SPIERScommon/src/colourswatchlabel.h \
    $$PWD/../SPIERScommon/src/themeselectorwidget.h \
    $$PWD/../SPIERScommon/src/netmodule.h \
    $$PWD/../SPIERScommon/src/updatedialog.h \
    $$PWD/../SPIERScommon/src/semanticversion.h \
    $$PWD/../SPIERScommon/src/prereleasecomponent.h \
    $$PWD/../SPIERScommon/src/crashdetector.h \
    $$PWD/src/gui/dialogs/mladdfeature.h

SOURCES += \
    $$PWD/src/processing/display.cpp \
    $$PWD/src/processing/generation.cpp \
    $$PWD/src/processing/maskcopy.cpp \
    $$PWD/src/processing/beamhardening.cpp \
    $$PWD/src/gui/views/beamhardeningcentericon.cpp \
    $$PWD/src/gui/views/paintbrush.cpp \
    $$PWD/src/project/bytearray2d.cpp \
    $$PWD/src/processing/curves.cpp \
    $$PWD/src/io/datasetcheck.cpp \
    $$PWD/src/processing/curveoutput.cpp \
    $$PWD/src/io/datasetcopy.cpp \
    $$PWD/src/io/fileio.cpp \
    $$PWD/src/io/slices/greyfiles.cpp \
    $$PWD/src/io/slices/lockfiles.cpp \
    $$PWD/src/io/slices/maskfiles.cpp \
    $$PWD/src/io/slices/slicefiles.cpp \
    $$PWD/src/io/slices/slicefileshared.cpp \
    $$PWD/src/io/slices/sourceimagefiles.cpp \
    $$PWD/src/io/slices/workingbytefiles.cpp \
    $$PWD/src/io/slices/workingfilepaths.cpp \
    $$PWD/src/io/spe/legacysettings.cpp \
    $$PWD/src/io/spe/speformat.cpp \
    $$PWD/src/io/spe/speproject.cpp \
    $$PWD/src/gui/dialogs/generatetestdata.cpp \
    $$PWD/src/app/globals.cpp \
    $$PWD/src/project/curve.cpp \
    $$PWD/src/project/mask.cpp \
    $$PWD/src/project/outputobject.cpp \
    $$PWD/src/project/segment.cpp \
    $$PWD/src/gui/dialogs/newprojectdialog.cpp \
    $$PWD/src/project/labelledpoint.cpp \
    $$PWD/src/gui/mainwindow/mainwindow.cpp \
    $$PWD/src/ml/mlcachedaccess.cpp \
    $$PWD/src/ml/mlcachedslice.cpp \
    $$PWD/src/ml/features/mlfeature.cpp \
    $$PWD/src/ml/features/mlfeaturecontrast.cpp \
    $$PWD/src/ml/features/mlfeaturedifferenceofgaussians.cpp \
    $$PWD/src/ml/features/mlfeaturegaussian.cpp \
    $$PWD/src/ml/features/mlfeaturegradient.cpp \
    $$PWD/src/ml/features/mlfeaturegradientcomponent.cpp \
    $$PWD/src/ml/features/mlfeaturehessian.cpp \
    $$PWD/src/ml/features/mlfeatureintensity.cpp \
    $$PWD/src/ml/features/mlfeaturelog.cpp \
    $$PWD/src/ml/mlfeaturepresets.cpp \
    $$PWD/src/ml/features/mlfeaturesquareintensity.cpp \
    $$PWD/src/ml/features/mlfeaturetensorcoherencelocal.cpp \
    $$PWD/src/ml/features/mlfeaturetensorcoherencewide.cpp \
    $$PWD/src/ml/features/mlfeaturetensorcomponentlocal.cpp \
    $$PWD/src/ml/features/mlfeaturetensorcomponentwide.cpp \
    $$PWD/src/ml/features/mlfeaturetensordeterminantlocal.cpp \
    $$PWD/src/ml/features/mlfeaturetensordeterminantwide.cpp \
    $$PWD/src/ml/features/mlfeaturetensortracelocal.cpp \
    $$PWD/src/ml/features/mlfeaturetensortracewide.cpp \
    $$PWD/src/gui/panels/mlfeatureuimanager.cpp \
    $$PWD/src/ml/features/mlfeaturevariance.cpp \
    $$PWD/src/ml/mlfileio.cpp \
    $$PWD/src/ml/mlinterface.cpp \
    $$PWD/src/ml/mlparallelforest.cpp \
    $$PWD/src/ml/mlroislice.cpp \
    $$PWD/src/ml/mlsegmentvalues.cpp \
    $$PWD/src/gui/dialogs/mlupdateblockingdialog.cpp \
    $$PWD/src/gui/views/slicescene.cpp \
    $$PWD/src/gui/dialogs/progressdialog.cpp \
    $$PWD/src/io/exportspv.cpp \
    $$PWD/src/gui/mainwindow/livelink.cpp \
    $$PWD/../SPIERScommon/src/linkchannel.cpp \
    $$PWD/../SPIERScommon/src/linkmessages.cpp \
    $$PWD/src/io/outputmodel.cpp \
    $$PWD/src/io/slicecomposer.cpp \
    $$PWD/src/gui/dialogs/exportspvdialog.cpp \
    $$PWD/src/gui/dialogs/datasetcheckdialog.cpp \
    $$PWD/src/gui/dialogs/moredialog.cpp \
    $$PWD/src/undo/undo.cpp \
    $$PWD/src/gui/dialogs/contrastdialog.cpp \
    $$PWD/src/gui/mainwindow/mainwindowbrush.cpp \
    $$PWD/src/gui/mainwindow/mainwindowcurves.cpp \
    $$PWD/src/gui/mainwindow/mainwindowfile.cpp \
    $$PWD/src/gui/mainwindow/mainwindowgeneration.cpp \
    $$PWD/src/gui/mainwindow/mainwindowmasks.cpp \
    $$PWD/src/gui/mainwindow/mainwindowoutput.cpp \
    $$PWD/src/gui/mainwindow/mainwindowsegments.cpp \
    $$PWD/src/gui/mainwindow/mainwindowview.cpp \
    $$PWD/src/gui/dialogs/deletemaskdialog.cpp \
    $$PWD/src/gui/dialogs/settingsdialog.cpp \
    $$PWD/src/gui/views/histogramview.cpp \
    $$PWD/src/gui/dialogs/selectsegmentdialog.cpp \
    $$PWD/src/gui/dialogs/curveresizedialog.cpp \
    $$PWD/src/io/output.cpp \
    $$PWD/src/io/recompression.cpp \
    $$PWD/src/io/segmentfiles.cpp \
    $$PWD/src/gui/dialogs/exportdxfdialog.cpp \
    $$PWD/src/gui/mainwindow/info.cpp \
    $$PWD/src/gui/dialogs/slicespacingdialog.cpp \
    $$PWD/src/gui/views/rangehistogramscene.cpp \
    $$PWD/src/gui/views/rangehistogramview.cpp \
    $$PWD/src/gui/dialogs/distributesegmentsdialog.cpp \
    $$PWD/src/gui/dialogs/resampledialog.cpp \
    $$PWD/src/gui/dialogs/aboutdialog.cpp \
    $$PWD/src/gui/widgets/keysafespinbox.cpp \
    $$PWD/src/gui/widgets/namecolumnfitter.cpp \
    $$PWD/src/gui/panels/panelscrollarea.cpp \
    $$PWD/src/gui/dialogs/slowworkprogress.cpp \
    $$PWD/src/gui/widgets/actionicons.cpp \
    $$PWD/src/undo/slicechangerecorder.cpp \
    $$PWD/src/undo/threedstroke.cpp \
    $$PWD/src/gui/views/threedstrokepainter.cpp \
    $$PWD/src/gui/panels/undohistorypanel.cpp \
    $$PWD/src/gui/panels/maintoolboxpanel.cpp \
    $$PWD/src/gui/panels/maskspanel.cpp \
    $$PWD/src/gui/panels/segmentspanel.cpp \
    $$PWD/src/gui/panels/curvespanel.cpp \
    $$PWD/src/gui/panels/outputobjectspanel.cpp \
    $$PWD/src/gui/panels/outputsettingspanel.cpp \
    $$PWD/src/gui/panels/generationpanel.cpp \
    $$PWD/src/gui/views/sliceview.cpp \
    $$PWD/src/gui/views/curvemarkers.cpp \
    $$PWD/src/gui/views/sliceimage.cpp \
    $$PWD/src/gui/mainwindow/commandstep.cpp \
    $$PWD/src/ml/mlprogress.cpp \
    $$PWD/src/gui/views/previewwidget.cpp \
    $$PWD/src/project/project.cpp \
    $$PWD/src/project/slicecache.cpp \
    $$PWD/src/project/slicewriter.cpp \
    $$PWD/src/project/projectmanager.cpp \
    $$PWD/src/undo/projectundohistory.cpp \
    $$PWD/src/app/appsettings.cpp \
    $$PWD/src/app/failurereport.cpp \
    $$PWD/src/app/logging.cpp \
    $$PWD/src/app/guistate.cpp \
    $$PWD/src/app/workprogress.cpp \
    $$PWD/../SPIERScommon/src/customstyletheme.cpp \
    $$PWD/../SPIERScommon/src/advancedpreferencesdialog.cpp \
    $$PWD/../SPIERScommon/src/colourswatchlabel.cpp \
    $$PWD/../SPIERScommon/src/themeselectorwidget.cpp \
    $$PWD/../SPIERScommon/src/netmodule.cpp \
    $$PWD/../SPIERScommon/src/updatedialog.cpp \
    $$PWD/../SPIERScommon/src/semanticversion.cpp \
    $$PWD/../SPIERScommon/src/prereleasecomponent.cpp \
    $$PWD/../SPIERScommon/src/crashdetector.cpp \
    $$PWD/src/gui/dialogs/mladdfeature.cpp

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


#------------------------------------------------------------------------------------------------
# SPIERSview
#------------------------------------------------------------------------------------------------
TARGET = SPIERSview64

TEMPLATE = app

# Allow debug in release
#QMAKE_CXXFLAGS_RELEASE += -g
#QMAKE_CFLAGS_RELEASE += -g
#QMAKE_LFLAGS_RELEASE =

CONFIG += qt \
    warn_on \
    sdk_no_version_check

DESTDIR \
    += \
    bin
	
UI_DIR += ui

RC_FILE = resources/icon.rc

DISTFILES += \
    LICENSE.md \
    .astylerc

MOC_DIR += build

OBJECTS_DIR += build

SOURCES += src/app/main.cpp

# Every other source, form and resource, shared with the tests
include(spiersviewsources.pri)

# MacOS build here
macx {
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 13.0
    QMAKE_APPLE_DEVICE_ARCHS = arm64 x86_64

    LIBS += -L/usr/local/homebrew/opt/icu4c/lib/ \
    -lstdc++

    INCLUDEPATH += /usr/local/homebrew/opt/icu4c/include/
    DEPENDPATH += /usr/local/homebrew/opt/icu4c/include/

    # Mac icon
    ICON = resources/SPIERSviewIcon.icns

    # macOS file associations are done through the Info.plist files under the application pakages
    # QT/qmake should be able to overwrite the default generated file with this custom file
    # We need to make sure that the custom Info.plist (below) is in XML format and not binary
    # as qmake uses sed for string replacements within it.
    QMAKE_INFO_PLIST = Info.plist
}

# Unix/Linux common build here
unix:!macx {
    LIBS += -lstdc++
    #Needed to make binaries launchable from file in Ubuntu - GCC default link flag -pie on newer Ubuntu versions this so otherwise recognised as shared library
    QMAKE_LFLAGS += -no-pie
}

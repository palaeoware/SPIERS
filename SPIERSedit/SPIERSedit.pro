#------------------------------------------------------------------------------------------------
# SPIERSedit
#
# The source, form and dependency lists live in spierseditsources.pri, which the Qt Test
# harness (tests/editcore) also includes. Only application-only settings belong here.
#------------------------------------------------------------------------------------------------

TARGET = SPIERSedit64

TEMPLATE = app

CONFIG += qt \
    debug_and_release \
    warn_on \
    thread \
    sdk_no_version_check

UI_DIR += ui

DESTDIR \
    += \
    bin

RC_FILE = resources/icon.rc

DISTFILES += \
    LICENSE.md \
    .astylerc

MOC_DIR += build

OBJECTS_DIR += build

include(spierseditsources.pri)

macx: HEADERS += src/app/spierseditapplication.h

SOURCES += src/app/main.cpp

# MacOS application bundle settings
macx {
    # Mac icon
    ICON = resources/SPIERSeditIcon.icns

    # macOS file associations are done through the Info.plist files under the application pakages
    # QT/qmake should be able to overwrite the default generated file with this custom file
    # We need to make sure that the custom Info.plist (below) is in XML format and not binary
    # as qmake uses sed for string replacements within it.
    QMAKE_INFO_PLIST = Info.plist
}

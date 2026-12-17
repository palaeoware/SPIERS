#------------------------------------------------------------------------------------------------
# SPIERSedit Qt Test suites
#
#   projectunit - unit tests for Project and ProjectManager (no MainWindow, fast)
#   editcore    - characterisation tests that drive the real SPIERSedit code through a hidden
#                 MainWindow and compare results with golden files (see editcore/main.cpp)
#
# Build:  qmake SPIERSedit/tests/tests.pro && make (or jom / nmake), or open tests.pro in Qt Creator.
# Run:    make check, or run each tst_* binary from its bin/ folder.
#------------------------------------------------------------------------------------------------

TEMPLATE = subdirs
SUBDIRS = projectunit \
          editcore

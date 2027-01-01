# qmake Build System Rules

## Golden Rules

- **Do not switch to CMake.** All build files are `.pro` / `.pri`.
- **Do not rename binary targets** (`SPIERSedit64`, `SPIERSview64`, `SPIERSalign64`, `SPIERScrashhandler64`).
- **Do not change `DESTDIR` or `OBJECTS_DIR`** — existing scripts and Qt Creator expect `bin/` and `build/`.

## Adding a Source File

If a file is **app-specific**, add it only to that app's `.pro`:
```qmake
HEADERS += src/myfeature.h
SOURCES += src/myfeature.cpp
```

**SPIERSedit exception:** its forms, headers and sources (everything except `src/app/main.cpp`) are
listed in `SPIERSedit/spierseditsources.pri`, which both `SPIERSedit.pro` and the test harness
`SPIERSedit/tests/editcore/editcore.pro` include. Add new SPIERSedit files there, with a `$$PWD/` prefix.
SPIERSedit sources sit in folders under `src/` by area (see "Source folders" in `spiersedit-architecture.md`);
include them by their path from `src` (`#include "project/project.h"`).

**SPIERSview** works the same way: everything except `src/app/main.cpp` is listed in `SPIERSview/spiersviewsources.pri`,
which `SPIERSview.pro` and the test harness `SPIERSview/tests/viewcore/viewcore.pro` include. Add new SPIERSview files
there, with a `$$PWD/` prefix. Its sources are in folders under `src/` by area, as SPIERSedit's (`spiersview-refactor-plan.md`,
stage 1); include them by their path from `src` (`#include "project/svobject.h"`).

If a file is **shared** (belongs in `SPIERScommon/src/`), add it to the build file of **every app that uses it**
(`SPIERSalign.pro`, and `SPIERSview/spiersviewsources.pri` and `SPIERSedit/spierseditsources.pri` with a `$$PWD/../SPIERScommon/src/` path;
SPIERScrashhandler uses only `commonresources.qrc`):
```qmake
HEADERS += ../SPIERScommon/src/mysharedfile.h
SOURCES += ../SPIERScommon/src/mysharedfile.cpp
```

## Bumping the Version

Edit `version.pri` only:
```qmake
DEFINES += SOFTWARE_VERSION='\\"4.1.0\\"'
```
All four apps include this file via `include(../version.pri)`. Also update the installer and the manuals
(`inno/SPIERSinstaller.iss`, the three `docs/conf.py` files).

## Adding a Qt Module

Add to the `QT +=` block in the relevant `.pro`. Common modules:
- `core gui widgets network` — all apps
- `opengl openglwidgets` — SPIERSedit, SPIERSview
- `concurrent` — SPIERSedit, SPIERSview
- `xml` — SPIERSview

## Adding a Resource

1. Place the file in the appropriate `resources/` folder.
2. Add a `<file>` entry to the relevant `.qrc` with an `alias`.
3. For shared assets → `SPIERScommon/commonresources.qrc` (prefix `/customstyle` for theme assets).
4. For app-specific assets → `SPIERSxxxx/SPIERSxxxx.qrc`.

## Platform-Specific Blocks

```qmake
win32 {
    # Windows-only config
}

macx {
    # macOS-only config
}

unix:!macx {
    # Linux-only config
}
```

## Standard Per-App `.pro` Structure

```qmake
TARGET   = SPIERSxxxx64
TEMPLATE = app

QT      += core gui widgets network ...
CONFIG  += qt debug_and_release warn_on thread sdk_no_version_check

RESOURCES = SPIERSxxxx.qrc \
            ../SPIERScommon/commonresources.qrc

UI_DIR      += ui
DESTDIR     += bin
MOC_DIR     += build
OBJECTS_DIR += build

include(../version.pri)

HEADERS += src/mainwindow.h \
           ../SPIERScommon/src/customstyletheme.h \
           ...

SOURCES += src/main.cpp \
           src/mainwindow.cpp \
           ../SPIERScommon/src/customstyletheme.cpp \
           ...
```

## Running qmake After .pro / .qrc Changes

In Qt Creator: **Build → Run qmake**, then rebuild.
From the command line:
```
qmake SPIERS.pro && make -j4
```
Always run qmake (not just make) after changing `.pro`, `.pri`, or `.qrc` files.

## SPIERSedit Regression Tests

`SPIERSedit/tests/tests.pro` builds two Qt Test programs (shadow build them; they are not in `SPIERS.pro`). The scripts in
`SPIERSedit/tests/scripts/` build and run them (`build.sh`, `runtests.sh`, `fullcheck.sh`; see `spiersedit-testing.md`):

- `tst_projectunit`: unit tests for `Project` / `ProjectManager`. `QEXPECT_FAIL` marks known gaps; an XPASS means a fix has landed and the marker should go.
- `tst_editcore`: drives a real `MainWindow` through File > New/Open/Save, brushes, generation, undo, SPV export and the 3D preview thread, and compares state dumps with `tests/editcore/golden/*.txt`.
  - Options: `--suite Name`, `--benchmarks`, and the usual Qt Test options (`-o` is split per suite).
  - Environment: `SPIERS_UPDATE_GOLDEN=1` (rewrite the golden files; only on known-good code), `SPIERS_STRESS_ROUNDS=N`, `SPIERS_TEST_KEEP_FILES=1`.
  - Slice files are written in the background (`SliceWriter`). Also run the suite with `SPIERS_TEST_WRITE_DELAY_MS=20 SPIERS_TEST_CACHE_MB=0`
    (every write slowed, a one-slice cache): a missing flush or queue read-through then shows as a golden mismatch.
  - It swaps the developer's `QSettings("Palaeoware", "SPIERSedit")` for fixed values during the run and restores them afterwards.
  - `--suite RealData` (never run by default) runs the manual checklist below on real datasets: set `SPIERS_REALDATA_DIR`
    to a folder of dataset folders. It mirrors them into `<dir>/_work` with robocopy first, so the originals are never written.
    Allow `QTEST_FUNCTION_TIMEOUT=3600000`; a full run takes 15-30 minutes on large datasets.
    A dataset folder with `imed/settings.dat` and no `.spe` is an old SPIERS 1.1 dataset: `importLegacyDatasets` imports
    its `_work` copy through File > Import (the settings file must be read whole) and checks it saves and reopens.

When moving a global into `Project`, update only `statedump.cpp` (and the harness, if it reads the variable). The golden files must not change.

Benchmark baseline from the unmodified code: `SPIERSedit/tests/editcore/benchmarks/baseline-phase0-win-msvc2022-qt6.12.1.xml`.
To compare, run `tst_editcore --suite Benchmarks -iterations 10 -o after.xml,xml` on the same machine.

### Manual GUI Smoke Checklist (run after each migration phase)

The automated suites do not cover mouse interaction, painting on screen or the 3D view itself. Use a real
dataset, such as `examples/SPIERSedit/TestCube_1pxTo1mm.zip`, and check each step in the running application:

1. File > New from an image folder; File > Open an existing `.spe`; File > Open Recent.
2. Move through slices with the slider, the spin box and the slice list. The display follows and nothing flickers or shows stale data.
3. Paint with each brush mode (brighten, mask, lock, segment, recalc), in 2D and 3D brush, square and round. Undo and Redo several steps, including across a slice change.
4. Add, rename, recolour, hide, lock and delete masks, segments and curves. Draw a curve on several slices, then Create mask from curve.
5. Generate with each tab (linear, ML, range, LCE, radial, gradient) on one slice and on a selection.
6. ML: apply a preset, train, generate, and use the mask flood fill.
7. 3D preview: each render mode, zoom and rotate, Z range and step changes. Keep painting while it rebuilds.
8. Export to SPIERSview (current and legacy code), Export and launch, Export DXF, Measure volumes, Output visible image set.
9. Save, close, reopen: everything is as it was. Settings dialog changes persist after restart.
10. Leave the program idle for 5 minutes with a project open: autosave and the undo timer run without errors.

`SPIERSedit/tests/slicecomposer/slicecomposer.pro` builds `tst_slicecomposer` (no widgets, about two seconds) the way shown below for
`tst_surfacing`: acceptance tests of `SliceComposer` and `OutputModel`, what the SPV export and the live link are made of.

## SPIERSview Characterisation Tests

`SPIERSview/tests/tests.pro` builds `tst_viewcore` (a real SPIERSview window per scenario, golden files in
`tests/viewcore/golden`) and the four unit test programs below. Build and run them with `SPIERSview/tests/scripts/`
(`build.sh`, `runtests.sh`, `fullcheck.sh`); details in `spiersview-testing.md`.

## SPIERSview Surfacing Tests

`SPIERSview/tests/surfacing/surfacing.pro` builds `tst_surfacing` (Qt Core and Concurrent only, under a second to run): acceptance tests
of `SliceSurfacer`, the threaded marching cubes. They were written from its specification by someone other than its author, and hold a
simple reference surfacer and their own copy of the triangle table to check against. Shadow build it (Windows, Git Bash):

```bash
Q="$(cygpath -w "$PWD/SPIERSedit/tests/scripts/qtenv.bat")"; PRO="$(cygpath -w "$PWD/SPIERSview/tests/surfacing/surfacing.pro")"
mkdir -p ~/spiers-build/surfacing && cd ~/spiers-build/surfacing
cmd //c "$Q" qmake "$PRO" && cmd //c "$Q" spiersmake 8 && PATH="$(cygpath -u "$QTDIR")/bin:$PATH" bin/tst_surfacing.exe -o result.txt,txt; cat result.txt
```

What must hold: vertices belong to slabs, in-plane ones numbered first (the live link splices edited slices in by relying on it).

`SPIERSview/tests/surfacepatches/surfacepatches.pro` builds `tst_surfacepatches` in the same way: tests of `SurfacePatches`, which works out the normals and cuts
the surface into patches for the graphics card. The normals must be bit-identical to one thread going through the triangles in order. An object keeps
its surface as slabs (`SVObject::surfaceSlabs`) or as `localMesh` (imported, stored in the file, or an old whole-array file), never both.

`SPIERSview/tests/sliceupdates/sliceupdates.pro` builds `tst_sliceupdates` in the same way (about two seconds): random edits to slices, after each of which the
surface updated near them (`SliceSurfacer::updateSlabs()`, `SurfacePatches::remakeGroup()`) must be bit-identical to one made afresh. An edit to slice s rebuilds slabs
s - 1 and s, and redraws the groups holding slabs s - 2 to s + 1. Edited slices come in through `SVObject::queueSlice()`, which keeps only the newest version of each, and
`applyQueuedSlices()`, which takes all that wait as one update: call it only when nothing else is at work on the objects. Code run by `QtConcurrent::blockingMap` must not call
`blockingMap` itself: it locks up when every pool thread waits.

### SPV file check

`SPIERSview/tests/spvfilecheck/spvfilecheck.pro` builds `tst_spvfilecheck` (Qt Core only, well under a second; build it as above): tests of `spvFileProblem()`,
which walks an SPV file of any version before `SPVReader` loads it. It must follow the layouts in `SPVReader::version5Below()` and `version6Plus()`: when
either format changes, change `spvfilecheck.cpp` and its tests too, or good files are refused. A file cut short in its slices can be opened in part, if the
user agrees; the reader then leaves the missing slices blank, so every read there must cope with the end of the file.

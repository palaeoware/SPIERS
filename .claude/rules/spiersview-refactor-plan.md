# SPIERSview Refactor: Plan and Progress

Goal (user, 2027-01-01): refactor SPIERSview as SPIERSedit was (`refactoring-playbook.md`): one open project held by a
project manager, almost every global replaced by a class that is passed in or reached through its owner, and a source
folder layout like SPIERSedit's. Behaviour does not change: each stage is proved by `tst_viewcore` and its golden files
(`spiersview-testing.md`). Branch: `foundation-cleanup` (stage 0 and 1 were made on `spiersview-foundation` and fast-forwarded into it).

Decisions marked **(ask)** are the user's; ask with a recommendation before starting that stage.

## Stage 0: safety net (done)

- SPV fixtures of known shapes made by SPIERSedit's writer (`SPIERSedit/tests/spvfixtures`), committed in `SPIERSview/tests/data`.
- `SPIERSview/spiersviewsources.pri` shared by the application and the tests.
- `tst_viewcore` (a scenario a process, golden files), fixtures written by SPIERSview itself (v11, presurfaced, SPVF,
  SP2, VAXML, a cut file), the scripts in `SPIERSview/tests/scripts`, `spiersview-testing.md`.
- The dump watches every global that is not about the screen; `viewSettings` sets the saved view globals (colours,
  grid, lighting, menu switches) away from their defaults and saves and reopens. Checked that the net fails: flipping
  the mirror in `MakePolyVerts` and swapping two writer fields failed 45 of 52 rows.
- `liveLink_shapes` plays SPIERSedit's end of the live link (Load, Slices, Looks, a second Load, closing) so stage 2
  cannot change SPIERSview's end unnoticed. The live link is a proof of concept (user, 2027-01-01) that will be
  reworked later: the row pins what it does today, not settled behaviour, and its golden will change then.

## Bug fixes agreed (done)

The group colour and the unset `SPV` fields (`spiersview-testing.md`), each in its own commit with its golden change.

## Stage 1: source folders (done)

A pure move (`git mv`, include paths rewritten, nothing else), proved by unchanged goldens and a diff in which every
changed source line is an `#include`. The layout under `SPIERSview/src`, includes written from `src`
(`#include "project/svobject.h"`):

| Folder | Files |
|--------|-------|
| `app/` | `main`, `globals` (until empty), `staticfunctions` |
| `project/` | `spv`, `svobject`, `compressedslice`, `meshdata`, later `project`, `projectmanager` |
| `io/` | `spvreader`, `spvwriter`, `spvfilecheck`, `vaxml`, `vaxmlgroup`, `vaxmlobject`, `objexporter`, `fbxexporter`, `blenderbridge` |
| `surfacing/` | `marchingcubes`, `marchingcubestables`, `slicesurfacer`, `surfacepatches`, `meshfilters`, `dataconnectivityfilter`, `isosurface`, `scalarfieldlayer` |
| `gui/mainwindow/` | `mainwindow` (split by topic in stage 5), `livelink` (moved from `io/` in stage 2) |
| `gui/dialogs/` | `aboutdialog`, `settingsimpl` (later `SettingsDialog`), `movetogroup` (later `MoveToGroupDialog`), `quickhelpbox`, `quickhelpdialog` |
| `gui/views/` | `gl3widget`, `surfacebuffers`, `scalegridoverlay`, `fullscreenwindow`, `positionclickhandler` |
| `zlib/` | unchanged (embedded zlib stays, CLAUDE.md) |

`src/qrc_sview.cpp` (generated in 2009, in no build file) was deleted. `src/blender_scripts.qrc` (in no build file;
`view.qrc` has the Blender script) stays in `src/` for now: the user will look into it later.

## Stage 2: Project and ProjectManager (names agreed 2027-01-01)

Recommended: `Project` (`project/project.h`) and `ProjectManager`, as in SPIERSedit, holding what is loaded: the
`SPVs` and `SVObjects` lists, `fname`, `isFileDirty`, `isFileLoaded`, `isSP2`, `sp2Lock`, `containsPresurfaced`,
`containsNonPresurfaced`, `isVaxmlMode`, `globalRescale`, `mmPerUnit`, the limits `minX`...`maxZ`, the information
fields (`infoTitle`...), `stlHash`, `totalTriangles`, and whatever the SPV writer saves with the model (to check: the
scale ball, quadric reduction, the view matrix). One project can hold several pieces (SP2, Import SPV). SPIERSview opens
one file a run today; the manager makes a fresh project for it (and for any later File > Open).
Then move the globals in one group per commit, lowest risk first, baseline row first where no row sets a non-default
value. Code outside `gui/` takes `Project &project`; GUI code looks it up once per function.

Done so far:
- `Project` (`project/project.h`, GUI thread only, no locks: SPIERSview's pool work is `blockingMap` waited for by the
  GUI thread), `ProjectManager` (`project/projectmanager.h`, made by `MainWindow`'s constructor with a fresh project)
  and `requireProject()`. `tst_projectunit` (`tests/projectunit`, no window) tests them.
- The information fields (`ProjectInformation`, `Project::information()`), after the `information` baseline row.
- The file-kind flags (`ProjectFileState`, `Project::fileState()`: `isSP2`, `sp2Lock`, `containsPresurfaced`,
  `containsNonPresurfaced`, `isVaxmlMode`, `stlHash`); `SVObject` takes its `Project &` in its constructor. `sp2Lock` is
  only on while an `.sp2` file's pieces are read, so no golden sees it on.
- The open file (`fileName`, `isFileDirty`, `isFileLoaded`, `currentFile` in `ProjectFileState`; user, 2027-01-01). The command
  line's file and link name are not the project's: `main()` hands them to `MainWindow::setStartupArguments()` (the tests too),
  and `StartTimer_fired()` copies the start-up file into the project. On macOS a FileOpen event asks
  `MainWindow::openFileName()` whether a file is open (commit `22de9a7` needs a Mac build).
- The scale and box (`ProjectGeometry`), the triangle counts (`ProjectTriangleCounts`; `MarchingCubes` takes a `Project &`),
  and the lists: `Project::spvs()` (the pieces, one `SPV` per file) and `Project::objects()` (every object and group, in tree
  order). The project holds these pointers but does not own them yet (user, 2027-01-01): `KillSPV()` and the commands
  that remove objects delete them, and nothing deletes them at exit, as before. `Project` owns and deletes them in
  stage 4, once the graphics buffers are off `SVObject` (deleting them needs the OpenGL context today).
- A script adds `const ProjectPtr project = requireProject();` at the top of each GUI function it changes: check
  constructors by hand (in `MainWindow`'s the manager is made there, so the lookup found no project and every row crashed).
- Pass the project in, as SPIERSedit (user, 2027-01-01): a class or function outside `gui/` that needs the project takes
  `Project &project` (`SPVReader`, `SPVWriter` and `VAXML` in their constructors, kept as `m_project`); only `gui/` code
  calls `requireProject()`, once at the top of a function, and passes `*project` down.
- The live link (`LiveLink`) drives the window throughout, so it moved to `gui/mainwindow/livelink`, as SPIERSedit's.
  `fullcheck.sh` prints `guard=0` when nothing outside `gui/` looks the project up.

## Stage 3: view state and preferences (done; homes agreed 2027-01-01)

Only `mainWindow` is left in `app/globals.h` (to be named `g_mainWindow` in stage 5).
- What the SPV file saves with the model (grid switches, background and grid colours, scale ball, the three lights and
  `ShadowMode`): `ProjectViewSettings`, `Project::viewSettings()`. `globalMatrix`, which the VAXML reader works out from
  the model's box, is in `ProjectGeometry` beside `globalRescale`.
- The camera counters (`rotationX`...`transformZ`, `currentFOV`): `ViewState` (`gui/views/viewstate.h`), a member of
  `GlWidget` (`viewState()`). `setSamples()` replaces the widget and copies it, and the screen ratio, to the new one.
  Baseline row `moveView` moves the view.
- The screen ratio (`applicationScaleX/Y`): `GlWidget` members; `MainWindow` keeps the ratio and passes it on whenever
  there is a view (resize events come before it is made). `currentScreen` is a local of `updateScreenRatio()`.
- `surfaceFormat`: a local of `main()`, made the default format; `GlWidget` takes `QSurfaceFormat::defaultFormat()`, so
  the test program's views now have the program's format (commit `6e51b31` needs a Mac build).
- Deleted, unused: `availableScreens`, `cubeBuffer`, `validprogbar`, `nextActualDlist`, the global `defaultClipAngle`
  (their dump fields went with them, the one golden change of the stage).
- Left for later: `macClickedNoForUpdateDownload` is a `SPIERScommon` global (`netmodule`), shared with the other programs.
  Preferences saved with `QSettings` (only the theme and the Blender path today) would go into an `AppSettings` if more appear.

## Stage 4: model code free of the window (GL resources decided 2027-01-01)

- `SVObject`, `SPVReader`, `SPVWriter`, `VAXML` and the exporters reach `mainWindow` (progress labels, menu check
  states, message boxes). Progress through a small interface (as SPIERSedit's `WorkProgress`), options passed in as
  values, questions and failures through handlers the GUI sets; worker threads never show dialogs.
- GPU buffers (`SurfaceBuffers`, `boundingBoxBuffer`) move off `SVObject` into the 3D view, keyed by a run-time object
  id (user's decision: testability first), so the model needs no OpenGL context and can have unit tests like SPIERSedit's
  `tst_projectunit`. The view is told when a surface changes and uploads again. First, as a baseline commit, the dump
  records per object what was uploaded (buffer groups, vertex and index counts): the goldens do not see the graphics
  card today, so the move could not be proved without it. Until then projects are deleted on the GUI thread with the
  context current.
Done so far: baseline rows (`e3b49da`: the dump's `uploaded` line per object; `antiAliasing`: `setSamples()` replaces
the widget). `SVObject::id` (`Project::newObjectId()`). `SurfaceLayout` (`surfacing/`): the drawn groups and patch
bounds as plain data, which `isDrawnFromSlabs()` and `updateSurface()` read. The buffers are `GlWidget`'s, by id, sent
through `SurfaceUploads` (`project/surfaceuploads.h`), which `MainWindow` gives the project (`setSurfaceUploads()`, moved
in `setSamples()`); a deleted object's destructor calls `forget()`. `fullcheck.sh` prints `glguard=0` when `io/`,
`project/` and `surfacing/` hold no OpenGL.
The model code no longer reaches the window (user's decisions, 2027-01-02; be consistent with SPIERSedit wherever possible):
- Menu switches the model uses are `Project` values: `ProjectOptions` (`options()`: Auto Resurface, Save Memory, Quadric
  Fidelity Reduction, Export Hidden Objects; the SPV saves Save Memory and Quadric Fidelity Reduction, the other two may
  be added to it later) and `ProjectViewSettings::showScaleBall`. A tick writes the project on `toggled` (before its `triggered()` slot);
  `MainWindow::showProjectSwitchesInMenus()` sets the ticks after every read. The dump prints a line if a tick disagrees.
- Progress: `WorkProgress` (`app/workprogress.h`, as SPIERSedit's), passed in: the readers, writer, `VAXML` and
  `MarchingCubes` take it in their constructors, `SVObject`'s functions as their first parameter. `MainWindow` implements
  it (the two bars, `keepResponsive()` = `processEvents()`, `ask()` for "Open What Is There").
- Failures: `reportFailure()` (`app/failurereport.h`, as SPIERSedit's), shown by the handler `MainWindow` sets.
- Refreshes: `ProjectListener` (`project/projectlistener.h`), held by the project (`setListener()`), called where the
  refreshes were (they run between objects being surfaced; `workStarted()`/`workFinished()` disable the commands
  that remove or export objects while a read lets input through).
- `fullcheck.sh` prints `windowguard=0`, with no exception since the VAXML download was removed (below).
Next: `Project` owns its pieces and objects, then the tree rows.
- `SVObject::widgetitem` (a tree row) moves into the panel, keyed by a run-time object id, as SPIERSedit's panels (agreed).

## Removed: the VAXML download (user, 2027-01-02)

Removed as a security concern, to be thought about again if it is wanted. How it worked, so it can be reinstated:
- A VAXML file's `<object>` may hold a `<url>` beside its `<file>` (the mesh, STL or PLY, by path from the VAXML file's
  folder). `VAXML::readVAXML()` read it into `VAXMLObject::url`; the finalised-file reader (`readSPVF()`) read it too but
  never used it ("will ignore in practice"), and `writeVAXML()` never writes one.
- When an object's file was missing and it had a URL, `readVAXML()` made the folders the file name needed
  (`QDir::mkpath`), then `NetModule::doDownload(url, path, the window's lower progress bar)` (`SPIERScommon`) fetched it
  with a `QNetworkAccessManager` GET (user agent "SPIERS") straight into that path, while the reader looped on
  `processEvents()` until `downloadDone` or `downloadError`. An error ended the read with "Problem downloading referenced
  file ... from URL ...". No test, fixture or example used it, and the manual does not mention it.
- The problems: opening an untrusted file made SPIERSview fetch any URL and write the result to any path the file
  named (the name was not checked, so `../` or an absolute path wrote outside the folder). A failed download ended
  the program with an integer divide by zero (fixture `tests/data/vaxml/url`, port 9 on the local machine, where
  nothing listens; most likely `NetModule::progress()` dividing by a total of 0). The wait was a busy loop that let
  user input through.
- To bring it back safely: only file names inside the VAXML file's folder (as the reader now requires of every mesh),
  ask the user before any download, report progress through `WorkProgress`, guard the divide in
  `NetModule::progress()`, and test it against a local server. `NetModule::doDownload()` is still in `SPIERScommon`,
  unused.
- A mesh file name must lead to a file in the VAXML file's folder or below (`isFileNameInsideFolder()`,
  `io/filenameinside.h`, tested in `tst_spvfilecheck`; row `open_outsideVaxml`): no `..` out of it, no absolute path,
  drive or colon. Applied to every mesh, not only downloads (user, 2027-01-02).
- `readVAXML()` still reads `<url>`, so files that have one open as before when the mesh is there; a missing mesh is
  "referenced file ... does not exist", URL or not (`open_urlVaxml`).

## Removed: the VAXML hash request (user, 2027-01-02)

Removed with the download, as a network request made just by opening a file. How it worked:
- `readVAXML()` made an MD5 hash of the meshes it read (`shasharray`; still stored as `ProjectFileState::stlHash`) and
  called `NetModule::checkHash()` (`SPIERScommon`), which sent a GET for `https://spiers-software.org/<hash>.txt`.
- The answer's first line, if it began "(c)" or "(C)", replaced the first comment of the model's information that began
  so, or was put before the comments: a copyright line for known published models.
- It never worked as meant: the `NetModule` was a local of `readVAXML()`, destroyed when the reader returned, so the
  answer could not arrive; and `NetModule::doingHash` was never initialised, yet every reply was routed by it. The
  request still went out on every VAXML open, the tests included.
- To bring it back: ask or tell the user first, keep the module alive until the reply (or give up after a time), pass
  the comments to update by value through a signal rather than a pointer into the project, and initialise the flags.

## Stage 5: structure and clean-ups

Split `mainwindow.cpp` (about 4,800 lines) by topic; panels as classes with their forms if wanted; new-style
connections (4 `SIGNAL()` left); `...Impl` to `...Dialog`; enums for int codes; camelCase names (tools in
`tools/refactor/`); logging categories; unused code removed; AStyle once at the very end.

## Open items for the user

- Whether Import Replacement should accept SPIERSedit exports (version 1000 and up), which it refuses as "too old".
- Decided: the test helpers (dialog responder, golden comparison) stay copied per program, not in `SPIERScommon`.
- Commits touching the macOS branch of `main.cpp` need a Mac build.

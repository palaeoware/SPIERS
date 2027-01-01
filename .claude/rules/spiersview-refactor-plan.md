# SPIERSview Refactor: Plan and Progress

Goal (user, 2027-01-01): refactor SPIERSview as SPIERSedit was (`refactoring-playbook.md`): one open project held by a
project manager, almost every global replaced by a class that is passed in or reached through its owner, and a source
folder layout like SPIERSedit's. Behaviour does not change: each stage is proved by `tst_viewcore` and its golden files
(`spiersview-testing.md`). Branch: `spiersview-foundation` (from `foundation-cleanup`).

Decisions marked **(ask)** are the user's; ask with a recommendation before starting that stage.

## Stage 0: safety net (done)

- SPV fixtures of known shapes made by SPIERSedit's writer (`SPIERSedit/tests/spvfixtures`), committed in `SPIERSview/tests/data`.
- `SPIERSview/spiersviewsources.pri` shared by the application and the tests.
- `tst_viewcore` (a scenario a process, golden files), fixtures written by SPIERSview itself (v11, presurfaced, SPVF,
  SP2, VAXML, a cut file), the scripts in `SPIERSview/tests/scripts`, `spiersview-testing.md`.
- The dump watches every global that is not about the screen; `viewSettings` sets the saved view globals (colours,
  grid, lighting, menu switches) away from their defaults and saves and reopens. Checked that the net fails: flipping
  the mirror in `MakePolyVerts` and swapping two writer fields failed 45 of 52 rows.
- Still to add before stage 2: a row for SPIERSview's end of the live link (`livelink.cpp`, which stage 2 rewrites):
  play SPIERSedit through `LinkChannel` and `linkmessages` (send a model, then an edited slice) and dump.

## Stage 1: source folders **(ask: now or later)**

A pure move (`git mv`, include paths rewritten, nothing else), proved by unchanged goldens and the file list check.
Proposed layout under `SPIERSview/src`, includes written from `src` (`#include "project/svobject.h"`):

| Folder | Files |
|--------|-------|
| `app/` | `main`, `globals` (until empty), `staticfunctions` |
| `project/` | `spv`, `svobject`, `compressedslice`, `meshdata`, later `project`, `projectmanager` |
| `io/` | `spvreader`, `spvwriter`, `spvfilecheck`, `vaxml`, `vaxmlgroup`, `vaxmlobject`, `objexporter`, `fbxexporter`, `blenderbridge`, `livelink` |
| `surfacing/` | `marchingcubes`, `marchingcubestables`, `slicesurfacer`, `surfacepatches`, `meshfilters`, `dataconnectivityfilter`, `isosurface`, `scalarfieldlayer` |
| `gui/mainwindow/` | `mainwindow` (split by topic in stage 5) |
| `gui/dialogs/` | `aboutdialog`, `settingsimpl` (later `SettingsDialog`), `movetogroup` (later `MoveToGroupDialog`), `quickhelpbox`, `quickhelpdialog` |
| `gui/views/` | `gl3widget`, `surfacebuffers`, `scalegridoverlay`, `fullscreenwindow`, `positionclickhandler` |
| `zlib/` | unchanged (embedded zlib stays, CLAUDE.md) |

Ripple: the four unit test `.pro` files (`../../src/slicesurfacer.cpp`, ...) and the build snippets in `qmake-build.md`.
Stray files to ask about before deleting: `src/qrc_sview.cpp` (generated, in no build file), `src/blender_scripts.qrc`
(in no build file; `view.qrc` has the Blender script).

## Stage 2: Project and ProjectManager **(ask: names, contents)**

Recommended: `Project` (`project/project.h`) and `ProjectManager`, as in SPIERSedit, holding what is loaded: the
`SPVs` and `SVObjects` lists, `fname`, `isFileDirty`, `isFileLoaded`, `isSP2`, `sp2Lock`, `containsPresurfaced`,
`containsNonPresurfaced`, `isVaxmlMode`, `globalRescale`, `mmPerUnit`, the limits `minX`...`maxZ`, the information
fields (`infoTitle`...), `stlHash`, `totalTriangles`, and whatever the SPV writer saves with the model (to check: the
scale ball, quadric reduction, the view matrix). One project can hold several pieces (SP2, Import SPV). SPIERSview opens
one file a run today; the manager makes a fresh project for it (and for any later File > Open).
Then move the globals in one group per commit, lowest risk first, baseline row first where no row sets a non-default
value. Code outside `gui/` takes `Project &project`; GUI code looks it up once per function.

## Stage 3: view state and preferences **(ask: homes)**

Rotation, translation, `currentFOV`, `globalMatrix`, clip angle, the scale grid switches and colours, the background
colour, lighting (`mainLight*`, `secondaryLight*`, `headlight*`, shadows), screens and surface format: recommended into
the GL widget or a `ViewState` (GUI thread only); any that the SPV file saves go to `Project` instead. Preferences saved
with `QSettings` (only the theme and the Blender path today) into an `AppSettings` if more appear.

## Stage 4: model code free of the window **(ask: GL resources, tree rows)**

- `SVObject`, `SPVReader`, `SPVWriter`, `VAXML` and the exporters reach `mainWindow` (progress labels, menu check
  states, message boxes). Progress through a small interface (as SPIERSedit's `WorkProgress`), options passed in as
  values, questions and failures through handlers the GUI sets; worker threads never show dialogs.
- GPU buffers (`SurfaceBuffers`, `boundingBoxBuffer`) live on `SVObject`; deleting a project needs a current context.
  Options: keep them there and destroy projects only on the GUI thread with `makeCurrent()`, or move them into the GL
  widget keyed by an object id. This is the trap particular to SPIERSview.
- `SVObject::widgetitem` (a tree row) in the model: SPIERSedit moved rows into its panels, keyed by a run-time id.

## Stage 5: structure and clean-ups

Split `mainwindow.cpp` (about 4,800 lines) by topic; panels as classes with their forms if wanted; new-style
connections (4 `SIGNAL()` left); `...Impl` to `...Dialog`; enums for int codes; camelCase names (tools in
`tools/refactor/`); logging categories; unused code removed; AStyle once at the very end.

## Open items for the user

- The pre-existing bugs in `spiersview-testing.md` (uninitialised group colour and SPV fields): fix each in its own commit?
- Whether Import Replacement should accept SPIERSedit exports (version 1000 and up), which it refuses as "too old".
- Whether the shared test helpers (dialog responder, golden comparison) move to `SPIERScommon` (then SPIERSedit's full
  check runs too) or stay copied.
- Commits touching the macOS branch of `main.cpp` need a Mac build.

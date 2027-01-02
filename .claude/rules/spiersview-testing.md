# Changing SPIERSview Safely: Tests, Fixtures and Golden Files

The SPIERSview safety net, made at the start of its refactor (branch `foundation-cleanup`, 2027). The method is
SPIERSedit's (`spiersedit-testing.md`, `refactoring-playbook.md`): baseline test first, golden files never change in a
refactor, one coherent change per commit, the full check before every commit.

---

## The test programs

`SPIERSview/tests/tests.pro` builds them all (shadow build; not part of `SPIERS.pro`):

| Program | Tests |
|---------|-------|
| `tst_viewcore` (`tests/viewcore`) | Characterisation tests: a real SPIERSview window opens, saves, exports and filters the files in `tests/data`; text dumps are compared with `tests/viewcore/golden/*.txt` |
| `tst_surfacing`, `tst_surfacepatches`, `tst_sliceupdates`, `tst_spvfilecheck` | Unit tests of the surfacing code and the SPV file check (see `qmake-build.md`) |

`tst_viewcore` builds every SPIERSview source through `SPIERSview/spiersviewsources.pri`, as the application does (its
`.pro` adds only `src/app/main.cpp`). Add new SPIERSview files to the `.pri`, never to `SPIERSview.pro`. The test program's
`main()` is `viewcoremain.cpp`: no test source may share a file name with a SPIERSview or SPIERScommon source (the MSVC
makefiles find sources by name, see `spiersedit-testing.md`).

## How tst_viewcore works

- SPIERSview opens one file a run and keeps it in globals, so **each test row runs one scenario in a process of its own**:
  the test (`tst_viewcore.cpp`) starts `tst_viewcore --scenario NAME --file F --work DIR --out OUT [--second F2]`, reads
  the lines it wrote and compares them with `golden/<row>.txt`. A row that writes a file opens it afterwards in a second
  process (`[reopened ...]` in the golden).
- The scenario process (`viewscenarios.cpp`) sets the `fname` global, makes a `MainWindow`, waits for its OpenGL
  context, and calls `StartTimer_fired()` as the program's start does (no update check, no file dialog). It runs inside
  `QApplication::exec()`: `QCoreApplication::quit()` does nothing outside an event loop. A quit request (SPIERSview quits
  when the first file cannot be opened) is swallowed and shown as `quit requested = yes`.
- Commands run through the window's slots by name (`invoke("on_actionSave_As_triggered")`), as the menus run them.
  Dialogs are answered by `ViewDialogResponder`: queued one-shot answers (file, number, message box button), otherwise
  a message box gets its default button and is logged, and any other dialog is rejected and logged as unexpected.
  `Qt::AA_DontUseNativeDialogs` is set so file dialogs can be answered.
- It needs a real OpenGL 4.1 context: the object code calls `gl3widget->makeCurrent()` throughout, so an offscreen
  platform does not work. Windows flash up while it runs; leave the machine alone.
- The files opened are copies in a temporary work folder (saving writes beside the file opened, `Save Changes` over it).
  `SPIERS_TEST_KEEP_FILES=1` keeps the work folders.
- `viewstatedump.cpp` is the one place that reads SPIERSview's state for the goldens: the model (file state, scale,
  limits, information fields, the pieces), every object (settings, matrices, boxes, the stored slices, the marching
  cubes slabs hashed exactly as integers, the final mesh after filters rounded to 3 decimals before hashing), and the
  object tree and pieces list as shown. **While globals move into classes, change only the dump** (and the scenarios,
  if they read a global): the golden files must not change.
- Files written are hashed byte for byte. The export hashes (STL, OBJ, FBX, DXF) and the SPV bytes were recorded with
  MSVC on Windows; a compiler that rounds floats differently (FMA contraction on ARM, for one) may give other bytes.
  If that happens on macOS or Linux, change those rows to compare parsed, rounded values rather than re-record them.

The `liveLink` scenario listens as SPIERSedit would (a `QLocalServer` named `spiersview-viewcore-link`, set as `linkName`
before the window starts), then sends Load, Slices (a filled slice, an emptied one, ones that do not fit, another
model's), Looks and a second Load, and closes the link. The live link is a proof of concept that will be reworked
(user, 2027-01-01): its golden pins today's behaviour for the refactor and is expected to change with that work.

## Test data (`SPIERSview/tests/data`, README there)

- `spv/`: SPV files made by SPIERSedit's real writer from projects built in memory with masks and segments of known
  shapes (`SPIERSedit/tests/spvfixtures`, `make_spv_fixtures`; `manifest.txt` has each object's voxel count). SPIERSedit's
  slice positions (`stretches`) are positions, not spacings.
- `viewer/`: files SPIERSview itself wrote from those, on the code before the refactor: version 11 compact saves, a
  presurfaced save, a finalised `.spvf`, and `shapes_cut.spv` (cut short, for the "Open What Is There" question).
- `sp2/` (an `.sp2` listing two SPV files beside it), `vaxml/groups/` (a VAXML file and its STL files), `old/` (the two
  samples from before the tests: version 1000 from SPIERSedit's legacy exporter, version 10 from SPIERSview).
- The tests never regenerate these files: every developer tests the same bytes. `tests/data/.gitattributes` keeps
  their bytes as they are (`-text`). A fixture changes only on purpose, with its golden files in the same commit.

## Running

Git Bash, from the repository root (settings as SPIERSedit's scripts: `SPIERS_BUILD_DIR`, `QTDIR`, ...):

```bash
S=SPIERSview/tests/scripts
$S/build.sh                  # the test programs, in $SPIERS_BUILD_DIR/viewtests
$S/build.sh --qmake          # after adding, removing or renaming a file
$S/runtests.sh quick         # unit tests and tst_viewcore; prints unit=0, viewcore=0
$S/runtests.sh one viewcore scenario:open_groups     # one row
$S/fullcheck.sh mychange     # the full check, about 5 minutes
```

A clean full check prints `build-viewtests=0`, `unit=0`, `viewcore=0` twice, `build-viewapp=0`, `guard=0` (no project
lookup outside `gui/`), `glguard=0` (no OpenGL in `io/`, `project/` or `surfacing/`), `windowguard=0` (those folders do not reach the window:
no `mainWindow`, `QMessageBox`, `processEvents`, `ui_mainwindow` or `gui/` include) and `eol=0`. Afterwards
`git status` must show only your own edits. Recording a golden for a new row (only on code known to be right):
`SPIERS_UPDATE_GOLDEN=1 $S/runtests.sh gold viewcore scenario:NEWROW`, then keep only the new file. Run the rows at
least three times before trusting a new golden: uninitialised memory shows up as a golden that changes between runs.

Intermittent timeouts (about one row in 350: `rescale_scaled`, `exportObj_groups`, `saveAs_pairSp2`) were the scenario
process hanging while it left the event loop, after its output was written (the step trace showed "output written").
Since 2027-01-02 it ends with `std::_Exit()` right after writing the output, as `main()` does after the loop. A row that
times out prints its steps: if one does again, note which step it stopped at.

## Known pre-existing bugs (do not fix silently)

Found by the first runs of `tst_viewcore`. A bug found is left out of the goldens until the user agrees a fix (each in
its own commit, with the golden change it brings). None is open.

Fixed: a group's `SVObject::Colour` was never set (groups saved whatever was in memory); it starts at 0 0 0 since
2027-01-01. Files saved before then (`tests/data/viewer/groups_v11.spv`, `groups_presurfaced.spv`) keep the random
bytes they were saved with. `SPV`'s constructor left `PixPerMM`, `SlicePerMM`, `SkewDown`, `SkewLeft`, `MirrorFlag` and
`bright` unset, and the VAXML and SPVF readers never set them; since 2027-01-01 they start at 1, 1, 0, 0, no and 0.

Behaviour the goldens pin that may be unintended (ask before changing): Import Replacement refuses any file read by
`SPVReader::version5Below()` (SPIERSedit exports, version 1000 and up) as "format too old".

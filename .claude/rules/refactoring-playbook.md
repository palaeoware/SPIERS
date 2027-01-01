# Refactoring Playbook: What SPIERSedit Taught, for SPIERSview and SPIERSalign

From December 2026, SPIERSedit was rebuilt from the inside on the branch `foundation-cleanup`, in about 380 commits,
without changing what the program does. Several bugs were found and fixed on the way, each agreed with the user first.
This file records how that was done and what was learned, so the same can be done to SPIERSview and SPIERSalign.
Read it before starting a structural change to either program.

SPIERSedit's result is described in `spiersedit-architecture.md` (where state lives, threads, locks, folders) and
`spiersedit-testing.md` (the method, the full check, the test scripts). This file is the route that got there, with the
pitfalls, and a plan for the other two programs.

---

## 1. Where SPIERSedit started

- About 200 global variables in `globals.h`, read and written from every file, including from worker threads.
- One global recursive mutex taken by hand in some places; other code used the same globals with no lock.
- A `Project` class that existed but held nothing.
- `MainWindow` split into `mainwindow.cpp`, `mainwindow2.cpp` and `mainwindow3.cpp` arbitrarily (about 7,000 lines).
- Data code (file reading, generation, export) that opened dialogs, read widgets and reached the window through a global.
- A fatal `Error()` that quit the program on any failure, including a file that could not be read.
- Int codes for modes and shapes (`0 = square, 1 = round`), PascalCase and short cryptic names, C-style casts,
  commented-out code, old `SIGNAL()`/`SLOT()` connections, `qDebug()` everywhere.
- No automated tests.

SPIERSview and SPIERSalign are in that state now (section 6).

## 2. What was done, in order

The order mattered: each stage made the next one safe. Commits are on `foundation-cleanup` (stages 0 to 5, and part of 6, were
merged to `master` in PRs #46 to #48).

| Stage | What | First commits |
|-------|------|---------------|
| 0. Safety net | Sources listed once in `spierseditsources.pri`, shared by the application and a test program. Characterisation tests drive a hidden `MainWindow` (New, Open, Save, brushes, generation, undo, export, the 3D preview thread) and compare text dumps of the state with golden files. Synthetic datasets made by the tests themselves. Benchmarks of slice load, render and generate, with a recorded baseline. Concurrency stress tests. A manual smoke checklist for what tests cannot see. | `de14ba5` |
| 1. Foundation | `Project` held through `QSharedPointer` (a worker keeps its project alive); one `QReadWriteLock` per data group (files, objects, pixels, view); getters return copies; compound edits through `update...()` / `with...()` lambdas; lock order written down. Unit tests for `Project` and `ProjectManager`. | `326eeaa`, `c848e64` |
| 2. Globals into `Project` | One global (or one coupled set) per commit, lowest risk first: metadata, geometry fixed after load, file lists, counts, object lists, pixel buffers. Each global swapped for an accessor at exactly the same reads and writes, so behaviour (quirks included) and the goldens stay unchanged. A baseline test first wherever no test exercised a non-default value. | `72609dc` ... `b7fe18d` |
| 3. Lifetime and locking | A fresh `Project` for each New, Open and Import (`901f044`). The legacy mutex retired: the slice cache and pixel buffers moved into `Project` with their own locks, the preview builder given its own buffers. Slice files written on a background thread (`SliceWriter`). | `901f044`, `bbf1a53`, `e736b69` |
| 4. The other globals | Project settings saved in the `.spe` into value types in `Project` (`ProjectOutputSettings`, `ProjectDisplaySettings`, ...). Program preferences into `AppSettings`. GUI state shared by several files into `GuiState` (GUI thread only). State used by one class into that class. Only `g_mainWindow` is left. | `5f9a30a` ... `5be9a96` |
| 5. Names and files | Classes PascalCase with matching lower-case file names; `...Impl` dialogs renamed `...Dialog`; `MainWindow` regrouped by topic (`mainwindowfile.cpp`, `mainwindowmasks.cpp`, ...); unbuilt files and uncalled functions deleted; enums for int codes. | `311de92`, `3437cb5`, `4418b1b` |
| 6. Features found missing | Undo redesigned (changes only, curves and panel settings as steps, objects named by run-time ids, not list positions); Escape stops long work; progress dialogs. These were the user's requests, not refactoring; they are SPIERSedit-specific. | `fca43a8`, `c6836f3` |
| 7. Panels | Each docked panel's contents became a class with its own form (`MasksPanel`, `SegmentsPanel`, ...), promoted into `mainwindow.ui`. | `a5415ad` ... `f353540` |
| 8. Folders and layers | `src/` split by area (`app`, `project`, `undo`, `io`, `processing`, `ml`, `gui/...`), includes written from `src`. Then the rule "nothing outside `gui/` includes a `gui/` header", reached by splitting each offender: drawing from computing, dialogs from file writers, questions and progress passed in as callbacks or small interfaces (`WorkProgress`, `MLProgress`, `MLInterfaceListener`, failure handlers). | `eac813d`, `e4d4be5` ... `3d36688` |
| 9. File format | The `.spe` reader and writer into `io/spe/`: a plain `SpeData` struct, a write and read function per section side by side, the optional tail as a table, and tagged chunks for new data with a copy-safe bit. The format pinned byte for byte by tests first. | `0939506`, `9d08f1f`, `7376b2d` |
| 10. Failures do not quit | `Error()` removed: each failure reports through a handler the GUI sets (Retry, Continue without it, Keep trying later, Stop) and the program carries on with a safe stand-in. | `6e6ef8b` ... `6bf646a` |
| 11. Long work out of dialogs | Work done inside `ProgressDialog` moved into `io/` and `processing/`, taking a `WorkProgress &`. Slice file code split by buffer type into `io/slices/`. | `d318021`, `bd5d9b9` |
| 12. Pass the project in | Code outside `gui/` takes `Project &project` as a parameter and never looks it up; GUI code takes `requireProject()` once per function. Checked by a grep in the full check. | `70e590c` ... `76c5c1e` |
| 13. Clean-ups | Named limits for bare numbers, C++ casts, commented-out code removed, camelCase for functions, slots, fields, form objects and locals, unused public members removed and internal ones made private, logging categories per folder, new-style connections only. | `f03b611` ... `0de5b4f` |
| 14. Formatting | AStyle over everything in one commit at the very end. | `a003e1a` |

## 3. The method

These are the rules that kept 380 commits from breaking the program. They are in `spiersedit-testing.md` too; here
with the reasons.

1. **Tests before any change.** A refactor is proved by tests that pass before and after. Characterisation tests
   (record what the code does now, right or wrong) are enough; you do not need to know what it should do.
2. **Baseline test first, on the old code, in its own commit.** Before touching something no test exercises with a
   non-default value, add the test, record its golden file on the unchanged code and commit it. The goldens alone
   often only ever see default values: moving a global no test sets to anything else proves nothing.
3. **Golden files never change in a refactor.** If one changes, stop and find out why. A golden changes only for a
   bug fix the user agreed, in its own commit with the reason in the message.
4. **One coherent change per commit**, then the full check, and commit only when all of it passes. Small commits also make
   `git bisect` quick when a regression turns up later.
5. **Bugs found on the way are written down, not fixed silently.** Ask the user; fix each in its own commit with a
   test. A bug the change itself introduced is fixed at once, with a test. Dozens of old bugs were found this way
   (crashes, memory reads past the end, an export deadlock, settings that did not save).
6. **Design decisions are the user's.** Who owns a piece of state, which class something goes in, whether a file
   format changes: ask, with a recommendation and the reason.
7. **Swap like for like first, change behaviour later.** Moving a global into a class kept every read and write
   where it was, even odd ones. Reset rules (what a new project starts with) changed once, on purpose, when each
   project became a fresh object.
8. **Pure moves are checked mechanically.** For a file split or regroup: count the code lines before and after and
   check that every function lands exactly once. For renames: the compiler finds every use once the old name is gone.
9. **Format last.** AStyle during a series of refactors buries the real changes in each diff. Run it once at the end;
   afterwards format new changes as you go.
10. **Line ends.** Sources are LF. A Python edit on Windows must open files with `newline=''`.

## 4. Tools and techniques that worked

- **Delete the declaration to find the uses.** To move a global: add the accessor, delete the `extern`, let the
  compiler list every use, convert them. The same for renames and for making a member private.
- **The tools are in `tools/refactor/`** (README with worked examples; Claude Code skill
  `spiers-refactor-tools`): renaming by a map, renaming class members with a build-and-fix loop, the
  clang-tidy naming chain, making members private, casts, commented-out code, logging categories and the
  slot name check, with `selftest.py`. The points below say what each technique is for.
- **Scripted edits for repetitive changes**, with a compile-and-fix loop: rename a name in every file (skipping
  comments and strings), the build lists what it missed or broke, repeat. Keep each map of old to new names in
  the commit message or the session notes.
- **clang-tidy for local variable and parameter names.** `readability-identifier-naming` with `LocalVariableCase`
  and `ParameterCase` set to `camelBack` (prefixes `m_` and `g_` ignored), run per folder with `--export-fixes`, then
  the fixes merged, de-duplicated and applied a folder per commit. A `compile_commands.json` can be made from a qmake
  Makefile's compile lines (driver `clang-cl` on Windows). On Windows the `--header-filter` must match backslash
  paths (`SPIERSedit.src`, not `SPIERSedit/src`). clang-tidy does **not** see a new name clashing with another in a
  nested scope or a member: build afterwards with the hiding warnings on (`build.sh --hiding-warnings`, MSVC
  C4456-C4459) and give such names a longer form (`x` → `pixelsX`).
- **Mechanical checks in the full check.** A grep that must print nothing turns an architectural rule into a test
  (SPIERSedit's: no `requireProject()` outside `gui/`). Others used once: every `on_<widget>_<signal>` slot still
  names a form object; no "No matching signal" lines in the test logs; a temporary counter on a getter to find
  per-pixel calls.
- **A counter in the class for unguarded access.** `Project` counts pixel buffer accesses made without the lock;
  every test suite requires zero. A cheap way to test a locking rule everywhere at once.
- **Real data as an opt-in suite.** `RealData` runs the manual checklist on the user's datasets, copied first so the
  originals are never written. Found what synthetic data could not (an SPIERS 1.1 import, ML on a large stack).
- **Test scripts**: `SPIERSedit/tests/scripts/` (`build.sh`, `runtests.sh`, `fullcheck.sh`), described in
  `SPIERSedit/tests/README.md` and `spiersedit-testing.md`. Copy and adapt them for the other programs.
- **Check that a check can fail.** A broken setup reports nothing too: the clang-tidy chain once reported no
  names because clang-tidy never started, and `build.sh` once printed `build-tests=0` for a broken build.
  Before trusting a new check, feed it something it must catch (a badly named local, a line of non-C++).

## 5. Pitfalls (each cost time once)

Qt and widgets:
- `connectSlotsByName` connects every `on_<object>_<signal>` slot of the window to a child of that name anywhere
  below it, panels included: a slot on both the window and a panel runs twice. Renaming a form object silently
  disconnects its slot (no error); rename the slot with it and check.
- uic drops a form `<connection>` whose widgets are not both in the form, with only a build warning ("Invalid
  signal/slot connection"). When moving widgets to another form, move their connections too.
- Docks and toolbars keep their object names: `QMainWindow::saveState()` stores them, and a renamed one loses the
  user's saved layout.
- New-style connections still call a slot while the receiver's children are being deleted (old string connections
  did not): disconnect in the destructor where a slot reads child widgets.
- Never rebuild a tree or list inside its own selection-change signal (it deletes items Qt is still using): defer it
  with `QTimer::singleShot(0, ...)`.
- `QProgressDialog::setValue()` on a modal dialog processes user input: keep progress dialogs non-modal and use
  `processEvents(QEventLoop::ExcludeUserInputEvents)`.
- An override of `QMainWindow::event()` must pass events on to `QMainWindow::event()`, or the dock separators stop
  dragging.
- A panel's constructor runs inside `setupUi()`: it cannot reach the window or the project yet.
- The QSS hard rules in `theme-system.md` (no rules on spin boxes, no global `QWidget` background, ...).

Threads and lifetime:
- Worker threads never show dialogs; they return a failure for the GUI thread to report.
- A function that takes a lock must not run on a pool thread while the GUI thread holds that lock and waits for the
  pool (`blockingMap`): deadlock. Pool code takes buffers and values as parameters.
- A lambda run later (`connect`, `singleShot`) must look the project up when it runs, not capture a local: the
  project may have been replaced.
- Destructors of model objects must not reach the open project: objects of a replaced project are deleted while
  another one is open.
- Something that holds a shared pointer to the project (a cache, a worker) keeps a replaced project alive; give it
  the new project or drop it when the project changes.

Tests:
- Tests share one window: controls and settings changed by one test leak into the next. Reset them, or set the
  model directly. The harness swaps the developer's `QSettings` for fixed values and restores them.
- Every path that can show a message box needs an automatic responder (`DialogResponder`), or the test hangs.
- Guard against `exit()`: SPIERSedit's runner turns an `exit()` during the tests into a failure.
- `SPIERS_UPDATE_GOLDEN=1` rewrites every golden file the run touches: keep only the one you meant and restore the
  others.
- After adding, removing or renaming a source file, rerun qmake in every build folder (also after `git stash` of a
  change that adds files).
- Benchmarks swing with the machine's state (by up to 2x): compare old and new code in the same session.

## 6. Applying this to SPIERSview and SPIERSalign

Neither program has tests yet, so both start at stage 0. Share what can be shared: the harness pieces that are not
SPIERSedit-specific (dialog responder, settings guard, exit guard, golden file comparison) could move to a small
test helper under `SPIERScommon` once a second program needs them. Remember that a change in `SPIERScommon` affects
all four programs: build and run each.

### SPIERSview (about 19,000 lines)

What is there now:
- 74 globals in `globals.h` (`mainWindow`, file state such as `isFileDirty`, `isFileLoaded`, `fname`; view state
  such as rotation, translation, `currentFOV`, `globalMatrix`; scale grid and background colours; lighting; the
  model's information fields `infoTitle`, `infoAuthor`, ...), plus the loaded data as the globals `SPVs`
  (`spv.h`) and `SVObjects` (`svobject.h`).
- `mainwindow.cpp` about 4,800 lines; `gl3widget.cpp` draws.
- One pool user: `meshfilters.cpp` (`QtConcurrent::blockingMap`).
- File code: `spvreader`, `spvwriter`, `vaxml` (VAXML and STL), and the exporters (`objexporter`, `fbxexporter`,
  `blenderbridge`).
- 4 old-style `SIGNAL()` connections. Two sample files, now in `SPIERSview/tests/data/old/` (a 100 px cube and sphere).

Stage 0 for SPIERSview is done (2027-01-01): see `spiersview-testing.md` and `spiersview-refactor-plan.md`, which
replace the suggested order below.

Suggested order:
1. **Test program** (`SPIERSview/tests/viewcore`, qmake, sources shared through a `.pri` as SPIERSedit's are).
   Characterisation tests on the sample files and a few small made-up ones: open each SPV and VAXML, dump the objects
   (names, colours, groups, visibility, triangle and vertex counts, bounding box, a hash of the vertex data, the
   information fields), save as SPV and compare bytes, export OBJ, FBX and STL and hash the output, the mesh filters
   on a known mesh. Compare data, not rendered pixels: rendering needs an OpenGL context and differs between drivers.
   Test a render only for "it does not crash", with an offscreen surface where available.
2. **A document class** for what is loaded (the role `Project` has in SPIERSedit): the `SPVs` and `SVObjects` lists,
   the information fields, the file name and dirty flag, the scale. Fresh for each Open. Then move the globals into it
   one group per commit, baseline test first.
3. **View state** (rotation, translation, FOV, the matrices, the scale grid switches) into the GL widget or a view
   state class, GUI thread only; **preferences** (colours, lighting saved with `QSettings`) into an `AppSettings`
   like SPIERSedit's, keeping the original keys and defaults.
4. **File formats** into an `io/` folder: a plain data struct per format, reader and writer side by side, pinned by
   byte tests first. SPV files are read by older SPIERSview versions: adopt a compatibility policy like the `.spe`'s
   (new data in tagged chunks, never reorder, no version bump unless unavoidable) before changing the writer.
5. **Split `mainwindow.cpp` by topic**, then folders by area with the same layering rule (only `gui/` includes
   `gui/`), then the clean-ups and naming pass, then AStyle.

### SPIERSalign (about 6,500 lines)

What is there now:
- 26 globals in `globals.h`, some of them **widget pointers** (`addMarker`, `swapButton`, `markerList`, `fileList`,
  `infoLabel`, ...) and scene items (`rectPointer`, `autoMarkersGroup`, `linePointers`), besides the data
  (`imageList`, `markers`, `propogation`, `cropArea`, the transforms `aM`, `setupM`) and flags packed as ints
  (`markersUp`, `cropUp`, `cropping`, `flagUp`).
- `mainwindowimpl.cpp` about 4,600 lines; `scene.cpp` handles the mouse.
- 33 old-style `SIGNAL()` connections.
- Leftovers to check with the user before deleting: `scene-qdeveloptmp.cpp` (not in the `.pro`) and the Qt 4 JPEG
  plug-in files in `src/` (`libqjpeg4.a`, `qjpeg4.dll`, ...).

Suggested order:
1. **Test program**: a synthetic stack of a few images with known offsets and rotations, made by the test; load it,
   place markers through the code (not the mouse), align, and compare the transforms and a hash of each output image
   with golden files. Cover the crop, the settings file it reads and writes, and the auto markers.
2. **Widget pointers become `MainWindow` members** (they are only globals because `scene.cpp` reaches them): give the
   scene a pointer to the window or signals instead.
3. **An alignment document class** (images, markers, propagation, crop, transforms), fresh per opened stack; the int
   flags become `bool` members or an `enum class` where they pick a mode.
4. **New-style connections**, `MainWindowImpl` renamed `MainWindow` (file names to match), the main window split by
   topic, then the clean-ups and AStyle.

### For both

- Ask before every design decision in the lists above; they are suggestions, not decisions.
- Keep the file formats readable by the released versions, and pin them with tests before touching them.
- Tell the user which commits touch macOS-only code (`#ifdef Q_OS_MAC`, `macx:`): they cannot be built on Windows.
- Write the program's own `*-architecture.md` and `*-testing.md` rules files as you go, as SPIERSedit has.

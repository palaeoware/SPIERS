# SPIERSedit Architecture: State, Threads and Ownership

How SPIERSedit holds its state after the globals clean-up (branch `foundation-cleanup`, 2026).
Read this before adding state, a thread, or a background task.

---

## Where state lives

| State | Home | Reached with | Threads |
|-------|------|--------------|---------|
| Data of the open project (files, segments, masks, curves, output objects, geometry, pixel buffers, settings saved in the `.spe`) | `Project` (`project.h`) | a `Project &project` parameter; GUI code: `requireProject()` (`projectmanager.h`), below | any, through its locks (below) |
| Program preferences saved with `QSettings("Palaeoware", "SPIERSedit")`, recent files | `AppSettings` (`appsettings.h`) | `appSettings()` | any value getter (atomic per field); recent files GUI thread only |
| Run-time GUI state shared by several files (launch file, `active`, paused timers, cursor position, slice image item, scenes, histogram view, curve markers, the paint brush) | `GuiState` (`guistate.h`) | `guiState()` | GUI thread only, no lock |
| State used by one class | that class, as an `m_camelCase` member | | |
| The main window | `g_mainWindow` (`mainwindow.h`) | | GUI thread |
| Machine-learning generation | `MainWindow::mlInterface()` (owned by `MainWindow`) | `g_mainWindow->mlInterface()` | GUI thread |

Rules:
- **No new global variables.** Put state in one of the homes above. If a global is truly unavoidable, name it `g_camelCase`.
- **Per-project data goes in `Project`; if in doubt, `Project` owns it** (user rule).
- **Pass the project in.** Code outside `gui/` (`app`, `io`, `processing`, `undo`, `ml`, `project`) never calls
  `requireProject()` or `currentProject()`: a function that uses the project takes `Project &project` as its first
  parameter (constructors of `Segment`, `Mask`, `Curve`, `OutputObject`, `UndoEvent` too; `PixelBuffersLocker` and
  `EditorWorkScope` take one, with no default). Only GUI code looks it up: a function takes
  `const ProjectPtr project = requireProject();` once at its top (the pointer keeps the project alive while the
  function runs; never `Project &p = *requireProject();`) and passes `*project` down. Exceptions:
  - A handler that replaces the project (New, Open, Open Recent, More, Import, the launch file in `screenUpdate()`)
    takes it only after `replaceWithFreshProject()`: a local taken earlier is the old project.
  - Work that keeps the window usable while it runs (processes user input: Output visible image set) calls
    `blockProjectReplacement(true)` for its duration: those commands are then disabled and do nothing, so the
    project cannot change under it. A new such loop does the same (or shows an application-modal dialog).
  - A lambda that runs later (`connect`, `QTimer::singleShot`, a stored handler) looks the project up when it runs,
    never captures the local.
  - Objects that live through a run hold a `ProjectPtr`: `MLInterface` (given the open project by `setProject()`,
    which `MainWindow` calls at start and in `replaceWithFreshProject()`), the ML cache `MLCachedAccess` (the open
    project, passed on by `setProject()` so a replaced project is freed at once; features use `data->project()`), the generation undo recorder, and the workers (below).
  The full check (`spiersedit-testing.md`) searches for a lookup outside `gui/`.
- A new saved preference goes in `AppSettings` with its getter, setter and its key in `load()`/`save()`.
  Keep the original `QSettings` key and default when moving an existing value.
- `GuiState` holds pointers it does not own (scenes, views, the slice image); whoever creates them deletes them.
  It must stay free of widget headers: the unit test program (`tests/projectunit`) builds `guistate.cpp` without Qt Widgets.
  That is why `GuiState::brush()` is defined in `paintbrush.cpp`.

## Project lifetime

- `ProjectManager` holds the open project in a `QSharedPointer` (`ProjectPtr`).
- File > New, Open and Import each replace it with a fresh `Project` (`MainWindow::replaceWithFreshProject()`).
  Resample keeps its project. `Project` owns the segments, masks, curves and output objects in its lists and deletes
  them in `clear()` and its destructor; one taken out (`take...()`, `remove...()`, or inside `with...()`) is the
  caller's to delete. The destructor runs on whichever thread lets go of the project last.
- Their classes have a file each (`segment.h`, `mask.h`, `curve.h`, `outputobject.h`, with their `.cpp`), free of
  widget headers (a tree item is only a forward-declared pointer; none has one any more: the panels keep the rows).
  Include the one a file uses; `globals.h` does
  not include them, and headers forward-declare them.
- The destructors of these objects must not reach the open project (`requireProject()`): a project's objects can be
  deleted while another project is open. A command that removes a segment-linked curve calls
  `Curve::markSegmentSlicesChanged()` itself.
  Nor do they hold scene items: the range histogram keeps one bar per segment (`RangeHistogramScene::m_segmentBars`,
  matched to the segments by index in `refresh()`).
- A thread that holds a `ProjectPtr` keeps that project alive after it is replaced. A worker must check
  `ProjectManager::current() != m_project` and stop when its project is no longer current.

## Locks and lock order

`Project` splits its data into four groups (files, objects, pixels, view), each with a `QReadWriteLock`.
Getters return copies; compound edits use the `update...()` / `with...()` functions. See the class comment in
`project.h` for the full rules. In short:

1. **Pixel buffers lock** (`PixelBuffersLocker` as the first statement of any function that uses
   `masks()`, `locks()`, `dirtyPixels()`, `colourArray()`, `segmentMap()`, `greyArrays()`).
   Accessors called without it are counted by `Project::unguardedPixelAccesses()`; the tests require zero.
2. **Slice cache mutex** (`sliceCache().mutex()`).
3. **Project group locks** (leaf locks: never call back into `Project`, emit a signal or take another lock inside `update...()`).
4. **SliceWriter queue lock** (last).

Never take them in the other order.

## Threads

| Thread | What it may touch |
|--------|-------------------|
| GUI thread | everything; the only writer of the view group, `GuiState`, widgets and `AppSettings` recent files |
| 3D preview builder (`PreviewBuilderWorker`) | its own `ProjectPtr`, snapshots copied when the build starts, the slice cache under its mutex, `appSettings()` values |
| ML feature/forest work (`QtConcurrent`) | data passed in; no widgets |
| SPV export (`QtConcurrent::blockingMap`) | per-object buffers; grey arrays and masks are read-only during the parallel phase |
| `SliceWriter` thread | its queue only |

Rules:
- **Worker threads never show dialogs** (`QMessageBox`, `showMessageBox()`): return a failure instead.
- A worker receives its `ProjectPtr` (or a geometry copy) from the thread that starts it; it does not call
  `requireProject()` itself, because during New/Open there is briefly no current project. Pool work that is
  waited for before the function returns (`blockingMap`, the forest's shards) may capture the `Project &`.
- **Per-pixel and pool code takes values as parameters** (or reads them once into a local before the loop),
  never calling `requireProject()` / `guiState()` / `appSettings()` per pixel.
- Painting comes first: the preview build waits while `Project::editorBusy()` unless the preview priority
  (Advanced settings) is High.

## Pixel buffer layouts

The current slice's buffers in `Project` do not share one layout (x, y in working pixels, y = 0 the top row):

| Buffer | Bytes a pixel | Row order | Index |
|--------|---------------|-----------|-------|
| `masks()` | 1 | bottom row first | `(fheight - 1 - y) * fwidth + x` |
| `locks()` | 2 (the lock brush writes the first) | bottom row first | `((fheight - 1 - y) * fwidth + x) * 2` |
| `greyArrays()[segment]` (8-bit `QImage`) | 1 | top row first | `y * fwidth4 + x` (`fwidth4`: `fwidth` rounded up to a multiple of 4) |
| `dirtyPixels()`, `segmentMap()` | 1 entry | top row first | `y * fwidth + x` |
| `doMaskLocking()` result | 1 | top row first | `y * fwidth + x` |

Code that copies a rectangle of these buffers (the 3D stroke's undo records, `ThreeDStroke::pack()`/`unpack()`)
must follow each layout; a test that paints masks only would not notice a wrong row order in locks or grey.

## The 3D brush stroke

- The 3D brush is a ball (`PaintBrush::Shape::Ball`, radius = brush size) or a cube (`Shape::Cube`, half-width
  size - 0.5, as deep as wide), centred on the clicked pixel's centre; depth is converted through pixPerMM and
  slicePerMM. A pixel is painted when half or more of it lies inside the slice's section
  (`PaintBrush::threeDBrushSection()`), so the clicked slice matches the 2D brush of the same shape. Golden
  `editing_brush_shapes` pins every footprint.
- During a drag only the current slice is painted (`SliceScene::m_threeDStroke`, a `ThreeDStrokePainter` in `gui/views`, records the path); on release
  `ThreeDStrokePainter::replay()` replays the path on every other slice the brush reaches.
- Each other slice changed gets a `ThreeDStrokeSlice` record: the rectangle around the path, only the buffers
  the mode writes, kept as compressed XOR changes plus old values (`ThreeDStroke::recordChanges()`/`restore()`;
  `undo/threedstroke` holds only these records, the painting is `ThreeDStrokePainter`'s).
  Escape uses them to remove the whole stroke; the stroke's single undo step holds them (`UndoEvent::otherSlices`).
  The segment brush's records hold masks and locks only when it applies them. Undo and Redo
  (`ThreeDStroke::applyToSlices()`) load, restore and save only the buffers with changes (`changedParts()`); the
  others keep another slice's data meanwhile but are not marked changed, so nothing writes them.
  `forEachStoredRow()` walks the stored layout; restore with plain pointers (QByteArray's non-const `operator[]`
  checks for sharing on every byte).
- The release (`replay()`) loads only what the mode's brush reads (segment mode: masks and locks only when
  applied), never loads a slice the brush does not reach (it sizes the brush for the next slice first), and
  compresses each record on the pool threads (`ThreeDStroke::compress()`), waiting for them after the loop.
- `ThreeDStrokePainter::estimateUndoBytes()` is an upper bound taken before any record is made. Above
  `GuiState::threeDUndoAskBytes()` (1 GB) the user chooses keep undo or no undo (session answer in `GuiState`).
  No undo records nothing and calls `MainWindow::clearUndoHistory()`.
- Undo and Redo of a stroke (`applyToSlices()`, given its progress by `MainWindow`) and the panel's Restore use `SlowWorkProgress`: a progress dialog
  that appears only after `GuiState::slowWorkShowAfterMs()` (1 s; tests lower it). It processes events other than
  user input while shown (input waits until the work is done), so the timers must be paused around the work. Keep
  it non-modal: `QProgressDialog::setValue()` on a modal dialog processes user input too. One inside another keeps the outer dialog
  painted instead of showing its own. Use it for other GUI-thread work that is usually quick but can be slow.
- `ProjectUndoHistory::trimToMemoryLimit()` never drops the two newest steps, so a stroke over the limit stays
  undoable; step sizes are `qint64`. It never leaves a slice change as the oldest step (`addUndo(..., sliceChange)`
  marks them; `storeUndoEvent()` passes `FileNumber != -1`): Undo takes it with the start step after it, which
  would empty the list.

## The undo history and its panel

- Each `UndoEvent` is a state of the current slice, but it keeps only how the pixel buffers changed since the step
  before (`pixelChanges`: before XOR after, compressed), how the curves changed on any slice (`curveChanges`) and a
  3D stroke's `otherSlices`. `ProjectUndoHistory::pixelBaseline()` holds the buffers as the newest step left them; a
  new step is the editor's buffers XOR that baseline. `undo()` applies `undoSteps()[0]`'s changes (state of `[0]` to
  `[1]`); `redo()` applies `redoSteps()[0]`'s changes. Before applying, the buffers are reset to the baseline (unsaved
  edits are dropped, as the old full copies overwrote them).
- Grey images pad each row to a multiple of four bytes (`fwidth4`), and the padding is never written: a copy from
  the compressed slice cache or a file has other bytes there. Compare or record grey images row by row over the
  pixels only (`compressedImageXor()`, the 3D stroke's rows), never with `memcmp` over `sizeInBytes()`.
- Curves work the same way across every slice: `ProjectUndoHistory::curveBaseline()` holds every curve's automatic
  range and its points on every stored slice (`splinePoints` index, so z sampling needs no special case). A step
  records each (curve, stored slice) whose points differ, with the points before and after (`UndoCurveChange`).
  Steps and the baseline name a curve by `Curve::id` (from `Project::newCurveId()`, run-time only, never reused in
  a project), not by its index, which changes when a curve before it is deleted;
  Undo puts back `before`, Redo `after` (`applyUndoCurveChanges()`), then `captureCurveUndoBaseline()`. The copies
  share their lists with the curves, so the baseline costs little and unchanged curves compare at once.
- A curve command is one step: `CommandStep step(this, QStringLiteral("Interpolate curve"));` before it changes
  anything stores edits not yet stored; when `step` goes out of scope, what the command changed is stored as a step
  of that name (nothing if no curve changed). There is no "cannot be redone" curve step any more.
- A curve's panel settings (name, colour, closed, filled, segment, list order: `CurveProperties`) are in the curve
  baseline beside its automatic range; a step records them in the curve's `storedSlice` -1 change. A curve the
  baseline does not know has no property change (its add step keeps it whole). `applyUndoCurveChanges()` returns
  whether properties changed, so Undo and Redo rebuild the Curves and Output panels, and marks a segment-linked
  curve's slices changed when its shape or segment changes, as the panel does. The Editing tests' `invokeSlot()`
  resets curve colours to fixed ones after every slot: press Undo and Redo directly where a colour is checked.
- Adding and deleting curves are `CommandStep`s too. The point comparison cannot see them (a new curve is empty,
  a deleted one is gone), so the step compares the curve Ids before and after and keeps each added or deleted curve
  whole (`UndoCurveRecord`: place, Id, every saved field, points) in `curvesAdded` / `curvesRemoved`, plus every
  output object's saved fields before and after (`UndoOutputObjectRecord`) when they changed.
  `MainWindow::applyUndoCurveListChanges()` puts them back before the point changes are applied: curves at their
  old place with their old Id (never a new one), `curveCount` and the selected curve kept in step. Output objects
  are restored as stored only if they still match the step's other side; otherwise (changed outside the history)
  they are kept and their `curveComponents` follow the curves by Id.
- The Output panel's commands (new, group, delete, up, down, ungroup, move to group, and name, colour, key,
  resample, show and merge by double-click) are `CommandStep`s too: their steps carry only the output objects.
  Restoring output objects marks every slice for redrawing (`Project::resetFilesDirty()`) and rebuilds the 3D preview in
  output mode, as the commands do. A new output object command needs a `CommandStep` at its start.
- Mask and segment panel settings (`UndoMaskProperties`, `UndoSegmentProperties`: names, colours, flags, contrast,
  list order; not a segment's generation settings) are recorded by every `CommandStep`, as changes naming the mask or segment by
  `Mask::id` / `Segment::id` (`maskChanges`, `segmentChanges`; from `Project::newMaskId()` / `newSegmentId()`, run-time
  only, never reused), as each segment's generation settings are.
  `MainWindow::applyUndoMaskSegmentChanges()` sets them and does what the panels do (rebuild the panels, curves and
  output objects, redraw; activation also `Project::resetFilesDirty()` and the range histogram; activation or colour rebuild
  the 3D preview). Choosing the current mask or segment is tool state, not a step.
- Generation settings (`UndoGenerationSettings`: each segment's linear and range values, `ProjectGenerationSettings`,
  which holds the radial correction's values too; not machine learning's) are recorded by every `CommandStep`; their
  handlers merge runs, and a range histogram drag merges its moves. Snapshots read the model, never the controls: in a
  handler the control already shows the new value, so a snapshot taken there is the old state only if the handler has
  not written the model yet. The radial controls show the project's values (`MainWindow::showRadialSettings()`). A merging run with Generate auto on also merges its
  pixel changes (`mergePixelChangesIntoStep()`: XOR of XORs) and recounts the step's size
  (`noteNewestStepChanged(dataSize)`). `applyUndoGenerationSettings()` sets the controls with signals blocked, so
  Undo and Redo never generate.
- Generate (every tab but machine learning) is a `CommandStep`. The generation loops (`processing/generation`) record each
  selected slice other than the current one with the recorder `makeGenerationRecorder()` gives (`undo/slicechangerecorder.h`;
  the GUI's is `GenerationUndoRecorder` in `commandstep.cpp`, set by `MainWindow`: whole-slice `ThreeDStrokeSlice` records
  of the segments it writes, compressed on the pool threads) and hand them to the open step through
  `MainWindow::commandSliceWork()`; the outermost `CommandStep` stores them as the step's `otherSlices` (Undo and Redo
  apply them as for a 3D stroke) and the current slice through the pixel baseline. Outside a `CommandStep` nothing is
  recorded. Above `GuiState::threeDUndoAskBytes()` the user is asked (`keepLargeUndo()`, shared with the 3D brush);
  no undo sets `discardUndo` and the step clears the history instead.
- A run with Generate auto over several slices merges like any other: `ThreeDStroke::mergeRecords()` combines each
  slice's record with the step's (changes XOR; old value from the first where it changed the byte, else the second),
  also within one step (a range drag generates twice). The large undo answer is asked once a step and reused by a
  change that continues the run (`GuiState::largeUndoRunAnswer()`: label and history revision, as merging checks).
  A question box during a range drag swallows the mouse release: `RangeHistogramScene::doMouse()` ends the drag if a
  question was shown (`largeUndoQuestionsShown()`) and no button is held.
- "Move item to group" waits for a group to be picked (`OutputObjectsPanel::beginRegroupMode()`, objects marked
  `tempSelected`). `outputObjectsPanel->endRegroupMode()` ends the wait in Undo, Redo, `start()` and `replaceWithFreshProject()`: anything that can
  replace the output objects must end it, or the next selection moves the wrong objects.
- Connections are new-style (`connect(sender, &Sender::signal, this, &Class::slot)`). Unlike the old `SLOT()` strings,
  these still call a widget's slot while its children are being deleted: a slot connected to a child's model or
  selection can then read a child already gone. Disconnect such connections in the destructor
  (`NewProjectDialog::~NewProjectDialog()`; `TestProjectLifecycle::newProjectDialogClosesWithFilesListed`).
- Never rebuild a tree or list (`OutputObjectsPanel::refresh()`, `CurvesPanel::refresh()`, ...) inside that widget's own selection-change
  signal: it deletes the items and cell widgets Qt is still handling (the move to group crash, about one run in three).
  Defer it with `QTimer::singleShot(0, this, ...)`.
- The Output panel's settings (`UndoOutputSettings`: slices and pixels per mm, edges, mirror, first and last output
  slice, downsampling, pixel sensitivity) are recorded by every `CommandStep`. Their handlers use
  `CommandStep(this, label, true)` (merge runs): a change that only changes settings, right after a step of the same
  label whose end values are where it starts, with no redo steps and the history's `revision()` unchanged since that
  step was stored or extended (`UndoEvent::mergeRevision`; Undo and Redo change it), extends that step
  (`ProjectUndoHistory::noteNewestStepChanged()`). Merging steps record nothing while `guiState().active()` is
  false (`start()` fills in the controls). Only the outermost open `CommandStep` records (`GuiState::openCommandSteps()`) (one control setting
  another, as first and last slice do, is one step). `MainWindow::applyUndoOutputSettings()` sets the values and the
  controls with their signals blocked, then repeats what the handlers do (slice list labels, `Project::resetFilesDirty()`).
- Keep the baseline equal to the newest step's state: `captureUndoBaseline()` after a step, Undo, Redo and loading
  another slice (`moveImage`), and `ProjectUndoHistory::clear()` empties it so the next step is a start. Do not
  capture it inside `loadSliceData()`: the 3D stroke loads other slices into the editor's buffers.
- Undo, Redo and the panel's Restore all store edits not yet stored (anything undo-dirty) as a step first, which
  clears the redo steps: Undo then undoes those edits, Redo has nothing left to redo. Never let a slice change
  store them while Redo is taking steps (its `undoTimer()` empties the redo list).
- A slice change stores a move step and the new slice's start step (no pixel data: its state is the slice as
  loaded). `undo()`/`redo()` treat the pair as one press.
- Steps carry `description`, `slice` and `created` for the Undo History panel (`UndoHistoryPanel`). Code that
  stores a step and knows what it is (a slice change, a 3D stroke, a start) sets `description`.
- The panel keeps no `Step` (`QSharedPointer`) alive: it rebuilds its rows when `ProjectUndoHistory::revision()`
  changes, and names a row's step by address. `MainWindow::restoreUndoHistoryTo()` loops `undo()`/`redo()`
  until that step is current; never jump through the lists by index.

## Named values, not bare numbers

These were plain ints; use the enums, and add one rather than a new int code (rules: `cpp-qt-conventions.md`, Enums):
- `EditMode` (`project.h`): the editing mode, `Project::currentMode()`. Its values are saved in the `.spe`
  (as an int): never change or reorder them.
- `StrokeButton` (`threedstroke.h`): the mouse button a stroke paints with (left, right, middle pans).
- `PaintBrush::Shape`: square, round, cube, ball; `PaintBrush::shapeFor(square, threeD)` picks it.
- `CurveColours` (`curves.h`): how `drawCurve()` colours a curve.
- `PreviewRenderMode` (`previewwidget.h`, also `PreviewWidget::RenderMode`): what the 3D preview shows; the
  builder worker takes it too.
- `Qt::MouseButton`: the button held in the range histogram (`RangeHistogramScene`).

## Logging

Log through the category of the file's folder (`app/logging.h`): `qCDebug(lcIo)`, `qCWarning(lcMl)`, never the plain
`qDebug()`. Categories: `lcApp`, `lcGui`, `lcIo`, `lcMl`, `lcPreview` (the 3D preview), `lcProcessing`, `lcProject`,
`lcUndo` (`spiersedit.app` and so on). Debug messages are off unless switched on with `QT_LOGGING_RULES`
(`spiersedit.ml.debug=true`, or `spiersedit.*.debug=true`); info, warnings and errors always print. The handler in
`main.cpp` prints the level and category with each message. A message a test checks with `QTest::ignoreMessage()` must
be a warning or above, or it never arrives. A new file that logs includes `app/logging.h`; `logging.cpp` is also in
`tests/projectunit/projectunit.pro`.

## Stopping long work (WorkProgress, ProgressDialog)

- Long work on the GUI thread shows its progress through `WorkProgress` (`app/workprogress.h`); `ProgressDialog`
  is the GUI's. `begin(title, cancellable, visible)` starts it (generation shows it only for more than one slice),
  `setSteps()`/`setStep()` move the bar, `keepPainted()` keeps it drawn while user input waits, `end()` hides it,
  and `ask()` puts a question with the dialog as its parent (it is application modal).
- Work that can stop part-way passes `cancellable`, pauses the timers (`pauseTimersForWork()`) and calls
  `stopRequested()` once a slice or file is done, then `break`s so the clean-up after the loop still runs. Stop only
  where the project is whole (between slices or files), and undo what a half-done operation started.
  `keepPainted()` (`processEvents(ExcludeUserInputEvents)`) never lets Escape or the close button through.
- Tests interrupt it as a user does with `ProgressInterrupter` (`testharness.h`): an Escape key or close request
  queued through the window system once the dialog is visible.

## Slice files and the background writer

The slice files are read and written in `io/slices/` (`slicefiles.h` says how they fit together):
- `slicefiles`: the whole slice (`loadSliceData()`, `saveChangedSliceData()`) and the slice cache (`clearSliceCache()`,
  `forgetCachedSegmentImages()`); `sourceimagefiles`, `greyfiles` (segment images), `maskfiles`, `lockfiles` each
  for one buffer.
- `load...()`/`save...()` work on working slice `fnum` (`ProjectSlices::files`), through the slice cache and the
  writer. `read...FileDirect()`/`write...FileDirect()` (resample) take a source slice (`fullFiles`) and touch the
  files only. `readSegmentImage()`/`readMasks()` are for other threads (no dialog, the project passed in).
- `workingfilepaths` is the one place that builds a working file's name (`s<n>_`, `m_`, `l_` beside the source
  image's name); build names only through it.
- Masks and locks files share `workingbytefiles`; a `WorkingByteFile` holds what differs, and these differences are
  on purpose: with "Tune cache for rendering" the locks (and the source image) are never cached; saving masks marks
  the slice changed; only masks clamp unknown mask numbers to 0 and have an off-thread read.
- `slicefileshared` holds the read failure question (`retryRead()`), writing a file at once and the cache limit.
  Only the files in `io/slices/` include it; `WorkingFileRead` (what a direct load found) is in `workingfileread.h`.
- `TestProjectLifecycle::sliceFilesUnderEveryStorageSetting` pins what is written and cached under every file
  compression, cache compression and rendering setting; extend it when changing these files.

`SliceWriter` (one per `Project`) writes working slice files on its own thread. Anything that reads, copies,
renames or rewrites working files (export, Save As, resample, segment changes, compression, closing a project)
calls `project.sliceWriter().flush()` first. A reader that misses the slice cache asks
`pendingImage()` / `pendingBytes()` before reading the file.
A write that fails is held, not dropped: readers still find it through `pendingImage()` / `pendingBytes()`,
and each `flush()` tries it once more (never waiting for it to work). The first failure is reported through
`reportWriteFailure()` (`app/failurereport`): Retry now, Keep trying later or Stop trying; no other report
until that is answered. A newer write of the same file replaces a held one. Before a project closes,
`MainWindow::resolveHeldWrites()` asks about any still held.

## Failures do not quit

Nothing quits the program on a failure (the fatal `Error()` is gone). Report through `app/failurereport.h` instead (the GUI
sets the handlers; off the GUI thread a report is only logged): `reportProgramError()` for a check that
should never fail (then carry on with a safe default), `reportWriteFailure()` for a file that cannot be
written, `reportReadFailure()` for a slice file that cannot be read (Retry now, or Continue without it).
`reportCacheFailure()` for a machine-learning cache file (whole-slice or tiled) that cannot be read or written: the
file is removed and the feature computed again. Inside a `CacheFailureBatch` (each `MLInterface` run opens one) the
failures are collected and the user warned once at its end, unless they ticked "Don't warn me again" (this session).
A new machine-learning run that reads or writes cache files opens a batch too.
`MLCachedAccess` throws `MLCacheTooSmall` when the features in use reach more slices than the cache holds; every
`MLInterface` run catches it (`runStoppingIfCacheTooSmall()`, the flood fill, the recalc brush's probability cache)
and stops with a message. A new run must catch it too: nothing else does, and an uncaught one ends the program.
Tests reach them with `DialogResponder` (the `Failures` suite; machine learning in `Generation`).

Continue without it gives a stand-in (a black source image, blank masks or locks) that is never cached, and
marks the file in `Project::fileUnreadable()`: later reads give the stand-in without asking, and nothing writes
that file (`saveMasks()`, `saveLocks()`) or, for a source image, the slice's segment files (`saveSegmentImage()`),
until it reads again. Only the user's answer marks a file: `NotAsked` (no handler, another thread, a box
already open) gives the stand-in once. A new writer of slice files checks `fileUnreadable()` too.
Resample is the exception: the old files no longer fit the new size, so an unreadable slice gets blank files at the
new size (`WorkingFileRead::Unreadable` from the direct loads; blank segments for an unreadable source) and the user
is told which slices. A whole file written directly (`writeMasksFileDirect()`, `writeLocksFileDirect()`) clears the mark. Machine
learning asks the same question for a source image it cannot read (`MLFileIO::loadMatFromImageFile()`). While any
source image is unreadable it writes and removes no cache file (3D features of other slices may use the black one);
once one reads again, the next run forgets everything it worked out meanwhile (`dropStandInsIfFilesReadAgain()`).

## The dataset check

`io/datasetcheck` looks through every file of a project once (`checkDatasetFiles()`, on up to `DATASET_CHECK_THREADS`
pool threads, files read with no project): mask numbers the project lacks in its masks files (the slice loader quietly
reads them as mask 0, `clampMaskNumbers()`), masks and locks files of the wrong size or damaged, segment images of the
wrong size or format (header only), source images missing, unreadable, of the wrong size or format (header only;
reported, never fixed). Each check has a name (saved: never change it) and a version in `datasetChecks()`; raise the
version when a check looks for more, and projects checked before are asked again. What ran is
`Project::healthChecks()` (the `.spe` chunk `SPE_CHUNK_HEALTH_CHECKS`), shown in the Info panel (`showHealthChecks()`).
- Opening (Open, Open Recent, More, a launch file, Import) asks first when `dueDatasetChecks()` is not empty, before
  the open project closes: the new `.spe` is read on its own (`readProjectFileQuietly()`; Import: `getSettingsQuietly()`)
  into a scratch `Project` on the heap (it is too big for the stack). Check now, Open without checking (the default:
  today's behaviour, nothing recorded) or Stop (nothing changes; Import removes its copy). A missing working folder is
  reported instead, and nothing is recorded (every file would read as missing and pass).
- `DatasetCheckDialog` shows what was found, a section each, with a Fix tick box: renumber unknown mask numbers
  (a new mask, one of the project's, or mask 0), set damaged masks, locks and segment files aside (`name.damaged`, they
  then read as blank). Left problems are recorded as not passed. `applyDatasetFix()` runs on the fresh project before
  any slice is loaded (`applyDatasetFixWhileOpening()`); the project is saved after `start()`.
- File > Check dataset files runs every check on the open project: it saves the current slice and flushes first, and
  a fix that changes files reloads the slice, clears the undo history (its steps hold the files as they were) and
  rebuilds the panels and the preview.
- File > New records every check passed: it made every working file itself.
- zlib decompresses in 256 KB pieces: a separate zlib if `spierseditsources.pri` finds one (`SPIERS_ZLIB_SYSTEM`),
  else Qt's own copy (`QT += zlib-private`, `SPIERS_ZLIB_QT`), else `qUncompress()`. Only the Windows routes are built so far.
- Output objects come from the `.spe` with the masks, so they never name an unknown number. One that names a mask,
  segment or curve the project does not have (a damaged or hand-edited `.spe`) is shown by number in the Output panel
  and skipped when selecting its components (it read past the lists until 2027).

## Source folders

`SPIERSedit/src` is split into folders by area. Includes name the folder from `src`
(`#include "project/project.h"`; `src` is the one include path); forms stay in `SPIERSedit/ui/`, and a promoted
widget's `<header>` in a form is written the same way (`gui/panels/maskspanel.h`).

| Folder | Holds |
|--------|-------|
| `app/` | `main.cpp`, `SpiersEditApplication` (macOS), `AppSettings`, `GuiState`, `globals`, the failure reports (`failurereport`), `WorkProgress` (how long work shows progress; `ProgressDialog` is the GUI's) |
| `project/` | the data model: `Project`, `ProjectManager`, `Segment`, `Mask`, `Curve`, `OutputObject`, the slice cache and writer, `ByteArray2D`, `LabelledPoint` |
| `undo/` | `UndoEvent` and the undo baselines (`undo.h`), `ProjectUndoHistory`, `ThreeDStroke`, `SliceChangeRecorder` (how generation records other slices for its step) |
| `io/` | `.spe` reading and writing (`fileio`; the format itself in `io/spe/`, below), SPV export (`ExportSPV`, which shows its progress through `ExportProgress`: `ExportSPVDialog` in `gui/dialogs`), the output array (`output`), `SourceImageNormalizer`, the slice files (`io/slices/`, below: source images, segment images, masks, locks, their names and the slice cache), copying a dataset (`datasetcopy`), the dataset check (`datasetcheck`), recompressing every working or source file (`recompression`), creating and deleting segment files (`segmentfiles`); work moved out of `ProgressDialog` takes a `WorkProgress &` |
| `processing/` | generation and drawing of the slice image (`display`), curve maths and drawing (`curves`), radial (beam hardening) correction, mask copying and masks from curves (`maskcopy`: selections come in as index lists, the caller redraws), generation over the selected slices (`generation`) |
| `ml/` | machine-learning generation (`MLInterface`, the forest, caches, presets, the feature list); `MLProgress` (`mlprogress.h`) and `MLInterfaceListener` (`mlinterfacelistener.h`), how ML work shows progress and its model without knowing the GUI |
| `ml/features/` | `MLFeature` and one class per feature |
| `gui/mainwindow/` | `MainWindow` (split by topic, below) and the info panel, `CommandStep` and `keepLargeUndo()` (`commandstep.h`) |
| `gui/panels/` | the docked panels' contents, `UndoHistoryPanel`, `PanelScrollArea`, `MLFeatureUIManager` (the ML feature table, owned by `GenerationPanel`) |
| `gui/dialogs/` | every dialog, `ProgressDialog`, `SlowWorkProgress` |
| `gui/views/` | the slice and histogram scenes and views, the 3D preview, `PaintBrush`, the radial centre icon, the curve node markers (`drawCurveMarkers()`), the slice image in the main view (`sliceimage.h`: `initImage()`, `showImage()`), `ThreeDStrokePainter` (the 3D brush stroke) |
| `gui/widgets/` | small widgets and helpers: `KeysafeSpinBox`, the themed action icons, `NameColumnFitter` |

Put a new file in the folder of its area and list it in `spierseditsources.pri` with its folder.
Aim: nothing outside `gui/` includes a `gui/` header. `processing/display` and `processing/curves` now compute only
(their drawing is in `gui/views/sliceimage` and `gui/views/curvemarkers`; questions and progress come in as callbacks,
as in `killNode()`, `generateLabels()` and `BeamHardening::measure()`). `app/globals.h` includes no widget or window header:
include what a file uses (`project/projectmanager.h` for `requireProject()`, `mainwindow.h` for `g_mainWindow`).
ML work reports progress through `MLProgress` (`ml/mlprogress.h`); `MainWindow` sets its listener, the ML dialog, at
start, as it sets `SliceWriter`'s failure handler. `MLInterface` takes the selected slices and options as values, asks
its questions through callbacks (`doPreset()`, `generate()`, `removeAllCacheFiles()`) and tells an `MLInterfaceListener`
(the `GenerationPanel`, set by `MainWindow`) when the feature table, the status line or the slice image need redrawing.
`io/fileio.cpp` reads the `.spe` into `Project` only (notes, `windowLayout()`, `mlSettings()`, `mlFeatureList()`);
`MainWindow::setUpGUIFromSettings()` shows them (`showSavedLayoutAndMLSettings()`: an empty layout or an unset ML value,
as in a new project, leaves the window as it is). Before writing, `writeProjectFile()` calls the handler `MainWindow` sets
(`setSettingsWriteHandler()` → `captureSettingsForSaving()`), which copies what only the window holds into `Project`;
the ML features come from `MLInterface` through `setMlFeaturesForSaving()` (`mlFeatureList()` stays the list read from the file).
A segment image that cannot be read, or is not the slice's size and one byte a pixel, asks through `retryRead()` as masks and
locks do (Retry now, or Continue without it: a blank segment, never written over the file); it used to ask again in a loop
until the file read, with no way out (until 2027).
Only `app/main.cpp` reaches the window from outside `gui/`. Do not add more.

## Source layout of MainWindow

`MainWindow` (`gui/mainwindow/`) is one class split by topic: `mainwindow.cpp` (construction, docks, menus, timers, help),
`mainwindowfile.cpp`, `mainwindowview.cpp`, `mainwindowbrush.cpp`, `mainwindowmasks.cpp`,
`mainwindowsegments.cpp`, `mainwindowcurves.cpp`, `mainwindowoutput.cpp`, `mainwindowgeneration.cpp`.
Put a new handler in the file for its panel or menu.

Panel classes (split out of `MainWindow`; the 3D preview, the slice selector and the info panel are still in
`mainwindow.ui`): `MainToolboxPanel` (`maintoolboxpanel.h/.cpp`, `ui/maintoolboxpanel.ui`, `window->mainToolboxPanel`)
is the Main Toolbox dock's contents: the brighten brush's sliders and spin boxes, the mask and segment boxes
(`refreshMaskBoxes()`, `refreshSegmentBoxes()`), contrast and transparency, with their slots; `MainWindow` fills
the brightness, contrast and transparency controls in `setUpGUIFromSettings()` and keeps `transToggled()`. `MasksPanel` (`maskspanel.h/.cpp`,
`ui/maskspanel.ui`) is the Masks dock's contents, promoted in `mainwindow.ui` (`window->masksPanel`). It holds the
list, its buttons and their slots, `refresh()`, `refreshMask(index)`, and each mask's row by `Mask::id`
(`item(index)`, `selectedMasks()`); it clears the rows map whenever it clears the list (a fresh project reuses
the Ids). The menu commands on selected masks and mask copying stay in `MainWindow` and use that
API. `SegmentsPanel` (`segmentspanel.h/.cpp`, `ui/segmentspanel.ui`, `window->segmentsPanel`) is built the same
way (`refreshSegment(index)`, `selectedSegments()`, rows by `Segment::id`); the segment menu commands and
Distribute over range stay outside it. `CurvesPanel` (`curvespanel.h/.cpp`, `ui/curvespanel.ui`,
`window->curvesPanel`) likewise (`refreshCurve(index)`, `selectedCurves()`, and `itemFor(curve)` for loops over
`Curve *`); the curve menu commands stay in `mainwindowcurves.cpp` and read the panel's list.
`OutputObjectsPanel` (`outputobjectspanel.h/.cpp`, `ui/outputobjectspanel.ui`, `window->outputObjectsPanel`) is
the Output dock's Objects tab page, promoted inside `outputTabs`: the
tree, the new-object controls (resample, key, curves), the buttons, rows by `OutputObject::id`
(`Project::newOutputObjectId()`, run-time only) and the "Move item to group" wait. Ungroup, Move item to group and
`cleanseOutputObjects()` stay in `MainWindow`.
`OutputSettingsPanel` (`outputsettingspanel.h/.cpp`, `ui/outputsettingspanel.ui`, `window->outputSettingsPanel`) is
the Settings tab page beside it: the scale, edge, mirror, output slice, downsampling and sensitivity controls and
their slots (merging `CommandStep`s). `showProjectSettings()` fills them when a project opens (their slots run);
`showSettings()` shows an undo step's values with signals blocked, for `MainWindow::applyUndoOutputSettings()`.
A slices per mm change relabels the slice list through `MainWindow::refreshSliceSelectorLabels()`.
`GenerationPanel` (`generationpanel.h/.cpp`, `ui/generationpanel.ui`, `window->generationPanel`) is the Generate
dock's contents: the method tabs and every `on_<control>_<signal>` slot of them (they write the model as merging
`CommandStep(m_window, ..., true)` steps and generate when Generate auto is on; `on_generateButton_clicked()` is
public, `MainWindow::genButton()` calls it). Staying in `MainWindow`, reaching the controls through
`generationPanel->`: filling them (`setUpGenerationToolbox()`, `showRadialSettings()`, the gradient setters),
`applyUndoGenerationSettings()`, the LCE boxes' handlers (connected in the constructor), and the menu commands.
Other files reach the controls as `g_mainWindow->generationPanel->tabWidget` and so on. When moving a panel, rewrite
only prefixed uses (`g_mainWindow->X`, `mw->X`) and bare names inside `MainWindow` bodies: `measure` and
`showCenter` are also member names of other classes, and layouts (`verticalLayoutRange`) are used by name too.
Move the form's `<connection>`s between the panel's widgets into the panel's form too: uic drops one whose widgets
are not in its form, with only a build warning ("Invalid signal/slot connection"), and the controls stop following each other.
Check that no `on_*` slot name is in both `mainwindow.h` and a panel's header (`connectSlotsByName` on the window
also finds the panels' children, so a slot on both runs twice). Each panel's
`forgetRows()` runs in `replaceWithFreshProject()`: a fresh project reuses the Ids, and the old rows would carry
their selection into it. A panel's constructor runs inside `MainWindow::setupUi()`: it must not reach the project or `g_mainWindow`;
`setMainWindow()` gives it the window afterwards. `MainWindow` must not keep a slot named for a panel's widget
(`on_maskAdd_pressed`): `connectSlotsByName` would connect it as well. The lists' shared click and rebuild state
is in `GuiState` (`rebuildingLists()`, `noSelectionUpdate()`, `listPressIsDoubleClick()`). Tests call slots with
`Harness::invokeWindowSlot()`, which finds them on the window or a panel.

Panels (dock widgets): `setUpDocks()` puts every panel's contents except the 3D preview in a scroll area
(`makeDockScrollable()`), so a crowded side scrolls inside each panel rather than squashing controls or growing
the window. A new panel created in code must be made before that loop runs, or be passed to `makeDockScrollable()`.
With no project open, the menus and panels that work on one are disabled (the form, and the end of the
`MainWindow` constructor); `start()` enables them. A new one is disabled the same way
(`TestProjectLifecycle::projectControlsWaitForAProject` lists them).
A panel's width in its form (350 px, 120 px on the left) is a minimum only, raised to what its controls need
(the larger font on wide screens): `makeDockScrollable()` removes the maximum from the dock and its contents, so the
panels of a side share its width and fill it, and the user can drag a side wider (saved with the window layout in
the `.spe`). Do not give a dock or its contents a maximum width again: a side widened by another panel then leaves
a gap beside it (`TestProjectLifecycle::dockPanelsFillTheirColumn`).
A side's minimum is the largest of its panels' minimums, tabbed ones included, so every panel on it must be able to
go as narrow as its controls: keep form widths low (120 px on the left), no fixed minimum widths on group boxes, and
no `MinimumExpanding` horizontal policy on a list or tree (it makes the list's preferred width, about 256 px, its
minimum: the Slice Selector held the left side at 286 px until 2026; `TestProjectLifecycle::leftSideShrinksToItsWidestControls`).
The separators between the sides and the slice view are drawn, show the resize cursor and are dragged by
`QMainWindow::event()`: `MainWindow` must not override `event()` without passing events on to it (an override
that called `QWidget::event()` left the sides fixed until 2026; `TestProjectLifecycle::dockSidesCanBeDraggedWiderAndNarrower`).
Inside, the trees of the Masks, Segments, Curves and Output panels give the spare width to their name column
(`NameColumnFitter::install(tree, column)`, in each panel's constructor; the last column no longer stretches). The
column is never narrower than its names, and it refits on resizes, row changes and `resizeColumnToContents()`.
Give a new column a width of its own (`setColumnWidth()`): an unset one keeps Qt's default 100 px.

## SPE file format

The current `.spe` format lives in `io/spe/`:
- `SpeData` (`spedata.h`): everything a `.spe` holds, as plain values, with no project or widget code.
- `speformat.h/.cpp`: `writeSpe()`, `readSpeHeader()` and `readSpe()`. Each section has a write and a read
  function side by side (settings, files, segment, mask, curve, output object, layout). The optional tail is a
  table, `TAIL_FIELDS`: each entry writes, reads and says what a file that ends before it means (`absent`; none:
  the value is kept). The table is closed: new data goes in a chunk (below), never in a new entry.
- The chunk area follows the tail when there are chunks: `SPE_CHUNK_AREA_MARKER`, then chunks (quint32 id, quint32
  length, bytes) to the end of the file. One chunk is known: `SPE_CHUNK_HEALTH_CHECKS` (copy-safe;
  `SpeData::healthChecks`, `Project::healthChecks()`): the checks of the project's files that have run, each a
  `ProjectHealthCheck` (name, version, passed, when). Checks this build does not know are kept as read. Unknown chunks whose id has `SPE_CHUNK_COPY_SAFE` set
  are kept (`SpeData::keptChunks`, `Project::keptSpeChunks()`) and written back; the others are skipped. Reading
  stops quietly at anything that is not a whole chunk. The unit tests (`tst_projectunit`, `spe*`) build
  `speformat.cpp` without widgets: it may use the project's value types (`project.h`), but never `requireProject()`,
  `Segment`/`Curve` objects or widgets. A new known chunk is written in `writeChunks()` (which writes the area only
  when there is a chunk to write) and read in `readChunks()` before the copy-safe branch, so it never lands in
  `keptChunks`; reset its field at the start of `readChunks()`, so a file without it clears it. Tests use ids from
  101 up for unknown chunks.
- `speproject.h/.cpp`: `speDataFromProject()` and `applySpeData()`, between `SpeData` and `Project`.
  `readProjectFile()` reads over the project as it is (`speDataFromProject()` first), so a field an older file does
  not reach keeps its value, as it always did.
- Fix-ups for what early versions wrote (zoom 0.1 up to version 2, colours over 255, curve interpolation data
  that does not fit) are in the reader; `applySpeData()` moves the slice paths beside the `.spe` and applies z
  sampling. A project with more than `MAX_MASKS` masks (saved before Add mask stopped there) keeps the first
  `MAX_MASKS` (`dropMasksPastTheLimit()`; `readProjectFile()` tells the user).
- `readProjectFile()` / `writeProjectFile()` in `io/fileio.cpp` keep the file handling, messages and backups.
- The SPIERS 1.1 import (`getSettings()`, `legacySettingsEndEarly()`) is `io/spe/legacysettings`. It writes into
  `Project` directly, not through `SpeData`; other old versions are reported as not supported.
- The `SpeFile` suite (`tst_spefile.cpp`) pins the bytes written, every cut-short length of the tail and the
  version 1 to 4 differences: any change to the format shows there.

See the "SPE File Format Compatibility Policy" in `CLAUDE.md` / `AGENTS.md`: new data in a tagged chunk, never
reorder, a file without chunks written as before.

## SPV export and the live link to SPIERSview

- `OutputModel` (`io/outputmodel`) is a copy of what an export is made of (output objects, settings, geometry, which segments are
  on), free of `Project`; it also writes the file. `SliceComposer` (`io/slicecomposer`) works out one output slice from copies of its
  working slices: `compose()` may run on any thread, `setWorkingSlice()` uses `blockingMap` and must not run on a pool thread.
  Export and link share both, at the same compression, so an unchanged slice has equal bytes. The legacy exporter does not.
- `OutputObject::exportedSlices` holds the slices from the last export; the next one makes only those whose working slices are dirty.
- F12 (`MainWindow::liveLink()`, `gui/mainwindow/livelink`): starts SPIERSview with `--link NAME`, exports to `temp.spv`, then every
  150 ms looks for changes unless the editor is busy. `Project::setFileDirty(n, true)` notes a changed slice for
  `takeChangedSlices()`; `resetFilesDirty()` does not (it means "redraw or export all again"). New code that changes a slice's
  images, masks or segment curves must mark it with `setFileDirty()`, or SPIERSview misses it.
- A different `OutputModel::isSameBuildAs()` exports the whole again once it has stayed the same for a second, without saving the
  project. Switching segments on or off is not a new build (user's decision): new slices use the segments that were on.
- The GUI thread reads a changed slice, a thread of its own composes it. One message is unanswered at a time; meanwhile changed
  slices collect, each once, so nothing queues up however long SPIERSview takes. `temp.spv` is never written while SPIERSview reads it.
- Messages: `SPIERScommon/src/linkmessages.h`. Change `LINK_PROTOCOL_VERSION` when they change. SPIERSview's end is
  `SPIERSview/src/gui/mainwindow/livelink`: it deals with a message only when idle, since many of its commands process events part-way.
- Tests: the `LiveLink` suite (a stand-in viewer in the test process must hold what a fresh export writes) and
  `tests/slicecomposer` (`tst_slicecomposer`, written from the specification by someone other than the author).

## Known pre-existing quirks (do not fix silently)

These are left unfixed on purpose. Fixing one changes behaviour (and, where a test is named, a golden file),
so agree it with the user first and fix it in its own commit:
- The polynomial colour code (`calcPoly`) has an RGB slip; it only runs for old projects with a fitted polynomial.

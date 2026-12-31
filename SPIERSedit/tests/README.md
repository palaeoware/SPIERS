# SPIERSedit tests

SPIERSedit has two Qt Test programs and a set of scripts that build and run them. Run the full check
before you commit a change to SPIERSedit: it is what every change on the 2026 clean-up passed.

| Program | Tests |
|---------|-------|
| `tst_projectunit` (`projectunit/`) | Unit tests of the project model (`Project`, `ProjectManager`, the `.spe` format). Fast, no window. |
| `tst_editcore` (`editcore/`) | Drives the real SPIERSedit code through a real main window: New, Open, Save, brushes, masks, segments, curves, generation, machine learning, undo, exports, the 3D preview thread, failure handling. Each test writes the resulting state as text and compares it with a golden file in `editcore/golden/`. |

The tests make their own small datasets, so nothing needs downloading. They do not move the real mouse:
they call the code a click runs, send Qt mouse and key events to the widgets, and answer dialogs
automatically. Painting by hand on screen and the 3D picture itself are checked with the manual checklist
in [`.claude/rules/qmake-build.md`](../../.claude/rules/qmake-build.md) (Manual GUI Smoke Checklist).

## Quick start

You need what SPIERSedit itself needs (Qt 6, OpenCV; on Windows Visual Studio 2022), plus Git Bash on
Windows (it comes with Git for Windows) and Python 3 for one of the checks. The scripts have been tested on
Windows; they are written for Linux and macOS too (untested there so far: if qmake is not found or is Qt 5's,
set `QTDIR` or `SPIERS_QMAKE`, for example `SPIERS_QMAKE=qmake6` on Ubuntu). From the repository root, in Git
Bash (Windows) or a terminal:

```bash
export SPIERS_BUILD_DIR=$HOME/spiers-build        # where to build; outside the source tree
SPIERSedit/tests/scripts/build.sh all             # first time: qmake, then the tests and the application
SPIERSedit/tests/scripts/fullcheck.sh mychange    # the full check, about 15 minutes
```

A clean full check prints `build-tests=0`, `guard=0`, `slots=0`, `unit=0`, five `exit=0` lines,
`build-app=0`, two lines of benchmark times and `eol=0`, and exits with 0. Afterwards `git status` should
show only your own edits: a changed golden file means the change altered what SPIERSedit does.

If Qt, OpenCV or Visual Studio are not in the default places, set `QTDIR`, `OPENCV_DIR`, `SPIERS_VCVARS` (and
`SPIERS_JOM_DIR`) first; `scripts/common.sh` lists every setting with its default. With little memory, set
`SPIERS_JOBS=4` (parallel compiles).

## The scripts

| Script | Does |
|--------|------|
| `scripts/build.sh [tests\|app\|all] [--qmake] [--hiding-warnings]` | Builds the tests and/or the application. `--qmake` after adding, removing or renaming a source file. |
| `scripts/runtests.sh NAME [arguments]` | Runs `tst_editcore` once and shows only what failed. Arguments go to the program: `--suite Editing`, a test function name, `-iterations 10`. |
| `scripts/fullcheck.sh NAME` | The full check: both programs, `tst_editcore` under five conditions (twice, compressed cache, slow writes with a one-slice cache, concurrency stress), the application build, benchmarks and three source checks. |

Results and logs go to `$SPIERS_BUILD_DIR/logs`, one text file per suite (`NAME1-Editing.txt` and so on).

Examples:
```bash
S=SPIERSedit/tests/scripts
$S/runtests.sh quick --suite Editing                              # one suite
$S/runtests.sh one --suite Editing brushShapesPaintTheirFootprint # one test
SPIERS_STRESS_ROUNDS=10 $S/runtests.sh soak --suite Concurrency   # thread stress
$S/runtests.sh bench --suite Benchmarks -iterations 10            # timings
```

The suites of `tst_editcore` are `ProjectLifecycle`, `Editing`, `Generation`, `Export`, `SpeFile`,
`Failures` and `Concurrency` (run by default), `Benchmarks` and `RealData` (only when named). `RealData`
runs the manual checklist on your own datasets: point `SPIERS_REALDATA_DIR` at a folder of dataset folders
(they are copied first and never written) and allow it 15 to 30 minutes.

Without the scripts, the programs build like any qmake project (`qmake SPIERSedit/tests/tests.pro`, then
`make`, `nmake` or `jom`, or open `tests.pro` in Qt Creator) and run from their `bin/` folders.

## Writing a test

- Before changing what SPIERSedit does, add a test that records what it does now, record its golden file on
  the unchanged code (`SPIERS_UPDATE_GOLDEN=1 scripts/runtests.sh gold --suite Editing myNewTest`), and
  commit that first. Then make the change: the golden shows exactly what it altered.
- A golden file changes only when a change is meant to alter behaviour, and the commit says why.
- A path that can show a message box needs an answer queued with `DialogResponder`, or the test waits
  forever.

The method, every test variable and the pitfalls that cost time once are in
[`.claude/rules/spiersedit-testing.md`](../../.claude/rules/spiersedit-testing.md) (written for AI agents, and
just as useful to people).

## Refactoring tools

Scripts for large mechanical changes (renaming across files, camelCase locals with clang-tidy, making
members private, casts, commented-out code, logging categories, slot name checks) are in
[`tools/refactor/`](../../tools/refactor/README.md). Their changes are checked with the full check above.

# Changing SPIERSedit Safely: Method and Test Pitfalls

What the 2026 globals clean-up (branch `foundation-cleanup`) taught about changing SPIERSedit without breaking it.
The test programs themselves are described in `.claude/rules/qmake-build.md`; the state and thread rules in
`.claude/rules/spiersedit-architecture.md`.

---

## Method

1. **Baseline test first, on the old code.** Before changing behaviour you cannot see in an existing golden file,
   add a test that records what the code does now, record its golden file, and commit that on its own.
2. **One coherent change per commit**, then build the application and the tests and run the full check (below).
   Commit only when every part passes.
3. **Golden files do not change** in a refactor. If one changes unexpectedly, stop and find out why; do not
   re-record it. A golden may change only for a bug fix the user has agreed to, in its own commit.
4. **A bug found on the way is written down, not fixed in the same commit** (see "Known pre-existing quirks" in
   the architecture rules). Ask the user before fixing it.
5. **A design decision** (who owns something, which class it goes in) is the user's: ask, with a recommendation.
6. Pure moves (renames, regrouping files) are checked mechanically: count the code lines before and after, and
   check every function lands exactly once.

## The full check

Run all of these after each change; a refactor passes only if all pass with no golden change:

- build the test programs and the application (rerun qmake first after adding, removing or renaming files);
- `tst_projectunit`;
- `tst_editcore` twice (catches order and timing effects);
- `tst_editcore` with `SPIERS_CACHE_COMPRESSION=1`;
- `tst_editcore` with `SPIERS_TEST_WRITE_DELAY_MS=20 SPIERS_TEST_CACHE_MB=0` (slow writes, one-slice cache);
- `tst_editcore --suite Concurrency` with `SPIERS_STRESS_ROUNDS=10`;
- no project lookup outside `gui/` (the rule in `spiersedit-architecture.md`, "Pass the project in"). From
  `SPIERSedit/src` this prints nothing:
  `grep -rn "requireProject()\|currentProject()" app io processing undo ml project | grep -v ":[0-9]*: *\(//\|\*\)" | grep -v "^project/projectmanager\.\(h\|cpp\):"`;
- every automatic slot `on_<object>_<signal>()` names an object in a form:
  `python tools/refactor/check_slot_names.py SPIERSedit/src SPIERSedit/ui` (a renamed object silently disconnects
  its slot);
- the benchmarks twice. They swing with the machine's state (the second figure between about 55 and 110 ms);
  compare A/B runs on the same machine before blaming the code.

`SPIERSedit/tests/scripts/fullcheck.sh` runs all of it (below). People start from `SPIERSedit/tests/README.md`;
this section has the detail. Large mechanical changes use the scripts in `tools/refactor/` (its README; the skill
`spiers-refactor-tools`).

## The test scripts

`SPIERSedit/tests/scripts/` holds the Bash scripts used for every check on `foundation-cleanup`. They run in Git Bash
on Windows (MSVC); they are written to work in a Linux or macOS shell too, but have only been tested on Windows
so far (set `SPIERS_QMAKE` if Qt 6's qmake is not found). They print short summary lines so a person or an AI agent can
see at once whether a change passes.

| Script | Does |
|--------|------|
| `build.sh [tests\|app\|all] [--qmake] [--hiding-warnings]` | Shadow builds the test programs (`$SPIERS_BUILD_DIR/tests`) and/or the release application (`$SPIERS_BUILD_DIR/edit`); prints `build-tests=0` / `build-app=0` and the first errors |
| `runtests.sh NAME [tst_editcore arguments]` | Runs `tst_editcore` once; prints `exit=N` and the FAIL, XPASS and SKIP lines with their details and each suite's totals |
| `fullcheck.sh NAME [--qmake]` | The full check above, about 15 minutes |
| `common.sh`, `qtenv.bat` | Settings shared by the scripts; `qtenv.bat` sets up MSVC on Windows |

### Setting up

Prerequisites: Qt 6 (the MSVC 2022 64-bit kit on Windows), OpenCV, and on Windows Visual Studio 2022 and Git Bash
(installed with Git for Windows). jom (installed with Qt Creator) is used when found, nmake otherwise.

The scripts find everything from environment variables; the defaults suit a standard Windows install:

| Variable | Default | Meaning |
|----------|---------|---------|
| `SPIERS_BUILD_DIR` | `$HOME/spiers-build` | Shadow build folder; keep it outside the source tree. Logs and results go to its `logs/` |
| `SPIERS_JOBS` | number of processors | Parallel compile jobs |
| `QTDIR` | `C:/Qt/6.12.1/msvc2022_64` (Windows); `qmake` on `PATH` elsewhere | The Qt kit (holds `bin/qmake`) |
| `OPENCV_DIR` | `C:/opencv/opencv` (Windows) | OpenCV (holds `build/`); elsewhere found by the `.pri` |
| `SPIERS_VCVARS` | VS 2022 Community's `vcvars64.bat` | Windows only |
| `SPIERS_JOM_DIR` | `C:/Qt/Tools/QtCreator/bin/jom` | Windows only |
| `SPIERS_TEST_TIMEOUT` | 1500 | Seconds before `runtests.sh` stops a hung run |
| `SPIERS_SKIP_BENCHMARKS` | unset | `1` leaves the benchmarks out of `fullcheck.sh` |

For example, in Git Bash from the repository root:
```bash
export SPIERS_BUILD_DIR=/d/build/spiers      # once per shell, or in ~/.bashrc
SPIERSedit/tests/scripts/build.sh all        # first build: runs qmake, then compiles (several minutes)
SPIERSedit/tests/scripts/fullcheck.sh mychange
```

### Reading the full check

A clean run prints, in order (the benchmark figures vary):
```
build-tests=0
guard=0
slots=0
unit=0
Totals: N passed, 0 failed, 0 skipped, ...   (tst_projectunit)
exit=0            (tst_editcore, first run)
exit=0            (second run)
exit=0            (SPIERS_CACHE_COMPRESSION=1)
exit=0            (slow writes, one-slice cache)
exit=0            (Concurrency, 10 stress rounds)
build-app=0
benchmarks1: 9.5 105 0.5 118
benchmarks2: 9.4 101 0.5 115
eol=0
```
Any `FAIL!` line is printed under the run it came from, with its `Actual`, `Expected` and `Loc:` lines; the full
results are in `$SPIERS_BUILD_DIR/logs/NAME1-Editing.txt` and so on (one file per suite). `guard=1` lists the project
lookups found outside `gui/`; `eol=1` lists the changed files with CRLF line ends. The script exits non-zero if
anything failed. Afterwards `git status` must show only your own edits: a changed golden file is a failure too.
Run it in the background when an agent drives it (it takes longer than most tool time limits) and read the summary
when it finishes.

### Smaller runs while working

```bash
S=SPIERSedit/tests/scripts
$S/build.sh                                   # rebuild the test programs only
$S/build.sh --qmake                           # after adding, removing or renaming a source file
$S/runtests.sh quick --suite Editing          # one suite
$S/runtests.sh one --suite Editing brushShapesPaintTheirFootprint  # one test function
SPIERS_TEST_WRITE_DELAY_MS=20 SPIERS_TEST_CACHE_MB=0 $S/runtests.sh slow --suite ProjectLifecycle
SPIERS_STRESS_ROUNDS=10 $S/runtests.sh soak --suite Concurrency
$S/runtests.sh bench --suite Benchmarks -iterations 10
```
The suites are `ProjectLifecycle`, `Editing`, `Generation`, `Export`, `LiveLink`, `SpeFile`, `Failures`, `DatasetCheck`, `Concurrency` (all run
by default), `Benchmarks` and `RealData` (only when named). `tst_projectunit` is run from
`$SPIERS_BUILD_DIR/tests/projectunit/bin`.

Real datasets (`RealData`, never in the full check; 15-30 minutes):
```bash
SPIERS_REALDATA_DIR='D:\datasets' QTEST_FUNCTION_TIMEOUT=3600000 SPIERS_TEST_TIMEOUT=7200 \
    SPIERSedit/tests/scripts/runtests.sh real --suite RealData
```

On Windows qmake prints "'vswhere.exe' is not recognized" while configuring: harmless (it looks for Visual
Studio itself; `vcvars64.bat` has already set it up).

Every summary line comes from the real exit code: a build that fails prints `build-tests=2` (not 0) and the
errors. `qtenv.bat` keeps the command outside any `( )` block for that reason; cmd lost the exit code there
until 2026-12-31, when a broken build printed `build-tests=0`.

Names hiding names (after renaming locals or members; MSVC only):
```bash
SPIERSedit/tests/scripts/build.sh --hiding-warnings   # recompiles the changed files with C4456-C4459 on
```
Every `warning C445x` it prints is a name hiding another; give one of them a different name.

Recording a golden file for a new test (only on code known to be right):
```bash
SPIERS_UPDATE_GOLDEN=1 SPIERSedit/tests/scripts/runtests.sh gold --suite Editing myNewTest
git status SPIERSedit/tests/editcore/golden    # keep only the new file; git checkout any other
```

## Test pitfalls

- `makeUndo()` stores a step only if something is marked dirty: set the dirty flag (for example
  `setMasksUndoDirty(true)`) before the action a test wants to see in the undo history.
- Mouse panning in a test does nothing at the default zoom: zoom in first so the view can scroll.
- `DialogResponder` answers dialogs automatically and records their text in `messages()`; use it for any
  path that can show a message box, or the test hangs.
- `SPIERS_UPDATE_GOLDEN=1` rewrites every golden file the run touches (with LF line ends). Keep only the new
  golden and restore the others with `git checkout`.
- `tests/projectunit` builds `project.cpp`, `guistate.cpp` and friends without Qt Widgets: keep widget headers out
  of those files.
- Never run two test programs at once (two build folders, a worktree and the main tree): each swaps the same
  `QSettings("Palaeoware", "SPIERSedit")` for fixed values and puts the developer's back, so they overwrite each
  other's (`lifecycle_app_settings` then fails) and can end with a fatal error. Run them one after the other.
- No test source may share a file name with a SPIERSedit or SPIERScommon source. The MSVC makefiles qmake writes find
  each source by name in every source folder (jom inference rules), so the test program's `main.cpp` once built
  `src/app/main.cpp` instead in a fresh build folder: the tests then ran the application, which took `-o` as a
  file to open and hung on "File -o does not exist". The test program's main is `editcoremain.cpp` since 2027-01-01.
- An out-of-line destructor is needed when a class holds a `std::unique_ptr` to a type that is only
  forward-declared in its header.
- The harness swaps the developer's `QSettings("Palaeoware", "SPIERSedit")` for fixed values and restores them;
  never rely on local settings in a test.

## Editing files

- Source files use LF line ends. A Python edit on Windows must open files with `newline=''`, or it writes CRLF.
  Check before committing: `git diff --cached --name-only | xargs git ls-files --eol | grep -v "i/lf "` should list
  nothing. Every source, document and golden file is LF (the goldens since 2026-12-24). Do not use
  `grep $'\r'`: Git Bash's grep does not see the CR at a line end, so it never finds anything.
- AStyle is not run during a series of refactor commits (it would bury the real changes); format in one
  separate commit at the end.
- Code changes that only affect macOS (`#ifdef Q_OS_MAC`, `macx:` in `.pro` files) cannot be built on Windows:
  tell the user which commits need a Mac build.

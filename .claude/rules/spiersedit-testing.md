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
- the benchmarks twice. They swing with the machine's state (the second figure between about 55 and 110 ms);
  compare A/B runs on the same machine before blaming the code.

## Test pitfalls

- `MakeUndo()` stores a step only if something is marked dirty: set the dirty flag (for example
  `setMasksUndoDirty(true)`) before the action a test wants to see in the undo history.
- Mouse panning in a test does nothing at the default zoom: zoom in first so the view can scroll.
- `DialogResponder` answers dialogs automatically and records their text in `messages()`; use it for any
  path that can show a message box, or the test hangs.
- `SPIERS_UPDATE_GOLDEN=1` rewrites every golden file the run touches (with LF line ends). Keep only the new
  golden and restore the others with `git checkout`.
- `tests/projectunit` builds `project.cpp`, `guistate.cpp` and friends without Qt Widgets: keep widget headers out
  of those files.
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

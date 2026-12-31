# Refactoring tools

Scripts for large mechanical changes to the SPIERS sources: renaming across many files, camelCase locals
with clang-tidy, making members private, and clean-ups (C-style casts, commented-out code, logging
categories). They were written for the 2026 clean-up of SPIERSedit and are meant for SPIERSview and
SPIERSalign next. How that clean-up was done, and in what order, is in
[`.claude/rules/refactoring-playbook.md`](../../.claude/rules/refactoring-playbook.md).

They are text tools, not C++ parsers: each change is checked by building and running the tests
(SPIERSedit: [`SPIERSedit/tests/scripts/fullcheck.sh`](../../SPIERSedit/tests/README.md)). Use them like this:

1. Start from a clean working tree (`git status` shows nothing), so `git diff` shows exactly what a tool
   did and `git checkout .` undoes it.
2. Run the tool without `--apply`: it reports what it would change and writes nothing.
3. Run it with `--apply`, read the diff, build, run the full check.
4. Commit one kind of change at a time (one rename map, one folder of locals), with a message that says
   what was renamed.

Requirements: Python 3.8 or later, nothing else. On Windows run them from Git Bash or a normal command prompt;
the shell scripts need Git Bash. Every script prints its full usage with `--help`. Files are read and written
with their LF line ends kept.

Check the tools themselves with `python tools/refactor/selftest.py` (samples for each text tool; prints
`all N checks passed`).

## The tools

| Tool | Does | Writes |
|------|------|--------|
| `rename_identifiers.py MAP PATH...` | Renames names (free functions, classes, globals, enum values) by a map, in code, comments and Markdown | with `--apply` |
| `rename_members.py methods\|fields MAP --src SRC --build-dir DIR` | Renames members of classes, then builds and fixes every line the compiler reports until it builds | at once (the build is the check) |
| `clang_tidy/` | camelCase local variables and parameters, found by clang-tidy, applied a folder at a time | `merge_fixes.py apply ... --apply` |
| `make_private.py LIST --src SRC` | Moves public members into the private section, with their comments | with `--apply` |
| `c_casts.py PATH...` | `(int)x` to `static_cast<int>(x)`, pointer casts of `.data()` to `reinterpret_cast` | with `--apply` |
| `remove_commented_code.py PATH... [--show]` | Removes commented-out code; comments in words stay | with `--apply` |
| `logging_categories.py SRC MAP` | `qDebug()` and friends to `qCDebug(category)` by source folder | with `--apply` |
| `check_slot_names.py SRC UI` | Lists `on_<object>_<signal>()` slots whose object is in no form (they are silently never called) | nothing; exit code 1 on a problem |
| `selftest.py` | Checks the text tools on samples | nothing |

`spierstools.py` holds what they share (file reading with LF kept, splitting C++ into code, comments
and strings, compiler error parsing, the build-and-fix loop).

## Renaming

### Names that are not class members: `rename_identifiers.py`

The map has one rename per line, `Old new`, optionally followed by `member`:

```
# old            new
LoadFile         loadFile
GetShort         readShort
RefreshOO        refreshOutputObjects    member
```

```bash
python tools/refactor/rename_identifiers.py map.txt SPIERSedit/src SPIERSedit/tests .claude          # report
python tools/refactor/rename_identifiers.py map.txt SPIERSedit/src SPIERSedit/tests .claude --apply  # write
```

- In code every whole-word use is renamed, except after `.`, `->` or `::`, which is a member of some class
  with the same name; `member` on the line renames those too.
- String literals stay, so text shown to the user is safe. With `--slot-strings`, a slot named in a string
  in `invokeWindowSlot("Old")`, `invokeMethod(object, "Old")` and the like is renamed too (tests call
  slots by name).
- In comments and Markdown only `Old(` and `` `Old` `` are renamed, so ordinary words are left alone.
- Renaming a Qt Designer object (`objectName`) also needs its `on_<object>_<signal>()` slots renamed, or
  they stop being called: put both in the map, rename the object in the `.ui` file by hand (or with the
  same map and a text editor), then run `check_slot_names.py`.

### Class members: `rename_members.py`

The compiler knows which `name` belongs to which class; this script lets it decide. It renames the
declarations, builds with "keep going", fixes every line whose compile error quotes an old name, and builds
again until nothing is reported (usually two builds).

```bash
export SPIERS_BUILD_DIR=/d/build/spiers
SPIERSedit/tests/scripts/build.sh                     # the build folder must be configured and building

# methods: "Old new", renamed in every class that declares Old
python tools/refactor/rename_members.py methods methods.txt --src SPIERSedit/src --build-dir "$SPIERS_BUILD_DIR/tests"

# fields: "header Class Old new", one class each
python tools/refactor/rename_members.py fields fields.txt --src SPIERSedit/src --build-dir "$SPIERS_BUILD_DIR/tests"
```

- The build folder must compile every file that uses the code. For SPIERSedit that is the test build,
  which builds all of `src` plus the tests (they use members too). For a program without tests, use its
  application build folder.
- Windows uses `SPIERSedit/tests/scripts/qtenv.bat` with jom; elsewhere `make -k`. Use `--build "COMMAND"` to change
  it and `--jobs N` to compile fewer files at once (memory).
- After a field rename it lists lines where a parameter or local now has the member's new name, which would
  hide the member without any error. Build with the hiding warnings as well:
  `SPIERSedit/tests/scripts/build.sh --hiding-warnings` (MSVC C4456-C4459).
- Members used by name rather than by code (form signal and slot connections, `invokeMethod`, `Q_PROPERTY`)
  are not found by the compiler: search for them.

### Local variables and parameters: clang-tidy

clang-tidy's `readability-identifier-naming` check finds every local variable and parameter not in
camelCase and knows every place each is used. Install clang-tidy: on Windows, Visual Studio's "C++ Clang
tools for Windows" component (the scripts find it there); elsewhere the `clang-tidy` package.

```bash
B="$SPIERS_BUILD_DIR"; F=/tmp/tidy
# 1. A compile database from the test build's Makefile (Makefile.Release on Windows, Makefile elsewhere)
python tools/refactor/clang_tidy/make_compile_commands.py "$B/tests/editcore/Makefile.Release" --output "$F"
# 2. Run clang-tidy on a folder; it saves its suggested fixes, changing nothing
tools/refactor/clang_tidy/run_clang_tidy.sh "$F" "$F/fixes" SPIERSedit/src/io
# 3. Read the suggestions, folder by folder
python tools/refactor/clang_tidy/merge_fixes.py list "$F/fixes" --src SPIERSedit/src
# 4. Write better names for the unclear ones (clang-tidy only changes the case) and keep constants
cat > overrides.txt <<'EOF'
GSflag      sourceIsGrey
FAS         fullOutArraySize
THRESHOLD   THRESHOLD
EOF
# 5. Apply one folder, then build with the hiding warnings and run the full check
python tools/refactor/clang_tidy/merge_fixes.py apply "$F/fixes" --src SPIERSedit/src --folder io --overrides overrides.txt --apply
SPIERSedit/tests/scripts/build.sh --hiding-warnings
```

- A rename belongs to the folder of the file its warning is in and takes all its replacements with it,
  headers elsewhere included.
- clang-tidy does not see a new name clashing with another in a nested scope or with a member (`X` and `x`
  as a loop counter). The hiding warnings and the compiler find those: give one a longer name (`pixelsX`).
- If a source file changed after clang-tidy ran, `apply` stops: run step 2 again.
- On Windows the header filter must match backslash paths: `run_clang_tidy.sh` uses `SPIERS[a-z]*.src`
  (`TIDY_HEADER_FILTER` to change it).
- To check that clang-tidy really runs (a broken setup also reports nothing): add `int BadName = 0;` to one
  file, run steps 2 and 3 on it, see `BadName->badName`, and `git checkout` the file.

## Making members private: `make_private.py`

```
# header from src            Class            member
gui/views/previewwidget.h    PreviewWidget    invalidate
undo/undo.h                  UndoEvent        storedPixels
```

```bash
python tools/refactor/make_private.py private.txt --src SPIERSedit/src           # report
python tools/refactor/make_private.py private.txt --src SPIERSedit/src --apply   # write, then build
```

Finding candidates is the real work: a member is a candidate when nothing outside its class uses it.
Search for its name outside the class's own files, and inside the class's `.cpp` look for uses from other
code there (a free function, a helper class in an anonymous namespace); those must stay public. Members
named in a form's connections or found by name (`invokeMethod`, `connectSlotsByName`) are used from outside
too. The build is the check: it reports every remaining outside use. A member nothing uses at all is
better removed than made private.

## Clean-ups

```bash
python tools/refactor/c_casts.py SPIERSview/src                        # C-style casts of built-in types
python tools/refactor/remove_commented_code.py SPIERSview/src --show   # each line it would remove
python tools/refactor/logging_categories.py SPIERSview/src categories.txt --include logging.h
```

- `c_casts.py`: check the diff; a pointer cast that is not of `.data()` becomes `static_cast` and may need
  `reinterpret_cast` instead (the compiler says so).
- `remove_commented_code.py`: a `//` line ending in `;` with no four plain words in a row is taken as
  code. Check the `--show` list before `--apply`: a comment that gives a code example looks like code too.
- `logging_categories.py`: the categories must exist first (see `SPIERSedit/src/app/logging.h` and
  `.cpp`); the map file lists `path-prefix category`, most specific first.

## Checking slot names: `check_slot_names.py`

```bash
python tools/refactor/check_slot_names.py SPIERSedit/src SPIERSedit/ui
```

`connectSlotsByName()` connects `on_okButton_clicked()` to the object `okButton`; when `okButton` is renamed
in the form, the slot is simply never called. This lists such slots (and objects named twice in one form),
with exit code 1. SPIERSedit's full check runs it. A slot connected with `connect()` is listed as a note:
it works, but a plain name would be clearer.

## Checking a tool

After changing a tool, run `python tools/refactor/selftest.py`, then a dry run on SPIERSedit, which has been
through every tool: it should report nothing (or a known exception) left to do. The build loop of
`rename_members.py` is checked by renaming a member of a small class (for example a field of
`NameColumnFitter`), seeing "build clean", and `git checkout SPIERSedit/src`.

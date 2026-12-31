---
name: spiers-refactor-tools
description: Use for mechanical changes across many SPIERS C++ files - renaming functions, classes, members, form objects, locals or parameters (camelCase passes), making members private, converting C-style casts, removing commented-out code, moving qDebug to logging categories, or checking on_<object>_<signal> slot names - in SPIERSedit, SPIERSview or SPIERSalign. Also when planning a refactor of SPIERSview or SPIERSalign.
---

# SPIERS refactoring tools

The scripts are in `tools/refactor/`; their README (`tools/refactor/README.md`) has the full usage, the
map file formats and worked examples. Read it before running one. How the SPIERSedit clean-up was done, and a
plan for the other two programs, is in `.claude/rules/refactoring-playbook.md`.

## Which tool

| Change | Tool |
|--------|------|
| Rename free functions, classes, globals, enum values | `rename_identifiers.py MAP PATH... [--slot-strings] [--apply]` |
| Rename methods or data members of classes | `rename_members.py methods\|fields MAP --src SRC --build-dir DIR` (build-and-fix loop) |
| camelCase locals and parameters | `clang_tidy/`: `make_compile_commands.py`, `run_clang_tidy.sh`, `merge_fixes.py list`, then `apply --folder F --overrides FILE --apply` |
| Make members private | `make_private.py LIST --src SRC [--apply]` |
| C-style casts | `c_casts.py PATH... [--apply]` |
| Commented-out code | `remove_commented_code.py PATH... --show`, then `--apply` |
| qDebug() to categories | `logging_categories.py SRC MAP [--include H] [--apply]` |
| Slots that lost their form object | `check_slot_names.py SRC UI` (in SPIERSedit's full check) |

## How to work with them

1. Start from a clean working tree, so `git diff` shows exactly what the tool did and `git checkout .`
   undoes it. On Windows use Git Bash; Python 3, no packages.
2. Dry run first (every tool but `rename_members.py` writes nothing without `--apply`), read the report, then
   apply.
3. They are text tools: the build and the tests are the check. For SPIERSedit run
   `SPIERSedit/tests/scripts/fullcheck.sh NAME` in the background (about 15 minutes) and commit only when it
   prints build-tests=0, guard=0, slots=0, unit=0, five exit=0 lines, build-app=0 and eol=0. Golden files must
   not change. After renaming locals or members also run `SPIERSedit/tests/scripts/build.sh --hiding-warnings`
   and rename whatever it reports (a new name hiding another is not an error otherwise).
4. One kind of change per commit (one map, one folder of locals); say in the message what was renamed.
5. clang-tidy only changes the case: give unclear short names real ones in the overrides file
   (`GSflag sourceIsGrey`) and keep constants (`THRESHOLD THRESHOLD`). Names it suggests are the user's
   call when they are not obvious: list them and ask.
6. Renaming a form object also renames its `on_<object>_<signal>()` slots and the tests that call them by name
   (`--slot-strings`); keep dock and toolbar names (`saveState()` stores them). Run `check_slot_names.py` after.
7. If a tool misbehaves, fix the tool (and `tools/refactor/selftest.py`), not just its output, and run
   `python tools/refactor/selftest.py`.

## Before trusting a run that found nothing

A broken setup also reports nothing. For clang-tidy, add `int BadName = 0;` to one file, run it on that
file and expect `BadName->badName`, then `git checkout` the file. For the build loop, the first build must
show errors to fix (exit not 0) when anything was renamed.

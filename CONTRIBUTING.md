# SPIERS Software

SPIERS is part of the **palaeware** and the **palaeoware** general conventions on contributing. 

Please see https://github.com/palaeoware/repoconventions for contributing conventions.

Before submitting a change:

- **SPIERSedit:** run the full check, `SPIERSedit/tests/scripts/fullcheck.sh NAME`, and include its result in the pull request. It builds and runs the regression tests; see [SPIERSedit/tests/README.md](SPIERSedit/tests/README.md). A change in behaviour comes with a test that shows it.
- **Formatting:** run AStyle with the program's `.astylerc` over the files you changed.
- **Large mechanical changes** (renames across many files, naming passes, clean-ups): use the scripts in [tools/refactor/](tools/refactor/README.md), one kind of change per commit.
- The rules the code follows, and how SPIERSedit was refactored (a guide for SPIERSview and SPIERSalign), are in `.claude/rules/` (see [CLAUDE.md](CLAUDE.md)).

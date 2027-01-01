# SPIERSview tests

| Folder | What |
|--------|------|
| `viewcore/` | `tst_viewcore`: characterisation tests. Each row opens a file from `data/` in a real SPIERSview window (a process of its own), saves, exports or filters it, and compares a text dump with `viewcore/golden/<row>.txt` |
| `surfacing/`, `surfacepatches/`, `sliceupdates/`, `spvfilecheck/` | Unit tests of the surfacing code and the SPV file check |
| `data/` | The files the tests open, and how they were made (`data/README.md`) |
| `scripts/` | `build.sh`, `runtests.sh` and `fullcheck.sh` (Git Bash; settings as SPIERSedit's scripts) |

From the repository root:

```bash
SPIERSview/tests/scripts/build.sh            # builds tests.pro in $SPIERS_BUILD_DIR/viewtests
SPIERSview/tests/scripts/runtests.sh quick   # prints unit=0 and viewcore=0 when everything passes
SPIERSview/tests/scripts/fullcheck.sh mine   # the full check before a commit
```

`tst_viewcore` needs OpenGL 4.1 and opens windows while it runs. The golden files must not change in a refactor;
`SPIERS_UPDATE_GOLDEN=1` rewrites them (only on code known to be right). More: `.claude/rules/spiersview-testing.md`.

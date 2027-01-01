# SPIERS — Claude Code Context

## What is SPIERS?

**Serial Palaeontological Image Editing and Rendering System** — a suite of three Qt6 C++ desktop applications for reconstructing and analysing tomographic (CT/serial-section) fossil datasets, plus a crash reporter they share.

| App | Target binary | Purpose |
|-----|--------------|---------|
| **SPIERSedit** | `SPIERSedit64` | Image-stack editor; paints segment masks, runs ML feature extraction, exports SPV/DXF |
| **SPIERSview** | `SPIERSview64` | 3D viewer for SPV and VAXML+STL formats; OpenGL rendering, marching cubes |
| **SPIERSalign** | `SPIERSalign64` | Manual image-stack alignment tool |
| **SPIERScrashhandler** | `SPIERScrashhandler64` | Crash reporter: started by the other apps after a crash to show and send a report |

- **Licence:** GNU GPL v3
- **Authors:** Mark D. Sutton, Russell J. Garwood, Alan R.T. Spencer
- **Repo:** https://github.com/palaeoware/SPIERS
- **Current version:** 4.1.0 (defined in `version.pri`)

---

## Repository Layout

```
SPIERS/
├── SPIERS.pro               # Root qmake subdirs project
├── version.pri              # Defines SOFTWARE_VERSION for all apps
├── SPIERSedit/              # Edit application
├── SPIERSview/              # View application
├── SPIERSalign/             # Align application
├── SPIERScrashhandler/      # Crash reporter used by the other apps
├── SPIERScommon/            # Shared library (theme, net, versioning)
│   ├── src/                 # Shared .h/.cpp files
│   ├── resources/           # Shared assets
│   │   └── customstyle/     # QSS stylesheets + icon PNGs
│   └── commonresources.qrc
├── resources/               # Root-level logos and icons
├── docs/                    # Sphinx documentation (per-app + root)
├── inno/                    # Windows installer scripts
├── tools/refactor/          # Scripts for large mechanical changes (renames, naming passes, clean-ups)
└── examples/                # Linux .desktop entry examples
```

Each application follows the same internal layout:

```
SPIERSxxxx/
├── SPIERSxxxx.pro
├── src/          # .h and .cpp files (SPIERSedit: in folders by area, see below)
├── ui/           # Qt Designer .ui forms + generated headers
├── resources/    # App-specific icons, .rc file
├── bin/          # Output directory for compiled binary (DESTDIR)
└── build/        # MOC/object intermediates (MOC_DIR / OBJECTS_DIR)
```

---

## Build System

- **qmake** — do not switch to CMake.
- Open `SPIERS.pro` in Qt Creator (Qt6, Fusion style kit) for a full build.
- Individual apps can be opened via their own `.pro`.
- The `version.pri` file is `include()`d by every app `.pro`; change the version string there only.
- All four apps include `../SPIERScommon/commonresources.qrc` in `RESOURCES`.
- Platform guards: `win32 {}`, `macx {}`, `unix:!macx {}`.
- **Never** copy a `SPIERScommon` file into an app. Add it, with its `../SPIERScommon/src/` relative path, to the build file of
  every app that uses it: `SPIERSalign/SPIERSalign.pro`, `SPIERSview/spiersviewsources.pri` and `SPIERSedit/spierseditsources.pri`
  (SPIERScrashhandler uses only the shared resources).

---

## SPIERScommon — Shared Code

All cross-app functionality lives here. Key files:

| File | Role |
|------|------|
| `customstyletheme.h/.cpp` | `CustomStyleTheme : QProxyStyle` — dark/light theme, palette, QSS loading |
| `advancedpreferencesdialog.h/.cpp` | Preferences dialog with the theme switcher (used by SPIERSalign) |
| `themeselectorwidget.h/.cpp` | Theme switcher widget, embedded in the SPIERSedit and SPIERSview settings dialogs |
| `colourswatchlabel.h/.cpp` | Colour swatch label used in lists and dialogs |
| `crashdetector.h/.cpp` | Installs crash handlers that start `SPIERScrashhandler64` after a crash |
| `netmodule.h/.cpp` | Update-check network module |
| `linkchannel.h/.cpp`, `linkmessages.h/.cpp` | The live link between SPIERSedit and SPIERSview: whole messages over a local socket, and what they hold |
| `updatedialog.h/.cpp` | Download / install-update dialog |
| `semanticversion.h/.cpp` | SemVer parser |
| `prereleasecomponent.h/.cpp` | Pre-release tag comparator |

SPIERSedit (`SPIERSedit/src/gui/dialogs/settingsdialog.cpp`) and SPIERSview (`SPIERSview/src/gui/dialogs/settingsimpl.cpp`) have their own settings dialogs that embed `ThemeSelectorWidget` rather than using `AdvancedPreferencesDialog`.

---

## Theme System

The custom theme is driven by `CustomStyleTheme` (a `QProxyStyle` over Fusion) plus two QSS stylesheets.

### ThemeMode enum
```cpp
enum class ThemeMode { Dark, Light, System };
```

### Key entry points
| Call | When |
|------|------|
| `CustomStyleTheme::readThemeSetting()` | `main()` — read saved preference |
| `QApplication::setStyle(new CustomStyleTheme(mode))` | `main()` — install at startup |
| `CustomStyleTheme::applyToApplication(mode)` | Live switch from preferences dialog |
| `CustomStyleTheme::writeThemeSetting(mode)` | Called inside `applyToApplication` |

### Settings key
`QSettings("Palaeoware", "SPIERS")` → key `"Theme"` (int cast of `ThemeMode`). Shared by SPIERSedit, SPIERSview and SPIERSalign.

### Resource paths
- `:/customstyle/stylesheet_dark.qss`
- `:/customstyle/stylesheet_light.qss`
- Icons: `:/customstyle/icon_*.png`
- QRC prefix: `/customstyle` (in `SPIERScommon/commonresources.qrc`)

### QSS rules — critical constraints
- **No `background-color` on global `QWidget`** — triggers `WA_StyledBackground`, breaks dock sizing.
- **No QSS rules on `QSpinBox` / `QDoubleSpinBox` / `QDateEdit`** — any CSS property kills Fusion's native arrow drawing.
- **No `QComboBox::drop-down` subcontrol** — hides the dropdown arrow.
- **No `QToolButton` global rules** — scope to `QToolBar QToolButton` only.
- `QMainWindow::separator` needs `padding: 2px` to be grabbable.

## SPIERSedit Structure (summary)

Details and the rules behind them: `.claude/rules/spiersedit-architecture.md`.

- `SPIERSedit/src` has folders by area: `app/`, `project/` (the data model), `undo/`, `io/`, `processing/`, `ml/`
  (`ml/features/`), and `gui/` (`mainwindow/`, `panels/`, `dialogs/`, `views/`, `widgets/`). Include headers by their
  path from `src`: `#include "project/project.h"`. Forms stay in `SPIERSedit/ui/`. Code outside `gui/` should not include
  `gui/` headers (a few files still do; see the architecture rules).

- **No global variables** apart from `g_mainWindow`. State lives in:
  - `Project` (`project.h`): everything about the open project. Code outside `gui/` takes it as a `Project &project`
    parameter and never looks it up; GUI code takes `const ProjectPtr project = requireProject();` once per function.
    Thread safe through four group locks and the pixel buffers lock. If in doubt, `Project` owns it.
  - `ProjectManager`: holds the open project as a `ProjectPtr` (`QSharedPointer`). New, Open and Import make a fresh `Project`.
  - `AppSettings` (`appSettings()`): program preferences in `QSettings("Palaeoware", "SPIERSedit")` and the recent files.
  - `GuiState` (`guiState()`): run-time GUI state shared by several files; GUI thread only.
  - `ProjectUndoHistory`: the undo steps of a project.
  - `SliceWriter`: writes working slice files on a background thread; call `flush()` before touching the files.
- Threads: the 3D preview builder (priority setting in Advanced settings), ML work and the SPV export run off the GUI thread.
  Worker threads never show dialogs.
- `MainWindow` is split by topic: `mainwindow.cpp`, `mainwindowfile.cpp`, `mainwindowview.cpp`, `mainwindowbrush.cpp`,
  `mainwindowmasks.cpp`, `mainwindowsegments.cpp`, `mainwindowcurves.cpp`, `mainwindowoutput.cpp`, `mainwindowgeneration.cpp`.
  The docked panels' contents are classes of their own, each with its form: `MainToolboxPanel` (`maintoolboxpanel.h`),
  `MasksPanel` (`maskspanel.h`),
  `SegmentsPanel` (`segmentspanel.h`), `CurvesPanel` (`curvespanel.h`), `OutputObjectsPanel` (`outputobjectspanel.h`,
  the Output dock's Objects tab), `OutputSettingsPanel` (`outputsettingspanel.h`, its Settings tab) and
  `GenerationPanel` (`generationpanel.h`).
- Class and file names match (`PaintBrush` in `paintbrush.h`, `SettingsDialog` in `settingsdialog.h`); dialogs end in `Dialog`, not `Impl`.
- SPIERSedit sources are listed in `SPIERSedit/spierseditsources.pri`, shared by the application and the tests.
- Regression tests: `SPIERSedit/tests/` (`tst_projectunit`, `tst_editcore` with golden files). See `.claude/rules/qmake-build.md`.
  Build and run them with the scripts in `SPIERSedit/tests/scripts/` (`fullcheck.sh` is the full check; see `SPIERSedit/tests/README.md`
  and `.claude/rules/spiersedit-testing.md`). Large mechanical changes use `tools/refactor/` (its README; skill `spiers-refactor-tools`).
- Every window takes the program icon from the application (`qApp->setWindowIcon()` in the `MainWindow` constructor); dialogs need no icon of their own.

---

## SPIERSview Structure (summary)

Being refactored as SPIERSedit was (`.claude/rules/spiersview-refactor-plan.md`). `SPIERSview/src` has folders by area:
`app/`, `project/` (the loaded model: `SPV`, `SVObject`), `io/` (SPV, VAXML, exporters), `surfacing/`
(marching cubes, mesh filters), `gui/` (`mainwindow/` with the live link, `dialogs/`, `views/`) and the embedded `zlib/`.
Include headers by their path from `src`. The open model is `Project`, held by `ProjectManager`: code outside `gui/` takes a
`Project &`, only `gui/` calls `requireProject()`. What the SPV file saves about the view is in `Project::viewSettings()`;
the camera counters are `GlWidget`'s `ViewState`. The only global is `mainWindow`. Sources are listed in `SPIERSview/spiersviewsources.pri`; tests in `SPIERSview/tests/`
(`.claude/rules/spiersview-testing.md`).

---

## Coding Conventions

Full specification: https://github.com/palaeoware/repoconventions
Rules files for AI agents (read the ones that match your task):

| File | Covers |
|------|--------|
| `.claude/rules/cpp-qt-conventions.md` | Palaeoware coding conventions (naming, braces, includes, comments, file header) |
| `.claude/rules/qmake-build.md` | qmake, adding files, the SPIERSedit test programs and the manual smoke checklist |
| `.claude/rules/theme-system.md` | `CustomStyleTheme` and the QSS hard rules |
| `.claude/rules/spiersedit-architecture.md` | Where SPIERSedit state lives, threads, locks and lock order, the slice writer, `MainWindow` file layout, known quirks |
| `.claude/rules/spiersedit-testing.md` | How to change SPIERSedit safely: baseline test first, golden files, the full check, the test scripts (`SPIERSedit/tests/scripts/`), test pitfalls |
| `.claude/rules/refactoring-playbook.md` | How SPIERSedit was refactored (stages, method, tools, pitfalls) and a plan for doing the same to SPIERSview and SPIERSalign |
| `.claude/rules/spiersview-testing.md` | SPIERSview's tests: `tst_viewcore` (a real window per scenario, golden files), the test data and its generator, the scripts (`SPIERSview/tests/scripts/`), known bugs |
| `.claude/rules/spiersview-refactor-plan.md` | The SPIERSview refactor: stages, what is done, the decisions to ask the user about |

### Naming

| Thing | Convention |
|-------|-----------|
| Classes | PascalCase (uppercase first letter) |
| Functions / methods | camelCase (lowercase first letter) |
| Variables | camelCase (lowercase first letter) |
| Constructors / destructors | Match class name (exception to camelCase rule) |
| Member variables | camelCase; `m_camelCase` in new code |
| Global variables | `g_camelCase`; avoid adding new ones |
| Constants | `UPPER_SNAKE` |
| Source files | `lowercase.h` / `.cpp` (no underscores) |
| Qt auto-slots | `on_<widget>_<signal>()` |

- One variable per line. No short or meaningless names.
- Single-character names only for loop counters and obvious temporaries.

### Pointers and References

```cpp
int *pointer;      // space before *, not after
QString &ref;      // space before &, not after
```

### Braces — Non-Attached Style

Opening brace on a **new line** for all constructs except namespaces, whose brace is attached (`namespace {`,
as the `.astylerc` option `--attach-namespaces` formats it):
```cpp
void MyClass::myFunction()
{
    if (condition)
    {
        doSomething();
    }
}
```

### Defines / Includes / Declarations Order

Within every translation unit:
1. `#define` macros (below file header, blank line after)
2. Project `.h` includes, then Qt includes — one per line, each group alphabetical, blank line between groups
3. Variable declarations — `static`/`extern`/`constexpr` before plain, alphabetical by type

### Line Length

Soft maximum **200 characters**. Break long signatures onto multiple lines when it aids readability; skip the break if it makes the code harder to follow.

### Comments (Doxygen)

```cpp
/**
 *
 * Block comment for functions, classes, and notable code sections.
 *
 **/

int segmentCount; /// Inline variable comment
```

### File Header

Every `.h` and `.cpp` opens with the GPL boilerplate (see `.claude/rules/cpp-qt-conventions.md` for the exact text).

### Header Guards

```cpp
#ifndef MYFILENAME_H
#define MYFILENAME_H
// ...
#endif // MYFILENAME_H
```

### Qt idioms
- Prefer `QString`, `QList`, `QVector`, `QMap` over STL equivalents.
- `Q_OBJECT` in every class using signals/slots.
- New-style connect: `connect(src, &Src::sig, dst, &Dst::slot)`.
- `QStringLiteral("...")` for compile-time string literals.
- Const-correct: mark methods `const` where they don't mutate state.
- Named values, not bare numbers: a value that picks one of a few states (a mode, a shape, a button) is an
  `enum class`, never an int code. Use Qt's enum where one fits (`Qt::MouseButton`). Details:
  `.claude/rules/cpp-qt-conventions.md` (Enums).

### Formatting
- 4-space indentation, no tabs.
- Run AStyle with the app's `.astylerc` before committing.

---

## Versioning

Releases follow **Semantic Versioning** (semver.org) and **PEP 440**:
- Version defined once in `version.pri`: `DEFINES += SOFTWARE_VERSION='\\"4.0.0\\"'`
- Release branches named `origin/vN.N.N` (e.g. `origin/v4.0.0`) — Read the Docs parses these automatically.
- The program version comes from `version.pri` only; do not hard-code it in source code.
- When bumping the version, also update `inno/SPIERSinstaller.iss` (`AppVersion`) and `version`/`release` in
  `SPIERSalign/docs/conf.py`, `SPIERSedit/docs/conf.py` and `SPIERSview/docs/conf.py`.

---

## SPE File Format Compatibility Policy (SPIERSedit)

When changing SPIERSedit `.spe` serialization, preserve cross-version safety with this rule:

1. **New data goes in a tagged chunk:** the chunk area at the end of the file holds chunks (id, length, bytes).
   Old builds stop reading before it; builds that do not know a chunk skip it. Never add a field to the fixed part
   or the tail (`TAIL_FIELDS` is closed).
2. **Never reorder existing fields:** keep all historic read/write ordering intact.
3. **Old-reader safety:** old builds must still parse their known prefix correctly. A file with no chunks is written
   byte for byte as before.
4. **Copy-safe bit:** set `SPE_CHUNK_COPY_SAFE` (the id's top bit) only for data that stays right whatever else in the
   project changes: a build that does not know the chunk then writes it back unchanged; otherwise it drops it.
5. **Version bumps are last resort:** bump `SPEFILEVERSION` only when a chunk cannot express the change safely.

Practical guidance for implementation:

- The format is in `SPIERSedit/src/io/spe/` (`speformat.h` describes it); a new chunk gets an id, a write in
  `writeChunks()` and a read in `readChunks()`, decoding its own bytes with a `QDataStream` of its own.
- The `SpeFile` editcore suite and the `spe*` unit tests pin the format; extend them with the new chunk.
- For incompatible future files (`version > SPEFILEVERSION`), fail closed (do not attempt partial/best-effort load).

---

## OpenGL Notes (SPIERSedit / SPIERSview)

- Uses Qt's `QOpenGLWidget` / `QOpenGLFunctions` wrappers.
- `SPIERSview` embeds zlib source directly (`adler32.c`, `compress.c`, etc.) — do not replace with system zlib.
- SPIERSedit needs OpenCV (machine-learning generation); a build without it is not supported.

---

## Documentation

- Each app has a `docs/` subdirectory with reStructuredText (`.rst`) files.
- Built via Sphinx multiproject; config in root `conf.py`.
- Hosted on Read the Docs: https://spiers-software.org/
- The end-user manual under `docs/` is `.rst` only: do not add Markdown pages to it.
- Notes for AI agents and developers live in `.claude/rules/*.md` (listed under Coding Conventions). Keep them up to date when
  a change makes them wrong, and add a new rules file when you learn something a later session needs.

---

## What NOT to Do

- Do not switch from qmake to CMake.
- Do not convert `.pro` targets or binary names (keep `SPIERSedit64`, `SPIERSview64`, etc.).
- Do not add VTK dependencies — removed in the Qt6 branch.
- Do not replace `QProxyStyle`/Fusion theming with a third-party style library.
- Do not use `QApplication::setStyleSheet()` (static call fails in Qt6) — use `qApp->setStyleSheet()`.
- Do not add emoji to source code or comments.

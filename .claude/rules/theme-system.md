# Theme System Rules

## Architecture

The theme system is `CustomStyleTheme : public QProxyStyle` (Fusion base).

```
SPIERScommon/src/customstyletheme.h    — class + ThemeMode enum
SPIERScommon/src/customstyletheme.cpp  — palette + QSS loading
SPIERScommon/resources/customstyle/    — .qss files + icon PNGs
SPIERScommon/commonresources.qrc       — registers resources under :/customstyle/
```

## ThemeMode

```cpp
enum class ThemeMode { Dark, Light, System };
```
- `System` resolves via `QStyleHints::colorScheme()` (Qt 6.5+); falls back to `Dark`.
- Default when no QSettings key exists: **Dark**.

## Applying at Startup (main.cpp)

```cpp
QApplication::setStyle(new CustomStyleTheme(CustomStyleTheme::readThemeSetting()));
```
The `polish(QApplication*)` override loads the QSS and scales the font on HiDPI screens.

## Live Theme Switching

```cpp
CustomStyleTheme::applyToApplication(ThemeMode::Light);
```
This single call: saves the setting, rebuilds the palette, installs a new style object, and reloads the QSS — no restart needed.

## Persisting the Preference

```cpp
// Write:
CustomStyleTheme::writeThemeSetting(ThemeMode::Dark);

// Read (returns ThemeMode::Dark if key is absent):
ThemeMode mode = CustomStyleTheme::readThemeSetting();
```
Storage: `QSettings("Palaeoware", "SPIERS")` key `"Theme"` (int).

## Icons per Theme

- Theme assets come in two copies, `:/customstyle/light/` and `:/customstyle/dark/`; load them with
  `CustomStyleTheme::themedIconPath(QStringLiteral("icon_eye_open.svg"))` (it picks the folder of the active theme).
- SPIERSedit's menu and toolbar icons (editing modes, Undo, Redo) are its own `.bmp` files, recoloured per theme at
  run time by `themedActionIcon()` (`SPIERSedit/src/gui/widgets/actionicons.cpp`). `MainWindow::setThemedActionIcons()` sets them
  at start and again on `QEvent::StyleChange` (a live theme switch), whether or not a project is open.
- `currentApplicationMode()` is never `System`: it is resolved to Dark or Light before it is stored.

## Contrast (accessibility)

- Every icon and its state markers reach **4.5:1** (WCAG AA) against **every background they can sit on**: the menu,
  menu bar and toolbar, the hovered button, and the highlighted menu item or checked button. Check the colours of
  both themes; `TestEditing::actionIconsContrastWithTheme` measures the SPIERSedit action icons at 16, 24 and 32 px.
- Small icons are scaled: a one-pixel outline blends with the colour inside it, so the inner colours must pass too.
- Light theme: an open menu, the highlighted menu item and a pressed or checked toolbar button use a pale tint
  (`#D6E6F7`) with a `#1F5799` border and dark text, not solid `palette(highlight)`, so the dark icons stay visible.
  The tint alone is too close to the background (1.2:1); the border carries the state. Rules that add a border on
  hover or selection give the normal state a `1px solid transparent` border, so nothing shifts.
- A checked menu item with an icon (SPIERSedit's editing modes) shows no tick: both stylesheets need a
  `QMenu::icon:checked` rule that frames the icon (light: the tint and blue border). `TestEditing::checkedMenuItemsShowAMark`
  checks the tick, the dot and the frame in both themes.
- `QPalette::Highlight` (selection in lists, trees, text) is unchanged in both themes.

## QSS Hard Rules — DO NOT VIOLATE

| Rule | Reason |
|------|--------|
| No `background-color` on `QWidget` globally | Sets `WA_StyledBackground` on every widget → breaks dock area sizing |
| No QSS rules on `QSpinBox` / `QDoubleSpinBox` / `QDateEdit` | Any CSS property forces full CSS paint mode, hiding Fusion's native arrows |
| No `QComboBox::drop-down` subcontrol styling | Makes the dropdown arrow invisible |
| No global `QToolButton { ... }` rules | Inflates toolbar button sizes; scope to `QToolBar QToolButton` only |
| `QMainWindow::separator` must have `padding: 2px` | Required to make it physically grabbable. The separator is a 1px line: `background-clip: content` paints only the line and leaves the padding transparent; on hover `background-clip: padding` lights the whole 5px |
| `QGroupBox::title` — no separate `background` or `border` | Title should sit on the group-box border line, not float in a separate box |
| Light theme: no solid `palette(highlight)` behind icons (menus, toolbar) | Dark icons vanish on the dark blue; use the pale tint and blue border (see Contrast) |

## Resource Paths

All resources registered under the `/customstyle` prefix:
- `:/customstyle/stylesheet_dark.qss`
- `:/customstyle/stylesheet_light.qss`
- `:/customstyle/icon_checkbox_checked.png` (and all other icon_*.png)

If you add a new icon, add it to **both**:
1. `SPIERScommon/resources/customstyle/` (the file itself)
2. `SPIERScommon/commonresources.qrc` (the QRC entry under prefix `/customstyle`)

## Adding the Theme Dialog to a New App

SPIERSalign uses `AdvancedPreferencesDialog`:
```cpp
#include "advancedpreferencesdialog.h"

void MainWindow::on_actionAdvancedPrefs_triggered() {
    AdvancedPreferencesDialog dlg(this);
    dlg.exec();
}
```
SPIERSedit (`settingsdialog.cpp`) and SPIERSview (`settingsimpl.cpp`) embed `ThemeSelectorWidget` in their own settings dialogs.

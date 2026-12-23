# Moving SciDAVis from Qt 5 to Qt 6

Status: plan (written after release 3.4.0). Nothing of this is done yet.

## Why

Qt 5 is out of open-source support (5.15 is the last line), MSYS2 keeps Qt 5 only as a legacy package, and
PyQt5 / qtconsole / IPython are moving to Qt 6. Qt 6 gives a maintained HiDPI path, a dark colour scheme,
and a current OpenGL / printing / text stack. The aim is a **4.0** release on Qt 6, with the same features and
the same 167+ automated checks passing.

## What the code looks like today (measured, not guessed)

| Area | Fact | Consequence |
|---|---|---|
| Size | ~243 files, ~76 000 lines in `libscidavis/src`, plus `3rdparty/` | a port, not a rewrite |
| Qt | 5.15.x from MSYS2 UCRT64; modules Core, Gui, Widgets, PrintSupport, OpenGL, Svg, Network (updater) | `OpenGL` becomes `OpenGLWidgets`; `Core5Compat` is a bridge |
| `QRegExp` | 63 lines in 18 files (+ 1 in Qwt) | replace by `QRegularExpression` (or use Core5Compat as a stop-gap) |
| `QTextCodec` | 26 lines | `QStringConverter`, or Core5Compat as a stop-gap |
| `SkipEmptyParts` | 170 lines | `Qt::SkipEmptyParts` (works already in Qt 5.14+, so it can be done first) |
| `setMargin()` | 21 (+46 in Qwt) | `setContentsMargins()` |
| `QPrinter` | 77 lines | page-size / orientation API changed (`QPageSize`, `QPageLayout`) |
| `QVariant::Type`, `QMatrix`, `qrand` | 8 / 2 / 5 | `QMetaType`, `QTransform`, `QRandomGenerator` |
| `SIGNAL()/SLOT()` strings | ~1 440 | still work in Qt 6, **no change needed** |
| `foreach` | ~170 | still works in Qt 6, no change needed |
| `QGLWidget` | none; `qwtplot3d` already uses `QOpenGLWidget` | the usual big Qt 6 blocker is already gone |
| Qwt | bundled `3rdparty/qwt5-qt5` (211 files); 51 files of ours use it | see decision D1 |
| Python | sip bindings (`scidavis.sip`, 2 019 lines) against **PyQt5**; helpers `scidavisrc/IPython/Panel/Tools.py`; all tests are Python | PyQt6 has scoped enums (see stage 6) |
| MSYS2 packages available | `qt6-base 6.12.1`, `qt6-5compat`, `qt6-svg`, `qt6-tools`, `python-pyqt6`, `python-pyqt6-sip`, `qwt-qt6 6.3.0` | the toolchain exists, nothing to build from source |

## Decisions that are yours (with my recommendation)

* **D1 - Qwt.** (a) Port the bundled Qwt 5 to Qt 6 (small: it uses few removed APIs: 1 `QRegExp`, 2 `QMatrix`,
  `setMargin`, mouse/wheel events, `QPrinter`); or (b) move to the maintained Qwt 6.3 (`qwt-qt6`), which means
  reworking 51 of our files (Qwt 6 changed `QwtData` -> `QwtSeriesData`, `QwtDoubleRect` -> `QRectF`,
  `QwtSymbol`, `QwtPlotPicker`, legend, scale engine ...). **Recommendation: (a) now, (b) later as its own
  project** - it keeps the plot behaviour identical during the move, which is what the tests can check.
* **D2 - Python.** PyQt6 (recommended) or keep PyQt5 for scripts. PyQt5 cannot run against Qt 6, so the embedded
  Python must move to PyQt6. User scripts that use Qt enums directly (`Qt.AlignLeft`) will need
  `Qt.AlignmentFlag.AlignLeft`; scripts that only use the SciDAVis API are not affected.
* **D3 - Qt5 build.** Keep a Qt 5 build working until Qt 6 passes everything (recommended: the CMake file builds
  with either), then drop Qt 5 in 4.0.

## Strategy

One code base that builds with **both** Qt 5 and Qt 6 during the move (CMake `find_package(QT NAMES Qt6 Qt5)`,
`Qt${QT_VERSION_MAJOR}::...`, `#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)` only where the API really differs).
Every stage ends with: Qt 5 build + the full test suite green, so nothing is ever left half broken, and each
stage is a separate commit set that can be reverted. Work happens on a branch `qt6`, merged when stage 7 is done.

## Stages

| # | Stage | What is done | Done when |
|---|---|---|---|
| 0 | Environment | `pacman -S` the Qt 6 packages above into the portable MSYS2 (`D:\Programs\Programming\msys64`); separate build dir `build-qt6` and `dist-qt6` next to the Qt 5 ones; branch `qt6` | `qmake6 --version` works; Qt 5 build unchanged |
| 1 | Clean-up on Qt 5 (no behaviour change) | `Qt::SkipEmptyParts`; `setContentsMargins`; `QVariant::Type` -> `QMetaType`; `QMatrix` -> `QTransform`; `qrand` -> `QRandomGenerator`; `QPrinter` page-size calls via `QPageSize`; turn on `QT_DISABLE_DEPRECATED_BEFORE=0x050F00` to list what is left | Qt 5 build and 167 checks green, deprecation warnings counted and shrinking |
| 2 | CMake for both | `find_package(QT NAMES Qt6 Qt5 ...)`, `Qt${QT_VERSION_MAJOR}::Core Gui Widgets PrintSupport Svg Network`, `OpenGLWidgets` (Qt 6), `Core5Compat` (stop-gap), `qt_add_translation`/`lrelease`, `lupdate` | both configurations configure |
| 3 | Compile on Qt 6 | first build with `Core5Compat` (keeps `QRegExp`/`QTextCodec` compiling); fix the rest: `QList`/`QVector` unification and `qsizetype` conversions, include moves (`QAction`, `QShortcut`, `QOpenGLWidget`), `QStringRef` ... | application links on Qt 6 (no Python yet) |
| 4 | Qwt and 3D | port `3rdparty/qwt5-qt5` -> `qwt5-qt6` (D1); `qwtplot3d` on `Qt6::OpenGLWidgets` (it already uses `QOpenGLWidget`; check the fixed-function GL calls on Qt 6 desktop OpenGL); `microtex` (LaTeX labels) against Qt 6 | a 2D graph, a 3D surface and a LaTeX label render; PNG/PDF/SVG export works |
| 5 | Replace the stop-gaps | `QRegExp` -> `QRegularExpression` (63 lines, careful with `exactMatch` and wildcard patterns, one test per replaced group), `QTextCodec` -> `QStringConverter`; drop `Core5Compat` | no `Core5Compat` in `CMakeLists` |
| 6 | Python on PyQt6 | `scidavis.sip` against PyQt6/sip 6 (`%Import` names, `PyQt6.sip`), the helper modules and **all tests** use scoped enums (`Qt.ConnectionType.DirectConnection`, `QMessageBox.StandardButton...`), `exec_` -> `exec`; qtconsole/IPython with `QT_API=pyqt6`; check the in-process kernel fixes still apply | `tests/run-tests.ps1` passes on the Qt 6 build |
| 7 | Look and behaviour | dark theme (Fusion vs. the new Windows 11 style, palette, `LightIconStyle`, tab bar styles), HiDPI (Qt 6 has it always on; remove the old attribute), dialogs in ru/uk, printing, clipboard, drag and drop, `tests/gui/gui-test.ps1`, screenshots before/after side by side | no visible regressions in the checklist (graph, table, matrix, notes, explorer, IPython, fit wizard, dialogs) |
| 8 | Packaging | `dist.sh` for Qt 6 DLLs and plugins (`platforms`, `styles`, `imageformats`, `iconengines`, **`tls`** for the updater, `generic`), the updater test, size check (Qt 6 is bigger), `check-release` workflow and `build.yml` on Qt 6, README/ChangeLog | the portable zip starts on a clean runner |
| 9 | Release 4.0 | merge `qt6` into `main`, release notes (what changes for Python scripts), keep a `qt5` branch at 3.4.x for fixes | released and the updater moves 3.4 -> 4.0 |

Rough effort (working days, mine plus your testing): stage 0: 0.5; 1: 2-3; 2: 1; 3: 3-5; 4: 3-5 (the least
predictable part); 5: 2-3; 6: 3-4; 7: 3; 8: 1-2; 9: 0.5. About **3-4 weeks** of calendar time with reviews.
The estimates for stages 3 and 4 will be firmer after stage 3 shows the real error count.

## Safety net

* The 167 script checks (`tests/py`) already cover tables, formulas, matrices, fits, analysis, project files,
  the IPython session and the explorer; they are run on **both** builds, the Qt 5 results are the reference.
* `tests/gui/gui-test.ps1` for real clicks, the crash-report test, and screenshot sets (light/dark, en/ru/uk)
  taken before the move and compared afterwards.
* Project files (`.sciprj`, `.opj` import) are text/XML written by our own code and do not depend on Qt's binary
  formats, so files from 3.x must open unchanged in 4.0; a test opens the old sample projects in `test/`.

## Risks

1. **Qwt 5 on Qt 6** - an unmaintained library; if the port fights back, fall back to Qwt 6.3 (D1b), which costs more.
2. **OpenGL on Windows with Qt 6** - the 3D plots use fixed-function GL; Qt 6 picks desktop OpenGL by default
   on Windows, which should work, but must be tested on this machine and on the CI runner.
3. **PyQt6 enum strictness** breaks user scripts that touch Qt directly - mitigated by a note in the release
   notes and by keeping the SciDAVis API unchanged.
4. **Look and feel**: Qt 6 changes default styles and palettes (Windows 11 style, dark mode); the dark-theme
   code (`applyTheme`, `LightIconStyle`, `MenuChipFilter`) needs a careful second look.
5. **Size**: the portable build grows; check against the zip size now (about 145 MB).
6. **`qsizetype` and `QList`/`QVector` merge** produce many warnings and a few real overflow/sign bugs: treat
   warnings as errors in the touched files.

## First steps when you say go

1. Install the packages (stage 0) and create the `qt6` branch.
2. Stage 1 on Qt 5 (safe, mergeable at any time, even if Qt 6 is postponed).
3. Report the real error count of the first Qt 6 compile before committing to the estimates of stages 4-8.

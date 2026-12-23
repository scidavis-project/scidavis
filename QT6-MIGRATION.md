# Moving SciDAVis from Qt 5 to Qt 6

Status: **decisions taken (2026-12-23), work started on branch `qt6`.**

Decisions: (D1) move to **Qwt 6.3**, not a port of the bundled Qwt 5; (D2) **PyQt6**; (D3) **pure Qt 6**: no
`Core5Compat`, no dual Qt 5/Qt 6 build; Qt 5 stays on the branch **`qt5`** (3.4.x, fixes only).

## Why

Qt 5 is out of open-source support (5.15 is the last line), MSYS2 keeps Qt 5 only as a legacy package, and
PyQt5 / qtconsole / IPython are moving to Qt 6. Qt 6 gives a maintained HiDPI path, a dark colour scheme,
and a current OpenGL / printing / text stack. The aim is a **3.5** release on Qt 6 (kept in the 3.x line: all the video tutorials are for version 3), with the same features and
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

## Decisions (taken)

* **D1 - Qwt 6.3** (`mingw-w64-ucrt-x86_64-qwt-qt6`), replacing the bundled `3rdparty/qwt5-qt5`. This means
  reworking the 51 files that use Qwt (`QwtData` -> `QwtSeriesData`, `QwtDoubleRect`/`QwtDoubleInterval` ->
  `QRectF`/`QwtInterval`, `QwtSymbol` constructors, `QwtPlotPicker`/zoomer, scale engines and draw, legend,
  `QwtText`, curves/markers/grid/spectrogram, painter). It is the biggest single item, done in its own stage with
  the 2D graph tests as the check. The bundled Qwt 5 is deleted at the end.
* **D2 - PyQt6** with sip 6. User scripts that use Qt enums directly (`Qt.AlignLeft`) need
  `Qt.AlignmentFlag.AlignLeft`; scripts that only use the SciDAVis API are not affected.
* **D3 - pure Qt 6.** No `Core5Compat`: `QRegExp` -> `QRegularExpression`, `QTextCodec` -> `QStringConverter`
  directly. No Qt 5 support in the new code (CMake requires Qt 6). The last Qt 5 version lives on the branch
  `qt5` (3.4.x) for fixes.

## Strategy

`main` stays at 3.4.0 until the move is done; all work is on the branch `qt6`, merged into `main` as 3.5.0.
The branch `qt5` is created from the 3.4.0 release for later fixes. During the move the Qt 5 build is **not**
kept alive in `qt6`; instead the safety net is the same test suite and the Qt 5 results as the reference
(the 3.4.0 build in `dist/` stays untouched, `dist-qt6/` is separate). Stages are separate commit series.

## Stages

| # | Stage | What is done | Done when |
|---|---|---|---|
| 0 | Environment | `pacman -S` the Qt 6 packages (`qt6-base`, `qt6-svg`, `qt6-tools`, `qwt-qt6`, `python-pyqt6`, `python-pyqt6-sip`) into the portable MSYS2; `build-qt6/`, `dist-qt6/`; branches `qt5` (from 3.4.0) and `qt6` | `qmake6 --version` works; the Qt 5 build in `build-py/` still builds |
| 1 | CMake and removed APIs | CMake requires Qt 6 (`Qt6::Core Gui Widgets PrintSupport Svg Network OpenGLWidgets`); `Qt::SkipEmptyParts`, `setContentsMargins`, `QVariant::Type` -> `QMetaType`, `QMatrix` -> `QTransform`, `qrand` -> `QRandomGenerator`, `QPrinter` page size via `QPageSize`; `QRegExp` -> `QRegularExpression` (63 lines, `exactMatch` -> anchored pattern, wildcard patterns) and `QTextCodec` -> `QStringConverter`, **one at a time with a check** | no `QRegExp`/`QTextCodec` left; the library compiles (without Qwt and Python) |
| 2 | Qwt 6.3 | link `Qt6` `qwt-qt6`; rework the 51 files; the curve/marker/picker/zoomer/scale/legend/spectrogram code; `3rdparty/qwt5-qt5` removed | 2D graphs, contour/colour maps, picker tools, fits drawn, export to PNG/PDF/SVG work |
| 3 | 3D and LaTeX labels | `qwtplot3d` on `Qt6::OpenGLWidgets` (it already uses `QOpenGLWidget`; check the fixed-function GL calls with Qt 6 desktop OpenGL); `microtex` against Qt 6 | a 3D surface and a LaTeX label render |
| 4 | Application builds and runs | `QList`/`QVector` unification and `qsizetype` conversions, include moves (`QAction`, `QShortcut`), the sip-free part runs; the updater (`Qt6::Network`, TLS plugin) | the window opens, tables/graphs/matrices work, project files from 3.x open |
| 5 | Python on PyQt6 | `scidavis.sip` against PyQt6/sip 6 (`%Import`, `PyQt6.sip`), helper modules and **all tests** use scoped enums (`Qt.ConnectionType.DirectConnection`, ...), `exec_` -> `exec`; qtconsole/IPython with `QT_API=pyqt6`; the in-process kernel fixes re-checked | `tests/run-tests.ps1` passes on the Qt 6 build |
| 6 | Look and behaviour | dark theme (Fusion vs. the new Windows 11 style, palette, `LightIconStyle`, tab bar styles), HiDPI (always on in Qt 6, remove the old attribute), dialogs in ru/uk, printing, clipboard, drag and drop, `tests/gui/gui-test.ps1`, screenshots before/after | no visible regressions in the checklist |
| 7 | Packaging | `dist.sh` for Qt 6 DLLs and plugins (`platforms`, `styles`, `imageformats`, `iconengines`, `tls`), updater test, size, `check-release` and `build.yml` on Qt 6, docs | the portable zip starts on a clean runner |
| 8 | Release 3.5.0 | merge `qt6` into `main`, release notes (what changes for Python scripts) | released; the updater moves 3.4 -> 4.0 |

Rough effort (working days, mine plus your testing): stage 0: 0.5; 1: 3-4; 2: 5-8 (the biggest part); 3: 2-3; 4: 3-4; 5: 3-4; 6: 3; 7: 1-2; 8: 0.5. About **4-5 weeks** of calendar time with reviews.
The estimates for stages 2 and 4 will be firmer once stage 1 shows the real error count.

## Safety net

* The 167 script checks (`tests/py`) already cover tables, formulas, matrices, fits, analysis, project files,
  the IPython session and the explorer; they are run on the Qt 6 build, the Qt 5 (3.4.0) results are the reference.
* `tests/gui/gui-test.ps1` for real clicks, the crash-report test, and screenshot sets (light/dark, en/ru/uk)
  taken before the move and compared afterwards.
* Project files (`.sciprj`, `.opj` import) are text/XML written by our own code and do not depend on Qt's binary
  formats, so files from 3.x must open unchanged in 3.5; a test opens the old sample projects in `test/`.

## Risks

1. **Qwt 6 API change** - differences in how curves, symbols, pickers and zoom are written may change plot details (symbol shapes, label placement, legends); the 2D tests and before/after screenshots catch them.
2. **OpenGL on Windows with Qt 6** - the 3D plots use fixed-function GL; Qt 6 picks desktop OpenGL by default
   on Windows, which should work, but must be tested on this machine and on the CI runner.
3. **PyQt6 enum strictness** breaks user scripts that touch Qt directly - mitigated by a note in the release
   notes and by keeping the SciDAVis API unchanged.
4. **Look and feel**: Qt 6 changes default styles and palettes (Windows 11 style, dark mode); the dark-theme
   code (`applyTheme`, `LightIconStyle`, `MenuChipFilter`) needs a careful second look.
5. **Size**: the portable build grows; check against the zip size now (about 145 MB).
6. **`qsizetype` and `QList`/`QVector` merge** produce many warnings and a few real overflow/sign bugs: treat
   warnings as errors in the touched files.

## First steps

1. Install the packages (stage 0), create the branches `qt5` and `qt6`.
2. Stage 1, then report the real error count before committing to the later estimates.

=== Release 3.6.1 ===
Filter of rows and excluded points; import of Excel, HDF5 and NumPy; groups and joined tables; errors as a filled band; zoom inset; units and roles of columns in the header of a table; the command palette finds commands by key; the IPython console in another Python (venv, uv, conda), notes run in it; many fixes in fits, FFT, statistics, matrices, projects, 3D plots and windows. See ChangeLog.md.

=== Release 3.6.0 ===
Plugins (fit workbench, error propagation, peak fitting, batch fit, figure style, symbolic regression), find a command (Ctrl+Shift+P), start page, graph properties panel, import preview, reload from the source file, journal of steps, Jupyter notebooks (.ipynb), find and replace; Python errors in scripts and plugins no longer close the program. See ChangeLog.md.

=== Release 3.5.1 ===
Fit errors fixed: the error of the time constant t (exponential fits) and of the Lorentz fit's area and centre; tables with underscores in their names; Ukrainian/Russian strings; offscreen mode works; plain numbers in setYErrorSource/setAlgorithm. Symbolic regression tool (experimental). See ChangeLog.md.

=== Release 3.5.0 ===
Qt 6 / Qwt 6 / PyQt6 port; notes editor on QScintilla (line numbers, folding, several cursors, cells); new SVG icon set; Origin-like column headers; many fixes. See ChangeLog.md.

=== Release 3.4.0 ===
IPython console keeps what you type (history file, project note IPython_session, question at close); notes have kinds with icons (Python, Markdown, IPython session) and a Run bar; light tool bar icons on the dark theme; axes named after the plotted columns; singular matrix inversion and ASCII export fixed; fixes from a UI and QA review. See ChangeLog.md.

=== Release 3.3.3 ===
Tables: empty cells are shown empty, column header click selects (Alt+drag moves), searchable function list in the Formula tab; one click in the explorer shows a window, F2 on the project root renames the project; tab options moved to Preferences; the exe has the new icon. See ChangeLog.md.

=== Release 3.3.2 ===
Fixed updater and readable update dialog, crash reports with a backtrace (switch: CrashReports in scidavis.ini), exact Savitzky-Golay smoothing at the edges, explorer menu cleanup in tabbed mode, new application icon, tests. See ChangeLog.md.

=== Release 3.3.1 ===
Replaces 3.3: plot commands, Del and other commands did nothing in tabbed-windows mode (the default). Also rename a window from its tab. See ChangeLog.md.

=== Release 3.3 ===
Fixes: crash in Matrix.recalculate() from scripts, results in muParser notes, the scripting language shown on the Formula tab, Fit Wizard function selection, quick() with underscores. See ChangeLog.md.

=== Release 3.2 ===
Data tools in the Analysis menu: digitize a graph from a picture, statistical tests, LOWESS smoothing,
baseline correction; a "Changed" column in the project explorer; an example of nonlinear regression
with IPython. See ChangeLog.md.

=== Release 3.1 ===
A side panel for the IPython console (project, variables, cheat sheet), updates that survive the move
to scidavis-project/scidavis, full licence texts in the zip. See ChangeLog.md.

=== Release 3.0 ===
- First release of the continued project (see ChangeLog.md for the full list): portable Windows
  build, HiDPI and dark theme, windows as tabs, LaTeX in plots, gnuplot and pgfplots export,
  Python scripting with an interactive console, IPython and notebook cells, a handbook in HTML,
  Russian and Ukrainian translations, and updates from GitHub (Help > Search for Updates).

=== Release 2.3.x ===
- 
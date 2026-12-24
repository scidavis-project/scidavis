# Bug report (found while writing the tutorial book)

Found 2026-12-23 with `D:\Programs\SciDavIs` (build of branch `qt6`), UI language `uk`.
Each item has a **Status** line (last update 2026-12-24).

## 1. Exponential fits: error of the time constant is the error of the rate

**Status: FIXED in 3.5.1.** `invertRate()` is applied in all three exponential fits; test `tests/py/test_fit_errors.py`.

**Where:** `libscidavis/src/ExponentialFit.cpp` (`ExponentialFit`, `TwoExpFit`, `ThreeExpFit`), `libscidavis/src/Fit.cpp` (`errors()`, `logFitInfo`, parameters table).

**What:** The model is fitted internally as `A*exp(-lambda*x)+y0` (`calculateFitCurveData`: `par[0]*exp(-par[1]*X[i])+par[2]`).
`storeCustomFitResults()` converts only the *value* for display: `d_results[1] = 1.0 / d_results[1]` (growth: `-1.0 / ...`).
The errors are still taken from the covariance matrix `covar`, computed for `lambda`
(`Fit::errors()` line ~457, `Fit.cpp` lines ~269-332 for the Results Log, line ~432 for the parameters table).
So the log shows the value of `t` with the error of `lambda`.

**Reproduce:** `datasets/rc_discharge.txt` of the book (synthetic, `A*exp(-t/tau)+y0`, tau=1.339):
Analysis > Quick fit > Exponential decay > First order, or script
`f = ExponentialFit(layer, "rc_V_V", 0); f.guessInitialValues(); f.fit(); f.results(); f.errors()`.

| | SciDAVis | correct (scipy `curve_fit`, same data) |
|---|---|---|
| A | 4.8011 +/- 0.01271 | 4.8011 +/- 0.01271 |
| t | 1.33947 +/- **0.00533** | 1.33947 +/- **0.00957** |
| y0 | 0.05742 +/- 0.00899 | 0.05742 +/- 0.00899 |

0.00957 / 1.33947^2 = 0.00533, i.e. the shown error is sigma_lambda.
Also seen with the unweighted `decay.txt` fit (`t` error 0.00032 for t=180.02).

**Expected:** sigma_t = sigma_lambda / lambda^2 = sigma_lambda * t^2 (linear propagation), also for the covariance matrix output.
`TwoExpFit` (t1, t2) and `ThreeExpFit` (t1, t2, t3) do the same `1/lambda` conversion, so they are probably affected too (read in the code, not run).

**Fix options:** (a) virtual hook in `Fit` that lets these classes transform `d_result_errors` and the covariance matrix;
(b) fit `t` directly (`A*exp(-x/t)+y0` with analytic derivatives) and drop the conversion.

## 2. Scripting: underscore in a table name breaks the fit silently

**Status: FIXED in 3.5.1** (according to the release commit 2a58fcc; not run again now).

`newTable("rc_discharge", 2, 1)` + `plot(t, "V_V", 1)` + `ExponentialFit(layer, "rc_discharge_V_V", 0)`
gives `results() == (0.0, 0.0, 0.0)` and no error message, although `guessInitialValues()` and `fit()` return normally.
With the table named `rc` (curve `rc_V_V`) or `decay` (`decay_N`) the same code works.
Curve titles are `<table>_<column>`; the lookup in `setDataFromCurve` apparently splits at the wrong underscore.
Expected: either parse correctly or raise an error. Workaround in the book: no underscores in table names.

## 3. Ukrainian translation gaps (`scidavis/translations/scidavis_uk.ts`)

**Status: FIXED in 3.5.1.** The strings are in `scidavis_uk.ts`, `dist.sh` ships `qtbase_uk.qm`.

Shown in English with `-l=uk`:
- Table menu: "Vectors XYXY", "Vectors XYAM" (Graph menu with a table active).
- Preferences > General: "Script editor font (notes, formulas)".
- The standard Qt file dialog of "Імпорт тексту / CSV..." is English ("Look in", "File name", "Open", "Cancel"): `qtbase_uk.qm` is probably not shipped in `translations\`.
- Fit wizard function list descriptions are English (e.g. "abs(x): Absolute value of x.").
- Fit dialog (error bars): "Existing column" not translated.

## 4. Minor

**Status:**
- initial time: the dialog now takes the first x of the data; FIXED in 3.5.1, checked by the new test;
- offscreen: FIXED, `qoffscreen.dll` is shipped and scripts run with it;
- outdated test: the old `test/pythonTests` are gone, `setYErrorSource` is covered by `tests/py/test_fit_errors.py`.

- Quick exponential fit dialog shows the field "Початковий час" with an odd initial value (-0.0573) for data starting at t=0: guess of the x-offset looks wrong, check `guessInitialValues()`.
- Running `scidavis.exe -x script.py` with `QT_QPA_PLATFORM=offscreen` crashes at start (exit code 0xC0000602); only the `windows` platform plugin is shipped.
- `test/pythonTests/nonlinear_and_gauss_fits.py` calls `f.setYErrorSource(0)`; with the sip6/PyQt6 build this raises
  `TypeError: argument 1 has unexpected type 'int'`. It must be `Fit.ErrorSource.UnknownErrors` (the enum is exposed as `Fit.ErrorSource.*`). The in-repo test (and probably others using int enums) are outdated.

## 5. Symbolic regression dialog (new, uncommitted `scidavis/symreg`)

**Status: FIXED 2026-12-24 except the English messages, not released** (`plugins/symreg/symreg/dialog.py`):
- group titles, preset, preview, table header and details translated (uk, ru); status-bar and error messages are STILL in English; the menu item was already translated in `plugin.json`;
- the presets and the two cosmology previews are off for "Direct y(x)";
- the exported recipe of such a fit has no cosmology, it evaluates the found formula;
- error column: no bug, `setCurrentIndex(3)` is done only with 3 or more columns.

- Not translated in Ukrainian although the dialog has uk strings: "Pareto Front (Complexity vs BIC)", group "Evolution & Optimizer", "Preset", "Preview:", the text lines "Symbolic / Fitted / LaTeX / Metrics / Params", the table headers; the menu item "S&ymbolic regression (physics-informed)..." is not in `scidavis_uk.ts`.
- In table mode the "Preset" list still shows cosmology templates ("Free E^2(z)").
- "Export # %% Note" in table mode writes a recipe that imports `build_joint_cosmology` / `cosmology_diagnostics` (q(z), w_eff(z)) even for a pendulum T(L) fit: the cosmology part should be left out when the data source is a table.
- The error column index in `_populate_columns` is `setCurrentIndex(3)` while the list is "(none)" + names: for a 3-column table this selects the 3rd column (OK), for 2 columns it is out of range - check.

## 6. Switching the scripting language back to Python crashes the program (found 2026-12-24)

**Status: the script below does NOT crash; three real crashes found next to it, all FIXED 2026-12-24, not released.**

With `os._exit(42)` in `s3` the exit code is 42, so `s3` is reached. `to Python` and `alive` are not seen because after the
switch `sys.stderr` is the console of the program. Now a program started with `-x` keeps the real stdout / stderr.

Real crashes (access violation, all reproduced before the fix):
- `print()` after Python -> muParser: `sys.stdout` was the deleted `PythonScripting`. The streams now go to a living object,
  and an old reference raises `RuntimeError`;
- a note that changes the language twice: the posted `ScriptingChangeEvent` had a deleted environment. The event now holds a reference;
- a change from a command of the Scripting Console: the running script was deleted. `Script::release()` now waits for its end.

Test: `tests/py/test_bugreport.py`; the whole suite (19 files, 408 checks) passed on 2026-12-24.

**What:** `Python -> muParser -> Python` kills the whole process silently: no message box, no crash dump in `crash\`
(exit code empty). The first switch to muParser returns `True`, the second one (back to Python) never returns.
Found while driving the program from a script for a demo video: a script note was meant to run Python code after the
language had been muParser.

**Reproduce** (build of branch `qt6`, release 3.6.0, `QT_QPA_PLATFORM=offscreen`; `scidavis.exe -x repro.py`):

```python
import __main__ as M, sys, os
from PyQt6 import QtCore
Q = QtCore.Qt.ConnectionType.DirectConnection
def setl(l): return QtCore.QMetaObject.invokeMethod(M.app, "setScriptingLang", Q, QtCore.Q_RETURN_ARG(bool), QtCore.Q_ARG(str, l))
def log(*a): print(*a, file=sys.stderr, flush=True)
def s1(): log("to muParser", setl("muParser")); QtCore.QTimer.singleShot(500, s2)
def s2(): log("to Python", setl("Python")); QtCore.QTimer.singleShot(500, s3)   # <- the process dies here
def s3(): log("alive"); os._exit(0)
QtCore.QTimer.singleShot(800, s1)
```

Output: `to muParser True`, then the process ends; `to Python` and `alive` are never printed.

**Where to look:** `ApplicationWindow::setScriptingLang` (`libscidavis/src/ApplicationWindow.cpp`, ~line 4468) creates a new environment on
every call (`ScriptingLangManager::newEnv`), connects it, calls `initialize()` and posts `ScriptingChangeEvent` to all child widgets.
The old environment is not checked or torn down in an orderly way, and nothing guards against the call arriving while Python code
(the `-x` script, a note, the console) is still running. `PythonScripting::initialize()` / `~PythonScripting()` (`PythonScripting.cpp`
~lines 330-381) drop `globals`, `math`, `sys` of the old instance. The exact crash site is not found yet.

**Not checked:** whether the same crash happens when the user switches by hand in the menu (Scripting > Scripting Language) with
nothing running. The same code path is used, so it probably does; this needs a run with the menu.

**Expected:** no crash in any case. At least: refuse the switch while a script runs, and re-use or cleanly re-create the Python environment
when switching back to it; show an error message instead of ending the process.

**Workaround:** none for scripts; in the UI, avoid switching Python -> muParser -> Python in one session (unverified).


**Update (2026-12-24, later): the same crash through a normal menu command.** `View/Scripting > IPython Console` calls
`ApplicationWindow::openIPythonConsole()`, which does `if (scriptEnv->objectName() != "Python" && !setScriptingLang("Python"))` first.
So when Python was already initialised, then the language was changed to muParser, opening the IPython console (or the side panel, which
opens the console) ends the process silently. Reproduced with `scidavis.exe -x repro3.py` (offscreen): `setScriptingLang("muParser")`
returns `True`, then `QMetaObject::invokeMethod(app, "openIPythonConsole", int 1)` never returns; no message box, no dump.
The same applies to every command that needs Python while the language is muParser (Python tools of the Analysis menu, plugins).
This makes the bug much more likely for users: it is enough to try a muParser note once and then open the IPython console.
Workaround: restart the program before opening the IPython console after a muParser session (unverified in the real menu path).

**Status of the update: repro3.py does NOT crash; a real crash next to it is FIXED (commit d0f89bf, not released).**
repro3.py also writes to `sys.stderr` and ends with `os._exit(0)`: with `os._exit(42)` the exit code is 42 in the old build too, the
last lines go to the console of the program. But muParser -> Python -> muParser -> IPython console in one go did crash the old build
(access violation, the deleted environment in the posted event). The new build passes that, and also the side panel and
plugins opened from muParser. Checked in `tests/py/test_bugreport.py` (28 checks). No restart is needed with the new build.

## 7. Notes from the demo recording (2026-12-24)

**Status:**
- hidden table: NOT REPRODUCED (a table made by a script is visible and active, checked by the new test); no code changed;
- (de)convolution message: FIXED 2026-12-24; "than" corrected, the text names the response column and gives both sizes;
- deconvolution of noise: DONE 2026-12-24; a hint in the results log when the response is almost zero at some frequencies.

- A table made by `newTable()` from a script stays hidden in the tabbed mode until `show()` is called, and its menus (Analysis for a table:
  Correlate, Autocorrelate, ...) are not offered until it is really the active window; `setActiveSubWindow()` alone sometimes gets
  overridden a moment later by the previously active graph. Not a crash, but surprising for scripts.
- Convolution / Deconvolution raise "The response dataset ... must be less then half the size of ..." (typo: "then" for "than") when the
  response column is as long as the signal; the message does not say which column is used as the response.
- Deconvolution of a noisy signal gives values up to 1e7 with no warning (expected mathematically, but a hint about regularisation would help).

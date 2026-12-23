# Bug report (found while writing the tutorial book)

Found 2026-12-23 with `D:\Programs\SciDavIs` (build of branch `qt6`), UI language `uk`.
Nothing here is fixed yet; no source file was changed.

## 1. Exponential fits: error of the time constant is the error of the rate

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

`newTable("rc_discharge", 2, 1)` + `plot(t, "V_V", 1)` + `ExponentialFit(layer, "rc_discharge_V_V", 0)`
gives `results() == (0.0, 0.0, 0.0)` and no error message, although `guessInitialValues()` and `fit()` return normally.
With the table named `rc` (curve `rc_V_V`) or `decay` (`decay_N`) the same code works.
Curve titles are `<table>_<column>`; the lookup in `setDataFromCurve` apparently splits at the wrong underscore.
Expected: either parse correctly or raise an error. Workaround in the book: no underscores in table names.

## 3. Ukrainian translation gaps (`scidavis/translations/scidavis_uk.ts`)

Shown in English with `-l=uk`:
- Table menu: "Vectors XYXY", "Vectors XYAM" (Graph menu with a table active).
- Preferences > General: "Script editor font (notes, formulas)".
- The standard Qt file dialog of "Імпорт тексту / CSV..." is English ("Look in", "File name", "Open", "Cancel"): `qtbase_uk.qm` is probably not shipped in `translations\`.
- Fit wizard function list descriptions are English (e.g. "abs(x): Absolute value of x.").
- Fit dialog (error bars): "Existing column" not translated.

## 4. Minor

- Quick exponential fit dialog shows the field "Початковий час" with an odd initial value (-0.0573) for data starting at t=0: guess of the x-offset looks wrong, check `guessInitialValues()`.
- Running `scidavis.exe -x script.py` with `QT_QPA_PLATFORM=offscreen` crashes at start (exit code 0xC0000602); only the `windows` platform plugin is shipped.
- `test/pythonTests/nonlinear_and_gauss_fits.py` calls `f.setYErrorSource(0)`; with the sip6/PyQt6 build this raises
  `TypeError: argument 1 has unexpected type 'int'`. It must be `Fit.ErrorSource.UnknownErrors` (the enum is exposed as `Fit.ErrorSource.*`). The in-repo test (and probably others using int enums) are outdated.

## 5. Symbolic regression dialog (new, uncommitted `scidavis/symreg`)

- Not translated in Ukrainian although the dialog has uk strings: "Pareto Front (Complexity vs BIC)", group "Evolution & Optimizer", "Preset", "Preview:", the text lines "Symbolic / Fitted / LaTeX / Metrics / Params", the table headers; the menu item "S&ymbolic regression (physics-informed)..." is not in `scidavis_uk.ts`.
- In table mode the "Preset" list still shows cosmology templates ("Free E^2(z)").
- "Export # %% Note" in table mode writes a recipe that imports `build_joint_cosmology` / `cosmology_diagnostics` (q(z), w_eff(z)) even for a pendulum T(L) fit: the cosmology part should be left out when the data source is a table.
- The error column index in `_populate_columns` is `setCurrentIndex(3)` while the list is "(none)" + names: for a 3-column table this selects the 3rd column (OK), for 2 columns it is out of range - check.

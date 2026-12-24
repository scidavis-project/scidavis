# What scidavis.org offers for SciDAVis 3 (digest of 2026-12-24)

Source: https://scidavis.org, 52 pages (sitemap), copy in `D:\Projects\Apps\scidavis-research\scidavis.org\pages\`.

**Reliability.** The site says on `/about/` that it is an *independent* editorial site, **not** affiliated with the upstream
team: SEO guides with affiliate links (pCloud, DataCamp, Paperpal ...), written for SciDAVis 2.8 / 2.9.2 (it knows nothing about
SciDAVis 3). So: use it as a map of *what users search for and complain about*, not as a specification. Text is not copied
into the project (not ours); only facts and ideas below.

## 1. What users expect, where v3 already answers

| Site says SciDAVis lacks | State in v3 |
|---|---|
| t-test / ANOVA / normality tests ("honest gap", repeated on 6 pages) | t-tests exist (`scidavisTools.py: run_test`); check ANOVA, Shapiro, SE column in the Statistics table |
| SE (standard error) not in "Statistics on Columns" | add an `SE` column (SD/sqrt(N)) - cheap |
| `.opju` (Origin 2018+) cannot be opened | `liborigin` in 3rdparty has some `opju` text in OriginAnyParser; test a real file |
| Waterfall plot (stacked offset spectra) | not a plot type; a plugin or Plot menu entry |
| 2D contour on flat axes | only 3D matrix pipeline; candidate feature |
| No native Apple Silicon build | out of scope here (Windows-only user), mention in README |
| Dark mode broken (Qt) | Qt 6 has a dark style; check the app in a dark Windows theme |
| Large tables (10k+ rows) slow | `benchmarks/` exists; add a 100k-row table case |
| Only straight pixel line profile | ROI / wide-line averaging is the obvious next step |
| No guided dose-response (EC50/IC50), model comparison | `fitlab` plugin: add 4PL/Hill models, AIC compare |
| No global fitting / peak deconvolution (vs Origin) | `peaks`, `batchfit` plugins exist; global fit is open |

## 2. Known-bug claims to re-test in v3 (all are SourceForge reports of 2.x)

1. Numbers pasted from Excel become text (SF #408).
2. PNG export is huge at default DPI (SF #254) - check the default DPI.
3. BMP export draws transparency as black (SF #254).
4. After opening an `.opj` the graphs "vanish" (they sit in the Project Explorer under the OPJ node) - check that the explorer opens/expands.
5. OPJ text in a local codepage is garbled (a codepage choice exists in the import dialog).
6. Undo/Redo does not cover plot changes.

## 3. Shortcut list the site documents (compare with the real app)

Ctrl+N project, Ctrl+T table, Ctrl+M matrix, Ctrl+Alt+N note, Ctrl+G graph, Ctrl+F function plot, Ctrl+Alt+Z 3D surface,
Ctrl+O/S/P open/save/print, Ctrl+E explorer, Ctrl+Z undo, **Ctrl+R redo** (v3 also has Ctrl+Y), Ctrl+X/C/V,
Ctrl++/Ctrl+- zoom, Ctrl+Shift+R rescale, Ctrl+D data reader. Worth a documentation page in v3 with *our* list
(plus the new Ctrl+Shift+P command palette); the site's page `/keyboard-shortcuts/` ranks for this search.

## 4. Content topics the site ranks for (candidates for the help / docs/ site)

Import ASCII/CSV/Excel, Origin OPJ, error bars (SD/SE/custom), multi-layer and twin-axis graphs, log axes, function plots,
3D scatter/surface, plot templates, FFT, spectroscopy multi-peak fits, Michaelis-Menten, descriptive statistics,
image line profile, SVG/EPS/PDF export, thesis figures, Python scripting, how to cite (APA/BibTeX), "is it safe",
Apple Silicon, troubleshooting, comparisons with Origin / LabPlot / Prism / SigmaPlot / QtiPlot / AlphaPlot / Excel,
pages for physics / chemistry / biology. Already in `docs/`: export-figures, nonlinear-fit, origin-alternative, plugins,
latex-labels. **Missing and cheap to write (in our own words, for v3):** shortcuts, how to cite (we have no DOI - could add
CITATION.cff and a Zenodo DOI), troubleshooting, vs-LabPlot/Prism comparisons, statistics, FFT, spectroscopy.

## 5. Suggested next steps (pick)

1. Re-test the six bugs of section 2 on 3.6.0 and fix what still fails.
2. Statistics table: SE column; ANOVA / Shapiro in the tests tool.
3. Waterfall plot and 2D contour as plugin features.
4. Write the missing docs pages (section 4) and add CITATION.cff.

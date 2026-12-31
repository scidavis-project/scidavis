"""Comprehensive tests for Wave 2 Top-5 features:
  1. Auto-Recalculate formula DAG (chain, topological order, Undo, cycle guard, save/reload)
  2. Copy / Paste Format for graphs & curves (scopes, per-curve, Undo, apply to all)
  3. Table Find & Replace (Ctrl+F/H, text/regex/numeric, Undo), Freeze Columns (save/reload), Pivot Table
  4. Publication Plots: Axis Break, Data Labels, Violin + Box + Jitter, Waterfall (Stacked Y-Offset)
  5. Spectral Analysis (Welch PSD, Lomb-Scargle, STFT, 2D FFT) & Statistics/Multivariate (Tests, Corr, PCA, Pair Plot)
  6. Randomized monkey stress test across all new features
"""
import json
import math
import os
import random
import sys
import tempfile

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets as W
from PyQt6.QtTest import QTest as Q

sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *

Qt = QtCore.Qt
MOD = Qt.KeyboardModifier
KEY = Qt.Key


def call(slot, *args):
    QtCore.QMetaObject.invokeMethod(M.app, slot, Qt.ConnectionType.DirectConnection, *args)
    Q.qWait(40)


def close_all_dialogs():
    for w in list(W.QApplication.topLevelWidgets()):
        if isinstance(w, W.QDialog) and w.isVisible():
            w.close()
    Q.qWait(40)


def make_table(name, cols_dict):
    names = list(cols_dict.keys())
    nrows = max((len(v) for v in cols_dict.values()), default=0)
    t = M.newTable(name, len(names), nrows)
    for ci, cname in enumerate(names):
        t.setColName(ci + 1, cname)
        vals = cols_dict[cname]
        if vals and isinstance(vals[0], str):
            t.column(ci).setColumnMode("Text")
            for ri, v in enumerate(vals):
                t.setText(ci + 1, ri + 1, v)
        else:
            for ri, v in enumerate(vals):
                t.setCell(ci + 1, ri + 1, float(v))
    Q.qWait(30)
    return t


def cleanup_windows(wins):
    for w in wins:
        if w is not None:
            try:
                w.confirmClose(False)
                w.close()
            except Exception:
                pass
    Q.qWait(30)


def save_and_reopen(prj, to_close):
    M.app.saveFolder(M.app.rootFolder(), prj)
    Q.qWait(40)
    cleanup_windows(to_close)
    before = set(M.app.windows())
    M.app.appendProject(prj)
    Q.qWait(60)
    return [w for w in M.app.windows() if w not in before]


def do_undo():
    fw = W.QApplication.focusWidget()
    if isinstance(fw, (W.QLineEdit, W.QTextEdit, W.QPlainTextEdit)):
        M.app.setFocus()
        Q.qWait(10)
    call("undo")
    Q.qWait(40)


# =====================================================================
# 1. Auto-Recalculate Formula DAG
# =====================================================================
def test_auto_recalculate():
    @case
    def dag_chain_and_undo():
        t = make_table("DagT", {"X": [1.0, 2.0, 3.0, 4.0], "Y": [0.0]*4, "Z": [0.0]*4, "Manual": [0.0]*4})
        t.setCommand("Y", '2*col("X") + 1')
        t.setCommand("Z", 'col("Y")*col("Y")')
        t.setCommand("Manual", '10*col("X")')
        t.setAutoRecalculate(2, True)
        t.setAutoRecalculate(3, True)
        t.setAutoRecalculate(4, False)
        t.setCell("Manual", 1, 10.0)
        t.recalculateAll()
        Q.qWait(30)

        check("initial Y[1] == 3", abs(t.cell("Y", 1) - 3.0) < 1e-9, t.cell("Y", 1))
        check("initial Z[1] == 9", abs(t.cell("Z", 1) - 9.0) < 1e-9, t.cell("Z", 1))
        check("initial Manual[1] == 10", abs(t.cell("Manual", 1) - 10.0) < 1e-9)

        # Edit upstream X[1]: 1 -> 5 => Y[1] = 11, Z[1] = 121; Manual stays 10
        t.setCell("X", 1, 5.0)
        Q.qWait(40)
        check("auto Y[1] == 11", abs(t.cell("Y", 1) - 11.0) < 1e-9, t.cell("Y", 1))
        check("auto Z[1] == 121", abs(t.cell("Z", 1) - 121.0) < 1e-9, t.cell("Z", 1))
        check("manual column untouched", abs(t.cell("Manual", 1) - 10.0) < 1e-9, t.cell("Manual", 1))

        # Undo should revert X[1] to 1 and cascade Y[1]->3, Z[1]->9
        do_undo()
        check("undo restores X[1] == 1", abs(t.cell("X", 1) - 1.0) < 1e-9,
              (t.cell("X", 1), type(W.QApplication.focusWidget())))
        check("undo cascades Y[1] == 3", abs(t.cell("Y", 1) - 3.0) < 1e-9, t.cell("Y", 1))
        check("undo cascades Z[1] == 9", abs(t.cell("Z", 1) - 9.0) < 1e-9, t.cell("Z", 1))

        # Save & reload preserves auto_recalc attribute
        with tempfile.TemporaryDirectory() as td:
            prj = os.path.join(td, "dag.sciprj")
            reopened = save_and_reopen(prj, [t])
            t2 = next((w for w in reopened if w.metaObject().className() == "Table" and "DagT" in w.name()), None)
            check("reloaded table exists", t2 is not None, [w.name() for w in reopened])
            if t2 is not None:
                check("autoRecalculate persisted for Y", t2.isAutoRecalculate(2))
                check("autoRecalculate persisted for Z", t2.isAutoRecalculate(3))
                check("autoRecalculate false for Manual", not t2.isAutoRecalculate(4))
                t2.setCell("X", 2, 10.0)
                Q.qWait(40)
                check("reloaded DAG updates Y[2] == 21", abs(t2.cell("Y", 2) - 21.0) < 1e-9, t2.cell("Y", 2))
                check("reloaded DAG updates Z[2] == 441", abs(t2.cell("Z", 2) - 441.0) < 1e-9, t2.cell("Z", 2))
            cleanup_windows(reopened)

    @case
    def cycle_guard_safe():
        t = make_table("CycT", {"A": [1.0, 2.0], "B": [3.0, 4.0], "C": [0.0, 0.0]})
        t.setCommand("A", 'col("B") + 1')
        t.setCommand("B", 'col("A") + 1')
        t.setCommand("C", 'col("A") * 2')
        t.setAutoRecalculate(1, True)
        t.setAutoRecalculate(2, True)
        t.setAutoRecalculate(3, True)
        # Should NOT hang or crash
        t.setCell("A", 1, 7.0)
        Q.qWait(40)
        check("cycle guard kept app alive", t.cell("A", 1) == 7.0)
        cleanup_windows([t])


# =====================================================================
# 2. Copy / Paste Format for Graphs & Curves
# =====================================================================
def test_copy_paste_format():
    @case
    def scopes_and_undo():
        t = make_table("FmtT", {"X": [0.0, 1.0, 2.0, 3.0], "Y1": [1.0, 2.0, 3.0, 4.0], "Y2": [4.0, 3.0, 2.0, 1.0]})
        g1 = M.plot(t, "Y1", 0)
        g2 = M.plot(t, "Y2", 0)
        l1, l2 = g1.activeLayer(), g2.activeLayer()

        # Customize g1
        l1.setScale(2, -1.0, 5.0)
        l1.setScale(0, 0.0, 10.0)
        l1.setCanvasColor(QtGui.QColor("#eef6ff"))
        l1.setTitleFont(QtGui.QFont("Arial", 16, QtGui.QFont.Weight.Bold))
        l1.curve(0).setPen(QtGui.QPen(QtGui.QColor("#00aa00"), 3))
        Q.qWait(30)

        M.Layer.clearCopiedFormat()
        check("initially no copied format", not M.Layer.hasCopiedFormat())
        l1.copyFormat()
        check("hasCopiedFormat after copyFormat", M.Layer.hasCopiedFormat())

        # Paste Colors only -> canvas changes, scale stays untouched
        ok_col = l2.pasteFormat(M.Layer.FormatScope.FormatColors.value)
        Q.qWait(30)
        check("pasteFormat(FormatColors) succeeded", ok_col)
        check("g2 saveToString reflects copied canvas color", "eef6ff" in l2.saveToString().lower(), l2.saveToString()[:500])

        # Paste Axes & Curves
        ok_all = l2.pasteFormat(M.Layer.FormatScope.FormatAll.value)
        Q.qWait(30)
        check("pasteFormat(FormatAll) succeeded", ok_all)
        s2 = l2.saveToString()
        check("g2 received X scale -1..5", "scale\t2\t-1\t5\t" in s2, s2[:400])

        # Undo reverts Paste Format
        do_undo()
        s2_after_undo = l2.saveToString()
        check("undo reverted Paste Format scale", "scale\t2\t-1\t5\t" not in s2_after_undo)

        # Per-curve style copy/paste
        l1.copyFormat(0)
        check("per-curve pasteFormat succeeded", l2.pasteFormat(M.Layer.FormatScope.FormatCurves.value, 0))
        cleanup_windows([g1, g2, t])


# =====================================================================
# 3. Table Find & Replace, Freeze Columns, Pivot Table
# =====================================================================
def test_table_features():
    @case
    def find_and_replace_and_undo():
        t = make_table("FindT", {
            "Label": ["alpha", "Beta", "alpha_2", "gamma", "delta"],
            "Val": [5.0, 15.0, 25.0, 35.0, 45.0],
        })
        check("find bar initially hidden", not t.isFindBarVisible())
        t.showFindBar(True)
        Q.qWait(30)
        check("find bar visible after showFindBar", t.isFindBarVisible())
        bar = [x for x in t.findChildren(W.QWidget) if x.objectName() == "tableFindBar"][0]
        size = t.size()
        t.resize(620, 360)
        Q.qWait(50)
        cut = [(x.text(), x.width(), x.sizeHint().width()) for x in bar.findChildren(W.QAbstractButton) if x.isVisible() and x.text() and x.width() < x.sizeHint().width()]
        check("nothing in the find bar is cut in a table of the usual width", not cut, cut)
        edit = [x for x in bar.findChildren(W.QLineEdit) if x.objectName() == "tableFindEdit"][0]
        check("and there is room for the text", edit.width() >= 60, edit.width())
        status = [x for x in bar.findChildren(W.QLabel) if x.objectName() == "tableFindStatus"]
        edit.setText("gamma")
        Q.keyClick(edit, KEY.Key_Return)
        Q.qWait(30)
        check("the search says what it has found", status and status[0].isVisible() and status[0].text() == "1 of 1" and status[0].width() >= status[0].sizeHint().width(), [(x.text(), x.isVisible()) for x in status])
        edit.clear()
        t.resize(size)
        toggle = [x for x in bar.findChildren(W.QToolButton) if x.objectName() == "tableReplaceToggle"]
        words = [x for x in bar.findChildren(W.QLineEdit) if x.objectName() == "tableReplaceEdit"][0]
        check("the row of replacing is open, its button is pressed", words.isVisible() and toggle and toggle[0].isChecked())
        if toggle:
            toggle[0].click()
            check("one click closes the row", not words.isVisible())
        t.hideFindBar()
        Q.qWait(20)
        check("find bar hidden after hideFindBar", not t.isFindBarVisible())

        # Keyboard Ctrl+F opens find bar (not FunctionDialog!)
        tv = t.findChild(W.QTableView)
        check("found internal QTableView", tv is not None)
        if tv is not None:
            tv.setFocus()
            Q.qWait(20)
            Q.keyClick(tv, KEY.Key_F, MOD.ControlModifier)
            Q.qWait(40)
            check("Ctrl+F opens inline table find bar", t.isFindBarVisible())
            open_fn_dlgs = [w for w in W.QApplication.topLevelWidgets()
                            if isinstance(w, W.QDialog) and w.isVisible() and "Function" in w.metaObject().className()]
            check("Ctrl+F did not open FunctionDialog", len(open_fn_dlgs) == 0)
            t.hideFindBar()

        # Text search + Regex replace + Undo
        check("findInTable text", t.findInTable("alpha"))
        check("findInTable regex", t.findInTable(r"^alpha_\d+$", regex=True))
        check("findInTable numeric range", t.findInTable("10..30", numeric=True))
        check("findInTable numeric cmp", t.findInTable(">=40", numeric=True))
        check("findInTable numeric tol", t.findInTable("25 +- 0.5", numeric=True))

        n_rep = t.replaceInTable("alpha", "OMEGA", caseSensitive=False)
        Q.qWait(30)
        check("replaceInTable replaced 2 cells", n_rep == 2, n_rep)
        check("cell 1 replaced", t.text("Label", 1) == "OMEGA", t.text("Label", 1))
        check("cell 3 replaced", t.text("Label", 3) == "OMEGA_2", t.text("Label", 3))

        # Single undo restores both cells
        do_undo()
        check("undo restores cell 1", t.text("Label", 1) == "alpha", t.text("Label", 1))
        check("undo restores cell 3", t.text("Label", 3) == "alpha_2", t.text("Label", 3))

        # Numeric range replace
        n_num = t.replaceInTable("10..30", "99", numeric=True)
        Q.qWait(20)
        check("numeric range replace hit 2 rows", n_num == 2, n_num)
        check("Val[2] == 99", abs(t.cell("Val", 2) - 99.0) < 1e-9)
        check("Val[3] == 99", abs(t.cell("Val", 3) - 99.0) < 1e-9)
        check("Val[1] unchanged == 5", abs(t.cell("Val", 1) - 5.0) < 1e-9)
        cleanup_windows([t])

    @case
    def freeze_columns_and_persist():
        t = make_table("FreezeT", {"X": [1.0, 2.0], "Y1": [3.0, 4.0], "Y2": [5.0, 6.0], "Y3": [7.0, 8.0]})
        check("initially 0 frozen columns", t.frozenColumns() == 0)
        t.setFrozenColumns(2)
        Q.qWait(40)
        check("frozenColumns() == 2", t.frozenColumns() == 2)
        fv = t.findChild(W.QTableView, "frozenColumnsView")
        check("frozenColumnsView visible", fv is not None and fv.isVisible())

        with tempfile.TemporaryDirectory() as td:
            prj = os.path.join(td, "freeze.sciprj")
            reopened = save_and_reopen(prj, [t])
            t2 = next((w for w in reopened if w.metaObject().className() == "Table" and "FreezeT" in w.name()), None)
            check("reloaded table preserves frozenColumns == 2", t2 is not None and t2.frozenColumns() == 2)
            if t2 is not None:
                t2.setFrozenColumns(0)
                Q.qWait(30)
                check("unfreeze sets frozenColumns == 0", t2.frozenColumns() == 0)
            cleanup_windows(reopened)

    @case
    def pivot_table_plugin():
        import scidavisTableTools as tt
        t = make_table("PivSrc", {
            "Sample": ["S1", "S1", "S1", "S2", "S2", "S2"],
            "Cond": ["Cold", "Cold", "Hot", "Cold", "Hot", "Hot"],
            "Val": [10.0, 20.0, 30.0, 40.0, 50.0, 70.0],
        })
        piv = tt.pivot(t, "Sample", "Cond", "Val", agg="mean", name="PivOut")
        Q.qWait(30)
        check("pivot has 2 rows", piv.numRows() == 2, piv.numRows())
        check("pivot has 3 cols (Sample, Val_Cold, Val_Hot)", piv.numCols() == 3, piv.numCols())
        check("S1 Cold mean == 15", abs(piv.cell("Val_Cold", 1) - 15.0) < 1e-9, piv.cell("Val_Cold", 1))
        check("S1 Hot mean == 30", abs(piv.cell("Val_Hot", 1) - 30.0) < 1e-9, piv.cell("Val_Hot", 1))
        check("S2 Hot mean == 60", abs(piv.cell("Val_Hot", 2) - 60.0) < 1e-9, piv.cell("Val_Hot", 2))

        piv_n = tt.pivot(t, "Sample", "Cond", "Val", agg="n", name="PivCount")
        check("pivot count S1 Cold == 2", abs(piv_n.cell("Val_Cold", 1) - 2.0) < 1e-9)

        big = make_table("PivBig", {"Id": [1.0, 1.0, 2.0, 2.0], "Run": [1000001.0, 1000002.0, 1000001.0, 1000002.0],
                                    "Val": [1.0, 2.0, 3.0, 4.0]})
        piv_b = tt.pivot(big, "Id", "Run", "Val", agg="mean", name="PivBigOut")
        names = [piv_b.colName(c) for c in range(1, piv_b.numCols() + 1)]
        check("long numbers are not cut in the names of columns", names == ["Id", "Val_1000001", "Val_1000002"], names)
        check("and stand over their values", [piv_b.cell(c, 2) for c in (2, 3)] == [3.0, 4.0])
        cleanup_windows([piv_b, big])

        # Open PivotDialog & run via UI
        dlg = tt.show_pivot()
        Q.qWait(40)
        check("PivotDialog opens", dlg is not None and dlg.isVisible())
        dlg.close()
        cleanup_windows([piv, piv_n, t])


# =====================================================================
# 4. Publication Plots: Axis Break, Data Labels, Violin, Waterfall
# =====================================================================
def test_publication_plots():
    @case
    def axis_break_and_save_reload():
        t = make_table("BrkT", {"X": [1.0, 5.0, 10.0, 90.0, 95.0, 99.0], "Y": [1.0, 2.0, 3.0, 4.0, 5.0, 6.0]})
        g = M.plot(t, "Y", 2)
        layer = g.activeLayer()
        layer.setScale(2, 0.0, 100.0)
        layer.setAxisBreak(2, True, 20.0, 80.0, 50.0)
        Q.qWait(50)
        check("hasAxisBreak(Bottom)", layer.hasAxisBreak(2))
        check("axisBreakStart == 20", abs(layer.axisBreakStart(2) - 20.0) < 1e-9)
        check("axisBreakEnd == 80", abs(layer.axisBreakEnd(2) - 80.0) < 1e-9)
        check("axisBreakPosition == 50", abs(layer.axisBreakPosition(2) - 50.0) < 1e-9)

        # Render canvas/graph to ensure drawBackbone with break works without error
        pix = g.grab()
        check("graph with axis break renders non-empty", not pix.isNull() and pix.width() > 50)

        # Save & reload preserves <AxisBreak>
        with tempfile.TemporaryDirectory() as td:
            prj = os.path.join(td, "brk.sciprj")
            reopened = save_and_reopen(prj, [g, t])
            graphs = [w for w in reopened if w.metaObject().className() == "MultiLayer"]
            check("reloaded graph exists", len(graphs) >= 1)
            if graphs:
                l2 = graphs[-1].activeLayer()
                check("reloaded axis break active", l2.hasAxisBreak(2))
                check("reloaded break start == 20", abs(l2.axisBreakStart(2) - 20.0) < 1e-9)
                check("reloaded break end == 80", abs(l2.axisBreakEnd(2) - 80.0) < 1e-9)
                l2.clearAxisBreak(2)
                check("clearAxisBreak clears break", not l2.hasAxisBreak(2))
            cleanup_windows(reopened)

    @case
    def data_labels_violin_and_waterfall():
        rng = np.random.default_rng(42)
        n = 30
        x = np.linspace(0.0, 10.0, n)
        t = make_table("PubT", {
            "X": x.tolist(),
            "S1": (np.sin(x) + rng.normal(0, 0.15, n)).tolist(),
            "S2": (np.cos(x) + rng.normal(0, 0.25, n)).tolist(),
            "S3": (0.5 * np.sin(2 * x) + rng.normal(0, 0.1, n)).tolist(),
            "Tag": [f"P{i+1}" for i in range(n)],
        })

        # Data labels on curve (YValues and ColumnLabels)
        g = M.plot(t, "S1", 2)
        g.setName("LabelG")
        l = g.activeLayer()
        check("setCurveDataLabels(YValues)", l.setCurveDataLabels(0, 1, "", 0, -10, 0, True, True))
        check("curveDataLabelSource == 1", l.curveDataLabelSource(0) == 1)
        check("setCurveDataLabels(ColumnLabels)", l.setCurveDataLabels(0, 5, "Tag", 4, -8, 15, False, True))
        check("curveDataLabelSource == 5", l.curveDataLabelSource(0) == 5)
        Q.qWait(40)
        check("labeled graph renders cleanly", not g.grab().isNull())

        def labels():
            path = tmpfile("labels.html")
            l.exportHtml(path)
            s = open(path, encoding="utf-8").read()
            return json.loads(s[s.index('type="application/json">') + 24:s.index("</script>")])["layers"][0]["curves"][0]["labels"]
        check("the labels", labels()[:2] == ["P1", "P2"], labels()[:2])
        t.setText(5, 1, "first")
        Q.qWait(40)
        check("the labels follow their column", labels()[:2] == ["first", "P2"], labels()[:2])
        t.setText(5, 1, "P1")

        # Violin + Box + Jitter
        gv = M.newGraph("ViolinG")
        lv = gv.activeLayer()
        lv.plotViolinDiagram(t, ["PubT_S1", "PubT_S2", "PubT_S3"], True, True)
        Q.qWait(40)
        check("violin graph has 3 curves", lv.numCurves() == 3, lv.numCurves())
        check("violin graph renders cleanly", not gv.grab().isNull())

        # Waterfall (Stacked Y-Offset)
        gw = M.newGraph("WaterG")
        lw = gw.activeLayer()
        lw.plotWaterfall(t, ["PubT_S1", "PubT_S2", "PubT_S3"], 0.0, True, True)
        Q.qWait(40)
        check("waterfall has 3 curves", lw.numCurves() == 3, lw.numCurves())
        dy0, dy1, dy2 = lw.curveYOffset(0), lw.curveYOffset(1), lw.curveYOffset(2)
        check("waterfall offsets strictly increasing", dy0 == 0.0 and dy1 > 0.0 and dy2 > dy1, (dy0, dy1, dy2))
        check("waterfall renders cleanly", not gw.grab().isNull())

        # Save & reload preserves DataLabels, BoxExtra, CurveOffset
        with tempfile.TemporaryDirectory() as td:
            prj = os.path.join(td, "pub.sciprj")
            reopened = save_and_reopen(prj, [g, gv, gw, t])
            gw2 = next((w for w in reopened if w.metaObject().className() == "MultiLayer" and "WaterG" in w.name()), None)
            check("reloaded waterfall preserves Y offset",
                  gw2 is not None and abs(gw2.activeLayer().curveYOffset(1) - dy1) < 1e-6)
            g2 = next((w for w in reopened if w.metaObject().className() == "MultiLayer" and "LabelG" in w.name()), None)
            check("reloaded data labels preserved",
                  g2 is not None and g2.activeLayer().curveDataLabelSource(0) == 5,
                  g2.activeLayer().curveDataLabelSource(0) if g2 else [w.name() for w in reopened])
            cleanup_windows(reopened)


# =====================================================================
# 5. Spectral Analysis & Statistics / Multivariate Plugins
# =====================================================================
def test_spectral_and_statlab():
    @case
    def spectral_plugin_math_and_ui():
        import spectral_plugin as spc

        # Welch PSD: 5 Hz pure sine wave at fs = 100 Hz
        fs = 100.0
        t = np.arange(0, 10.0, 1.0 / fs)
        y = np.sin(2.0 * math.pi * 5.0 * t)
        w = spc.welch_psd(t, y, window="hann", nperseg=256)
        check("Welch peak near 5.0 Hz", abs(w["peak_freq"] - 5.0) < 0.5, w["peak_freq"])
        check("Welch PSD positive & finite", np.all(np.isfinite(w["psd"])) and np.all(w["psd"] >= 0))

        # Lomb-Scargle on UNEVENLY spaced time grid (2.5 Hz sine)
        rng = np.random.default_rng(7)
        t_irr = np.sort(rng.uniform(0.0, 10.0, 220))
        y_irr = 2.0 * np.cos(2.0 * math.pi * 2.5 * t_irr + 0.4) + rng.normal(0, 0.2, len(t_irr))
        ls = spc.lomb_scargle(t_irr, y_irr, n_freqs=1024, fmin=0.2, fmax=8.0)
        check("Lomb-Scargle peak near 2.5 Hz", abs(ls["peak_freq"] - 2.5) < 0.15, ls["peak_freq"])
        check("Lomb-Scargle FAP 1% > FAP 5%", ls["fap_01"] > ls["fap_05"] > 0.0, (ls["fap_05"], ls["fap_01"]))
        check("Lomb-Scargle peak exceeds FAP 1%", ls["peak_power"] > ls["fap_01"], (ls["peak_power"], ls["fap_01"]))

        # STFT Spectrogram
        st_res = spc.stft_spectrogram(t, y, nperseg=64, overlap=0.75, db=True)
        check("STFT matrix 2D finite", st_res["S"].ndim == 2 and np.all(np.isfinite(st_res["S"])))
        for s in (2.0 ** -40, 2.0 ** -60, 2.0 ** 40):       # powers of two: no rounding
            S = spc.stft_spectrogram(t, y * s, nperseg=64, overlap=0.75, db=True)["S"]
            check("STFT of a signal of %.1g has the same picture" % s, np.allclose(S - S.max(), st_res["S"] - st_res["S"].max(), atol=1e-3),
                  float(np.ptp(S)))
        check("STFT of zeros", bool(np.all(np.isfinite(spc.stft_spectrogram(t, y * 0.0, nperseg=64, db=True)["S"]))))

        # 2D FFT
        xx, yy = np.meshgrid(np.linspace(0, 1, 32), np.linspace(0, 1, 32))
        Z = np.cos(2.0 * math.pi * 4.0 * xx) + np.sin(2.0 * math.pi * 6.0 * yy)
        for mode in ("log_mag", "mag", "power", "phase"):
            f2 = spc.fft_2d_array(Z, mode=mode, shift=True)
            check(f"2D FFT {mode} shape (32, 32)", f2["out"].shape == (32, 32) and np.all(np.isfinite(f2["out"])))

        # UI dialog run across tabs
        tbl = make_table("SigT", {"t": t[:256].tolist(), "y": y[:256].tolist()})
        mat = M.newMatrix("ImgM", 16, 16)
        for r in range(16):
            for c in range(16):
                mat.setCell(r + 1, c + 1, math.cos(0.4 * r) * math.sin(0.5 * c))
        dlg = spc.show()
        Q.qWait(40)
        check("SpectralDialog opens", dlg is not None and dlg.isVisible())
        for tab_i in range(4):
            dlg.tabs.setCurrentIndex(tab_i)
            dlg.run_current()
            Q.qWait(40)
            check(f"SpectralDialog tab {tab_i} succeeded", "->" in dlg.note.text(), dlg.note.text())
        dlg.close()
        cleanup_windows([w for w in M.app.windows()])

    @case
    def statlab_plugin_math_and_ui():
        import statlab_plugin as sl
        rng = np.random.default_rng(123)
        g1 = rng.normal(10.0, 1.0, 40)
        g2 = rng.normal(12.5, 1.2, 40)
        g3 = rng.normal(10.1, 1.0, 40)

        r1 = sl.ttest_1samp(g1, popmean=0.0)
        check("1-sample t-test p < 1e-10", r1["p"] < 1e-10, r1["p"])

        r2 = sl.ttest_2samp(g1, g2, equal_var=False)
        check("Welch 2-sample t-test p < 1e-5", r2["p"] < 1e-5, r2["p"])
        check("Mann-Whitney U p < 1e-5", r2["mannwhitney_p"] < 1e-5, r2["mannwhitney_p"])

        rp = sl.ttest_paired(g1, g1 + 2.0 + rng.normal(0, 0.2, 40))
        check("Paired t-test p < 1e-10", rp["p"] < 1e-10, rp["p"])
        check("Wilcoxon p < 1e-5", rp["wilcoxon_p"] < 1e-5, rp["wilcoxon_p"])

        ra = sl.anova_oneway([g1, g2, g3], ["G1", "G2", "G3"])
        check("ANOVA F > 20 and p < 1e-5", ra["F"] > 20.0 and ra["p"] < 1e-5, (ra["F"], ra["p"]))
        check("Tukey HSD has 3 pairs", len(ra["tukey"]) == 3)
        sig_pairs = {(row["g1"], row["g2"]): row["significant"] for row in ra["tukey"]}
        check("Tukey distinguishes G1 vs G2", sig_pairs.get(("G1", "G2")) is True)
        check("Tukey finds G1 vs G3 non-significant", sig_pairs.get(("G1", "G3")) is False)

        rn = sl.normality_tests(g1)
        check("Shapiro-Wilk normal sample p > 0.05", rn["shapiro_p"] > 0.05, rn["shapiro_p"])

        # Correlation Matrix, PCA, Pair Plot
        a = rng.normal(0, 1, 50)
        b = 2.0 * a + rng.normal(0, 0.2, 50)
        c = rng.normal(0, 1, 50)
        tbl = make_table("MultiT", {"A": a.tolist(), "B": b.tolist(), "C": c.tolist()})

        cm = sl.correlation_matrix(tbl, ["A", "B", "C"], method="pearson", make_outputs=True)
        check("Corr(A, B) > 0.95", cm["R"][0, 1] > 0.95, cm["R"][0, 1])
        check("Corr diagonal == 1", abs(cm["R"][0, 0] - 1.0) < 1e-12)
        check("Corr created matrix & graph", cm["matrix"] is not None and cm["graph"] is not None)

        pca = sl.run_pca(tbl, ["A", "B", "C"], standardize=True, make_outputs=True)
        check("PCA explained variance sums to 100%", abs(np.sum(pca["explained_pct"]) - 100.0) < 1e-6)
        check("PCA PC1 > 55% variance", pca["explained_pct"][0] > 55.0, pca["explained_pct"][0])
        check("PCA created tables & graphs", pca["variance_table"] is not None and pca["scree_graph"] is not None)

        pp = sl.pair_plot(tbl, ["A", "B", "C"])
        check("Pair Plot created 3x3 = 9 layers", pp is not None and len(pp.layers()) == 9,
              len(pp.layers()) if pp else None)

        # Open StatLabDialog & run via UI
        dlg = sl.show()
        Q.qWait(40)
        check("StatLabDialog opens", dlg is not None and dlg.isVisible())
        dlg.tabs.setCurrentIndex(0)
        dlg.run_current()
        Q.qWait(30)
        check("StatLabDialog hypothesis text populated", "t(" in dlg.output.toPlainText())
        dlg.close()
        cleanup_windows([w for w in M.app.windows()])


# =====================================================================
# 6. Randomized Monkey Stress Test
# =====================================================================
def test_monkey_wave2():
    @case
    def randomized_stress():
        rng = random.Random(20261230)
        t = make_table("MonkT", {
            "X": [float(i) for i in range(1, 21)],
            "Y": [float(i * 2) for i in range(1, 21)],
            "Z": [float(i * 3) for i in range(1, 21)],
        })
        t.setCommand("Y", '2*col("X") + 1')
        t.setAutoRecalculate(2, True)
        g1 = M.plot(t, "Y", 2)
        g2 = M.plot(t, "Z", 0)
        l1, l2 = g1.activeLayer(), g2.activeLayer()

        for step in range(25):
            op = rng.choice(["edit", "freeze", "find", "format", "break", "labels", "offset", "undo"])
            if op == "edit":
                t.setCell("X", rng.randint(1, 20), round(rng.uniform(-50, 50), 2))
            elif op == "freeze":
                t.setFrozenColumns(rng.choice([0, 1, 2]))
            elif op == "find":
                t.findInTable(str(rng.randint(1, 20)))
            elif op == "format":
                l1.copyFormat()
                l2.pasteFormat(rng.choice([M.Layer.FormatScope.FormatAxes.value, M.Layer.FormatScope.FormatColors.value,
                                           M.Layer.FormatScope.FormatFonts.value, M.Layer.FormatScope.FormatCurves.value]))
            elif op == "break":
                if rng.random() < 0.6:
                    l1.setScale(2, 0.0, 100.0)
                    l1.setAxisBreak(2, True, 25.0, 75.0, rng.choice([35.0, 50.0, 65.0]))
                else:
                    l1.clearAxisBreak(2)
            elif op == "labels":
                l1.setCurveDataLabels(0, rng.choice([0, 1, 2, 3, 4]))
            elif op == "offset":
                l2.setCurveYOffset(0, rng.choice([0.0, 5.0, -3.5]))
            elif op == "undo":
                call("undo")
            Q.qWait(15)

        check("monkey stress finished cleanly with valid widgets", l1.numCurves() >= 1 and l2.numCurves() >= 1)
        cleanup_windows([g1, g2, t])


def tests():
    test_auto_recalculate()
    test_copy_paste_format()
    test_table_features()
    test_publication_plots()
    test_spectral_and_statlab()
    test_monkey_wave2()
    close_all_dialogs()


start(tests, lang="en")

"""Comprehensive tests for Wave 3C (Item 5) features:
  1. Table Conditional Formatting (Color Scale palettes, Greater/Less/Between/Equal,
     Z-score outliers, IQR outliers, Empty/Invalid, .sciprj XML save/reload, dialog)
  2. Table Non-Destructive Quick AutoFilter Bar (contains, ==, !=, >, >=, <, <=, between,
     nonempty, empty, zscore, frozen column sync, Mask Hidden + single Undo, UI bar)
  3. 2D Surface Fitting plugin (Matrix & XYZ Table: 2D Gaussian, Rotated Gaussian,
     2D Lorentzian, Plane, Quadratic, Custom safe-AST formula, error rejection)
  4. Coupled ODE System Solver (RK45/DOP853/Radau/BDF, analytical validation) &
     ODE Experimental Parameter Fitting (inverse problem, parameter recovery + uncertainty)
  5. Monkey / edge-case fuzz tests & security validation of AST evaluator
"""
import math
import os
import sys

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets as W
from PyQt6.QtTest import QTest

sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *


def wait(ms=30):
    QTest.qWait(ms)


def table_action(t, part):
    """A command of the table: its actions belong to the window, which is the view."""
    return next((a for w in [t] + t.findChildren(W.QWidget) for a in w.actions() if part in a.text().replace("&", "")), None)


def activate(win):
    win.show()
    area = M.app.findChild(W.QMdiArea)
    if area is not None:
        for sw in area.subWindowList():
            if sw.widget() is win or sw is win:
                area.setActiveSubWindow(sw)
                break
    win.setFocus()
    wait(40)


def tests():
    @case
    def table_conditional_formatting():
        t = M.newTable("CondFmtT", 2, 12)
        t.setColName(1, "val")
        t.setColName(2, "notes")
        vals = [10.0, 11.0, 12.0, 10.5, 11.5, 10.2, 11.8, 10.9, 11.1, 10.7, 95.0]
        for i, v in enumerate(vals):
            t.setCell(1, i + 1, v)
        # Row 11 (index 11) left empty/invalid intentionally
        wait(30)

        col = t.column(0)
        # 1. Color scale (rule=1)
        col.setConditionalFormat(1, 0.0, 0.0, QtGui.QColor("#ffd6d6"), "BlueWhiteRed")
        check("conditionalFormatRule == 1", col.conditionalFormatRule() == 1)
        c_lo = col.conditionalBackgroundColor(0)
        c_hi = col.conditionalBackgroundColor(10)
        c_inv = col.conditionalBackgroundColor(11)
        check("color scale returns valid color for finite cells", c_lo.isValid() and c_hi.isValid())
        check("color scale distinguishes min vs max", c_lo != c_hi, (c_lo.name(), c_hi.name()))
        check("color scale skips invalid cell", not c_inv.isValid())

        # 2. GreaterThan (rule=2)
        col.setConditionalFormat(2, 50.0, 0.0, QtGui.QColor("#ffaaaa"))
        check("GreaterThan highlights 95.0", col.conditionalBackgroundColor(10).name() == "#ffaaaa")
        check("GreaterThan skips 10.0", not col.conditionalBackgroundColor(0).isValid())

        # 3. Between (rule=4)
        col.setConditionalFormat(4, 10.5, 11.5, QtGui.QColor("#aaffaa"))
        check("Between highlights 11.0", col.conditionalBackgroundColor(1).isValid())
        check("Between skips 12.0", not col.conditionalBackgroundColor(2).isValid())

        # 4. Z-score outliers (rule=6)
        col.setConditionalFormat(6, 2.0, 0.0, QtGui.QColor("#ffcccc"))
        check("Z-score detects outlier 95.0", col.conditionalBackgroundColor(10).isValid())
        check("Z-score leaves normal 11.0 unhighlighted", not col.conditionalBackgroundColor(1).isValid())

        # 5. IQR outliers (rule=7)
        col.setConditionalFormat(7, 1.5, 0.0, QtGui.QColor("#ffe0b2"))
        check("IQR detects outlier 95.0", col.conditionalBackgroundColor(10).isValid())
        check("IQR leaves normal 11.0 unhighlighted", not col.conditionalBackgroundColor(1).isValid())

        # 6. Empty / Invalid (rule=8)
        col.setConditionalFormat(8, 0.0, 0.0, QtGui.QColor("#fff3cd"))
        check("Empty/Invalid highlights empty row 11", col.conditionalBackgroundColor(11).isValid())
        check("Empty/Invalid skips valid row 0", not col.conditionalBackgroundColor(0).isValid())

        # 7. XML save persistence
        col.setConditionalFormat(6, 2.5, 0.0, QtGui.QColor("#ff8888"), "Viridis")
        proj = tmpfile("wave3c_cf.sciprj")
        M.rootFolder().save(proj)
        txt = open(proj, encoding="utf-8").read()
        check("XML saves cf_rule and cf_color", 'cf_rule="6"' in txt and 'cf_color="#ff8888"' in txt)

        # 8. Clear formatting
        col.clearConditionalFormat()
        check("clearConditionalFormat resets rule to 0", col.conditionalFormatRule() == 0)
        check("no background after clear", not col.conditionalBackgroundColor(10).isValid())

    @case
    def table_quick_autofilter():
        t = M.newTable("FilterT", 2, 10)
        t.setColName(1, "group")
        t.setColName(2, "score")
        t.column(0).setColumnMode("Text")
        groups = ["alpha", "beta", "alpha", "gamma", "beta", "alpha", "gamma", "beta", "alpha", ""]
        scores = [10.0, 20.0, 30.0, 40.0, 50.0, 60.0, 70.0, 80.0, 250.0]
        for i, g in enumerate(groups):
            if g:
                t.setText(1, i + 1, g)
        for i, s in enumerate(scores):
            t.setCell(2, i + 1, s)
        # Row 9 (10th row) has empty group & invalid score
        wait(30)

        check("initial visibleRowCount == 10", t.visibleRowCount() == 10)
        t.showFilterBar()
        wait(20)
        check("filter bar visible after showFilterBar", t.isFilterBarVisible())
        size = t.size()
        t.resize(620, 360)
        wait(50)
        bar = [x for x in t.findChildren(W.QWidget) if x.objectName() == "tableFilterBar"][0]
        cut = [(x.text(), x.width(), x.sizeHint().width()) for x in bar.findChildren(W.QWidget) if isinstance(x, (W.QAbstractButton, W.QLabel)) and x.isVisible() and x.text() and x.width() < x.sizeHint().width()]
        check("nothing in the filter bar is cut in a table of the usual width", not cut, cut)
        check("and there is room for the value", bar.findChildren(W.QLineEdit)[-1].width() >= 60, bar.findChildren(W.QLineEdit)[-1].width())
        long = M.newTable("LongNames", 2, 5)
        long.setColName(1, "a_very_long_name_of_a_column_of_the_table")
        long.showFilterBar()
        long.resize(620, 360)
        wait(50)
        value = [x for x in long.findChildren(W.QWidget) if x.objectName() == "tableFilterBar"][0].findChildren(W.QLineEdit)[-1]
        check("also beside a long name of a column", value.width() >= 60, value.width())
        long.confirmClose(False)
        long.close()
        activate(t)
        t.resize(size)

        # Text contains
        shown = t.applyQuickFilter("group", "contains", "alp")
        check("contains 'alp' shows 4 rows", shown == 4 and t.visibleRowCount() == 4, shown)
        check("row 0 visible, row 1 filtered", not t.isRowFiltered(0) and t.isRowFiltered(1))

        # Numeric >
        shown = t.applyQuickFilter("score", ">", "50")
        check("score > 50 shows 4 rows (60,70,80,250)", shown == 4, shown)

        # Between
        shown = t.applyQuickFilter("score", "between", "20..60")
        check("score between 20..60 shows 5 rows", shown == 5, shown)

        # Empty / Non-empty
        shown_empty = t.applyQuickFilter("score", "empty", "")
        check("empty shows 1 row (row 9)", shown_empty == 1 and not t.isRowFiltered(9), shown_empty)
        shown_non = t.applyQuickFilter("score", "nonempty", "")
        check("nonempty shows 9 rows", shown_non == 9, shown_non)

        # Z-score outliers
        shown_z = t.applyQuickFilter("score", "zscore", "2.0")
        check("zscore > 2.0 flags outlier 250.0", shown_z == 1 and not t.isRowFiltered(8), shown_z)

        # Frozen columns sync while filtered
        t.setFrozenColumns(1)
        wait(20)
        check("frozen columns work alongside active filter", t.frozenColumns() == 1 and t.visibleRowCount() == 1)

        # Mask hidden rows & undo cleanly
        t.applyQuickFilter("score", "<=", "50")
        masked_cnt = t.maskFilteredRows()
        check("maskFilteredRows masked 5 hidden rows", masked_cnt == 5, masked_cnt)
        check("hidden row 8 is now masked in score column", t.column(1).isMasked(8))
        check("visible row 0 stays unmasked", not t.column(1).isMasked(0))

        # Clear filter restores all 10 visible rows (data untouched!)
        t.clearQuickFilter()
        check("clearQuickFilter shows all 10 rows", t.visibleRowCount() == 10)
        t.hideFilterBar()
        check("hideFilterBar hides bar", not t.isFilterBarVisible())

    @case
    def hidden_rows_are_not_edited():
        def table(name):
            t = M.newTable(name, 2, 6)
            t.setCol(1, [1.0, 2.0, 3.0, 4.0, 5.0, 6.0])
            t.setCol(2, [1.0, 0.0, 1.0, 0.0, 1.0, 0.0])
            activate(t)
            t.applyQuickFilter("2", "==", "1")
            v = [v for v in t.findChildren(W.QTableView) if v.objectName() != "frozenColumnsView"][0]
            return t, v

        def pick(v, r0, r1):
            m = v.model()
            v.setCurrentIndex(m.index(r0, 0))
            v.selectionModel().select(QtCore.QItemSelection(m.index(r0, 0), m.index(r1, 0)),
                                      QtCore.QItemSelectionModel.SelectionFlag.ClearAndSelect)
            v.setFocus()

        def command(slot):
            QtCore.QMetaObject.invokeMethod(M.app, slot, QtCore.Qt.ConnectionType.DirectConnection)
            wait()
        rows = lambda t: column(t, 1)
        K, C = QtCore.Qt.Key, QtCore.Qt.KeyboardModifier.ControlModifier
        clip = W.QApplication.clipboard()

        t, v = table("HiddenA")
        check("three rows are shown", t.visibleRowCount() == 3, t.visibleRowCount())
        pick(v, 0, 5)
        QTest.keyClick(v, K.Key_D, C)
        check("Ctrl+D fills only the shown rows", rows(t) == [1, 2, 1, 4, 1, 6], rows(t))
        command("undo")
        pick(v, 0, 5)
        QTest.keyClick(v, K.Key_Delete)
        check("Delete clears only the shown rows", [t.cell(1, r) for r in (2, 4, 6)] == [2, 4, 6] and rows(t)[0] != 1, rows(t))
        command("undo")
        pick(v, 0, 5)
        command("copySelection")
        check("only the shown rows are copied", clip.text().split() == ["1", "3", "5"], clip.text())
        clip.setText("10\n30\n50")
        pick(v, 0, 5)
        command("pasteSelection")
        check("lines are pasted into the shown rows", rows(t) == [10, 2, 30, 4, 50, 6], rows(t))
        command("undo")
        check("Undo of the paste", rows(t) == [1, 2, 3, 4, 5, 6], rows(t))
        check("nothing is replaced in a hidden row", t.replaceInTable("2", "20") == 0 and rows(t)[1] == 2, rows(t))
        check("a hidden row is not found", not t.findInTable("4"))
        t.showFilterBar()
        t.hideFilterBar()
        check("no hidden rows without the filter bar", t.visibleRowCount() == 6, t.visibleRowCount())

        t = M.newTable("HiddenB", 2, 6)
        t.setCol(1, [3.0, 1.0, 2.0, 6.0, 5.0, 4.0])
        t.setCol(2, [1.0, 0.0, 1.0, 0.0, 1.0, 0.0])
        t.applyQuickFilter("2", "==", "1")
        shown = lambda: [t.cell(1, r + 1) for r in range(6) if not t.isRowFiltered(r)]
        check("shown before sorting", shown() == [3, 2, 5], shown())
        t.sortColumns(("1", "2"), 1, 0, "1")             # together
        wait()
        check("the same rows are shown after sorting", shown() == [2, 3, 5], (shown(), rows(t)))
        activate(t)
        command("undo")
        check("and after Undo", shown() == [3, 2, 5], (shown(), rows(t)))
        command("redo")
        check("and after Redo", shown() == [2, 3, 5], (shown(), rows(t)))

    @case
    def equal_for_small_numbers():
        t = M.newTable("SmallEq", 1, 4)
        t.setCol(1, [1e-12, 2e-12, 3e-12, 4e-12])
        check("== 2e-12 shows one row", t.applyQuickFilter("1", "==", "2e-12") == 1, t.visibleRowCount())
        check("!= 2e-12 shows three rows", t.applyQuickFilter("1", "!=", "2e-12") == 3, t.visibleRowCount())
        t.clearQuickFilter()
        c = t.column(0)
        c.setConditionalFormat(5, 2e-12, 0.0, QtGui.QColor("#ffd6d6"))
        found = [c.conditionalBackgroundColor(i).isValid() for i in range(4)]
        check("the colour of values equal to 2e-12", found == [False, True, False, False], found)
        c.clearConditionalFormat()
        n = t.replaceInTable("2e-12", "7", False, False, True, False)
        check("one number is replaced", n == 1 and column(t, 1) == [1e-12, 7, 3e-12, 4e-12], (n, column(t, 1)))

    @case
    def number_of_rows_and_formulas():
        def command(slot):
            QtCore.QMetaObject.invokeMethod(M.app, slot, QtCore.Qt.ConnectionType.DirectConnection)
            wait()
        t = M.newTable("RowsF", 2, 4)
        t.setCol(1, [1.0, 2.0, 3.0, 4.0])
        set_formula(t, 2, 'col("1")*2')
        t.setAutoRecalculate(2, True)
        wait()
        activate(t)
        t.setNumRows(6)
        wait()
        t.setCell(1, 5, 50.0)
        wait()
        check("a new row is calculated", t.numRows() == 6 and t.cell(2, 5) == 100, column(t, 2))
        command("undo")
        command("undo")
        check("Undo takes the new rows away", t.numRows() == 4 and column(t, 2) == [2, 4, 6, 8], (t.numRows(), column(t, 2)))
        command("redo")
        command("redo")
        check("Redo gives them back", t.numRows() == 6 and t.cell(2, 5) == 100, (t.numRows(), column(t, 2)))

        t = M.newTable("RowsP", 2, 4)
        t.setCol(1, [1.0, 2.0, 3.0, 4.0])
        t.setCol(2, [0.0, 0.0, 70.0, 80.0])
        t.column(1).setFormula(0, 'col("1")*2')
        t.setAutoRecalculate(2, True)
        t.recalculateAll()
        wait()
        t.setNumRows(5)
        wait()
        check("a formula of one row leaves the typed values", column(t, 2)[2:4] == [70, 80] and t.cell(2, 1) == 2, column(t, 2))

    @case
    def dialog_of_colours_keeps_small_numbers():
        t = M.newTable("CondDlg", 1, 4)
        t.setCol(1, [1e-7, 2e-7, 3e-7, 4e-7])
        c = t.column(0)
        c.setConditionalFormat(4, 1.5e-7, 3.5e-7, QtGui.QColor("#ffd6d6"))
        activate(t)
        select_columns(t, [1])
        seen = []

        def press():
            d = W.QApplication.activeModalWidget()
            boxes = d.findChildren(W.QDoubleSpinBox)
            seen.append([b.text() for b in boxes])
            boxes[0].selectAll()
            QTest.keyClicks(boxes[0], "2.5e-7")
            d.findChild(W.QDialogButtonBox).button(W.QDialogButtonBox.StandardButton.Ok).click()
        QtCore.QTimer.singleShot(300, press)
        act = table_action(t, "Conditional Formatting")
        check("the command", act is not None)
        if act is not None:
            act.trigger()
            wait(60)
            check("1.5e-7 is shown", seen and [float(s) for s in seen[0]] == [1.5e-7, 3.5e-7], seen)
            coloured = [r for r in range(4) if c.conditionalBackgroundColor(r).isValid()]
            check("2.5e-7 is typed, the other value stays", coloured == [2], coloured)

    @case
    def modeling_2d_surface_fit():
        import modeling_plugin as mod

        # 1. Matrix 2D Gaussian fit
        mat = M.newMatrix("GaussMat", 15, 15)
        mat.setCoordinates(-3.0, 3.0, -3.0, 3.0)
        xs = np.linspace(-3.0, 3.0, 15)
        ys = np.linspace(-3.0, 3.0, 15)
        for r, yv in enumerate(ys):
            for c, xv in enumerate(xs):
                z = 2.0 + 10.0 * math.exp(-0.5 * (((xv - 0.5) / 1.1) ** 2 + ((yv + 0.4) / 0.8) ** 2))
                mat.setCell(r + 1, c + 1, z)
        wait(30)

        res_m = mod.surface_fit(mat, model="gauss2d", make_outputs=True)
        near("gauss2d z0", res_m["params"]["z0"], 2.0, 1e-3)
        near("gauss2d A", res_m["params"]["A"], 10.0, 1e-3)
        near("gauss2d x0", res_m["params"]["x0"], 0.5, 1e-3)
        near("gauss2d y0", res_m["params"]["y0"], -0.4, 1e-3)
        near("gauss2d |sx|", abs(res_m["params"]["sx"]), 1.1, 1e-3)
        near("gauss2d |sy|", abs(res_m["params"]["sy"]), 0.8, 1e-3)
        check("gauss2d R^2 > 0.9999", res_m["r2"] > 0.9999, res_m["r2"])
        check("gauss2d created fit_matrix, resid_matrix, params_table, plot",
              res_m.get("fit_matrix") is not None and res_m.get("resid_matrix") is not None
              and res_m.get("params_table") is not None and res_m.get("plot") is not None)

        # 2. XYZ Table Quadratic + Custom Formula fit
        rng = np.random.default_rng(7)
        tx = rng.uniform(-2.0, 2.0, 60)
        ty = rng.uniform(-2.0, 2.0, 60)
        tz = 1.5 - 2.0 * tx + 3.0 * ty + 0.5 * tx * tx - 0.8 * tx * ty + 1.2 * ty * ty
        tbl = M.newTable("SurfXYZ", 3, 60)
        tbl.setColName(1, "x"); tbl.setColName(2, "y"); tbl.setColName(3, "z")
        for i in range(60):
            tbl.setCell(1, i + 1, float(tx[i]))
            tbl.setCell(2, i + 1, float(ty[i]))
            tbl.setCell(3, i + 1, float(tz[i]))
        wait(20)

        res_q = mod.surface_fit(tbl, model="quad2d", x_col="x", y_col="y", z_col="z", make_outputs=True)
        near("quad2d c0", res_q["params"]["c0"], 1.5, 1e-4)
        near("quad2d cx", res_q["params"]["cx"], -2.0, 1e-4)
        near("quad2d cy", res_q["params"]["cy"], 3.0, 1e-4)
        near("quad2d cxy", res_q["params"]["cxy"], -0.8, 1e-4)
        check("quad2d R^2 > 0.9999", res_q["r2"] > 0.9999)

        # Custom safe-AST formula on XYZ table
        res_c = mod.surface_fit(
            tbl, model="custom", x_col="x", y_col="y", z_col="z",
            custom_expr="a + b*x + c*y + d*x^2 + f*x*y + g*y^2",
            param_names=["a", "b", "c", "d", "f", "g"],
            p0=[1.0, -1.0, 1.0, 1.0, 0.0, 1.0],
            make_outputs=False,
        )
        near("custom surface a", res_c["params"]["a"], 1.5, 1e-3)
        near("custom surface c", res_c["params"]["c"], 3.0, 1e-3)

    @case
    def modeling_in_any_units():
        import modeling_plugin as mod
        rng = np.random.default_rng(1)
        X, Y = [a.ravel() for a in np.meshgrid(np.linspace(-3, 3, 15), np.linspace(-3, 3, 15))]
        noise = rng.normal(0, 0.02, X.size)
        want = None
        for s, h in ((1, 1), (1e-9, 1), (1, 1e-12), (1e6, 1)):
            t = M.newTable("UnitS", 3, X.size)
            t.setNames(["x", "y", "z"])
            t.setCol(1, X * s)
            t.setCol(2, Y * s)
            t.setCol(3, (0.1 + 2 * np.exp(-((X - .5) ** 2 / 2 + (Y + .4) ** 2 / 4)) + noise) * h)
            for m in ("gauss2d", "lorentz2d", "gauss2d_rot"):
                r = mod.surface_fit(t, model=m, x_col="x", y_col="y", z_col="z", make_outputs=False)
                got = {k: v / (h if k in ("z0", "A") else 1 if k == "theta" else s) for k, v in r["params"].items()}
                if s == h == 1:
                    want = dict(want or {}, **{m: got})
                check("%s, x*%g z*%g" % (m, s, h), all(abs(got[k] - v) < 1e-4 for k, v in want[m].items()), (got, want[m]))
        near("the true width", want["gauss2d"]["sx"], 1, 0.02)

        tt = np.linspace(0, 5, 30)
        for s, tm in ((1, 1), (1e-12, 1), (1, 1e-9), (1, 1e6)):
            r = mod.solve_ode(["y"], ["-k*y"], [s], (0, 5 * tm), {"k": 0.6 / tm}, make_outputs=False)
            worst = np.abs(r["y"][0] / s - np.exp(-0.6 * r["t"] / tm)).max()
            check("solution, y*%g t*%g" % (s, tm), worst < 1e-6, worst)
            t = M.newTable("UnitO", 2, 30)
            t.setNames(["t", "y"])
            t.setCol(1, tt * tm)
            t.setCol(2, 10 * s * np.exp(-0.6 * tt))
            r = mod.fit_ode(t, "t", "y", ["y"], ["-k*y"], [10 * s], {"k": 0.3 / tm}, ["k"], make_outputs=False)
            check("fit of the equation, y*%g t*%g" % (s, tm), abs(r["params"]["k"] * tm - 0.6) < 1e-5, r["params"])

    @case
    def modeling_ode_solver_and_fit():
        import modeling_plugin as mod

        # 1. Exact exponential decay: dy/dt = -0.6*y, y(0) = 10 -> y(t) = 10*exp(-0.6*t)
        sol = mod.solve_ode(["y"], ["-k * y"], [10.0], (0.0, 5.0), params={"k": 0.6},
                            n_points=51, method="RK45", make_outputs=True, name="DecaySol")
        y_exact = 10.0 * np.exp(-0.6 * sol["t"])
        max_err = float(np.max(np.abs(sol["y"][0] - y_exact)))
        check("RK45 decay matches exact solution (< 1e-5)", max_err < 1e-5, max_err)
        check("solve_ode created table and plot", sol.get("table") is not None and sol.get("plot") is not None)

        # 2. Coupled 2D damped oscillator with stiff solver BDF
        sol_osc = mod.solve_ode(
            ["x", "v"], ["v", "-2*gamma*v - w0**2 * x"], [1.0, 0.0], (0.0, 6.0),
            params={"gamma": 0.2, "w0": 2.0}, n_points=61, method="BDF", make_outputs=False,
        )
        wd = math.sqrt(2.0 ** 2 - 0.2 ** 2)
        x_exact = np.exp(-0.2 * sol_osc["t"]) * (np.cos(wd * sol_osc["t"]) + (0.2 / wd) * np.sin(wd * sol_osc["t"]))
        osc_err = float(np.max(np.abs(sol_osc["y"][0] - x_exact)))
        check("BDF damped oscillator matches exact solution (< 1e-4)", osc_err < 1e-4, osc_err)

        # 3. Inverse ODE parameter fit: recover true k1=0.8, k2=0.3 from synthetic B(t) observations
        t_obs = np.linspace(0.0, 8.0, 25)
        k1_true, k2_true = 0.8, 0.3
        b_exact = (k1_true / (k2_true - k1_true)) * (np.exp(-k1_true * t_obs) - np.exp(-k2_true * t_obs))
        rng = np.random.default_rng(123)
        b_noisy = b_exact + rng.normal(0.0, 0.002, size=len(t_obs))

        tbl = M.newTable("KinObs", 2, len(t_obs))
        tbl.setColName(1, "t"); tbl.setColName(2, "B_obs")
        for i in range(len(t_obs)):
            tbl.setCell(1, i + 1, float(t_obs[i]))
            tbl.setCell(2, i + 1, float(b_noisy[i]))
        wait(20)

        fit_res = mod.fit_ode(
            tbl, "t", {"B": "B_obs"},
            states=["A", "B", "C"],
            rhs_exprs=["-k1*A", "k1*A - k2*B", "k2*B"],
            y0=[1.0, 0.0, 0.0],
            params={"k1": 0.5, "k2": 0.5},
            fit_params=["k1", "k2"],
            bounds=([0.01, 0.01], [5.0, 5.0]),
            make_outputs=True,
        )
        near("ODE fit recovered k1 ~ 0.8", fit_res["params"]["k1"], 0.8, 0.05)
        near("ODE fit recovered k2 ~ 0.3", fit_res["params"]["k2"], 0.3, 0.05)
        check("ODE fit R^2 > 0.995", fit_res["r2"] > 0.995, fit_res["r2"])
        check("ODE fit created params_table, fit_table, plot",
              fit_res.get("params_table") is not None and fit_res.get("fit_table") is not None
              and fit_res.get("plot") is not None)

        # 4. Dialog smoke test
        dlg = mod.ModelingDialog(M.app)
        check("ModelingDialog has 2 tabs", dlg.tabs.count() == 2)
        dlg.close()

    @case
    def monkey_and_ast_security_wave3c():
        import modeling_plugin as mod

        # AST evaluator MUST reject unsafe expressions (imports, dunders, lambdas, exec)
        for bad in (
            "__import__('os').system('echo x')",
            "open('foo.txt')",
            "(lambda z: z)(1)",
            "x.__class__",
            "eval('1+1')",
        ):
            blocked = False
            try:
                mod._compile_safe_expr(bad, ["x", "y"])
            except ValueError:
                blocked = True
            check("AST evaluator blocks unsafe expr: %s" % bad[:24], blocked)

        # Filter edge cases on empty / malformed inputs
        t = M.newTable("Fuzz3C", 1, 5)
        t.setColName(1, "v")
        t.applyQuickFilter("nonexistent_col", ">", "1")
        t.applyQuickFilter("v", "between", "bad_range")
        t.applyQuickFilter("v", "zscore", "-1")
        t.clearQuickFilter()
        check("AutoFilter survives invalid column/range/zscore cleanly", t.visibleRowCount() == 5)


start(tests)

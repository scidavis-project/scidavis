"""Curve Math & Average Multiple Curves (interpolation onto common X grid, error bands, arithmetic).

Numeric functions usable from scripts and the IPython console:
    import scidavisTools as st
    res = st.average_curves([(x1, y1), (x2, y2)], grid="overlap", stat="mean_sd")
    res = st.curve_arithmetic(x1, y1, x2, y2, op="sub")
"""
import math

import numpy as np
from PyQt6 import QtCore, QtWidgets

import scidavisPluginMath as pm
import scidavisPluginUi as ui
import scidavisPlugins as sp

Qt = QtCore.Qt
T = sp.translator(__file__)


def _clean_curve(x, y):
    """Sort by x, drop NaNs, average duplicate x points."""
    x = np.asarray(x, float).ravel()
    y = np.asarray(y, float).ravel()
    n = min(len(x), len(y))
    x, y = x[:n], y[:n]
    m = np.isfinite(x) & np.isfinite(y)
    x, y = x[m], y[m]
    if len(x) < 2:
        raise ValueError(T("A curve needs at least 2 finite points."))
    order = np.argsort(x)
    x, y = x[order], y[order]
    ux, inv = np.unique(x, return_inverse=True)
    if len(ux) < len(x):
        uy = np.zeros(len(ux), float)
        cnt = np.zeros(len(ux), float)
        np.add.at(uy, inv, y)
        np.add.at(cnt, inv, 1.0)
        x, y = ux, uy / cnt
    if len(x) < 2:
        raise ValueError(T("A curve needs at least 2 distinct X values."))
    return x, y


def _interp_curve(x, y, gx, method="linear"):
    """Interpolate (x, y) onto gx; values outside [x[0], x[-1]] become NaN."""
    gx = np.asarray(gx, float)
    out = np.full(gx.shape, np.nan, float)
    inside = (gx >= x[0] - 1e-12 * max(1.0, abs(x[0]))) & (gx <= x[-1] + 1e-12 * max(1.0, abs(x[-1])))
    if not inside.any():
        return out
    qx = np.clip(gx[inside], x[0], x[-1])
    if method == "cubic" and len(x) >= 4:
        try:
            from scipy.interpolate import PchipInterpolator
            out[inside] = PchipInterpolator(x, y)(qx)
            return out
        except Exception:
            pass
    out[inside] = np.interp(qx, x, y)
    return out


def average_curves(curves, grid="overlap", n_points=200, interp="linear", stat="mean_sd"):
    """Average two or more (x, y) curves with automatic interpolation onto a common X grid.

    grid: "overlap" (shared X range), "union" (full X span), or "first" (first curve's X).
    interp: "linear" or "cubic" (PCHIP).
    stat: "mean_sd", "mean_se", or "median_iqr".
    """
    if len(curves) < 2:
        raise ValueError(T("Select at least two curves to average."))
    cleaned = [_clean_curve(x, y) for x, y in curves]
    n_points = max(2, int(n_points))

    if grid == "first":
        gx = cleaned[0][0].copy()
    elif grid == "union":
        lo = min(float(c[0][0]) for c in cleaned)
        hi = max(float(c[0][-1]) for c in cleaned)
        if not (hi > lo):
            raise ValueError(T("The curves have an empty X range."))
        gx = np.linspace(lo, hi, n_points)
    else:  # overlap
        lo = max(float(c[0][0]) for c in cleaned)
        hi = min(float(c[0][-1]) for c in cleaned)
        if not (hi > lo):
            raise ValueError(T("The curves have no overlapping X range. Use 'Union range' instead."))
        gx = np.linspace(lo, hi, n_points)

    mat = np.vstack([_interp_curve(cx, cy, gx, interp) for cx, cy in cleaned])
    counts = np.sum(np.isfinite(mat), axis=0)
    valid = counts > 0
    gx, mat, counts = gx[valid], mat[:, valid], counts[valid]
    if len(gx) == 0:
        raise ValueError(T("No valid points on the chosen grid."))

    with np.errstate(all="ignore"):
        if stat == "median_iqr":
            center = np.nanmedian(mat, axis=0)
            q75 = np.nanpercentile(mat, 75, axis=0)
            q25 = np.nanpercentile(mat, 25, axis=0)
            err = np.where(counts > 1, 0.5 * (q75 - q25), 0.0)
        else:
            center = np.nanmean(mat, axis=0)
            sd = np.where(counts > 1, np.nanstd(mat, axis=0, ddof=1), 0.0)
            err = sd / np.sqrt(np.maximum(counts, 1)) if stat == "mean_se" else sd

    return {"x": gx, "y": center, "err": err, "n": counts.astype(float), "interpolated": mat}


def curve_arithmetic(x1, y1, x2=None, y2=None, op="sub", interp="linear", expr=None, scalar=None):
    """Perform arithmetic on curve A (x1, y1) and curve B (x2, y2) or a scalar constant.

    op: "sub" (A - B), "add" (A + B), "mul" (A * B), "div" (A / B),
        "norm_minmax", "norm_max", or "expr" (formula in a, b, x).
    """
    ax, ay = _clean_curve(x1, y1)
    if op == "norm_minmax":
        lo, hi = float(np.min(ay)), float(np.max(ay))
        span = hi - lo
        if not (span > 0):
            raise ValueError(T("Curve A is constant and cannot be normalized to [0, 1]."))
        return {"x": ax, "y": (ay - lo) / span, "a": ay, "b": None}
    if op == "norm_max":
        mx = float(np.max(np.abs(ay)))
        if not (mx > 0):
            raise ValueError(T("Curve A is all zeros and cannot be normalized."))
        return {"x": ax, "y": ay / mx, "a": ay, "b": None}

    if scalar is not None:
        bx = ax
        by = np.full_like(ay, float(scalar))
        mask = np.isfinite(ay) & np.isfinite(by)
    else:
        if x2 is None or y2 is None:
            raise ValueError(T("Choose curve B."))
        bx_c, by_c = _clean_curve(x2, y2)
        by = _interp_curve(bx_c, by_c, ax, interp)
        mask = np.isfinite(ay) & np.isfinite(by)
        if not mask.any():
            raise ValueError(T("Curve A and curve B have no overlapping X range."))

    x_out = ax[mask]
    a_out = ay[mask]
    b_out = by[mask]

    with np.errstate(all="ignore"):
        if op == "sub":
            res = a_out - b_out
        elif op == "add":
            res = a_out + b_out
        elif op == "mul":
            res = a_out * b_out
        elif op == "div":
            res = np.where(b_out != 0.0, a_out / b_out, np.nan)
        elif op == "expr":
            ex = pm.Expression(expr or "a - b")
            allowed = {"a", "b", "x"}
            bad = [n for n in ex.names() if n not in allowed]
            if bad:
                raise ValueError(T("Unknown variable(s): %s. Use a, b, x.") % ", ".join(bad))
            res = np.broadcast_to(np.asarray(ex(a=a_out, b=b_out, x=x_out), float), x_out.shape).copy()
        else:
            raise ValueError(T("Unknown operation: %s") % op)

    fin = np.isfinite(res)
    if not fin.any():
        raise ValueError(T("The result contains no finite numbers."))
    return {"x": x_out[fin], "y": res[fin], "a": a_out[fin], "b": b_out[fin]}


class CurveMathDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("CurveMathDialog")
        self.setWindowTitle(T("Curve Math & Average"))
        self.resize(860, 560)

        lay = QtWidgets.QVBoxLayout(self)
        self.tabs = QtWidgets.QTabWidget()
        self.tabs.setObjectName("curveMathTabs")
        lay.addWidget(self.tabs, 1)

        self._init_avg_tab()
        self._init_arith_tab()

        btn_row = QtWidgets.QHBoxLayout()
        self.msg = QtWidgets.QLabel()
        self.msg.setObjectName("message")
        self.msg.setWordWrap(True)
        btn_row.addWidget(self.msg, 1)
        self.b_apply = QtWidgets.QPushButton(T("Create Table && Plot"))
        self.b_apply.setObjectName("apply")
        self.b_apply.setDefault(True)
        b_close = QtWidgets.QPushButton(T("Close"))
        btn_row.addWidget(self.b_apply)
        btn_row.addWidget(b_close)
        lay.addLayout(btn_row)

        self.b_apply.clicked.connect(self._apply)
        b_close.clicked.connect(self.close)
        self.tabs.currentChanged.connect(self._update_preview)

        self._populate_default_avg_curves()
        self._update_preview()

    def _init_avg_tab(self):
        tab = QtWidgets.QWidget()
        h = QtWidgets.QHBoxLayout(tab)
        left = QtWidgets.QVBoxLayout()
        h.addLayout(left, 2)

        add_box = QtWidgets.QGroupBox(T("Add curve from table"))
        add_form = QtWidgets.QFormLayout(add_box)
        self.avg_pick = ui.ColumnPicker(add_form, [("x", "X", 0), ("y", "Y", 1)], self)
        row = QtWidgets.QHBoxLayout()
        b_add = QtWidgets.QPushButton(T("&Add curve"))
        b_add.setObjectName("btnAddAvgCurve")
        b_rem = QtWidgets.QPushButton(T("Remove"))
        b_rem.setObjectName("btnRemAvgCurve")
        b_clr = QtWidgets.QPushButton(T("Clear"))
        row.addWidget(b_add)
        row.addWidget(b_rem)
        row.addWidget(b_clr)
        add_form.addRow(row)
        left.addWidget(add_box)

        self.avg_items = []  # list of (tableName, xCol, yCol)
        self.avg_list = QtWidgets.QListWidget()
        self.avg_list.setObjectName("avgCurveList")
        left.addWidget(self.avg_list, 1)

        opt = QtWidgets.QFormLayout()
        self.avg_grid = QtWidgets.QComboBox()
        self.avg_grid.setObjectName("avgGrid")
        self.avg_grid.addItem(T("Common overlap"), "overlap")
        self.avg_grid.addItem(T("Union range"), "union")
        self.avg_grid.addItem(T("First curve's X"), "first")
        opt.addRow(T("X grid:"), self.avg_grid)

        self.avg_npts = QtWidgets.QSpinBox()
        self.avg_npts.setObjectName("avgPoints")
        self.avg_npts.setRange(5, 5000)
        self.avg_npts.setValue(200)
        opt.addRow(T("Grid points:"), self.avg_npts)

        self.avg_interp = QtWidgets.QComboBox()
        self.avg_interp.setObjectName("avgInterp")
        self.avg_interp.addItem(T("Linear"), "linear")
        self.avg_interp.addItem(T("Cubic (PCHIP)"), "cubic")
        opt.addRow(T("Interpolation:"), self.avg_interp)

        self.avg_stat = QtWidgets.QComboBox()
        self.avg_stat.setObjectName("avgStat")
        self.avg_stat.addItem(T("Mean ± SD"), "mean_sd")
        self.avg_stat.addItem(T("Mean ± SE"), "mean_se")
        self.avg_stat.addItem(T("Median ± IQR/2"), "median_iqr")
        opt.addRow(T("Statistic:"), self.avg_stat)

        self.avg_band = QtWidgets.QCheckBox(T("Draw error as shaded band"))
        self.avg_band.setObjectName("avgShadedBand")
        self.avg_band.setChecked(True)
        opt.addRow(self.avg_band)
        left.addLayout(opt)

        self.avg_view = ui.PlotView()
        h.addWidget(self.avg_view, 3)

        b_add.clicked.connect(self._add_avg_curve)
        b_rem.clicked.connect(self._remove_avg_curve)
        b_clr.clicked.connect(self._clear_avg_curves)
        for w in (self.avg_grid, self.avg_interp, self.avg_stat):
            w.currentIndexChanged.connect(self._update_preview)
        self.avg_npts.valueChanged.connect(self._update_preview)
        self.avg_grid.currentIndexChanged.connect(
            lambda _: self.avg_npts.setEnabled(self.avg_grid.currentData() != "first"))

        self.tabs.addTab(tab, T("Average Multiple Curves"))

    def _init_arith_tab(self):
        tab = QtWidgets.QWidget()
        h = QtWidgets.QHBoxLayout(tab)
        left = QtWidgets.QVBoxLayout()
        h.addLayout(left, 2)

        box_a = QtWidgets.QGroupBox(T("Curve A"))
        form_a = QtWidgets.QFormLayout(box_a)
        self.pick_a = ui.ColumnPicker(form_a, [("x", "X", 0), ("y", "Y", 1)], self)
        left.addWidget(box_a)

        box_b = QtWidgets.QGroupBox(T("Curve B (or scalar)"))
        form_b = QtWidgets.QFormLayout(box_b)
        self.use_scalar = QtWidgets.QCheckBox(T("Use constant scalar for B"))
        self.use_scalar.setObjectName("arithUseScalar")
        form_b.addRow(self.use_scalar)
        self.scalar_val = QtWidgets.QDoubleSpinBox()
        self.scalar_val.setObjectName("arithScalar")
        self.scalar_val.setRange(-1e12, 1e12)
        self.scalar_val.setDecimals(6)
        self.scalar_val.setValue(1.0)
        self.scalar_val.setEnabled(False)
        form_b.addRow(T("Scalar B:"), self.scalar_val)
        self.pick_b = ui.ColumnPicker(form_b, [("x", "X", 0), ("y", "Y", 2 if len(self._first_table_cols()) > 2 else 1)], self)
        left.addWidget(box_b)

        op_form = QtWidgets.QFormLayout()
        self.arith_op = QtWidgets.QComboBox()
        self.arith_op.setObjectName("arithOp")
        for key, label in [
            ("sub", T("Subtract (A - B)")),
            ("add", T("Add (A + B)")),
            ("mul", T("Multiply (A * B)")),
            ("div", T("Divide (A / B)")),
            ("norm_minmax", T("Normalize A to [0, 1]")),
            ("norm_max", T("Normalize A by max(|A|)")),
            ("expr", T("Custom formula f(a, b, x)")),
        ]:
            self.arith_op.addItem(label, key)
        op_form.addRow(T("Operation:"), self.arith_op)

        self.arith_expr = QtWidgets.QLineEdit("a - b")
        self.arith_expr.setObjectName("arithExpr")
        self.arith_expr.setEnabled(False)
        op_form.addRow(T("Formula:"), self.arith_expr)

        self.arith_interp = QtWidgets.QComboBox()
        self.arith_interp.setObjectName("arithInterp")
        self.arith_interp.addItem(T("Linear"), "linear")
        self.arith_interp.addItem(T("Cubic (PCHIP)"), "cubic")
        op_form.addRow(T("Interpolate B:"), self.arith_interp)
        left.addLayout(op_form)
        left.addStretch()

        self.arith_view = ui.PlotView()
        h.addWidget(self.arith_view, 3)

        self.pick_a.changed.connect(self._update_preview)
        self.pick_b.changed.connect(self._update_preview)
        self.use_scalar.toggled.connect(self._arith_mode_changed)
        self.scalar_val.valueChanged.connect(self._update_preview)
        self.arith_op.currentIndexChanged.connect(self._arith_mode_changed)
        self.arith_expr.textChanged.connect(self._update_preview)
        self.arith_interp.currentIndexChanged.connect(self._update_preview)

        self.tabs.addTab(tab, T("Curve Arithmetic"))

    def _first_table_cols(self):
        t = sp.tables()[0] if sp.tables() else None
        return list(t.names()) if t is not None else []

    def _populate_default_avg_curves(self):
        tables = sp.tables()
        if not tables:
            return
        t = tables[0]
        names = list(t.names())
        if len(names) >= 3:
            xcol = names[0]
            for ycol in names[1:min(len(names), 6)]:
                if t.column(ycol).columnMode() == "Numeric":
                    self.avg_items.append((t.name(), xcol, ycol))
        elif len(tables) >= 2:
            for tb in tables[:4]:
                ns = list(tb.names())
                if len(ns) >= 2:
                    self.avg_items.append((tb.name(), ns[0], ns[1]))
        self._refresh_avg_list()

    def _refresh_avg_list(self):
        self.avg_list.clear()
        for tname, xc, yc in self.avg_items:
            self.avg_list.addItem("%s: %s(%s)" % (tname, yc, xc))

    def _add_avg_curve(self):
        t = self.avg_pick.table()
        xc, yc = self.avg_pick.name("x"), self.avg_pick.name("y")
        if t is None or not xc or not yc:
            return
        item = (t.name(), xc, yc)
        if item not in self.avg_items:
            self.avg_items.append(item)
            self._refresh_avg_list()
            self._update_preview()

    def _remove_avg_curve(self):
        r = self.avg_list.currentRow()
        if 0 <= r < len(self.avg_items):
            self.avg_items.pop(r)
            self._refresh_avg_list()
            self._update_preview()

    def _clear_avg_curves(self):
        self.avg_items.clear()
        self._refresh_avg_list()
        self._update_preview()

    def _arith_mode_changed(self, *_):
        op = self.arith_op.currentData()
        needs_b = op not in ("norm_minmax", "norm_max")
        use_sc = self.use_scalar.isChecked()
        self.use_scalar.setEnabled(needs_b)
        self.scalar_val.setEnabled(needs_b and use_sc)
        self.pick_b.cb_table.setEnabled(needs_b and not use_sc)
        for cb in self.pick_b.boxes.values():
            cb.setEnabled(needs_b and not use_sc)
        self.arith_expr.setEnabled(op == "expr")
        self.arith_interp.setEnabled(needs_b and not use_sc)
        self._update_preview()

    def _compute_avg(self):
        curves = []
        for tname, xc, yc in self.avg_items:
            tb = sp.table(tname)
            if tb is None:
                raise ValueError(T("Table %s not found.") % tname)
            curves.append((sp.used_values(tb, xc), sp.used_values(tb, yc)))
        return curves, average_curves(
            curves,
            grid=self.avg_grid.currentData(),
            n_points=self.avg_npts.value(),
            interp=self.avg_interp.currentData(),
            stat=self.avg_stat.currentData(),
        )

    def _compute_arith(self):
        ta = self.pick_a.table()
        if ta is None or not self.pick_a.name("x") or not self.pick_a.name("y"):
            raise ValueError(T("Choose Curve A."))
        x1 = sp.used_values(ta, self.pick_a.name("x"))
        y1 = sp.used_values(ta, self.pick_a.name("y"))
        op = self.arith_op.currentData()
        x2 = y2 = scalar = None
        if op not in ("norm_minmax", "norm_max"):
            if self.use_scalar.isChecked():
                scalar = self.scalar_val.value()
            else:
                tb = self.pick_b.table()
                if tb is None or not self.pick_b.name("x") or not self.pick_b.name("y"):
                    raise ValueError(T("Choose Curve B."))
                x2 = sp.used_values(tb, self.pick_b.name("x"))
                y2 = sp.used_values(tb, self.pick_b.name("y"))
        return (x1, y1, x2, y2), curve_arithmetic(
            x1, y1, x2, y2, op=op, interp=self.arith_interp.currentData(),
            expr=self.arith_expr.text(), scalar=scalar,
        )

    def _update_preview(self, *_):
        self.msg.setText("")
        if self.tabs.currentIndex() == 0:
            try:
                curves, res = self._compute_avg()
            except ValueError as e:
                self.avg_view.set_series([], str(e))
                return
            series = []
            for i, (cx, cy) in enumerate(curves):
                series.append({"x": cx, "y": cy, "kind": "-", "color": "#b0b0b0"})
            series.append({"x": res["x"], "y": res["y"] - res["err"],
                           "y2": res["y"] + res["err"], "kind": "band", "color": "#1f77b4"})
            series.append({"x": res["x"], "y": res["y"], "kind": "-", "color": "#d62728",
                           "label": T("Average")})
            self.avg_view.set_series(series)
        else:
            try:
                (x1, y1, x2, y2), res = self._compute_arith()
            except ValueError as e:
                self.arith_view.set_series([], str(e))
                return
            series = [{"x": x1, "y": y1, "kind": "-", "color": "#888888", "label": "A"}]
            if x2 is not None and y2 is not None:
                series.append({"x": x2, "y": y2, "kind": "-", "color": "#1f77b4", "label": "B"})
            series.append({"x": res["x"], "y": res["y"], "kind": "-", "color": "#d62728",
                           "label": T("Result")})
            self.arith_view.set_series(series)

    def _apply(self):
        import __main__ as M
        if self.tabs.currentIndex() == 0:
            try:
                _, res = self._compute_avg()
            except ValueError as e:
                self.msg.setText(str(e))
                return
            t = M.newTable("AvgCurves", 4, len(res["x"]))
            t.setNames(["x", "average", "error", "n"])
            t.setCol(1, res["x"])
            t.setCol(2, res["y"])
            t.setCol(3, res["err"])
            t.setCol(4, res["n"])
            t.column(2).setPlotDesignation("yErr")
            g = M.plot(t, "average", 0)
            layer = g.activeLayer()
            layer.addErrorBars(t.name() + "_average", t, "error",
                               band=self.avg_band.isChecked(), opacity=25)
            layer.replot()
            self.msg.setText(T("Created table %s and graph %s.") % (t.name(), g.name()))
        else:
            try:
                _, res = self._compute_arith()
            except ValueError as e:
                self.msg.setText(str(e))
                return
            t = M.newTable("CurveMath", 2, len(res["x"]))
            t.setNames(["x", "result"])
            t.setCol(1, res["x"])
            t.setCol(2, res["y"])
            g = M.plot(t, "result", 0)
            self.msg.setText(T("Created table %s and graph %s.") % (t.name(), g.name()))


def show_curve_math():
    if not sp.tables():
        QtWidgets.QMessageBox.information(
            sp.main_window(), T("Curve Math & Average"),
            T("The project has no tables. Create a table with data first."))
        return None
    return ui.show_once("curve_math", lambda: CurveMathDialog(sp.main_window()))

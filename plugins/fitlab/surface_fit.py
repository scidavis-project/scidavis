"""2D Surface Fit dialog (z = f(x, y; params)) for Matrices and XYZ Tables."""
import math

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets

import scidavisPluginMath as pm
import scidavisPluginUi as ui
import scidavisPlugins as sp

Qt = QtCore.Qt
T, N = sp.translator(__file__), sp.mark

SURFACE_MODELS = [
    (N("Plane"), "a + b*x + c*y"),
    (N("Paraboloid"), "z0 + a*(x - x0)^2 + b*(y - y0)^2 + c*(x - x0)*(y - y0)"),
    (N("2D Gaussian"), "z0 + A*exp(-((x - x0)^2/(2*sx^2) + (y - y0)^2/(2*sy^2)))"),
    (N("2D Lorentzian"), "z0 + A/(1 + ((x - x0)/wx)^2 + ((y - y0)/wy)^2)"),
    (N("Bilinear"), "a + b*x + c*y + d*x*y"),
]

# Viridis 5-stop LUT for fast 2D heatmap QImage rendering
_VIRIDIS_STOPS = np.array([
    [68, 1, 84],
    [59, 82, 139],
    [33, 145, 140],
    [94, 201, 98],
    [253, 231, 37],
], float)
_COOLWARM_STOPS = np.array([
    [59, 76, 192],
    [141, 176, 254],
    [235, 235, 235],
    [244, 154, 123],
    [180, 4, 38],
], float)


def _colorize(arr2d, vmin, vmax, stops):
    """Map 2D float array to RGB QImage."""
    t = np.clip((arr2d - vmin) / max(1e-30, vmax - vmin), 0.0, 1.0)
    pos = t * (len(stops) - 1)
    idx = np.clip(pos.astype(int), 0, len(stops) - 2)
    frac = (pos - idx)[..., None]
    rgb = (stops[idx] * (1.0 - frac) + stops[idx + 1] * frac).astype(np.uint8)
    bad = ~np.isfinite(arr2d)
    if bad.any():
        rgb[bad] = [200, 200, 200]
    rgb = np.ascontiguousarray(rgb)
    h, w, _ = rgb.shape
    return QtGui.QImage(rgb.data, w, h, 3 * w, QtGui.QImage.Format.Format_RGB888).copy()


def guess_surface(formula, x, y, z):
    """Automatic starting values for built-in 2D surface models."""
    m = np.isfinite(x) & np.isfinite(y) & np.isfinite(z)
    x, y, z = x[m], y[m], z[m]
    if len(x) < 3:
        return {}
    z_med = float(np.median(z))
    k = int(np.argmax(np.abs(z - z_med)))
    x0, y0 = float(x[k]), float(y[k])
    amp = float(z[k] - z_med)
    sx = float(np.ptp(x)) / 4.0 or 1.0      # no absolute least value: x may be in metres
    sy = float(np.ptp(y)) / 4.0 or 1.0
    if formula == SURFACE_MODELS[0][1]:  # Plane
        A = np.column_stack([np.ones_like(x), x, y])
        c, *_ = np.linalg.lstsq(A, z, rcond=None)
        return {"a": float(c[0]), "b": float(c[1]), "c": float(c[2])}
    if formula == SURFACE_MODELS[1][1]:  # Paraboloid
        return {"z0": float(z[k]), "a": -amp / (sx ** 2), "b": -amp / (sy ** 2), "c": 0.0,
                "x0": x0, "y0": y0}
    if formula == SURFACE_MODELS[2][1]:  # 2D Gaussian
        return {"z0": z_med, "A": amp or 1.0, "x0": x0, "y0": y0, "sx": sx, "sy": sy}
    if formula == SURFACE_MODELS[3][1]:  # 2D Lorentzian
        return {"z0": z_med, "A": amp or 1.0, "x0": x0, "y0": y0, "wx": sx, "wy": sy}
    if formula == SURFACE_MODELS[4][1]:  # Bilinear
        A = np.column_stack([np.ones_like(x), x, y, x * y])
        c, *_ = np.linalg.lstsq(A, z, rcond=None)
        return {"a": float(c[0]), "b": float(c[1]), "c": float(c[2]), "d": float(c[3])}
    return {}


class SurfacePreview(QtWidgets.QWidget):
    """Side-by-side 2D heatmap view of Data, Fitted Surface, and Residuals."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("surfacePreview")
        self.setMinimumSize(360, 260)
        self.panels = []  # [(title, QImage, vmin, vmax), ...]
        self.empty_text = ""

    def set_grids(self, data_grid, model_grid=None, resid_grid=None, text=""):
        self.panels = []
        self.empty_text = text
        if data_grid is not None and np.isfinite(data_grid).any():
            lo = float(np.nanmin(data_grid))
            hi = float(np.nanmax(data_grid))
            if model_grid is not None and np.isfinite(model_grid).any():
                lo = min(lo, float(np.nanmin(model_grid)))
                hi = max(hi, float(np.nanmax(model_grid)))
            self.panels.append((T("Data"), _colorize(np.flipud(data_grid), lo, hi, _VIRIDIS_STOPS), lo, hi))
            if model_grid is not None:
                self.panels.append((T("Fit"), _colorize(np.flipud(model_grid), lo, hi, _VIRIDIS_STOPS), lo, hi))
            if resid_grid is not None and np.isfinite(resid_grid).any():
                rmax = float(np.nanmax(np.abs(resid_grid))) or 1.0
                self.panels.append((T("Residuals"), _colorize(np.flipud(resid_grid), -rmax, rmax, _COOLWARM_STOPS), -rmax, rmax))
        self.update()

    def paintEvent(self, ev):
        p = QtGui.QPainter(self)
        pal = self.palette()
        bg, fg = pal.base().color(), pal.text().color()
        w, h = self.width(), self.height()
        p.fillRect(0, 0, w, h, bg)
        if not self.panels:
            p.setPen(fg)
            p.drawText(QtCore.QRectF(12, 12, w - 24, h - 24),
                       int(Qt.AlignmentFlag.AlignCenter) | int(Qt.TextFlag.TextWordWrap),
                       self.empty_text)
            p.end()
            return
        fm = p.fontMetrics()
        n = len(self.panels)
        gap = 12
        pw = max(40.0, (w - gap * (n + 1)) / n)
        ph = max(40.0, h - fm.height() * 2 - 22)
        side = min(pw, ph)
        y_top = fm.height() + 10
        for i, (title, img, lo, hi) in enumerate(self.panels):
            x0 = gap + i * (pw + gap) + (pw - side) / 2.0
            r = QtCore.QRectF(x0, y_top, side, side)
            p.setPen(fg)
            p.drawText(QtCore.QRectF(x0, 4, side, fm.height() + 2), int(Qt.AlignmentFlag.AlignCenter), title)
            p.drawImage(r, img)
            p.setPen(QtGui.QPen(QtGui.QColor(fg.red(), fg.green(), fg.blue(), 120), 1.0))
            p.drawRect(r)
            p.setPen(fg)
            p.drawText(QtCore.QRectF(x0, r.bottom() + 4, side, fm.height()),
                       int(Qt.AlignmentFlag.AlignCenter), "[%.3g, %.3g]" % (lo, hi))
        p.end()


def _to_grid(x, y, z, bins=32):
    """Project scattered (x, y, z) or structured grid into a 2D array for preview."""
    def lines(v):
        """numbers of the lines of a grid, whatever its step is: values differ by rounding only"""
        lo, span = float(np.min(v)), float(np.ptp(v)) or 1.0
        return np.round((v - lo) / span, 9)

    gx, gy = lines(x), lines(y)
    ux, uy = np.unique(gx), np.unique(gy)
    if len(ux) * len(uy) == len(z) and 2 <= len(ux) <= 256 and 2 <= len(uy) <= 256:
        ix = np.searchsorted(ux, gx)
        iy = np.searchsorted(uy, gy)
        g = np.full((len(uy), len(ux)), np.nan)
        g[iy, ix] = z
        return g
    x0, x1 = float(np.nanmin(x)), float(np.nanmax(x))
    y0, y1 = float(np.nanmin(y)), float(np.nanmax(y))
    if not (x1 > x0 and y1 > y0):
        return None
    s_sum, _, _ = np.histogram2d(y, x, bins=bins, range=[[y0, y1], [x0, x1]], weights=z)
    cnt, _, _ = np.histogram2d(y, x, bins=bins, range=[[y0, y1], [x0, x1]])
    with np.errstate(divide="ignore", invalid="ignore"):
        return np.where(cnt > 0, s_sum / cnt, np.nan)


class SurfaceFitDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("SurfaceFitDialog")
        self.setWindowTitle(T("2D Surface Fit"))
        self.resize(980, 620)
        self.result = None
        self.filling = False

        lay = QtWidgets.QHBoxLayout(self)
        left = QtWidgets.QVBoxLayout()
        lay.addLayout(left, 2)

        src_box = QtWidgets.QGroupBox(T("Data source"))
        src_form = QtWidgets.QFormLayout(src_box)
        self.src_kind = QtWidgets.QComboBox()
        self.src_kind.setObjectName("surfaceSourceKind")
        self.src_kind.addItem(T("XYZ Table"), "table")
        self.src_kind.addItem(T("Matrix"), "matrix")
        src_form.addRow(T("Source:"), self.src_kind)

        self.table_widget = QtWidgets.QWidget()
        t_form = QtWidgets.QFormLayout(self.table_widget)
        t_form.setContentsMargins(0, 0, 0, 0)
        self.pick = ui.ColumnPicker(t_form, [("x", "X", 0), ("y", "Y", 1), ("z", "Z", 2)], self)
        src_form.addRow(self.table_widget)

        self.matrix_cb = QtWidgets.QComboBox()
        self.matrix_cb.setObjectName("surfaceMatrix")
        self.matrix_label = QtWidgets.QLabel(T("Matrix:"))
        src_form.addRow(self.matrix_label, self.matrix_cb)
        left.addWidget(src_box)

        fn_box = QtWidgets.QGroupBox(T("Surface model z = f(x, y)"))
        fn_form = QtWidgets.QFormLayout(fn_box)
        self.model_cb = QtWidgets.QComboBox()
        self.model_cb.setObjectName("surfaceModel")
        for name, f in SURFACE_MODELS:
            self.model_cb.addItem(T(name), f)
        self.model_cb.addItem(T("Own formula"), "")
        self.formula = QtWidgets.QLineEdit(SURFACE_MODELS[2][1])
        self.formula.setObjectName("surfaceFormula")
        self.model_cb.setCurrentIndex(2)
        fn_form.addRow(self.model_cb)
        fn_form.addRow("z(x, y) =", self.formula)
        left.addWidget(fn_box)

        self.params = QtWidgets.QTableWidget(0, 6)
        self.params.setObjectName("surfaceParams")
        self.params.setHorizontalHeaderLabels([
            T("Parameter"), T("Start"), T("Min"), T("Max"), T("Fixed"), T("Result")
        ])
        h = self.params.horizontalHeader()
        h.setSectionResizeMode(QtWidgets.QHeaderView.ResizeMode.ResizeToContents)
        h.setSectionResizeMode(5, QtWidgets.QHeaderView.ResizeMode.Stretch)
        self.params.verticalHeader().hide()
        left.addWidget(self.params, 1)

        self.msg = QtWidgets.QLabel()
        self.msg.setObjectName("message")
        self.msg.setWordWrap(True)
        self.msg.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        left.addWidget(self.msg)

        right = QtWidgets.QVBoxLayout()
        lay.addLayout(right, 3)
        self.preview = SurfacePreview()
        right.addWidget(self.preview, 1)

        btn_row = QtWidgets.QHBoxLayout()
        btn_row.addStretch()
        self.b_fit = QtWidgets.QPushButton(T("&Fit Surface"))
        self.b_fit.setObjectName("fitSurface")
        self.b_fit.setDefault(True)
        self.b_out = QtWidgets.QPushButton(T("To output"))
        self.b_out.setObjectName("surfaceOutput")
        self.b_tex = QtWidgets.QPushButton(T("Copy LaTeX"))
        self.b_tex.setObjectName("surfaceLatex")
        b_close = QtWidgets.QPushButton(T("Close"))
        for b in (self.b_fit, self.b_out, self.b_tex, b_close):
            b.setAutoDefault(b is self.b_fit)
            btn_row.addWidget(b)
        right.addLayout(btn_row)

        self._refresh_matrices()
        self.src_kind.currentIndexChanged.connect(self._source_changed)
        self.pick.changed.connect(self._data_changed)
        self.matrix_cb.currentIndexChanged.connect(self._data_changed)
        self.model_cb.currentIndexChanged.connect(self._model_changed)
        self.formula.textEdited.connect(self._formula_edited)
        self.b_fit.clicked.connect(self.fit)
        self.b_out.clicked.connect(self.output)
        self.b_tex.clicked.connect(self.latex)
        b_close.clicked.connect(self.close)

        # Default to matrix if no tables with >= 3 cols exist and a matrix exists
        if not any(len(t.names()) >= 3 for t in sp.tables()) and self.matrix_cb.count() > 0:
            self.src_kind.setCurrentIndex(1)
        self._source_changed()

    def _matrices(self):
        import __main__ as M
        return [w for w in M.app.windows() if w.inherits("Matrix")]

    def _refresh_matrices(self):
        self.matrix_cb.clear()
        for m in self._matrices():
            self.matrix_cb.addItem(m.name())

    def _source_changed(self, *_):
        is_mat = self.src_kind.currentData() == "matrix"
        self.table_widget.setVisible(not is_mat)
        self.matrix_cb.setVisible(is_mat)
        self.matrix_label.setVisible(is_mat)
        self._data_changed()

    def _load_data(self):
        if self.src_kind.currentData() == "matrix":
            name = self.matrix_cb.currentText()
            mat = next((m for m in self._matrices() if m.name() == name), None)
            if mat is None:
                raise ValueError(T("Choose a matrix."))
            nr, nc = mat.numRows(), mat.numCols()
            if nr < 2 or nc < 2:
                raise ValueError(T("Matrix must be at least 2x2."))
            xs = np.linspace(mat.xStart(), mat.xEnd(), nc)
            ys = np.linspace(mat.yStart(), mat.yEnd(), nr)
            X, Y = np.meshgrid(xs, ys)
            Z = np.array([[mat.cell(r + 1, c + 1) for c in range(nc)] for r in range(nr)], float)
            return X.ravel(), Y.ravel(), Z.ravel(), (nr, nc, xs, ys, Z)
        t = self.pick.table()
        if t is None or not self.pick.name("x") or not self.pick.name("y") or not self.pick.name("z"):
            raise ValueError(T("Choose X, Y, and Z columns."))
        x = sp.used_values(t, self.pick.name("x"))
        y = sp.used_values(t, self.pick.name("y"))
        z = sp.used_values(t, self.pick.name("z"))
        return x, y, z, None

    def _data_changed(self, *_):
        self.result = None
        self._fill_params()

    def _model_changed(self, *_):
        f = self.model_cb.currentData()
        if f:
            self.formula.setText(f)
        self.result = None
        self._fill_params()

    def _formula_edited(self, *_):
        i = self.model_cb.findData(self.formula.text())
        self.model_cb.blockSignals(True)
        self.model_cb.setCurrentIndex(i if i >= 0 else self.model_cb.findData(""))
        self.model_cb.blockSignals(False)
        self.result = None
        self._fill_params()

    def _fill_params(self):
        try:
            ex = pm.Expression(self.formula.text())
            names = [n for n in ex.names() if n not in ("x", "y")]
        except ValueError as e:
            self.msg.setText(str(e))
            self.b_fit.setEnabled(False)
            self._draw()
            return
        self.b_fit.setEnabled(True)
        self.msg.setText("")
        try:
            x, y, z, _ = self._load_data()
            starts = guess_surface(self.formula.text(), x, y, z)
        except Exception:
            starts = {}
        self.filling = True
        self.params.setRowCount(len(names))
        for r, n in enumerate(names):
            texts = [n, "%.6g" % starts.get(n, 1.0), "", "", "", ""]
            for c, s in enumerate(texts):
                it = QtWidgets.QTableWidgetItem(s)
                if c in (0, 5):
                    it.setFlags(Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsSelectable)
                elif c == 4:
                    it.setFlags(Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsUserCheckable)
                    it.setCheckState(Qt.CheckState.Unchecked)
                self.params.setItem(r, c, it)
        self.filling = False
        self._draw()

    def _read_params(self):
        out = []
        for r in range(self.params.rowCount()):
            cell = lambda c: self.params.item(r, c).text().strip().replace(",", ".") if self.params.item(r, c) else ""
            num = lambda s: float(s) if s else None
            p = {
                "name": cell(0),
                "value": num(cell(1)) if cell(1) else 1.0,
                "min": num(cell(2)),
                "max": num(cell(3)),
                "fixed": self.params.item(r, 4).checkState() == Qt.CheckState.Checked,
            }
            out.append(p)
        return out

    def fit(self):
        try:
            x, y, z, grid_info = self._load_data()
            r = pm.fit_surface_2d(self.formula.text(), x, y, z, self._read_params())
        except (ValueError, np.linalg.LinAlgError) as e:
            self.result = None
            self.msg.setText(str(e))
            self._draw()
            return
        self.result = (r, grid_info)
        self.filling = True
        for row in range(self.params.rowCount()):
            v, e = r.values[row], r.errors[row]
            self.params.item(row, 5).setText(" ± ".join(t for t in pm.format_error(v, e) if t))
        self.filling = False
        self.msg.setText("χ²/dof = %.4g / %d = %.4g     R² = %.6f" % (
            r.chi2, r.dof, r.chi2 / r.dof if r.dof else float("nan"), r.r2))
        self._draw()

    def _draw(self):
        self.b_out.setEnabled(self.result is not None)
        self.b_tex.setEnabled(self.result is not None)
        try:
            x, y, z, grid_info = self._load_data()
        except ValueError as e:
            self.preview.set_grids(None, text=str(e))
            return
        if self.result is not None:
            r, gi = self.result
            if gi is not None:
                nr, nc, xs, ys, Z = gi
                X, Y = np.meshgrid(xs, ys)
                M = r.predict(X, Y)
                self.preview.set_grids(Z, M, Z - M)
            else:
                dg = _to_grid(r.x, r.y, r.z)
                mg = _to_grid(r.x, r.y, r.predicted)
                rg = _to_grid(r.x, r.y, r.residuals)
                self.preview.set_grids(dg, mg, rg)
        else:
            dg = grid_info[4] if grid_info is not None else _to_grid(x, y, z)
            self.preview.set_grids(dg)

    def latex(self):
        if self.result is None:
            return
        r, _ = self.result
        QtWidgets.QApplication.clipboard().setText(pm.latex_table(r, "z = " + self.formula.text()))
        self.msg.setText(T("The LaTeX table is in the clipboard."))

    def output(self):
        if self.result is None:
            return
        import __main__ as M
        r, gi = self.result
        pt = M.newTable("SurfaceFitParams", 3, len(r.names))
        pt.setNames(["parameter", "value", "error"])
        pt.column(0).setColumnMode("Text")
        for i, n in enumerate(r.names):
            pt.column(0).setTextAt(i, n)
        pt.setCol(2, r.values)
        pt.setCol(3, r.errors)
        if gi is not None:
            nr, nc, xs, ys, Z = gi
            X, Y = np.meshgrid(xs, ys)
            Mf = r.predict(X, Y)
            mat = M.newMatrix("SurfaceFit", nr, nc)
            mat.setCoordinates(float(xs[0]), float(xs[-1]), float(ys[0]), float(ys[-1]))
            for ri in range(nr):
                for ci in range(nc):
                    mat.setCell(ri + 1, ci + 1, float(Mf[ri, ci]))
            self.msg.setText(T("Created table %s and matrix %s.") % (pt.name(), mat.name()))
        else:
            dt = M.newTable("SurfaceFitData", 5, len(r.x))
            dt.setNames(["x", "y", "z", "fit", "residual"])
            dt.setArray(np.column_stack([r.x, r.y, r.z, r.predicted, r.residuals]))
            self.msg.setText(T("Created tables %s and %s.") % (pt.name(), dt.name()))


def show_surface_fit():
    return ui.show_once("surface_fit", lambda: SurfaceFitDialog(sp.main_window()))

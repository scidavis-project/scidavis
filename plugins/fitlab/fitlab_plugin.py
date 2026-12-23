"""Fit workbench: data sets, function and parameters on the left, live plot with residuals on the right."""
import numpy as np
from PyQt6 import QtCore, QtWidgets

import scidavisPluginMath as pm
import scidavisPluginUi as ui
import scidavisPlugins as sp

Qt = QtCore.Qt
T = lambda en, uk, ru: sp.tr({"en": en, "uk": uk, "ru": ru})
MODELS = [
    (("Line", "Пряма", "Прямая"), "a + b*x"),
    (("Parabola", "Парабола", "Парабола"), "a + b*x + c*x^2"),
    (("Exponential decay", "Експоненційний спад", "Экспоненциальный спад"), "y0 + A*exp(-x/t)"),
    (("Saturation", "Насичення", "Насыщение"), "A*(1 - exp(-x/t))"),
    (("Power law", "Степенева", "Степенная"), "A*x^n"),
    (("Gauss", "Гаусс", "Гаусс"), "y0 + A*exp(-(x - xc)^2/(2*w^2))"),
    (("Lorentz", "Лоренц", "Лоренц"), "y0 + A/(1 + ((x - xc)/w)^2)"),
    (("Damped oscillation", "Затухаючі коливання", "Затухающие колебания"), "y0 + A*exp(-x/t)*sin(2*pi*f*x + phi)"),
    (("Michaelis-Menten", "Міхаеліса — Ментен", "Михаэлиса — Ментен"), "V*x/(K + x)"),
]


def guess(formula, sets):
    """Start values for the ready functions from the first data set; 1 for anything else."""
    x, y = sets[0][:2]
    m = np.isfinite(x) & np.isfinite(y)
    x, y = x[m], y[m]
    if len(x) < 2:
        return {}
    o = np.argsort(x)
    x, y = x[o], y[o]
    span, k = float(np.ptp(x)) or 1.0, int(np.argmax(np.abs(y - np.median(y))))
    half = np.abs(y - y[0]) > abs(y[-1] - y[0]) * 0.63
    t = float(x[np.argmax(half)] - x[0]) if half.any() else span / 3
    t = t or span / 3
    if formula == MODELS[0][1] or formula == MODELS[1][1]:
        b, a = np.polyfit(x, y, 1)
        return {"a": a, "b": b, "c": 0.0}
    if formula == MODELS[2][1]:
        return {"y0": y[-1], "A": y[0] - y[-1], "t": t}
    if formula == MODELS[3][1]:
        return {"A": y[-1], "t": t}
    if formula == MODELS[4][1]:
        p = (x > 0) & (y > 0)
        if p.sum() > 1:
            n, a = np.polyfit(np.log(x[p]), np.log(y[p]), 1)
            return {"A": np.exp(a), "n": n}
    if formula in (MODELS[5][1], MODELS[6][1]):
        base = float(np.median(np.r_[y[:max(1, len(y) // 10)], y[-max(1, len(y) // 10):]]))
        high = np.abs(y - base) > abs(y[k] - base) / 2
        return {"y0": base, "A": y[k] - base, "xc": x[k], "w": max(float(np.ptp(x[high])) / 2.35, span / 100)}
    if formula == MODELS[7][1]:
        c = y - y.mean()
        grid = np.linspace(x[0], x[-1], max(64, len(x)))
        sp_ = np.abs(np.fft.rfft(np.interp(grid, x, c), 8 * len(grid)))
        f = float(np.fft.rfftfreq(8 * len(grid), grid[1] - grid[0])[1 + np.argmax(sp_[1:])])
        env = [np.max(np.abs(h)) for h in np.array_split(c, 2)]
        tau = span / 2 / np.log(env[0] / env[1]) if env[0] > env[1] > 0 else span * 2
        s, co = np.sin(2 * np.pi * f * x) * np.exp(-x / tau), np.cos(2 * np.pi * f * x) * np.exp(-x / tau)
        (a, b), *_ = np.linalg.lstsq(np.column_stack([s, co]), c, rcond=None)
        return {"y0": y.mean(), "A": float(np.hypot(a, b)), "t": tau, "f": f, "phi": float(np.arctan2(b, a))}
    if formula == MODELS[8][1]:
        return {"V": y.max() * 1.2, "K": float(np.median(x))}
    return {}


class FitDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle(T("Fit workbench", "Майстерня підгонки", "Мастерская подгонки"))
        self.resize(1080, 680)
        self.sets, self.result, self.values = [], None, {}
        self.filling = False
        lay = QtWidgets.QHBoxLayout(self)
        left = QtWidgets.QVBoxLayout()
        lay.addLayout(left, 2)

        box = QtWidgets.QGroupBox(T("Data", "Дані", "Данные"))
        form = QtWidgets.QFormLayout(box)
        self.pick = ui.ColumnPicker(form, [("x", "X", 0), ("y", "Y", 1), ("err", T("Errors of Y", "Похибки Y", "Погрешности Y"), None)], self)
        row = QtWidgets.QHBoxLayout()
        self.b_add = QtWidgets.QPushButton(T("&Add one more data set", "&Додати ще один набір", "&Добавить ещё один набор"))
        self.b_add.setObjectName("add")
        self.b_del = QtWidgets.QPushButton(T("Clear the list", "Очистити список", "Очистить список"))
        row.addWidget(self.b_add)
        row.addWidget(self.b_del)
        form.addRow(row)
        self.list = QtWidgets.QLabel()
        self.list.setWordWrap(True)
        form.addRow(self.list)
        left.addWidget(box)

        box = QtWidgets.QGroupBox(T("Function", "Функція", "Функция"))
        form = QtWidgets.QFormLayout(box)
        self.model = QtWidgets.QComboBox()
        self.model.setObjectName("model")
        for names, f in MODELS:
            self.model.addItem(T(*names), f)
        self.model.addItem(T("Own formula", "Власна формула", "Своя формула"), "")
        self.formula = QtWidgets.QLineEdit(MODELS[0][1])
        self.formula.setObjectName("formula")
        form.addRow(self.model)
        form.addRow("y(x) =", self.formula)
        left.addWidget(box)

        self.params = QtWidgets.QTableWidget(0, 7)
        self.params.setObjectName("params")
        self.params.setHorizontalHeaderLabels([
            T("Parameter", "Параметр", "Параметр"), T("Start", "Початок", "Начало"), T("Min", "Мін.", "Мин."),
            T("Max", "Макс.", "Макс."), T("Fixed", "Сталий", "Фикс."), T("Shared", "Спільний", "Общий"),
            T("Result", "Результат", "Результат")])
        h = self.params.horizontalHeader()
        h.setSectionResizeMode(QtWidgets.QHeaderView.ResizeMode.ResizeToContents)
        h.setSectionResizeMode(6, QtWidgets.QHeaderView.ResizeMode.Stretch)
        self.params.verticalHeader().hide()
        left.addWidget(self.params, 1)
        self.scale = QtWidgets.QCheckBox(T("Scale the errors of the parameters by √(χ²/dof)", "Множити похибки параметрів на √(χ²/dof)",
                                           "Умножать погрешности параметров на √(χ²/dof)"))
        self.scale.setToolTip(T("Always done when Y has no errors", "Завжди робиться, якщо Y не має похибок",
                                "Всегда делается, если у Y нет погрешностей"))
        left.addWidget(self.scale)
        self.msg = QtWidgets.QLabel()
        self.msg.setObjectName("message")
        self.msg.setWordWrap(True)
        self.msg.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        left.addWidget(self.msg)

        right = QtWidgets.QVBoxLayout()
        lay.addLayout(right, 3)
        self.view = ui.PlotView()
        right.addWidget(self.view, 1)
        row = QtWidgets.QHBoxLayout()
        right.addLayout(row)
        self.band = QtWidgets.QComboBox()
        self.band.setObjectName("band")
        for k, n in (("", T("No band", "Без смуги", "Без полосы")), ("conf", T("95% confidence band", "Смуга довіри 95%", "Полоса доверия 95%")),
                     ("pred", T("95% prediction band", "Смуга передбачення 95%", "Полоса предсказания 95%"))):
            self.band.addItem(n, k)
        self.band.setCurrentIndex(1)
        row.addWidget(self.band)
        row.addStretch()
        self.b_fit = QtWidgets.QPushButton(T("&Fit", "&Підігнати", "&Подогнать"))
        self.b_fit.setObjectName("fit")
        self.b_fit.setDefault(True)
        self.b_out = QtWidgets.QPushButton(T("To tables and graph", "У таблиці й графік", "В таблицы и график"))
        self.b_out.setObjectName("output")
        self.b_tex = QtWidgets.QPushButton(T("Copy LaTeX", "Копіювати LaTeX", "Копировать LaTeX"))
        self.b_tex.setObjectName("latex")
        b_close = QtWidgets.QPushButton(T("Close", "Закрити", "Закрыть"))
        for b in (self.b_fit, self.b_out, self.b_tex, b_close):
            b.setAutoDefault(b is self.b_fit)
            row.addWidget(b)

        self.b_add.clicked.connect(self.add_set)
        self.b_del.clicked.connect(self.clear_sets)
        self.pick.changed.connect(self.data_changed)
        self.model.currentIndexChanged.connect(self.model_changed)
        self.formula.textEdited.connect(self.formula_edited)
        self.params.itemChanged.connect(self.param_changed)
        self.scale.toggled.connect(self.refit)
        self.band.currentIndexChanged.connect(self.draw)
        self.b_fit.clicked.connect(self.fit)
        self.b_out.clicked.connect(self.output)
        self.b_tex.clicked.connect(self.latex)
        b_close.clicked.connect(self.close)
        self.fill_params()

    # ---- data sets
    def current(self):
        return (self.pick.cb_table.currentText(), self.pick.name("x"), self.pick.name("y"), self.pick.name("err"))

    def chosen(self):
        return self.sets or ([self.current()] if self.pick.table() is not None and self.pick.name("y") else [])

    def add_set(self):
        s = self.current()
        if s[0] and s not in self.sets:
            self.sets.append(s)
        self.data_changed()

    def clear_sets(self):
        self.sets = []
        self.data_changed()

    def data(self):
        out = []
        for t, x, y, e in self.chosen():
            tb = sp.table(t)
            if tb is None:
                raise ValueError(T("There is no table %s.", "Немає таблиці %s.", "Нет таблицы %s.") % t)
            out.append((sp.column_values(tb, x), sp.column_values(tb, y), sp.column_values(tb, e) if e else None))
        if not out:
            raise ValueError(T("Choose the data.", "Оберіть дані.", "Выберите данные."))
        return out

    def data_changed(self, *_):
        self.list.setText("\n".join("%d. %s: %s(%s)%s" % (i + 1, t, y, x, " ± " + e if e else "")
                                    for i, (t, x, y, e) in enumerate(self.sets)) or
                          T("One data set: the columns chosen above.", "Один набір: стовпці, вибрані вище.",
                            "Один набор: столбцы, выбранные выше."))
        self.values = {}
        self.fill_params()

    # ---- function and parameters
    def model_changed(self, *_):
        f = self.model.currentData()
        if f:
            self.formula.setText(f)
            self.values = {}
        self.fill_params()

    def formula_edited(self, *_):
        i = self.model.findData(self.formula.text())
        self.model.blockSignals(True)
        self.model.setCurrentIndex(i if i >= 0 else self.model.count() - 1)
        self.model.blockSignals(False)
        self.fill_params()

    def fill_params(self):
        self.result = None
        try:
            names = [n for n in pm.Expression(self.formula.text()).names() if n != "x"]
        except ValueError as e:
            self.msg.setText(str(e))
            self.b_fit.setEnabled(False)
            return
        self.b_fit.setEnabled(True)
        self.msg.setText("")
        try:
            start = guess(self.formula.text(), self.data())
        except (ValueError, np.linalg.LinAlgError):
            start = {}
        old = {p["name"]: p for p in self.read_params(strict=False)}
        self.filling = True
        self.params.setRowCount(len(names))
        for r, n in enumerate(names):
            o = old.get(n, {})
            v = self.values.get(n, start.get(n, 1.0))
            texts = [n, "%.6g" % v, "" if o.get("min") is None else "%g" % o["min"], "" if o.get("max") is None else "%g" % o["max"], "", "", ""]
            for c, s in enumerate(texts):
                it = QtWidgets.QTableWidgetItem(s)
                if c in (0, 6):
                    it.setFlags(Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsSelectable)
                elif c in (4, 5):
                    it.setFlags(Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsUserCheckable)
                    it.setCheckState(Qt.CheckState.Checked if o.get("fixed" if c == 4 else "shared") else Qt.CheckState.Unchecked)
                self.params.setItem(r, c, it)
        self.params.setColumnHidden(5, len(self.chosen()) < 2)
        self.filling = False
        self.draw()

    def param_changed(self, it):
        if self.filling or it.column() == 6:
            return
        if it.column() == 1:
            try:
                self.values[self.params.item(it.row(), 0).text()] = float(it.text().replace(",", "."))
            except ValueError:
                pass
        self.result = None
        self.draw()

    def read_params(self, strict=True):
        out = []
        for r in range(self.params.rowCount()):
            cell = lambda c: self.params.item(r, c).text().strip().replace(",", ".") if self.params.item(r, c) else ""
            try:
                num = lambda s: float(s) if s else None
                p = {"name": cell(0), "value": num(cell(1)), "min": num(cell(2)), "max": num(cell(3))}
            except ValueError:
                if strict:
                    raise ValueError(T("Parameter %s: a number is expected.", "Параметр %s: потрібне число.",
                                       "Параметр %s: нужно число.") % cell(0)) from None
                continue
            if p["value"] is None:
                p["value"] = 1.0
            p["fixed"] = self.params.item(r, 4).checkState() == Qt.CheckState.Checked
            p["shared"] = self.params.item(r, 5).checkState() == Qt.CheckState.Checked
            out.append(p)
        return out

    # ---- fit
    def fit(self):
        QtWidgets.QApplication.setOverrideCursor(Qt.CursorShape.WaitCursor)
        try:
            r = pm.fit_models(self.formula.text(), self.data(), self.read_params(), True if self.scale.isChecked() else None)
        except (ValueError, np.linalg.LinAlgError) as e:
            self.result = None
            self.msg.setText(str(e))
            self.draw()
            return
        finally:
            QtWidgets.QApplication.restoreOverrideCursor()
        self.result = r
        self.filling = True
        for row in range(self.params.rowCount()):
            n = self.params.item(row, 0).text()
            seen, parts = [], []
            for ix in r.index:
                j = ix[n]
                if j not in seen:
                    seen.append(j)
                    parts.append(" ± ".join(t for t in pm.format_error(r.values[j], r.errors[j]) if t))
            self.params.item(row, 6).setText(";  ".join(parts))
        self.filling = False
        text = "χ²/dof = %.4g / %d = %.4g     R² = %.6f" % (r.chi2, r.dof, r.chi2 / r.dof if r.dof else float("nan"), r.r2)
        if r.weighted and r.dof > 0:
            from scipy import stats
            text += "     p = %.3g" % stats.chi2.sf(r.chi2, r.dof)
        if not r.converged or r.singular:
            text += T("\nNot reliable: the data does not determine all parameters. Fix some of them or change the start values.",
                      "\nНенадійно: дані не визначають усіх параметрів. Зафіксуйте частину або змініть початкові значення.",
                      "\nНенадёжно: данные не определяют всех параметров. Зафиксируйте часть или измените начальные значения.")
        self.msg.setText(text)
        self.draw()

    def refit(self, *_):
        if self.result is not None:
            self.fit()

    def half_width(self, i, xx):
        """(y, half width of the chosen band) of data set i"""
        r = self.result
        y, s = r.band(i, xx)
        if self.band.currentData() == "pred":
            err = r.sets[i][2]
            noise = float(np.median(err)) ** 2 * (r.chi2 / r.dof if r.scaled and r.dof else 1.0) if r.dof else np.nan
            s = np.sqrt(s ** 2 + noise)
        return y, s * r.t_factor()

    def draw(self, *_):
        self.b_out.setEnabled(self.result is not None)
        self.b_tex.setEnabled(self.result is not None)
        try:
            data = self.data()
        except ValueError as e:
            self.view.set_panels([], str(e))
            return
        r, series, res = self.result, [], []
        for i, (x, y, e) in enumerate(data):
            c = ui.COLORS[i % len(ui.COLORS)]
            name = self.chosen()[i][2]
            series.append({"x": x, "y": y, "kind": "o", "err": e, "color": c, "label": name if len(data) > 1 else ""})
            ok = np.isfinite(x)
            if not ok.any():
                continue
            xx = np.linspace(x[ok].min(), x[ok].max(), 600)
            if r is not None:
                if self.band.currentData() and not r.singular:
                    yy, w = self.half_width(i, xx)
                    if np.isfinite(w).all():
                        series.append({"x": xx, "y": yy - w, "y2": yy + w, "kind": "band", "color": c})
                series.append({"x": xx, "y": r.predict(i, xx), "kind": "-", "color": c if len(data) > 1 else "#d62728"})
                res.append({"x": r.sets[i][0], "y": r.residuals[i], "kind": "o", "color": c,
                            "err": r.sets[i][2] if r.weighted else None})
            else:
                try:      # the curve for the start values
                    p = {q["name"]: q["value"] for q in self.read_params()}
                    yy = np.broadcast_to(pm.Expression(self.formula.text())(x=xx, **p), xx.shape)
                    lo, hi = np.nanmin(y), np.nanmax(y)
                    d = (hi - lo) or 1.0
                    yy = np.where((yy > lo - d) & (yy < hi + d), yy, np.nan)   # a bad start must not squeeze the data
                    series.append({"x": xx, "y": yy, "kind": "-", "color": "#999999"})
                except (ValueError, KeyError):
                    pass
        panels = [{"series": series, "weight": 3}]
        if res:
            lo = min(float(s["x"].min()) for s in res)
            hi = max(float(s["x"].max()) for s in res)
            res.append({"x": np.array([lo, hi]), "y": np.zeros(2), "kind": "-", "color": "#999999"})
            panels.append({"series": res, "weight": 1, "label": T("residuals", "залишки", "остатки")})
        self.view.set_panels(panels)

    def latex(self):
        QtWidgets.QApplication.clipboard().setText(pm.latex_table(self.result, "y = " + self.formula.text()))
        self.msg.setText(T("The LaTeX table is in the clipboard.", "Таблиця LaTeX у буфері обміну.", "Таблица LaTeX в буфере обмена."))

    def output(self):
        import __main__ as M
        r = self.result
        t = M.newTable("FitParameters", 3, len(r.names))
        t.setNames(["parameter", "value", "error"])
        t.column(0).setColumnMode("Text")
        for i, n in enumerate(r.names):
            t.column(0).setTextAt(i, n)
        t.setCol(2, r.values)
        t.setCol(3, r.errors)
        graph = None
        for i, (x, y, e) in enumerate(r.sets):
            band = bool(self.band.currentData()) and not r.singular
            xx = np.linspace(x.min(), x.max(), 300)
            yy, w = self.half_width(i, xx) if band else (r.predict(i, xx), None)
            c = M.newTable("FitCurve", 4 if band else 2, len(xx))
            c.setNames(["x", "fit"] + (["lower", "upper"] if band else []))
            c.setArray(np.column_stack([xx, yy] + ([yy - w, yy + w] if band else [])))
            d = M.newTable("FitData", 3 + (e is not None and r.weighted), len(x))
            d.setNames(["x", "data", "residual"] + (["error"] if r.weighted else []))
            d.setArray(np.column_stack([x, y, r.residuals[i]] + ([e] if r.weighted else [])))
            if graph is None:
                graph = M.plot(d, "data", 2)
            else:
                graph.activeLayer().insertCurve(d, "data", 2)
            for name in c.names()[1:]:
                graph.activeLayer().insertCurve(c, name, 0)
        layer = graph.activeLayer()
        layer.setXTitle(self.chosen()[0][1])
        layer.setYTitle(self.chosen()[0][2])
        layer.replot()
        self.msg.setText(T("The table %s, the curves and a graph are created.", "Створено таблицю %s, криві й графік.",
                           "Созданы таблица %s, кривые и график.") % t.name())


def show():
    return ui.show_once("fitlab", lambda: FitDialog(sp.main_window()))

"""Dialogs that do something with a curve or a layer: opened from the menu, filled, the button pressed, the result compared."""
import math, os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *
from dialog_fields import *

N = 64


def graph(f, name="D"):
    t = M.newTable(name, 2, N)
    for i in range(N):
        t.setCell(1, i + 1, i / 10)
        t.setCell(2, i + 1, f(i / 10))
    g = M.plot(t, "2", 1)
    g.show()
    g.setFocus()
    QtTest.QTest.qWait(60)
    return t, g


def names():
    return {w.name() for w in M.app.windows()}


def fill(d, kind, n, v):
    w = [w for _, w in fields(d) if type(w) is kind][n]
    if isinstance(w, W.QLineEdit):
        w.setText(v)
    elif isinstance(w, W.QComboBox):
        w.setCurrentIndex(v)
        w.activated.emit(v)
    else:
        w.setValue(v)


def press(text, *what):
    def work(d):
        for w in what:
            fill(d, *w)
        button(d, text).click()
        QtTest.QTest.qWait(30)
    return work


def run(slot, text, *what):
    """New windows and new curves of the active graph after the button is pressed."""
    g = [w for w in M.app.windows() if w.metaObject().className() == "MultiLayer"][-1]
    g.setFocus()
    before, curves = names(), list(g.activeLayer().curveNames())
    messages.clear()
    with_dialog(lambda: call(slot), press(text, *what))
    added = [c for c in g.activeLayer().curveNames() if c not in curves]
    global last
    last = [g.activeLayer().curve(c) for c in added]
    return names() - before, added


last = []           # the curves added by the last dialog


def points():
    return [(last[0].x(i), last[0].y(i)) for i in range(last[0].dataSize())] if last and last[0] else []


def result(new):
    """The table a dialog has made, also a hidden one."""
    for n in new:
        t = M.app.table(n)
        if t is not None:
            return [[c for c in column(t, k + 1)] for k in range(t.numCols())]
    return []


def log_text():
    return M.app.resultsLog() if hasattr(M.app, "resultsLog") else ""


def tests():
    @case
    def polynomial_fit():
        graph(lambda x: 1 + 2 * x + 3 * x * x, "Pol")
        new, curves = run("showFitPolynomDialog", "Fit", (W.QSpinBox, 0, 2))
        check("polynomial fit: a curve is added", len(curves) == 1, (new, curves, messages))
        p = points()
        check("polynomial fit: the curve is the parabola", p and all(abs(y - (1 + 2 * x + 3 * x * x)) < 1e-6 * (1 + abs(y)) for x, y in p), p[:3])

    @case
    def interpolation():
        graph(math.sin, "Int")
        new, curves = run("showInterpolationDialog", "Make", (W.QComboBox, 1, 1))
        r = result(new)
        check("interpolation: a curve is added", len(curves) == 1, (new, curves, messages))
        check("interpolation: a cubic spline goes along the sine", r and max(abs(y - math.sin(x)) for x, y in zip(r[0], r[1])) < 1e-3, r and (r[0][:3], r[1][:3]))

    @case
    def integration():
        graph(lambda x: 2 * x, "Itg")
        box = M.app.findChildren(W.QTextEdit)
        run("showIntegrationDialog", "Integrate")
        text = "\n".join(b.toPlainText() for b in box)
        check("integration: the area under 2x from 0 to 6.3 is written", "39.69" in text or "3.969" in text, text[-300:])

    @case
    def smoothing():
        for slot in ("showSmoothSavGolDialog", "showSmoothFFTDialog", "showSmoothAverageDialog"):
            graph(lambda x: math.sin(x) + .2 * (-1) ** round(x * 10), slot[10:14])
            new, curves = run(slot, "Smooth")
            r = result(new)
            check(slot + ": a curve is added", len(curves) == 1, (new, curves, messages))
            check(slot + ": the noise is smaller", r and sum(abs(y - math.sin(x)) for x, y in list(zip(r[0], r[1]))[8:-8]) / (len(r[0]) - 16) < 0.15, r and r[1][:5])

    @case
    def filters():
        for slot, what in (("lowPassFilterDialog", ((W.QLineEdit, 0, "0.5"),)), ("highPassFilterDialog", ((W.QLineEdit, 0, "0.5"),)),
                           ("bandPassFilterDialog", ((W.QLineEdit, 0, "0.5"), (W.QLineEdit, 1, "2"))),
                           ("bandBlockFilterDialog", ((W.QLineEdit, 0, "0.5"), (W.QLineEdit, 1, "2")))):
            # 1 and 6 whole periods in the 6.3 s
            graph(lambda x: math.sin(2 * math.pi * x / 6.3) + math.sin(2 * math.pi * 6 * x / 6.3), slot[:5])
            new, curves = run(slot, "Filter", *what)
            r = result(new)
            want = {"low": (1, 0), "hig": (0, 1), "bandPass": (0, 1), "bandBlock": (1, 0)}[slot[:3] if slot[0] in "lh" else slot[:8] if "Pass" in slot else slot[:9]]
            ok = r and max(abs(y - want[0] * math.sin(2 * math.pi * x / 6.3) - want[1] * math.sin(2 * math.pi * 6 * x / 6.3)) for x, y in zip(r[0], r[1])) < 0.06      # the data are resampled by straight lines
            check(slot + ": only the wanted frequencies are left", ok, (new, curves, messages, r and r[1][:4]))

    @case
    def fft():
        graph(lambda x: math.sin(2 * math.pi * 2.5 * x), "Fft")
        new, _ = run("showFFTDialog", "OK")
        tables = [r for r in [result({n}) for n in new] if r]
        check("FFT: a table and a graph are made", len(new) == 2 and len(tables) == 1, (new, messages))
        r = tables[0]
        top = max(range(len(r[0])), key=lambda i: r[-2][i] or 0)
        near("FFT: the peak is at 2.5 Hz", abs(r[0][top]), 2.5, 1e-6)

    @case
    def function():
        t, g = graph(math.sin, "Fun")
        with_dialog(lambda: call("addFunctionCurve"), lambda d: (d.findChildren(W.QTextEdit)[0].setPlainText("x^2") if d.findChildren(W.QTextEdit) else fill(d, W.QLineEdit, 0, "x^2"),
                                                                  button(d, "Ok").click()))
        check("a function is added to the graph", len(g.activeLayer().curveNames()) == 2, (g.activeLayer().curveNames(), messages))

    @case
    def edit_a_function():
        t, g = graph(math.sin, "Par")
        g.activeLayer().insertParametricCurve("cos(m)", "sin(m)")
        from PyQt6 import QtGui                     # the menu of a curve tells the command which one
        [a for a in M.app.findChildren(QtGui.QAction) if a.text() == "&Edit Function..."][0].setData(2)
        g.setFocus()
        shown = with_dialog(lambda: call("showFunctionDialog"), lambda d: [w.currentText() for w in d.findChildren(W.QComboBox) if w.isEditable()])
        check("Edit function: both formulas of the curve are shown", "cos(m)" in shown and "sin(m)" in shown, shown)

    @case
    def arrange_layers():
        t, g = graph(math.sin, "Lay")
        for _ in range(3):
            g.addLayer()
            g.activeLayer().insertCurve(t, "Lay_2", 1)

        def set_grid(d):
            fit = [w for _, w in fields(d) if isinstance(w, W.QCheckBox)]
            for b in fit:
                b.setChecked(False)
            s = {n: w for n, w in fields(d)}
            [w for n, w in s.items() if "Columns" in n][0].setValue(2)
            [w for n, w in s.items() if "Rows" in n][0].setValue(2)
            button(d, "OK").click()
        g.setFocus()
        with_dialog(lambda: call("showLayerDialog"), set_grid)
        QtTest.QTest.qWait(50)
        r = [w.geometry() for w in g.layers()]
        check("Arrange layers: two columns, two rows", len({q.x() // 40 for q in r}) == 2 and len({q.y() // 40 for q in r}) == 2, [q.getRect() for q in r])
        check("Arrange layers: they do not lie on each other", all(not a.intersects(b) for i, a in enumerate(r) for b in r[:i]), [q.getRect() for q in r])

    @case
    def add_and_remove_curves():
        t, g = graph(math.sin, "Cur")
        M.newTable("Other", 2, 5)
        for i in range(5):
            M.app.table("Other").setCell(1, i + 1, i)
            M.app.table("Other").setCell(2, i + 1, i)
        g.setFocus()

        def work(d):
            have, shown = d.findChildren(W.QListWidget)
            for i in range(have.count()):
                if have.item(i).text() == "Other_2":
                    have.setCurrentRow(i)
            arrows = [b for b in d.findChildren(W.QPushButton) if not b.text()]
            arrows[0].click()
            added = list(g.activeLayer().curveNames())
            shown.setCurrentRow(0)
            arrows[1].click()
            button(d, "OK").click()
            return added, list(g.activeLayer().curveNames())
        added, left = with_dialog(lambda: call("showCurvesDialog"), work)
        check("Add/Remove curves: added", added == ["Cur_2", "Other_2"], added)
        check("Add/Remove curves: removed", left == ["Other_2"], left)

    @case
    def curve_range():
        t, g = graph(math.sin, "Ran")
        from PyQt6 import QtGui                     # the menu of a curve tells the command which one
        [a for a in M.app.findChildren(QtGui.QAction) if a.text() == "Edit &Range..."][0].setData(1)
        with_dialog(lambda: call("showCurveRangeDialog"), press("OK", (W.QSpinBox, 0, 5), (W.QSpinBox, 1, 10)))
        c = g.activeLayer().curve(0)
        check("Edit range: only these rows are drawn", c.dataSize() == 6, c.dataSize())

    @case
    def titles():
        t, g = graph(math.sin, "Tit")
        for slot, get in (("showXAxisTitleDialog", lambda: g.activeLayer().axisTitle(2)), ("showYAxisTitleDialog", lambda: g.activeLayer().axisTitle(0))):
            with_dialog(lambda: call(slot), lambda d: (d.findChildren(W.QTextEdit)[0].setPlainText("new title"), button(d, "OK").click()))
            check(slot + ": the title is changed", get() == "new title", get())


start(tests, "muParser")

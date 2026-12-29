"""Rows left out of graphs, fits and statistics: Table > Filter rows, excluded cells and points, Undo, the project file."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from context_menu import Q, menu, right_click
import numpy as np

NAN = float("nan")


def out(t, c=None):
    """Numbers of the excluded rows, from 1"""
    return [int(i) + 1 for i in np.nonzero(t.excluded(c))[0]]


def points(g, i=0):
    c = g.activeLayer().curve(i)
    return [(round(c.x(k), 9), round(c.y(k), 9)) for k in range(c.dataSize())]


def at_point(w, x, y):
    """The right click on a point of the canvas; both axes are from 0 to 10"""
    l = w.activeLayer()
    c = l.canvas()
    a = c.contentsRect()
    p = QtCore.QPoint(a.left() + round(x / 10 * (a.width() - 1)), a.top() + round((1 - y / 10) * (a.height() - 1)))
    return lambda: right_click(l, c.mapTo(l, p))


def fill(d, lines, any=False, keep=False):
    """Types the conditions [(column, operator, value[, value2])] into the dialog"""
    f = lambda name: [w for w in d.findChildren(W.QComboBox, name) if w.isVisibleTo(d)]
    while len(f("column")) < len(lines):
        d.findChild(W.QPushButton, "add").click()
        W.QApplication.processEvents()
    while len(f("column")) > len(lines):
        f("column")[-1].parentWidget().findChild(W.QPushButton, "remove").click()
        W.QApplication.processEvents()
    for i, (col, op, *vals) in enumerate(lines):
        f("column")[i].setCurrentText(col)
        f("op")[i].setCurrentText(op)
        assert f("op")[i].currentText() == op, (op, f("op")[i].currentText())
        rows = [w for w in d.findChildren(W.QComboBox, "value") if w.parentWidget() is f("column")[i].parentWidget()]
        if vals:
            rows[0].setEditText(vals[0])
        if len(vals) > 1:
            rows[0].parentWidget().findChild(W.QComboBox, "value2").setEditText(vals[1])
    d.findChild(W.QComboBox, "any").setCurrentIndex(int(any))
    d.findChild(W.QCheckBox, "keepExcluded").setChecked(keep)


def filter_rows(t, lines, press="apply", **more):
    """Table > Filter Rows; the text below the conditions"""
    def work(d):
        fill(d, lines, **more)
        text = d.findChild(W.QLabel, "count").text()
        b = d.findChild(W.QPushButton, press)
        got.append((text, b.isEnabled()))
        b.click() if b.isEnabled() else d.reject()
    got = []
    command(t, "Filter Rows...", work)
    return got[0]


def data(name):
    return table(name, [1, 2, 3, 4, 5, 6], [10, 20, 30, 40, 50, 60], ["A", "B", "A", "B", "a", None])


def actions_of(t):
    return [x for o in (view(t), view(t).parent(), t) for x in o.actions()]


def saved_and_opened(p):
    """The windows of the project file, appended to this project"""
    M.rootFolder().save(p)
    return new_windows(lambda: M.app.appendProject(p))


def tests():
    @case
    def conditions():
        t = data("C1")
        t.setNames(["x", "y", "g"])
        for name, lines, more, want in (
                ("greater", [("x", ">", "3")], {}, [1, 2, 3]),
                ("less or equal", [("x", "≤", "2")], {}, [3, 4, 5, 6]),
                ("between, both ends", [("x", "between", "2", "4")], {}, [1, 5, 6]),
                ("two conditions", [("x", ">", "1"), ("g", "=", "A")], {}, [1, 2, 4, 5, 6]),
                ("one of two conditions", [("x", ">", "5"), ("g", "=", "B")], {"any": True}, [1, 3, 5]),
                ("a text is there", [("g", "contains", "A")], {}, None),
                ("empty", [("g", "is empty")], {}, [1, 2, 3, 4, 5]),
                ("not empty", [("g", "is not empty")], {}, [6])):
            text, ok = filter_rows(t, lines, **more)
            got = out(t)
            if want is None:
                check(name, 1 not in got and 3 not in got and 2 in got and 4 in got, got)
            else:
                check(name, ok and got == want, (got, text))
                check(name + ": the number of rows", text == "%d of 6 rows stay" % (6 - len(want)), text)
        seen = []
        command(t, "Filter Rows...", lambda d: (fill(d, [("x", ">", "1")]), Q.qWait(20), seen.append(d.findChild(W.QPushButton, "apply").isDefault()),
                                                Q.keyClick(d.findChildren(W.QComboBox, "value")[0].lineEdit(), QtCore.Qt.Key.Key_Return)))
        check("Enter filters", seen == [True] and out(t) == [1], (seen, out(t)))
        check("the values are still there", t.cell(2, 1) == 10 and t.numRows() == 6)

    @case
    def wrong_conditions():
        t = data("C2")
        t.setNames(["x", "y", "g"])
        for name, line, word in (("a word for a number", ("x", ">", "abc"), "not a number"), ("no value", ("x", ">", ""), "missing"), ("a comma", ("x", ">", "2,5"), "not a number")):
            text, ok = filter_rows(t, [line])
            check(name, not ok and word in text and out(t) == [], (text, ok))
        text, ok = filter_rows(t, [("x", ">", "2.5")])
        check("a decimal point", ok and out(t) == [1, 2], (text, out(t)))
        action = [a for a in actions_of(t) if a.text().replace("&", "") == "Filter Rows..."][0]
        f = []
        call("switchToLanguage", QtCore.Q_ARG(str, "uk"))
        for v in ("2.5", "2,5"):
            drive(action.trigger, lambda d: (d.findChildren(W.QComboBox, "value")[0].setEditText(v), f.append(d.findChild(W.QPushButton, "apply").isEnabled()), d.reject()))
        call("switchToLanguage", QtCore.Q_ARG(str, "en"))
        check("in Ukrainian too: a point is a number, a comma is not", f == [True, False], f)

    @case
    def undo_redo():
        t = data("U1")
        look = lambda t: (out(t), out(t, 1), t.cell(1, 1))
        before = look(t)
        filter_rows(t, [("1", ">", "2")])
        undone("filter", t, look, before)
        before = look(t)
        command(t, "Include All Data")
        check("Include All Data", out(t) == [], out(t))
        undone("include all", t, look, before)
        select(t, (2, 3), (2, 5))
        before = look(t), out(t, 2)
        command(t, "Exclude from Analysis")
        check("only the selected cells", out(t, 2) == [3, 5] and out(t, 1) == [], (out(t, 2), out(t, 1)))
        undone("exclude cells", t, lambda t: (look(t), out(t, 2)), before)
        command(t, "Include in Analysis")
        check("Include in Analysis", out(t, 2) == [], out(t, 2))

    @case
    def single_cells_stay():
        t = data("K1")
        t.exclude([2], 2)
        t.exclude([5])
        filter_rows(t, [("1", "<", "5")])
        check("a filter judges excluded rows anew, a single cell stays excluded", out(t) == [5, 6] and out(t, 2) == [2, 5, 6], (out(t), out(t, 2)))
        filter_rows(t, [("1", ">", "2")])
        check("another filter instead of the first", out(t) == [1, 2], out(t))
        filter_rows(t, [("1", "<", "6")], keep=True)
        check("keep out what is excluded", out(t) == [1, 2, 6], out(t))

    @case
    def graph_and_fit():
        n = 11
        x = [float(i) for i in range(n)]
        y = [2 * v + 1 for v in x]
        y[4], y[8] = 100.0, -50.0
        t = table("G1", x, y)
        g = M.app.plot(t, "2", 1)
        layer = g.activeLayer()
        check("all points", layer.curve(0).dataSize() == n)
        t.exclude([5, 9])
        check("the graph leaves the rows out", (4.0, 100.0) not in points(g) and layer.curve(0).dataSize() == n - 2, points(g))
        f = M.LinearFit(layer, "G1_2")
        f.fit()
        near("fit without them: intercept", f.results()[0], 1, 1e-9)
        near("fit without them: slope", f.results()[1], 2, 1e-9)
        t.include()
        check("they are back", layer.curve(0).dataSize() == n)
        call("undo")
        t.include()

    @case
    def everything_excluded():
        x = [1.0, 2, 3, 4]
        t = table("E1", x, [1.0, 4, 9, 16], [0.1, 0.2, 0.3, 0.4])
        g = M.app.plot(t, "2", 1)
        layer = g.activeLayer()
        layer.addErrorBars("E1_2", t, "3")
        n = len(layer.curves())
        t.exclude([True] * 4)
        Q.qWait(30)
        check("the curves stay without points", len(layer.curves()) == n and layer.curve(0).dataSize() == 0, (layer.curves(), n))
        layer.replot()
        t.include()
        check("the points come back", layer.curve(0).dataSize() == 4 and len(layer.curves()) == n, (layer.curves(), layer.curve(0).dataSize()))

    @case
    def other_graphs():
        v = [1.0, 2, 3, 4, 5, 100]
        t = table("O1", v, [1.0, 1, 1, 1, 1, 1], [2.0] * 6, [3.0] * 6)
        for style, name in ((13, "box"), (9, "histogram"), (3, "bars")):
            g = M.app.plot(t, "1" if style != 3 else "2", style)
            t.exclude([6])
            Q.qWait(10)
            check(name + ": a row less", len(g.activeLayer().curves()) == 1)
            t.exclude([True] * 6)
            Q.qWait(10)
            check(name + ": stays without rows", len(g.activeLayer().curves()) == 1, g.activeLayer().curves())
            g.activeLayer().replot()
            t.include()

    @case
    def statistics():
        t = table("S1", [1.0, 2, 3, 4, 1000])
        t.exclude([5])
        select(t, (1, 1, 1, 5))
        s = new_windows(lambda: call("showColStatistics"))[0]
        names = s.names()
        row = {n: s.text(k + 1, 1) for k, n in enumerate(names)}
        near("mean without the excluded row", float(row["Mean"]), 2.5)
        t.include()
        row = {n: s.text(k + 1, 1) for k, n in enumerate(names)}
        near("and with it", float(row["Mean"]), 202)

    @case
    def rows_and_columns_change():
        t = table("R1", [1.0, 2, 3, 4], [1.0, 2, 3, 4])
        t.exclude([2])
        t.setNumCols(3)
        check("a new column follows the excluded rows", out(t) == [2] and out(t, 3) == [2], out(t, 3))
        t.column(0).insertRows(0, 2)
        check("inserted rows move the excluded ones of the column", out(t, 1) == [4], out(t, 1))
        t.column(0).removeRows(0, 3)
        check("so do removed ones", out(t, 1) == [1], out(t, 1))

    @case
    def copy_of_rows():
        t = data("Q1")
        t.setNames(["x", "y", "g"])
        t.column(1).setUnit("V")
        t.column(0).setComment("time")
        before = {w.name() for w in M.app.windows()}
        filter_rows(t, [("g", "=", "B")], press="copy")
        new = [w for w in M.app.windows() if w.name() not in before]
        check("a new table", len(new) == 1, [w.name() for w in new])
        n = new[0]
        check("only these rows", cells(n) == [["2", "4"], ["20", "40"], ["B", "B"]], cells(n))
        check("names, units, comments", n.names() == ["x", "y", "g"] and n.column(1).unit() == "V" and n.column(0).comment() == "time")
        check("the first table is as it was", out(t) == [] and t.numRows() == 6)

    @case
    def project():
        t = data("P1")
        t.setNames(["x", "y", "g"])
        filter_rows(t, [("x", ">", "2"), ("g", "is not empty")])
        t.exclude([4], 2)
        p = tmpfile("filter.sciprj")
        new = [w for w in saved_and_opened(p) if w.metaObject().className() == "Table" and w.names() == ["x", "y", "g"]]
        n = [w for w in new if w.excluded().sum() == 3][0]
        got = [i + 1 for i in range(6) if n.column(0).isMasked(i)], [i + 1 for i in range(6) if n.column(1).isMasked(i)]
        check("the excluded rows are in the file", got == ([1, 2, 6], [1, 2, 4, 6]), got)
        seen = []

        def work(d):
            c = [w for w in d.findChildren(W.QComboBox, "column")]
            seen.append(([w.currentText() for w in c], [w.currentText() for w in d.findChildren(W.QComboBox, "op")]))
            d.reject()
        n.column(0).setName("time")
        drive(lambda: [x for x in actions_of(n) if x.text().replace("&", "") == "Filter Rows..."][0].trigger(), work)
        check("the conditions too, with the new name of the column", seen == [(["time", "g"], [">", "is not empty"])], seen)

    @case
    def from_the_graph():
        n = 100
        t = table("Pt", [i / 10 for i in range(n)], [i / 10 for i in range(n)])
        w = M.app.plot(t, "2", 1)
        w.resize(500, 400)
        l = w.activeLayer()
        l.enableAutoscaling(False)
        l.setScale(0, 0, 10); l.setScale(2, 0, 10)
        activate(w); Q.qWait(30)
        point = at_point(w, 8, 8)
        text = [x for x in menu(point) if x.startswith("Exclude Point of Row ")]
        check("the point can be excluded in the menu of the curve", len(text) == 1, menu(point))
        row = int(text[0].split()[-1])
        menu(point, text[0]); Q.qWait(20)
        check("only its value is excluded, the row stays", out(t, 2) == [row] and out(t, 1) == [] and l.curve(0).dataSize() == n - 1, (row, out(t, 2)))
        point = at_point(w, 6, 6)
        menu(point, "Include All Points"); Q.qWait(20)
        check("Include All Points", out(t, 2) == [] and l.curve(0).dataSize() == n, out(t, 2))
        check("nothing is excluded: no such entry", "Include All Points" not in menu(point), menu(point))

    @case
    def python():
        t = table("Y1", [1.0, 2, 3], [4.0, 5, 6])
        t.exclude(t.col(1) > 2)
        check("exclude with True and False", out(t) == [3] and list(t.excluded(1)) == [False, False, True])
        check("maskedRows", t.column(0).maskedRows() == [2], t.column(0).maskedRows())
        check("col() has all values", list(t.col(1)) == [1, 2, 3])
        for name, work in (("a row that is not there", lambda: t.exclude([4])), ("a wrong length", lambda: t.exclude([True])),
                           ("a wrong column", lambda: t.excluded("zz")), ("a negative row", lambda: t.column(0).setMasked(-1))):
            try:
                work()
                check(name, False)
            except ValueError:
                check(name, True)
        import scidavisPlugins as sp
        v = sp.used_values(t, 1)
        check("used_values: NaN for the excluded row", v[0] == 1 and math.isnan(v[2]), v)

    @case
    def large():
        import time
        n = 50000
        t = M.newTable("Big", 6, n)
        x = np.arange(n, dtype=float)
        for c in range(6):
            t.setCol(c + 1, x if c == 0 else np.sin(x / 1000 + c))
        g = M.app.plot(t, ("2", "3", "4", "5", "6"), 0)
        now = time.perf_counter()
        t.exclude(x % 2 == 1)
        dt = time.perf_counter() - now
        check("every second row of 50000, five curves: %.2f s" % dt, dt < 5 and g.activeLayer().curve(0).dataSize() == n // 2, dt)
        now = time.perf_counter()
        filter_rows(t, [("1", "<", "1000")])
        dt = time.perf_counter() - now
        check("filter of 50000 rows: %.2f s" % dt, dt < 5 and int((~t.excluded()).sum()) == 1000, dt)


start(tests)

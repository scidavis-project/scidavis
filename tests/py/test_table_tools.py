"""Groups of rows (mean values with errors) and two tables joined by a column."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from context_menu import Q
import numpy as np
import scidavisTableTools as tt


def grid(t):
    """Rows of the table; numbers rounded, None for an empty cell"""
    def one(c, r):
        if t.column(c).isInvalid(r):
            return None
        return round(t.cell(c + 1, r + 1), 9) if t.column(c).columnMode() == "Numeric" else t.text(c + 1, r + 1) or None
    return [[one(c, r) for c in range(t.numCols())] for r in range(t.numRows())]


def named(name, names, *cols):
    t = table(name, *cols)
    t.setNames(names)
    return t


def fails(name, word, work):
    n = len(windows())
    try:
        work()
        check(name, False, "no error")
    except ValueError as e:
        check(name, word in str(e) and len(windows()) == n, e)


def sample(name):
    return named(name, ["g", "k", "y"], ["b", "a", "b", "a", "b", None], [1, 1, 2, 2, 1, 1], [1, 10, 2, 30, 6, 99])


def tests():
    @case
    def groups():
        t = sample("Gr1")
        t.column(2).setUnit("V")
        n = tt.group(t, "g", "y", ["mean", "sd", "se", "n", "min", "max", "median", "sum"])
        check("names", n.names() == ["g", "y_mean", "y_sd", "y_se", "y_median", "y_min", "y_max", "y_sum", "y_n"], n.names())
        b, a = [1, 2, 6], [10, 30]
        row = lambda k, v: [k] + [round(float(x), 9) for x in (np.mean(v), np.std(v, ddof=1), np.std(v, ddof=1) / len(v) ** .5, np.median(v), min(v), max(v), sum(v), len(v))]
        check("values, groups as they come", grid(n) == [row("b", b), row("a", a)], grid(n))
        check("units", n.column(1).unit() == "V" and n.column(8).unit() == "", [n.column(i).unit() for i in range(9)])
        check("roles", [n.column(i).plotDesignation() for i in range(4)] == ["X", "Y", "yErr", "yErr"], [n.column(i).plotDesignation() for i in range(9)])
        n = tt.group(t, ["g", "k"], ["y"], ["mean", "n"])
        check("two columns make a group", grid(n) == [["b", 1, 3.5, 2], ["b", 2, 2, 1], ["a", 1, 10, 1], ["a", 2, 30, 1]], grid(n))
        n = tt.group(t, "k", "y", ["sd", "n"])
        check("groups by numbers in rising order", [r[0] for r in grid(n)] == [1, 2], grid(n))

    @case
    def group_edges():
        t = named("Gr2", ["x", "y"], [0.3, 0.1 + 0.2, 5, 4, None], [1, 3, 7, None, 8])
        n = tt.group(t, 1, 2, ["mean", "sd", "n"])
        check("numbers that differ by rounding are one group; one value has no sd; no value: empty",
              grid(n) == [[.3, 2, round(2 ** .5, 9), 2], [4, None, None, 0], [5, 7, None, 1]], grid(n))
        t.exclude([2])
        t.exclude([3], 2)
        n = tt.group(t, 1, 2, ["mean", "n"])
        check("excluded rows and cells are not used", grid(n) == [[.3, 1, 1], [4, None, 0], [5, None, 0]], grid(n))
        d = named("Gr3", ["d", "y"], [1, 2, 3], [1, 2, 6])
        d.column(0).setColumnMode("DateTime")
        day = [QtCore.QDateTime(QtCore.QDate(2026, 5, k), QtCore.QTime(0, 0)) for k in (2, 1, 2)]
        d.column(0).replaceDateTimes(0, day)
        d.column(0).setColumnFormat("dd.MM.yyyy")
        n = tt.group(d, "d", "y", ["sum"])
        check("groups by dates, the format stays", grid(n) == [["01.05.2026", 2], ["02.05.2026", 7]], grid(n))
        words = sample("Gr4")
        fails("a column of text has no mean", "no numbers", lambda: tt.group(words, "k", "g"))
        fails("nothing chosen", "Choose", lambda: tt.group(t, [], "y"))
        fails("a wrong statistic", "Unknown", lambda: tt.group(t, 1, 2, ["variance"]))
        fails("a column that is not there", "zz", lambda: tt.group(t, "zz", 2))
        t.exclude([1, 2, 3, 4, 5])
        fails("everything is excluded", "no rows", lambda: tt.group(t, 1, 2))

    @case
    def group_dialog():
        t = sample("Gr5")
        activate(t)
        call_menu = lambda: command(t, "Group Rows...")
        call_menu()
        d = [w for w in W.QApplication.topLevelWidgets() if w.objectName() == "GroupDialog"][0]
        d.pick.reload()
        d.pick.cb_table.setCurrentText("Gr5")
        check("the column of text is the group, the columns Y are calculated", (d.chosen(d.keys), d.chosen(d.values)) == (["g"], ["k", "y"]), (d.chosen(d.keys), d.chosen(d.values)))
        new = new_windows(d.findChild(W.QPushButton, "ok").click)
        n = [w for w in new if w.metaObject().className() == "Table"]
        g = [w for w in new if w.metaObject().className() == "MultiLayer"]
        check("a table and a graph", len(n) == 1 and len(g) == 1, [w.name() for w in new])
        check("the table", n[0].names() == ["g", "k_mean", "k_se", "k_n", "y_mean", "y_se", "y_n"], n[0].names())
        check("two curves with errors", len(g[0].activeLayer().curves()) == 4, g[0].activeLayer().curves())
        check("the message", "2 groups" in d.note.text() and "1 rows" in d.note.text(), d.note.text())
        check("Enter calculates", d.findChild(W.QPushButton, "ok").isDefault())
        for c in d.stats.values():
            c.setChecked(False)
        check("nothing to calculate: a message, no window", new_windows(d.findChild(W.QPushButton, "ok").click) == [] and "Choose" in d.note.text(), d.note.text())
        d.close()

    @case
    def joins():
        a = named("Ja", ["t", "U"], [1, 2, 3, 2], [10, 20, 30, 21])
        b = named("Jb", ["time", "U", "s"], [2, 3, 3, 9], [200, 300, 301, 900], ["p", "q", "r", "z"])
        b.column(1).setUnit("V")
        n = tt.join(a, b, "t", "time")
        check("rows of both, all pairs", grid(n) == [[2, 20, 200, "p"], [3, 30, 300, "q"], [3, 30, 301, "r"], [2, 21, 200, "p"]], grid(n))
        check("names and units", n.names() == ["t", "U", "U-Jb", "s"] and n.column(2).unit() == "V", n.names())
        n = tt.join(a, b, "t", "time", how="left")
        check("all rows of the first", [r[0] for r in grid(n)] == [1, 2, 3, 3, 2] and grid(n)[0] == [1, 10, None, None], grid(n))
        n = tt.join(a, b, "t", "time", how="outer")
        check("all rows of both, in rising order", grid(n)[0] == [1, 10, None, None] and grid(n)[-1] == [9, None, 900, "z"] and len(grid(n)) == 6, grid(n))
        b.exclude([1])
        n = tt.join(a, b, "t", "time")
        check("an excluded row is not joined", [r[0] for r in grid(n)] == [3, 3], grid(n))

    @case
    def join_tolerance():
        a = named("Jt", ["t", "x"], [0, 1, 2, 3.5], [1, 2, 3, 4])
        b = named("Ju", ["t", "y"], [0.1, 0.95, 1.2, 2.6], [5, 6, 7, 8])
        check("no equal values", True)
        fails("without a tolerance", "no common", lambda: tt.join(a, b, "t"))
        n = tt.join(a, b, "t", tolerance=0.1)
        check("the nearest one", grid(n) == [[0, 1, 5], [1, 2, 6]], grid(n))
        n = tt.join(a, b, "t", how="left", tolerance=0.6)
        check("a larger one", [r[2] for r in grid(n)] == [5, 6, 8, None], grid(n))
        s = named("Jv", ["t", "y"], ["1", "2.0", "x"], [5, 6, 7])
        n = tt.join(a, s, "t", how="left")
        check("numbers and texts", [r[2] for r in grid(n)] == [None, 5, None, None], grid(n))
        fails("a tolerance for texts", "two columns with numbers", lambda: tt.join(a, s, "t", tolerance=1))
        fails("a wrong kind", "Unknown", lambda: tt.join(a, b, "t", how="right"))

    @case
    def join_dialog():
        a = named("Jx", ["n", "key"], [1, 2], ["p", "q"])
        b = named("Jy", ["key", "m"], ["q", "p"], [20, 10])
        activate(a)
        command(a, "Join Two Tables...")
        d = [w for w in W.QApplication.topLevelWidgets() if w.objectName() == "JoinDialog"][0]
        for p, name in zip(d.picks, ("Jx", "Jy")):
            p.reload()
            p.cb_table.setCurrentText(name)
        check("the common name is chosen", [p.name("key") for p in d.picks] == ["key", "key"], [p.name("key") for p in d.picks])
        ok = d.findChild(W.QPushButton, "ok")
        new = new_windows(lambda: Q.keyClick(d.tolerance, QtCore.Qt.Key.Key_Return))
        check("Enter joins, the window stays open", d.isVisible())
        check("the new table", len(new) == 1 and grid(new[0]) == [[1, "p", 10], [2, "q", 20]], [grid(w) for w in new])
        check("the message", "2 rows" in d.note.text(), d.note.text())
        for text in ("abc", "0,5", "-1"):
            d.tolerance.setText(text)
            check("tolerance %s: a message, no window" % text, new_windows(ok.click) == [] and "tolerance" in d.note.text().lower(), d.note.text())
        d.close()

    @case
    def large():
        import time
        n = 50000
        t = M.newTable("Lg", 2, n)
        t.setCol(1, np.arange(n) % 500)
        t.setCol(2, np.arange(n, dtype=float))
        now = time.perf_counter()
        r = tt.group(t, 1, 2)
        d = time.perf_counter() - now
        check("50000 rows, 500 groups: %.2f s" % d, r.numRows() == 500 and r.cell(4, 1) == 100 and d < 5, d)
        u = M.newTable("Lh", 2, n)
        u.setCol(1, np.arange(n)[::-1])
        u.setCol(2, np.arange(n, dtype=float))
        now = time.perf_counter()
        r = tt.join(t, u, 2, 1)
        d = time.perf_counter() - now
        check("two tables of 50000 rows: %.2f s" % d, r.numRows() == n and r.cell(3, 1) == n - 1 and d < 10, d)
        same = M.newTable("Li", 2, 3000)
        same.setCol(1, np.zeros(3000))
        fails("too many pairs", "too often", lambda: tt.join(same, same, 1))


start(tests)

"""Errors as a filled band: drawing, order, dialogs, the project file, copies and the export to gnuplot and pgfplots."""
import os, re, shutil, subprocess, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from PyQt6 import QtGui

RED = QtGui.QColor(255, 0, 0)
GNUPLOT = shutil.which("gnuplot")
LATEX = shutil.which("pdflatex")


def saved(path=None):
    path = path or tmpfile("band.sciprj")
    M.rootFolder().save(path)
    return [l.split("\t") for l in open(path, encoding="utf-8").read().splitlines() if l.startswith("ErrorBars")]


def lines(name):
    return [l for l in saved() if l[3].startswith(name + "_")]


def band(name, cols, opacity=25, **kw):
    """A graph of column 2 with a red band from column 3, drawn as a line, on axes 0..10."""
    t = table(name, *cols)
    w = M.plot(t, ("2",), 0)
    w.resize(500, 400)
    g = w.activeLayer()
    g.addErrorBars(name + "_2", t, "3", kw.get("direction", 1), 1, 8, RED, False, kw.get("minus", True), kw.get("plus", True), True, opacity)
    g.setScale(2, 0, 10); g.setScale(0, 0, 10)
    g.setCanvasColor(QtGui.QColor("white"))
    for on in (g.grid().setXMajor, g.grid().setXMinor, g.grid().setYMajor, g.grid().setYMinor):
        on(False)
    w.show(); activate(w); g.replot(); QtTest.QTest.qWait(20)
    return t, w, g


def seen(g, x, y):
    """The colour of the canvas at a point of the axes 0..10, as (red, green, blue)."""
    c = g.canvas()
    im = c.grab().toImage()
    p = im.pixelColor(int(c.width() * x / 10), int(c.height() * (1 - y / 10)))
    return p.red(), p.green(), p.blue()


def pink(c, opacity=25, tol=6):
    want = 255 - 255 * opacity / 100
    return c[0] > 240 and abs(c[1] - want) < tol and abs(c[2] - want) < tol


white = lambda c: min(c) > 250


def tests():
    @case
    def drawing():
        t, w, g = band("D", ([1, 5, 9], [5, 5, 5], [2, 2, 2]))
        check("inside", pink(seen(g, 3, 6)) and pink(seen(g, 7, 4)), (seen(g, 3, 6), seen(g, 7, 4)))
        check("outside", all(white(seen(g, *p)) for p in ((3, 8), (3, 2), (0.5, 6), (9.6, 6))), seen(g, 3, 8))
        check("no bars at the points", pink(seen(g, 5, 6)), seen(g, 5, 6))
        t, w, g = band("D2", ([1, 5, 9], [5, 5, 5], [2, 2, 2]), 60)
        check("another opacity", pink(seen(g, 3, 6), 60), seen(g, 3, 6))
        t, w, g = band("D3", ([1, 5, 9], [5, 5, 5], [2, 2, 2]), minus=False)
        check("only plus", pink(seen(g, 3, 6)) and white(seen(g, 3, 4)), (seen(g, 3, 6), seen(g, 3, 4)))
        t, w, g = band("D4", ([1, 5, 9], [5, 5, 5], [2, 2, 2]), plus=False)
        check("only minus", white(seen(g, 3, 6)) and pink(seen(g, 3, 4)), (seen(g, 3, 6), seen(g, 3, 4)))

    @case
    def the_curve_is_above():
        t, w, g = band("O", ([1, 5, 9], [5, 5, 5], [2, 2, 2]), 100)
        c = g.curve(0)
        c.setPen(QtGui.QPen(QtGui.QColor(0, 0, 255), 5)); g.replot()
        check("a band of full opacity does not hide its curve", seen(g, 3, 5)[2] > 200 and seen(g, 3, 5)[0] < 60, seen(g, 3, 5))
        check("its number in the list is the same", [str(x) for x in g.curveNames()] == ["O_2", "O_3"], g.curveNames())

    @case
    def rows():
        t, w, g = band("R", ([9, 1, 5], [5, 5, 5], [2, 2, 2]))
        check("rows out of order", all(pink(seen(g, x, y)) for x in (2, 4, 6, 8) for y in (4, 6)), [seen(g, x, 6) for x in (2, 4, 6, 8)])
        t, w, g = band("R2", ([1, 3, 5, 7, 9], [5, 5, None, 5, 5], [2, 2, 2, 2, 2]))
        check("a row without a value is left out", pink(seen(g, 5, 6)) and white(seen(g, 5, 1)), (seen(g, 5, 6), seen(g, 5, 1)))
        t, w, g = band("R3", ([1, 5, 9], [5, 5, 5], [-2, -2, -2]))
        check("the sign of an error means nothing", pink(seen(g, 3, 6)) and pink(seen(g, 3, 4)))
        t, w, g = band("R4", ([5], [5], [2]))
        check("one point: nothing to fill", white(seen(g, 5.3, 6)), seen(g, 5.3, 6))
        t, w, g = band("R5", ([1, 5, 9], [5, 5, 5], [2, 2, 2]))
        t.setCell(3, 1, 4); t.setCell(3, 2, 4); t.setCell(3, 3, 4); QtTest.QTest.qWait(30)
        g.setScale(2, 0, 10); g.setScale(0, 0, 10); g.replot()
        check("new numbers of the table", pink(seen(g, 3, 8)), seen(g, 3, 8))

    @case
    def errors_of_x():
        t, w, g = band("X", ([5, 5, 5], [1, 5, 9], [2, 2, 2]), direction=0)
        check("beside the curve", pink(seen(g, 6, 3)) and pink(seen(g, 4, 7)) and white(seen(g, 8, 3)), (seen(g, 6, 3), seen(g, 8, 3)))

    @case
    def logarithmic():
        t, w, g = band("L", ([1, 5, 9], [5, 5, 5], [7, 7, 7]))
        g.setScale(0, 1, 100, 0, 5, 9, 1); g.replot()       # y - error < 0
        c = g.canvas(); im = c.grab().toImage()
        at = lambda share: im.pixelColor(int(c.width() * .3), int(c.height() * (1 - share)))
        check("an end below zero goes to the edge", all(at(s).green() < 200 and at(s).red() > 240 for s in (.05, .2, .5)), [at(s).getRgb() for s in (.05, .2, .5)])
        check("and the other end is where it was", at(.6).green() > 250, at(.6).getRgb())

    @case
    def file_and_copies():
        t, w, g = band("F", ([1, 5, 9], [5, 5, 5], [2, 2, 2]), 40)
        g.addErrorBars("F_2", t, "3")
        got = lines("F")
        check("a band has two fields more", [l[11:] for l in got] == [["band", "40"], []], got)
        check("and the colour", QtGui.QColor(got[0][7]) == RED, got[0])
        p = tmpfile("band2.sciprj"); saved(p)
        new = new_windows(lambda: M.app.appendProject(p), "MultiLayer")
        n = [l for l in saved() if l[11:] == ["band", "40"]]
        check("opened from the file: both are there", len(n) == 2 and len(new) >= 1, saved())
        n = len(saved())
        activate(w); new_windows(lambda: call("clone"), "MultiLayer")
        check("a copy of the window", [l[11:] for l in saved()[n:]] == [["band", "40"], []], saved()[n:])
        old = tmpfile("old.sciprj")             # what an older version writes
        text = open(p, encoding="utf-8").read().replace("\tband\t40", "")
        open(old, "w", encoding="utf-8").write(text)
        n = len(saved())
        M.app.appendProject(old)
        check("a file without the two fields has bars", len(saved()) > n and all(len(l) == 11 for l in saved()[n:] if l[3].startswith("F")), saved()[n:])

    @case
    def new_errors_dialog():
        t = table("N", [1, 2, 3], [4, 5, 6], [1, 1, 1])
        w = M.plot(t, ("2",), 0); activate(w); g = w.activeLayer()
        g.curve(0).setPen(QtGui.QPen(QtGui.QColor(0, 0, 255), 1))

        def work(d):
            combo_ = [c for c in d.findChildren(W.QComboBox) if c.findText("3") >= 0][-1]
            combo_.setCurrentText("3")
            box(d, "Draw as a filled band").setChecked(True)
            box(d, "Add").click()
            box(d, "Draw as a filled band").setChecked(False)
            box(d, "Percent of data").setChecked(True)
            box(d, "Add").click()
            d.reject()
        drive(lambda: call("addErrorBars"), work)
        got = lines("N")
        check("a band and bars", [l[11:] for l in got] == [["band", "25"], []], got)
        check("the band has the colour of its curve, the bars are black", [QtGui.QColor(l[7]).name() for l in got] == ["#0000ff", "#000000"], got)

    @case
    def details():
        t, w, g = band("P", ([1, 5, 9], [5, 5, 5], [2, 2, 2]), 40)
        g.addErrorBars("P_2", t, "3")

        def work(d):
            tree = d.findChild(W.QTreeWidget)
            items = tree.findItems("3(yErr)", QtCore.Qt.MatchFlag.MatchContains | QtCore.Qt.MatchFlag.MatchRecursive)
            opacity = [s for s in d.findChildren(W.QSpinBox) if s.suffix() == " %"][0]
            on = box(d, "Filled band")
            tree.setCurrentItem(items[0]); QtTest.QTest.qWait(20)
            first = on.isChecked(), opacity.value(), opacity.isEnabled(), box(d, "Through Symbol").isEnabled()
            tree.setCurrentItem(items[1]); QtTest.QTest.qWait(20)
            second = on.isChecked(), opacity.isEnabled(), box(d, "Through Symbol").isEnabled()
            looked = [l[11:] for l in lines("P")]
            on.click(); opacity.setValue(70); button(d, "Apply").click()
            changed = [l[11:] for l in lines("P")]
            on.click()
            bars = [l[11:] for l in lines("P")]
            d.reject()
            return first, second, looked, changed, bars
        first, second, looked, changed, bars = with_dialog(lambda: call("showPlotDialog", QtCore.Q_ARG(int, 1)), work)
        check("the page shows the band", first == (True, 40, True, False), first)
        check("and the bars", second == (False, False, True), second)
        check("looking changes nothing", looked == [["band", "40"], []], looked)
        check("bars become a band", changed == [["band", "40"], ["band", "70"]], changed)
        check("and bars again", bars == [["band", "40"], []], bars)

    @case
    def names_in_python():
        t = table("Y", [1, 5, 9], [5, 5, 5], [2, 2, 2])
        g = M.plot(t, ("2",), 0).activeLayer()
        g.addErrorBars("Y_2", t, "3", band=True, opacity=33)
        check("band= and opacity=", [l[11:] for l in lines("Y")] == [["band", "33"]], lines("Y"))

    @case
    def gnuplot():
        t, w, g = band("G", ([9, 1, 5], [5, 5, 5], [2, 1, 2]), 40)
        f = tmpfile("bandplot.plt")
        activate(w)
        drive(lambda: call("exportGnuplot"), choose_files(f[:-4]))
        text = open(f, encoding="utf-8").read()
        parts = text.split("\nplot ")[1].split(", \\\n")
        check("the band comes first, under the line", "filledcurves closed" in parts[0] and "solid 0.4" in parts[0] and "with lines" in parts[1], parts)
        data = [[float(x) for x in l.split()] for l in open(f[:-4] + "_1.dat", encoding="utf-8") if not l.startswith("#")]
        check("the outline", data == [[1, 6], [5, 7], [9, 7], [9, 3], [5, 3], [1, 4]], data)
        if GNUPLOT:
            r = subprocess.run([GNUPLOT, "-e", "set terminal pngcairo size 500,400; set output 'bandplot.png'", os.path.basename(f)], cwd=os.path.dirname(f), capture_output=True, timeout=30)
            check("gnuplot draws it", r.returncode == 0 and not r.stderr.strip(), r.stderr[-300:])

    @case
    def pgfplots():
        t, w, g = band("T", ([9, 1, 5], [5, 5, 5], [2, 1, 2]), 40)
        f = tmpfile("bandtex.tex")
        w.exportPgfplots(f)
        plots = open(f, encoding="utf-8").read().split("\\addplot")[1:]
        check("a closed area under the line", "fill opacity=0.4" in plots[0] and "\\closedcycle" in plots[0] and "forget plot" in plots[0] and "closedcycle" not in plots[1], plots)
        if LATEX:
            r = subprocess.run([LATEX, "-interaction=nonstopmode", "-halt-on-error", os.path.basename(f)], cwd=os.path.dirname(f), capture_output=True, timeout=60)
            check("LaTeX draws it", r.returncode == 0, r.stdout[-400:])


start(tests)

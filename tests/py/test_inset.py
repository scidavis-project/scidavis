"""A zoom inset: a small layer over the graph with a part of it enlarged, and the frame around this part."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from PyQt6 import QtGui

QT = QtTest.QTest
BTN, NO = QtCore.Qt.MouseButton, QtCore.Qt.KeyboardModifier.NoModifier
X, Y, TOP, RIGHT = 2, 0, 3, 1


def graph(name, y=None, size=(600, 480), style=0):
    n = 101
    t = table(name, [i / 10 for i in range(n)], y or [i / 10 for i in range(n)])      # a line from corner to corner
    w = M.plot(t, ("2",), style)
    w.resize(*size)
    w.show(); activate(w)
    g = w.activeLayer()
    g.setTitle("Title"); g.setScale(X, 0, 10); g.setScale(Y, 0, 10); g.replot(); QT.qWait(20)
    return t, w, g



def text(w):
    p = tmpfile("inset.sciprj")
    M.rootFolder().save(p)
    s = open(p, encoding="utf-8").read()
    for part in s.split("<multiLayer>\n")[1:]:
        if part.split("\t")[0] == w.name():
            return part.split("</multiLayer>")[0]


def scales(w, layer):
    """{axis: (from, to)} of a layer (from 1), as they are in the project file."""
    part = text(w).split("<graph>\n")[layer]
    return {int(f[1]): (float(f[2]), float(f[3])) for f in (l.split("\t") for l in part.splitlines()) if f[0] == "scale"}


def marks(w):
    return [[l for l in part.splitlines() if l.startswith("InsetOf")] for part in text(w).split("<graph>\n")[1:]]


def close(a, b, tol=0.05):
    return all(abs(p - q) < tol for p, q in zip(a, b))


def grey(g, x, y):
    """Is a line of the frame at this point of the axes 0..10, or a pixel or two beside it?"""
    c = g.canvas()
    im = c.grab().toImage()
    px, py = c.width() * x / 10, c.height() * (1 - y / 10)
    return any(im.pixelColor(int(px) + i, int(py) + j).getRgb()[:3] == (0x50, 0x50, 0x50) for i in range(-3, 4) for j in range(-3, 4)
               if 0 <= int(px) + i < im.width() and 0 <= int(py) + j < im.height())


def drag(g, a, b):
    c = g.canvas()
    at = lambda p: QtCore.QPoint(int(c.width() * p[0] / 10), int(c.height() * (1 - p[1] / 10)))
    QT.mousePress(c, BTN.LeftButton, NO, at(a))
    for k in (.3, .7, 1):
        p = QtCore.QPointF(at((a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k)))
        W.QApplication.sendEvent(c, QtGui.QMouseEvent(QtCore.QEvent.Type.MouseMove, p, c.mapToGlobal(p), BTN.NoButton, BTN.LeftButton, NO))
    QT.mouseRelease(c, BTN.LeftButton, NO, at(b))
    QT.qWait(50)


def action(name):
    return [a for a in M.app.findChildren(QtGui.QAction) if a.text().replace("&", "") == name][0]


def tests():
    @case
    def with_the_mouse():
        t, w, g = graph("M")
        a = action("Zoom Inset")
        a.trigger()
        check("the button is pressed", a.isChecked())
        drag(g, (4, 4), (4.05, 4.05))
        check("a click makes no inset, the tool waits", w.numLayers() == 1 and a.isChecked(), w.numLayers())
        drag(g, (6, 6), (4, 4))                                 # from any corner
        check("one more layer", w.numLayers() == 2, w.numLayers())
        s = scales(w, 2)
        check("it shows the part in the frame", close(s[X], (4, 6)) and close(s[Y], (4, 6)), s)
        check("the tool is off", not a.isChecked() and action("Disable tools").isChecked())
        check("the large layer has its axes", scales(w, 1)[X] == (0, 10), scales(w, 1))
        drag(g, (1, 1), (3, 3))
        check("and draws no more frames", w.numLayers() == 2)
        a.trigger(); action("Disable tools").trigger(); drag(g, (1, 1), (3, 3))
        check("the tool can be put away", w.numLayers() == 2, w.numLayers())

    @case
    def what_is_in_it():
        t, w, g = graph("I")
        g.newLegend("words"); g.setAxisTitle(X, "x title")
        i = w.addInset(g, 4, 6, 3, 7)
        check("Python: the layer comes back", i is not None and i is w.activeLayer(), i)
        check("the same curves", [str(c) for c in i.curveNames()] == ["I_2"], i.curveNames())
        part = text(w).split("<graph>\n")[2]
        check("no title, no legend, no titles of axes", "PlotTitle\t\t" in part and "words" not in part and "x title" not in part, part[:400])
        r, big = i.geometry(), g.geometry()
        check("inside the large layer", big.contains(r) and r.width() < big.width() / 2, (r, big))
        mid = i.mapTo(w, i.rect().center())
        check("on top of it", w.childAt(mid) is not None and i.isAncestorOf(w.childAt(mid)), w.childAt(mid))
        check("the frame", all(grey(g, *p) for p in ((4, 4.5), (6, 3.5), (5, 3), (5, 7))) and not grey(g, 5, 4), [grey(g, *p) for p in ((4, 4.5), (6, 3.5), (5, 3), (5, 7), (5, 4))])

    @case
    def its_place():
        up, down = graph("U")[1:], graph("V", [10 - i / 10 for i in range(101)])[1:]
        a = up[0].addInset(up[1], 4, 6, 4, 6).geometry().center() - up[1].geometry().center()
        b = down[0].addInset(down[1], 4, 6, 4, 6).geometry().center() - down[1].geometry().center()
        check("a rising line: left above or right below", a.x() * a.y() > 0, a)
        check("a falling line: right above or left below", b.x() * b.y() < 0, b)

    @case
    def nothing_to_show():
        t, w, g = graph("E")
        check("an empty part", w.addInset(g, 4, 4, 1, 2) is None and w.numLayers() == 1)
        check("a layer of another graph", w.addInset(graph("E2")[2], 4, 5, 1, 2) is None and w.numLayers() == 1)
        g.setScale(Y, 1, 10, 0, 5, 9, 1); g.replot()
        check("zero on a logarithmic axis", w.addInset(g, 4, 5, 0, 2) is None and w.numLayers() == 1)
        i = w.addInset(g, 4, 5, 2, 5)
        line = [l for l in text(w).split("<graph>\n")[2].splitlines() if l.startswith("scale\t0\t")][0].split("\t")
        check("a logarithmic axis stays one", i is not None and line[7] == "1" and close((float(line[2]), float(line[3])), (2, 5)), line)
        activate(M.newGraph())
        drive(lambda: action("Zoom Inset").trigger())
        check("a graph without curves: a message", len(boxes) == 1 and "no curves" in boxes[0], boxes)
        check("and the pointer again", action("Disable tools").isChecked())

    @case
    def the_data_change():
        t, w, g = graph("C")
        w.addInset(g, 4, 6, 4, 6)
        t.setCell(2, 1, 50); QT.qWait(50)
        s = scales(w, 2)
        check("the inset keeps its part", close(s[X], (4, 6)) and close(s[Y], (4, 6)), s)

    @case
    def the_frame_follows():
        t, w, g = graph("A")
        i = w.addInset(g, 4, 6, 4, 6)
        check("a frame", grey(g, 4, 5.5))
        i.setScale(X, 2, 6); QT.qWait(30)
        check("other axes of the inset: another frame", not grey(g, 4, 5.5) and grey(g, 2, 5.5), (grey(g, 4, 5.5), grey(g, 2, 5.5)))
        w.setActiveLayer(g); QT.qWait(20)
        mid = i.mapTo(w, i.rect().center())
        check("the large layer is chosen: the inset is still seen", i.isAncestorOf(w.childAt(mid)), w.childAt(mid))
        w.setActiveLayer(i)
        drive(lambda: call("deleteLayer"))
        QT.qWait(50)
        check("without the inset there is no frame, and no question", w.numLayers() == 1 and not grey(g, 2, 5.5) and not [b for b in boxes if "rearrange" in b], (w.numLayers(), boxes))

    @case
    def the_large_layer_goes():
        t, w, g = graph("B")
        i = w.addInset(g, 4, 6, 4, 6)
        w.setActiveLayer(g)
        answers[:] = ["No"]
        drive(lambda: call("deleteLayer"))
        QT.qWait(50)
        check("the inset stays, a layer like others", w.numLayers() == 1 and marks(w) == [[]], (w.numLayers(), marks(w)))
        i.setScale(X, 1, 2); QT.qWait(20)
        w.arrangeLayers(True)
        check("and it is arranged", i.geometry().width() > w.width() / 2, i.geometry())
        w.confirmClose(False); w.close(); QT.qWait(30)
        check("closed", True)

    @case
    def arranging():
        t, w, g = graph("R")
        i = w.addInset(g, 4, 6, 4, 6)
        share = lambda: tuple(round(v, 2) for v in ((i.x() - g.x()) / g.width(), (i.y() - g.y()) / g.height(), i.width() / g.width(), i.height() / g.height()))
        before = share()
        w.arrangeLayers(True); QT.qWait(20)
        check("one layer in the grid, the inset on it", g.width() > w.width() * .8 and close(share(), before, .03), (g.geometry(), share(), before))
        h = w.addLayer(); h.insertCurve(t, "R_2", 1)
        w.arrangeLayers(True); QT.qWait(20)
        check("two layers side by side", g.geometry().intersected(h.geometry()).isEmpty() and close(share(), before, .03), (g.geometry(), h.geometry(), share()))
        w.resize(800, 600); QT.qWait(30)
        check("a larger window", close(share(), before, .03), (share(), before))

    @case
    def file_and_copies():
        t, w, g = graph("S")
        w.addInset(g, 4, 6, 4, 6)
        check("the file knows whose inset it is", marks(w) == [[], ["InsetOf\t1"]], marks(w))
        p = tmpfile("inset2.sciprj"); M.rootFolder().save(p)
        new = [x for x in new_windows(lambda: M.app.appendProject(p), "MultiLayer") if x.numLayers() == 2]
        good = [x for x in new if marks(x) == [[], ["InsetOf\t1"]]]
        check("opened from the file", len(good) >= 1, [marks(x) for x in new])
        x = good[-1]
        s = scales(x, 2)
        activate(x); QT.qWait(30)
        check("with its axes", s[X][0] >= 1.9 and s[X][1] <= 6.1 and s[X][1] - s[X][0] < 5, s)
        activate(w)
        c = new_windows(lambda: call("clone"), "MultiLayer")[0]
        check("a copy of the window", c is not w and marks(c) == [[], ["InsetOf\t1"]], marks(c))
        t.setCell(2, 1, 77); QT.qWait(50)
        s = scales(c, 2)
        check("and there it keeps its part too", close(s[X], (4, 6)) and close(s[Y], (4, 6)), s)

    @case
    def in_a_picture():
        t, w, g = graph("Z")
        f = tmpfile("inset-before.png"); w.exportImage(f)
        w.addInset(g, 4, 6, 4, 6)
        f2 = tmpfile("inset-after.png"); w.exportImage(f2)
        a, b = QtGui.QImage(f), QtGui.QImage(f2)
        frame = sum(b.pixelColor(x, y).getRgb()[:3] == (0x50, 0x50, 0x50) for x in range(b.width()) for y in range(0, b.height(), 3))
        check("the frame and the inset are in it", a.size() == b.size() and a != b and frame > 30, (a.size(), b.size(), frame))
        f3 = tmpfile("inset.pdf"); w.exportVector(f3)
        check("PDF", os.path.getsize(f3) > 3000)


start(tests)

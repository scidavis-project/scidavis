"""Layers of a graph: adding, removing, arranging, choosing and resizing them with the mouse, the wheel and the keys."""
import os, re, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from file_dialogs import *
from PyQt6 import QtGui

Q = QtTest.QTest
MOD, KEY, BTN = QtCore.Qt.KeyboardModifier, QtCore.Qt.Key, QtCore.Qt.MouseButton


def tests():
    t = M.newTable("L", 5, 5)
    for r in range(5):
        for c in range(5):
            t.setCell(c + 1, r + 1, r * (c + 1) + 1)

    def graph(n):
        w = M.plot(t, "2", 1)
        w.resize(600, 480)
        for k in range(1, n):
            w.addLayer().insertCurve(t, "L_%d" % (k + 2), 1)
        w.arrangeLayers(True)
        w.show(); activate(w); Q.qWait(30)
        return w

    def answer(command, text):
        answers[:] = [text]
        drive(lambda: call(command))
        check(command + ": the question was asked", len(boxes) == 1 and not answers, boxes)

    curves = lambda w: [w.layer(k + 1).curveNames()[0] for k in range(w.numLayers())]
    rects = lambda w: [w.layer(k + 1).geometry() for k in range(w.numLayers())]
    buttons = lambda w: [b for b in w.findChildren(W.QPushButton) if b.metaObject().className() == "LayerButton" and not b.isHidden()]
    chosen = lambda w: [b.text() for b in buttons(w) if b.isChecked()]
    canvas = lambda w: w.layer(1).parentWidget()
    apart = lambda w: all(not a.intersects(b) for i, a in enumerate(rects(w)) for b in rects(w)[:i])
    inside = lambda w: all(canvas(w).rect().adjusted(-2, -2, 2, 2).contains(r) for r in rects(w))

    @case
    def arranging():
        for n in (2, 3, 4):
            w = graph(n)
            check("%d layers do not overlap and are inside" % n, apart(w) and inside(w), rects(w))
            w.setCols(1); w.setRows(n); w.arrangeLayers(False); Q.qWait(10)
            r = rects(w)
            check("%d layers in a column" % n, apart(w) and all(a.bottom() <= b.top() for a, b in zip(r, r[1:])), r)
            w.confirmClose(False); w.close()

    @case
    def removing():
        w = graph(4)
        w.setActiveLayer(w.layer(2))
        answer("deleteLayer", "Cancel")
        check("Cancel", curves(w) == ["L_2", "L_3", "L_4", "L_5"], curves(w))
        old = rects(w)
        answer("deleteLayer", "No")
        check("the active layer is removed, the others stay in place", curves(w) == ["L_2", "L_4", "L_5"] and rects(w) == [old[0], old[2], old[3]], (curves(w), rects(w)))
        check("the buttons are numbered again", [b.text() for b in buttons(w)] == ["1", "2", "3"] and chosen(w) == ["2"], ([b.text() for b in buttons(w)], chosen(w)))
        w.setActiveLayer(w.layer(3))
        answer("deleteLayer", "Yes")
        Q.qWait(10)
        check("the last one is removed, the others are arranged", curves(w) == ["L_2", "L_4"] and apart(w) and w.activeLayer().curveNames()[0] == "L_4", (curves(w), rects(w)))
        answer("deleteLayer", "No")
        call("deleteLayer")
        check("no layers", w.numLayers() == 0, w.numLayers())
        for k in (KEY.Key_F10, KEY.Key_F12):
            Q.keyClick(w, k)
        call("deleteLayer"); call("autoArrangeLayers")
        w.repaint(); Q.qWait(20)
        check("a graph without layers stands the keys and the commands", w.numLayers() == 0)
        answer("addLayer", "Guess")
        check("and takes a new layer", w.numLayers() == 1 and w.activeLayer() is not None)
        answer("addLayer", "Top-left corner")
        check("a layer in the corner", w.numLayers() == 2 and w.layer(2).pos() == QtCore.QPoint(0, 0), rects(w))
        answer("addLayer", "Cancel")
        check("Cancel adds nothing", w.numLayers() == 2)

    @case
    def keys_and_buttons():
        w = graph(3)
        w.setActiveLayer(w.layer(1))
        seen = []
        for k in (KEY.Key_F12, KEY.Key_F12, KEY.Key_F12, KEY.Key_F10):
            Q.keyClick(w, k)
            seen.append((w.activeLayer().curveNames()[0], chosen(w)))
        check("F12 goes to the next layer, F10 to the previous", seen == [("L_3", ["2"]), ("L_4", ["3"]), ("L_2", ["1"]), ("L_4", ["3"])], seen)
        Q.mouseClick(buttons(w)[1], BTN.LeftButton)
        check("the button chooses its layer", w.activeLayer().curveNames()[0] == "L_3" and chosen(w) == ["2"], chosen(w))

    @case
    def wheel():
        w = graph(2)
        c = canvas(w)

        def turn(layer, mod, delta):
            g = w.layer(layer)
            p = QtCore.QPointF(c.mapTo(w, g.geometry().center()))
            before = g.size()
            e = QtGui.QWheelEvent(p, QtCore.QPointF(w.mapToGlobal(p.toPoint())), QtCore.QPoint(), delta, BTN.NoButton, mod, QtCore.Qt.ScrollPhase.NoScrollPhase, False)
            W.QApplication.sendEvent(w, e)
            return g.width() - before.width(), g.height() - before.height()
        up, side = QtCore.QPoint(0, 120), QtCore.QPoint(120, 0)
        check("Ctrl: height", turn(1, MOD.ControlModifier, up) == (0, 5) and turn(1, MOD.ControlModifier, -up) == (0, -5))
        check("Alt: width (Qt turns the wheel sideways)", turn(2, MOD.AltModifier, side) == (5, 0) and turn(2, MOD.AltModifier, -side) == (-5, 0))
        check("Shift: both", turn(1, MOD.ShiftModifier, up) == (5, 5), rects(w))
        check("no key: nothing", turn(1, MOD.NoModifier, up) == (0, 0))
        for _ in range(200):
            turn(1, MOD.ShiftModifier, -up)
        check("never smaller than nothing", w.layer(1).width() >= 20 and w.layer(1).height() >= 20, rects(w))
        g = w.layer(2)
        r = g.geometry()
        g.move(r.x(), 0)
        p = c.mapTo(w, QtCore.QPoint(r.center().x(), 3))
        e = QtGui.QWheelEvent(QtCore.QPointF(p), QtCore.QPointF(w.mapToGlobal(p)), QtCore.QPoint(), up, BTN.NoButton, MOD.ControlModifier, QtCore.Qt.ScrollPhase.NoScrollPhase, False)
        W.QApplication.sendEvent(w, e)
        check("the layer under the mouse, also at its edge", g.height() == r.height() + 5, (g.height(), r.height()))

    @case
    def with_the_mouse():
        w = graph(2)
        c = canvas(w)
        selector = lambda: [x for x in c.findChildren(W.QWidget) + w.findChildren(W.QWidget) if x.metaObject().className() == "SelectionMoveResizer"]

        def press(g, mod=MOD.NoModifier):
            Q.mouseClick(w, BTN.LeftButton, mod, c.mapTo(w, g.geometry().topLeft() - QtCore.QPoint(2, 2)))
        press(w.layer(1))
        check("a click on the edge of a layer selects it", len(selector()) >= 1 and chosen(w) == ["1"], (selector(), chosen(w)))
        s = selector()[0]
        old = rects(w)
        m = s.mapFrom(c, old[0].center())
        Q.mousePress(s, BTN.LeftButton, MOD.NoModifier, m)
        Q.mouseMove(s, m + QtCore.QPoint(10, 6)); Q.qWait(10)
        Q.mouseMove(s, m + QtCore.QPoint(20, 12)); Q.qWait(10)
        Q.mouseRelease(s, BTN.LeftButton, MOD.NoModifier, m + QtCore.QPoint(20, 12)); Q.qWait(10)
        now = rects(w)
        check("dragging moves the layer, not its size, not the other one", now[0].topLeft() - old[0].topLeft() == QtCore.QPoint(20, 12) and now[0].size() == old[0].size() and now[1] == old[1], (old, now))
        press(w.layer(2), MOD.ShiftModifier)
        old = rects(w)
        for k in (KEY.Key_Right, KEY.Key_Down, KEY.Key_Return):
            Q.keyClick(selector()[0], k)
        now = rects(w)
        check("both layers move with the arrows and Enter", all(b.topLeft() - a.topLeft() == QtCore.QPoint(1, 1) for a, b in zip(old, now)), (old, now))
        answer("deleteLayer", "No")
        Q.qWait(30)
        if selector():
            Q.keyClick(selector()[0], KEY.Key_Right)
        c.repaint(); Q.qWait(20)
        check("a selected layer can be removed", w.numLayers() == 1)
        call("deleteLayer"); Q.qWait(30)
        check("and the last selected one", w.numLayers() == 0 and not selector(), selector())

    @case
    def a_small_layer_on_a_large_one():
        """A click on the large layer brings it to the front; the small one that lies on it must stay in sight."""
        w = graph(3)
        big, small, other = (w.layer(k) for k in (1, 2, 3))
        page = canvas(w).rect()
        big.setGeometry(page); small.setGeometry(page.width() // 2, 40, page.width() // 3, page.height() // 3)
        other.setGeometry(page.width() // 2 + 30, 60, page.width() // 3, page.height() // 3)
        on_top = lambda g: g.isAncestorOf(canvas(w).childAt(g.geometry().center())) or g is canvas(w).childAt(g.geometry().center())
        def click(g, x, y):
            at = g.mapTo(canvas(w), QtCore.QPoint(int(g.width() * x), int(g.height() * y))); c = canvas(w).childAt(at)
            check("the click reaches the layer", g.isAncestorOf(c), c)
            Q.mouseClick(c, BTN.LeftButton, MOD.NoModifier, c.mapFrom(canvas(w), at)); Q.qWait(30)
        for what, choose in (("a click", lambda: click(big, .2, .8)), ("its button", lambda: Q.mouseClick([b for b in buttons(w) if b.text() == "1"][0], BTN.LeftButton)), ("Python", lambda: w.setActiveLayer(big))):
            w.setActiveLayer(small); w.setActiveLayer(other); choose(); Q.qWait(30)
            check(what + ": the large layer is chosen", chosen(w) == ["1"], chosen(w))
            check(what + ": the small ones are in sight, in the same order", on_top(other) and not on_top(small), (on_top(other), on_top(small)))
        w.setActiveLayer(small)
        check("of two that overlap the chosen one is in front", on_top(small))
        click(small, .1, .5)
        check("a click on the small one chooses it", chosen(w) == ["2"], chosen(w))
        other.setGeometry(page)
        w.setActiveLayer(big)
        check("of two in one place the chosen one is in front", on_top(small) and big.isAncestorOf(canvas(w).childAt(20, page.height() - 40)), canvas(w).childAt(20, page.height() - 40))
        w.setActiveLayer(other)
        check("also the other", other.isAncestorOf(canvas(w).childAt(20, page.height() - 40)) and on_top(small))

    @case
    def the_frame_of_a_layer():
        """The frame that moves a layer: easy to get, and always around the chosen layer."""
        w = graph(2)
        big, small = w.layer(1), w.layer(2)
        page = canvas(w).rect()
        def places():
            big.setGeometry(page); small.setGeometry(page.width() // 2, 60, page.width() // 3, page.height() // 3)
            w.setActiveLayer(small); w.setActiveLayer(big); Q.qWait(20)
        frames = lambda: [x for x in canvas(w).findChildren(W.QWidget) if x.metaObject().className() == "SelectionMoveResizer"]
        def framed():
            """Which layer moves with the frame?"""
            if len(frames()) != 1:
                return len(frames())
            old = rects(w)
            Q.keyClick(frames()[0], KEY.Key_Right); Q.keyClick(frames()[0], KEY.Key_Return)
            moved = [str(k + 1) for k, (a, b) in enumerate(zip(old, rects(w))) if a != b]
            Q.keyClick(frames()[0], KEY.Key_Left); Q.keyClick(frames()[0], KEY.Key_Return)
            return "".join(moved)
        def button(text, click=Q.mouseClick):
            click([b for b in buttons(w) if b.text() == text][0], BTN.LeftButton); Q.qWait(20)
        def click(p):
            c = canvas(w).childAt(p); Q.mouseClick(c, BTN.LeftButton, MOD.NoModifier, c.mapFrom(canvas(w), p)); Q.qWait(20)
            return c
        places()
        check("a chosen layer has no frame of itself", framed() == 0, framed())
        button("1"); check("the button of the active layer: a frame", framed() == "1", framed())
        button("2"); check("another button: the frame goes with it", framed() == "2" and chosen(w) == ["2"], (framed(), chosen(w)))
        button("2"); check("the same button again: no frame", framed() == 0 and chosen(w) == ["2"], (framed(), chosen(w)))
        button("1"); check("without a frame a button only chooses", framed() == 0 and chosen(w) == ["1"], (framed(), chosen(w)))
        button("1"); Q.keyClick(frames()[0], KEY.Key_Escape); Q.qWait(20)
        check("Escape removes the frame", framed() == 0)
        button("1"); w.setActiveLayer(small)
        check("Python chooses another layer: no frame is left behind", framed() == 0, framed())

        places(); button("1")
        c = click(small.geometry().center())
        check("a small layer on the framed one gets its clicks", small.isAncestorOf(c) and chosen(w) == ["2"] and framed() == 0, (c, chosen(w), framed()))

        # the blank places beside the words
        big.setTitle("Large")
        for what, at in (("title", lambda g: QtCore.QPoint(g.width() // 4, 8)), ("title of the X axis", lambda g: QtCore.QPoint(60, g.height() - 6)), ("title of the Y axis", lambda g: QtCore.QPoint(6, 60))):
            places()
            click(at(big))
            check("a click beside the %s: a frame" % what, framed() == "1", (framed(), canvas(w).childAt(at(big))))
        for what, at in (("title", QtCore.QPoint(page.width() // 2, 8)), ("title of the X axis", None)):
            places()
            if at is None:
                x = [s for s in big.findChildren(W.QWidget) if s.metaObject().className() == "QwtScaleWidget" and s.isVisible() and s.width() > s.height()][-1]
                at = x.mapTo(canvas(w), QtCore.QPoint(x.width() // 2, x.height() - 5))
            click(at)
            check("a click on the %s: no frame" % what, framed() == 0, framed())

        # a layer is made larger than its neighbour
        big.setGeometry(0, 0, page.width() // 3, page.height()); w.setActiveLayer(small); w.setActiveLayer(big)
        button("1"); f = frames()[0]
        corner = QtCore.QPoint(big.geometry().right() - 2, big.geometry().bottom() - 2)
        Q.mousePress(f, BTN.LeftButton, MOD.NoModifier, corner)
        for x in (corner.x() + 20, page.right() - 2):
            Q.mouseMove(f, QtCore.QPoint(x, corner.y())); Q.qWait(10)
        Q.mouseRelease(f, BTN.LeftButton, MOD.NoModifier, QtCore.QPoint(page.right() - 2, corner.y())); Q.qWait(20)
        check("it grew over the small one", big.geometry().contains(small.geometry()), rects(w))
        check("which stays in sight", small.isAncestorOf(canvas(w).childAt(small.geometry().center())), canvas(w).childAt(small.geometry().center()))

    @case
    def a_layer_of_text():
        w = graph(1)
        answer("addText", "Cancel")
        check("Cancel: no text", w.numLayers() == 1 and W.QApplication.overrideCursor() is None)
        c, old = canvas(w), rects(w)[0]
        answer("addText", "On New Layer")

        def write(d):
            d.findChildren(W.QTextEdit)[0].setPlainText("written by the test")
            button(d, "OK").click()
        drive(lambda: Q.mouseClick(c, BTN.LeftButton, MOD.NoModifier, QtCore.QPoint(60, 70)), write)
        Q.qWait(30)
        g = w.layer(w.numLayers())
        check("a layer where the mouse was pressed", w.numLayers() == 2 and g.pos() == QtCore.QPoint(60, 70) and rects(w)[0] == old, rects(w))
        f = tmpfile("text.sciprj")
        M.rootFolder().save(f)
        check("the text of the dialog is on it", "written by the test" in open(f, encoding="utf-8").read())
        check("the mouse is free again", W.QWidget.mouseGrabber() is None and W.QApplication.overrideCursor() is None, (W.QWidget.mouseGrabber(), W.QApplication.overrideCursor()))
        answer("addText", "On New Layer")
        w.confirmClose(False); w.close(); Q.qWait(30)
        check("the graph is closed instead: the mouse is free too", W.QWidget.mouseGrabber() is None and W.QApplication.overrideCursor() is None, (W.QWidget.mouseGrabber(), W.QApplication.overrideCursor()))
        while W.QApplication.overrideCursor():
            W.QApplication.restoreOverrideCursor()

    @case
    def smaller_and_larger():
        w = graph(4)
        font = lambda: [x.font().pointSizeF() for x in w.findChildren(W.QWidget) if x.metaObject().className() in ("ScaleWidget", "QwtScaleWidget")][0]
        size, old, text = w.size(), rects(w), font()
        for a, b in ((431, 347), (533, 411), (467, 329), (709, 613), (403, 301), (571, 367)):
            w.resize(a, b); Q.qWait(5)
        w.resize(size); Q.qWait(20)
        check("a window that was smaller and larger: the layers are where they were", rects(w) == old and abs(font() - text) < 0.01, (old, rects(w), text, font()))
        w.confirmClose(False); w.close()

    @case
    def opened_again():
        """The last one: the window of the program is another one afterwards."""
        kind = lambda w, name: [x for x in w.findChildren(W.QWidget) if x.metaObject().className() == name]

        def look(app):
            """Of each graph: the canvas, the places of the layers as parts of it, the size of the numbers, the height."""
            out = {}
            for w in kind(app, "MultiLayer"):
                if w.objectName() in names:
                    app.findChild(W.QMdiArea).setActiveSubWindow(w); Q.qWait(60)
                    ls = kind(w, "Graph")
                    c = ls[0].parentWidget().size()
                    out[w.objectName()] = c, [(l.x() / c.width(), l.y() / c.height(), l.width() / c.width(), l.height() / c.height()) for l in ls], \
                        [x.font().pointSizeF() for x in (kind(w, "ScaleWidget") + kind(w, "QwtScaleWidget"))[:1]], ls[0].height()
            return out

        def opened(f):
            m = QtCore.QMimeData()
            m.setUrls([QtCore.QUrl.fromLocalFile(f)])
            a = (QtCore.Qt.DropAction.CopyAction, m, BTN.LeftButton, MOD.NoModifier)
            shown = lambda: [x for x in W.QApplication.topLevelWidgets() if x.metaObject().className() == "ApplicationWindow" and x.isVisible()]
            for x in shown():
                settle(x)
            W.QApplication.sendEvent(shown()[0], QtGui.QDragEnterEvent(QtCore.QPoint(5, 5), *a))
            W.QApplication.sendEvent(shown()[0], QtGui.QDropEvent(QtCore.QPointF(5, 5), *a))
            Q.qWait(900)
            return [x for x in shown() if str(x.property("projectFile")).endswith(os.path.basename(f))][0]

        def parts(f):
            """Name of a graph in the file: its first layer as parts of the canvas that the file tells."""
            out = {}
            for text in open(f, encoding="utf-8").read().split("<multiLayer>\n")[1:]:
                num = lambda key: [int(x) for x in re.search("^%s\t(.*)$" % key, text, re.M)[1].split("\t")]
                (x, y, w, h), (cw, ch) = num("ggeometry"), num("LayersArea")
                out[text.split("\t")[0]] = [(x / cw, y / ch, w / cw, h / ch)]
            return out
        far = lambda a, b: max(abs(p - q) for x, y in zip(a, b) for p, q in zip(x, y))
        for w in [w for w in M.app.windows() if w.inherits("MultiLayer")]:
            w.confirmClose(False); w.close()
        root, sub = M.rootFolder(), M.Folder("Not looked at")
        root.addChild(sub)
        M.app.setActiveFolder(sub)
        aside = graph(1)
        c = canvas(aside)
        aside.layer(1).setGeometry(c.width() // 4, c.height() // 5, c.width() // 2, c.height() // 2)
        M.app.setActiveFolder(root)
        one, four, moved = graph(1), graph(4), graph(1)
        c = canvas(moved)
        moved.layer(1).setGeometry(c.width() // 5, c.height() // 4, c.width() // 2, c.height() // 2)
        names, unseen = [w.name() for w in (one, four, moved)], aside.name()
        Q.qWait(60)
        was = look(M.app)
        f = tmpfile("again.sciprj")
        root.save(f)
        first = parts(f)
        check("the project tells the canvas of each graph", sorted(first) == sorted(names + [unseen]) and all(far(first[n], was[n][1]) < 0.001 for n in names), (first, was))
        app = opened(f)
        now = look(app)
        for n, what in zip(names, ("one layer", "four layers", "a layer that was moved and made smaller")):
            (area, old, font, height), (area2, new, font2, height2) = was[n], now[n]
            check(what + ": in the same place", len(new) == len(old) and far(old, new) < 2.5 / min(area2.width(), area2.height()), (area, old, area2, new))
            check(what + ": the text goes with the layer", abs(font2[0] - round(font[0]) * height2 / height) < 0.15, (font, height, font2, height2))
        settle(app, "saveProject")
        again = parts(f)
        check("saved again: a graph that was not looked at keeps the place of its layer", far(first[unseen], again[unseen]) < 0.01, (first[unseen], again[unseen]))

        # a project of an older version does not tell the canvas: at least nothing is cut off
        g = tmpfile("older.sciprj")
        with open(g, "w", encoding="utf-8", newline="\n") as out:
            out.write(re.sub("(?m)^LayersArea\\t.*\n", "", open(f, encoding="utf-8").read()))
        app = opened(g)
        for n, (area, new, font, height) in look(app).items():
            check("an older project: the layers are inside the window", all(x >= 0 and y >= 0 and (x + w) * area.width() <= area.width() + 1 and (y + h) * area.height() <= area.height() + 1 for x, y, w, h in new), (area, new))
        settle(app)


start(tests, lang="en")

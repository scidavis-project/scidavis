"""Context menus, opened with the right button as a user does: what is in them and what the entries do."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *
from dialog_fields import with_dialog


def tests():
    t = table("C_1", [1, 2, 3, 4], [1, 2, 3, 4], [4, 3, 2, 1], [.1, .1, .1, .1])

    def graph(*cols):
        w = M.plot(t, cols or ("2", "3"), 2)
        w.resize(500, 400)
        w.activeLayer().setScale(0, 0, 10); w.activeLayer().setScale(2, 0, 10)
        w.show(); activate(w); Q.qWait(30)
        return w

    def at_point(w, x, y):
        l = w.activeLayer()
        c = l.canvas()
        a = c.contentsRect()
        p = QtCore.QPoint(a.left() + round(x / 10 * (a.width() - 1)), a.top() + round((1 - y / 10) * (a.height() - 1)))
        return lambda: right_click(l, c.mapTo(l, p))

    curves = lambda w: list(w.activeLayer().curveNames())
    shown = lambda w: [x.split("\t")[-1] == "1" for x in saved(w) if x.startswith("curve\t")]

    def saved(w):
        """The lines of the project file about the graph."""
        f = tmpfile("menus.sciprj")
        M.rootFolder().save(f)
        text = open(f, encoding="utf-8").read()
        return [b for b in text.split("<multiLayer>")[1:] if b.lstrip().startswith(w.name() + "\t")][0].split("</multiLayer>")[0].splitlines()

    line = lambda w, key: [x for x in saved(w) if x.startswith(key)][0].split("\t")[1:]

    @case
    def of_a_curve():
        w = graph()
        first = at_point(w, 1, 1)
        got = menu(first)
        check("the menu of the curve under the mouse", got[0] == "C_1_2" and "Hide" in got and "Hide Other Curves" in got and "Show All Curves" not in got, got)
        menu(first, "Hide")
        check("Hide", shown(w) == [False, True], shown(w))
        got = menu(first)
        check("a hidden curve has no menu, the graph has", "Show All Curves" in got and "C_1_2" not in got, got)
        menu(first, "Show All Curves")
        check("Show All Curves", shown(w) == [True, True], shown(w))
        menu(at_point(w, 1, 4), "Hide Other Curves")
        check("Hide Other Curves", shown(w) == [False, True], shown(w))
        call("showAllCurves")
        menu(first, "Worksheet"); Q.qWait(20)
        chosen = {i.column() for i in view(t).selectionModel().selectedIndexes()}
        check("Worksheet: the table in front, with the column", in_front() == t.name() and chosen == {1}, (in_front(), chosen))
        activate(w)
        menu(first, "Delete")
        check("Delete: this curve only", curves(w) == ["C_1_3"], curves(w))
        w.confirmClose(False); w.close()

    @case
    def to_the_table():
        """From a point of the graph to its row; the table lies behind the graph, is hidden, or in another folder."""
        n = 300
        b = table("Big", [i / 30 for i in range(n)], [None if i == 5 else i / 30 for i in range(n)])
        w = M.plot(b, ("2",), 2)
        w.resize(500, 400)
        l = w.activeLayer()
        l.setScale(0, 0, 10); l.setScale(2, 0, 10)
        activate(w); Q.qWait(30)
        point = at_point(w, 8, 8)                               # rows 239..243 are nearly there
        go = [x for x in menu(point) if x.startswith("Go to Row ")]
        check("the row of the point is in the menu", len(go) == 1 and abs(int(go[0].split()[-1]) - 241) <= 2, go)
        row = int(go[0].split()[-1])
        chosen = lambda: sorted((i.row() + 1, i.column() + 1) for i in view(b).selectionModel().selectedIndexes())

        def seen():
            v = view(b)
            return v.viewport().rect().contains(v.visualRect(v.currentIndex()).center()) and v.currentIndex().row() + 1 == row

        def goes(name):
            menu(point, go[0]); Q.qWait(30)
            check(name, in_front() == "Big" and chosen() == [(row, 1), (row, 2)] and seen(), (in_front(), chosen(), seen()))
        goes("the table is in front, the two cells are chosen and on the screen")
        activate(b); call("hideActiveWindow"); activate(w)
        check("the table is hidden", b.isHidden())
        goes("a hidden table is shown")
        activate(w)
        menu(point, "Worksheet"); Q.qWait(20)
        check("Worksheet: the whole column", in_front() == "Big" and len(chosen()) == n and {c for _, c in chosen()} == {2}, in_front())
        activate(w)
        first = [x for x in menu(at_point(w, .2, .2)) if x.startswith("Go to Row ")]
        check("an empty cell before the point does not move the row", first in (["Go to Row 7"], ["Go to Row 8"]), first)

        root, other = M.app.activeFolder(), M.Folder("Other")
        root.addChild(other)
        M.app.setActiveFolder(other)
        w = M.plot(b, ("2",), 2)
        w.resize(500, 400)
        l = w.activeLayer()
        l.setScale(0, 0, 10); l.setScale(2, 0, 10)
        activate(w); Q.qWait(30)
        point = at_point(w, 8, 8)
        goes("a table in another folder")
        check("its folder is opened", M.app.activeFolder().name() == root.name(), M.app.activeFolder().name())

    @case
    def to_the_matrix():
        m = matrix("Mz", [[1, 2], [3, 4]])
        activate(m)
        w = new_windows(lambda: call("plotGrayScale"), "MultiLayer")[0]
        activate(w)

        def work(d):
            [b for b in d.findChildren(W.QPushButton) if plain(b.text()) == "Worksheet"][0].click()
        with_dialog(lambda: call("showPlotDialog", QtCore.Q_ARG(int, 1)), work); Q.qWait(20)
        check("Plot details of a map, Worksheet: the matrix in front", in_front() == "Mz", in_front())

    @case
    def of_a_function():
        w = M.newGraph(); w.show(); activate(w)
        l = w.activeLayer()
        l.insertFunctionCurve("x", 0, 10, 11)
        l.setScale(0, 0, 10); l.setScale(2, 0, 10); Q.qWait(30)
        got = menu(at_point(w, 5, 5))
        check("a function is edited, it has no range of rows", "Edit Function..." in got and "Edit Range..." not in got, got)
        new = new_windows(lambda: menu(at_point(w, 5, 5), "Worksheet"), "Table")
        check("Worksheet: a table of the points", len(new) == 1 and new[0].numRows() == 11, new)

    @case
    def of_the_graph():
        w = graph()
        middle = lambda: right_click(w.activeLayer(), QtCore.QPoint(4, 4))
        got = menu(middle)
        check("entries", all(x in got for x in ("Analyze", "Copy", "Export", "Print", "Geometry...", "Properties...", "Delete Layer")), got)
        W.QApplication.clipboard().clear()
        menu(middle, "Copy", "Window")
        check("Copy, Window: a picture", W.QApplication.clipboard().mimeData().hasImage())
        menu(middle, "Copy", "Layer")
        got = menu(middle)
        check("a copied layer can be pasted", "Paste Layer" in got, got)
        menu(middle, "Paste Layer")
        check("Paste Layer", w.numLayers() == 2, w.numLayers())
        f = tmpfile("menu.png")
        if os.path.exists(f):
            os.remove(f)
        menu(middle, "Export", "Layer", works=[choose_files(f)])
        check("Export, Layer: a file", os.path.exists(f))
        answers[:] = ["No"]
        menu(middle, "Delete Layer")
        check("Delete Layer", w.numLayers() == 1, w.numLayers())

    @case
    def of_a_pie():
        activate(t)
        select(t, (2, 1, 2, 4))
        w = new_windows(lambda: call("plotPie"), "MultiLayer")[0]
        Q.qWait(30)
        any_place = lambda: right_click(w.activeLayer(), QtCore.QPoint(5, 5))
        got = menu(any_place)
        check("a pie has nothing to analyze", "Analyze" not in got and "Remove Pie Curve" in got, got)
        menu(any_place, "Remove Pie Curve"); Q.qWait(20)
        check("Remove Pie Curve", w.activeLayer().numCurves() == 0)
        got = menu(any_place)
        check("then it is an empty graph", "Analyze" in got and "Remove Pie Curve" not in got, got)

    @case
    def of_the_layer_button():
        w = graph()
        b = lambda k=0: [x for x in w.findChildren(W.QPushButton) if x.metaObject().className() == "LayerButton" and not x.isHidden()][k]
        press = lambda k=0: lambda: Q.mouseClick(b(k), BTN.RightButton)
        answers[:] = ["Guess"]
        menu(press(), "Add Layer")
        check("Add Layer", w.numLayers() == 2, w.numLayers())
        menu(press(0))
        check("the button chooses its layer", curves(w) == ["C_1_2", "C_1_3"], curves(w))
        answers[:] = ["No"]
        menu(press(1), "Remove Layer")
        check("Remove Layer: that of the button", w.numLayers() == 1 and curves(w) == ["C_1_2", "C_1_3"], (w.numLayers(), curves(w)))

    @case
    def of_titles_and_axes():
        w = graph()
        l = w.activeLayer()
        kids = lambda kind: [x for x in l.findChildren(W.QWidget) if x.metaObject().className() == kind and not x.isHidden()]
        l.setTitle("The title"); l.setXTitle("time"); l.setYTitle("speed"); Q.qWait(20)
        label = kids("QwtTextLabel")[0]                           # there is none before: the settings can say "no title"
        scale = lambda k: max(kids("QwtScaleWidget"), key=lambda x: x.y() if k == 2 else -x.x())
        title_text = lambda: line(w, "PlotTitle")[0].strip()
        axis_texts = lambda: [x.strip() for x in line(w, "AxesTitles")]
        title = lambda: Q.mouseClick(label, BTN.RightButton)
        menu(title, "Copy")
        check("title: Copy", clipboard() == "The title" and title_text() == "The title", clipboard())
        clipboard("-")
        menu(title, "Cut")
        check("title: Cut", clipboard() == "The title" and title_text() == "", (clipboard(), title_text()))
        l.setTitle("again"); Q.qWait(10)
        menu(title, "Delete")
        check("title: Delete", title_text() == "", title_text())

        def axis(k, on_title):
            s = scale(k)
            if on_title:
                pos = QtCore.QPoint(s.width() // 2, s.height() - 5) if k == 2 else QtCore.QPoint(5, s.height() // 2)
            else:
                pos = QtCore.QPoint(s.width() // 2, 3) if k == 2 else QtCore.QPoint(s.width() - 3, s.height() // 2)
            return lambda: Q.mouseClick(s, BTN.RightButton, MOD.NoModifier, pos)
        menu(axis(2, True), "Copy")
        check("axis title: Copy", clipboard() == "time", clipboard())
        menu(axis(0, True), "Cut")
        check("axis title: Cut takes its own", clipboard() == "speed" and "speed" not in axis_texts() and "time" in axis_texts(), (clipboard(), axis_texts()))
        menu(axis(2, True), "Delete")
        check("axis title: Delete", "time" not in axis_texts(), axis_texts())
        menu(axis(2, False), "Rescale to show all")
        at = lambda: [x for x in saved(w) if x.startswith("scale")]
        check("axis: Rescale", at() and all("\t10\t" not in x for x in at()), at())
        n = len(kids("QwtScaleWidget"))
        menu(axis(0, False), "Hide axis"); Q.qWait(10)
        check("axis: Hide", len(kids("QwtScaleWidget")) == n - 1)
        grid = line(w, "grid")
        menu(axis(2, False), "Show grids")
        now = line(w, "grid")
        check("axis: Show grids", now != grid, (grid, now))
        menu(axis(2, False), "Show grids")
        check("and off again", line(w, "grid") == grid, line(w, "grid"))

    @case
    def of_a_window():
        g = graph()
        m = M.newMatrix("M_1", 3, 3)

        def title_menu(w, *path, **k):
            activate(w)
            return menu(lambda: call("showWindowTitleBarMenu"), *path, **k)
        got = title_menu(t)
        check("table", "Depending Graphs" in got and "Properties..." in got, got)
        got = menu(lambda: call("showWindowTitleBarMenu"), "Depending Graphs", g.name()); Q.qWait(20)
        check("the graph of the table is opened", menu(lambda: call("showWindowTitleBarMenu")) != got, got)
        got = title_menu(g)
        check("graph", "Depends on" in got, got)
        for w, kind in ((t, "Table"), (m, "Matrix"), (g, "Graph")):
            title_menu(w, "Properties...")
            for i in range(100):                                # the computer may be busy
                Q.qWait(20)
                b = [x for x in M.app.findChildren(W.QMessageBox) if x.isVisible()]
                if b or boxes:
                    break
            # on a busy computer drive() closes the window first and keeps its text
            text = b[-1].text() if b else boxes[-1] if boxes else ""
            check("Properties of the window of the menu: " + kind, text.startswith(w.name() + "\n") and "Type: " + kind in text, text)
            for x in b:
                x.close()
        got = title_menu(M.newNote("Alone"))
        check("a note depends on nothing", "Depends on" not in got and "Depending Graphs" not in got, got)
        e = M.newGraph("Fn"); e.activeLayer().insertFunctionCurve("x", 0, 1, 5)
        got = title_menu(e)
        check("nor does a graph of a function", "Depends on" not in got, got)

    @case
    def of_the_page():
        w = graph()
        got = menu(lambda: right_click(w, QtCore.QPoint(3, 3)))
        check("page of a graph", all(x in got for x in ("Add Layer", "Remove Layer", "Copy Page", "Export Page")), got)
        answers[:] = ["No"]
        call("deleteLayer")
        got = menu(lambda: right_click(w, QtCore.QPoint(3, 3)))
        check("without layers", "Add Layer" in got and "Remove Layer" not in got, got)
        m = matrix("Mx", [[1, 2], [3, 4]])
        activate(m)
        got = menu(lambda: call("showWindowContextMenu"))
        check("matrix", "Insert Row" in got and "Clear" in got, got)


start(tests, lang="en")

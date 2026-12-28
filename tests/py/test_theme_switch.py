"""Change of the theme in Preferences with windows of every kind open: no crash, and the colours follow the theme."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *
from dialog_fields import call, with_dialog, fields, show_page, button, W, QtCore, QtTest
from PyQt6 import QtGui

DARK = 1


def set_theme(i):
    def work(d):
        box = [w for n, w in fields(d) if "'Theme'" in n][0]
        show_page(box)
        box.setCurrentIndex(i)
        button(d, "Apply").click()
        QtTest.QTest.qWait(50)
    with_dialog(lambda: call("showPreferencesDialog"), work)
    QtTest.QTest.qWait(50)


def light_of(w, role=QtGui.QPalette.ColorRole.Window):
    return w.palette().color(role).lightness()


def follows(name, dark):
    app = W.QApplication.instance()
    P = QtGui.QPalette.ColorRole
    p = app.palette()
    check(name + ": the window is " + ("dark" if dark else "light"),
          (p.color(P.Window).lightness() < 100) == dark, p.color(P.Window).name())
    check(name + ": the text can be read on it",
          abs(p.color(P.WindowText).lightness() - p.color(P.Window).lightness()) > 100)
    bars = M.app.findChildren(W.QToolBar)
    odd = [b.objectName() or b.windowTitle() for b in bars if ("#3d4046" in b.styleSheet()) != dark]     # the colour under the mouse of the dark sheet; Windows 11 has a light one
    check(name + ": all tool bars, also those of the notes", bars and not odd, odd)
    for w in M.app.windows():               # everything is painted once: a deleted style would be used here
        w.show()
        w.grab()
    M.app.grab()


def tests():
    t = M.newTable("Data", 3, 30)
    for i in range(30):
        t.setCell(1, i + 1, i)
        t.setCell(2, i + 1, i * i)
    m = M.newMatrix("Mx", 5, 5)
    M.newNote("plain")
    M.newNote("a.py")
    M.newNote("b.md")
    M.plot(t, "2", 1)
    m.show()
    QtTest.QTest.qWait(50)
    call("plot3DWireframe")
    QtTest.QTest.qWait(200)

    @case
    def table_header():
        """The comment line and the widths of the columns are not a matter of the theme."""
        def look(w):
            h = [v for v in w.findChildren(W.QTableView)][0].horizontalHeader()
            return [h.sectionSize(k) for k in range(h.count())]

        def lines(w):
            h = [v for v in w.findChildren(W.QTableView)][0].horizontalHeader()
            return round(h.height() / (QtGui.QFontMetrics(h.font()).height() + 4))

        def toggle(w):
            [a for a in w.actions() if a.text().replace("&", "") in ("Show/Hide comments", "Show Comments", "Hide Comments")][0].trigger()
            QtTest.QTest.qWait(30)
        a, b = t, M.newTable("Other", 2, 5)
        a.column(0).setComment("first")
        [v for v in a.findChildren(W.QTableView)][0].horizontalHeader().resizeSection(1, 77)
        QtTest.QTest.qWait(30)
        toggle(b)                           # one table with the line of comments, one without it
        QtTest.QTest.qWait(30)
        was = [(lines(w), look(w)) for w in (a, b)]
        check("the two tables differ", was[0][0] != was[1][0], was)
        for i in (DARK, 0, DARK, 0):
            set_theme(i)
            got = [(lines(w), look(w)) for w in (a, b)]
            check("theme %d: comments and widths of the tables stay" % i, got == was, (was, got))
            for w in (a, b):
                w.grab()
        check("theme: the comment itself stays", a.column(0).comment() == "first", a.column(0).comment())
        toggle(b)

    @case
    def header_field_open():
        """The theme changes while a name is being edited in the header: the text is kept, the field goes away."""
        for i in (DARK, 0):
            t.show()
            M.app.findChild(W.QMdiArea).setActiveSubWindow(t)
            h = [v for v in t.findChildren(W.QTableView)][0].horizontalHeader()
            pos = QtCore.QPoint(h.sectionViewportPosition(2) + 20, 5)
            left = QtCore.Qt.MouseButton.LeftButton
            QtTest.QTest.mouseClick(h.viewport(), left, pos=pos)
            QtTest.QTest.mouseDClick(h.viewport(), left, pos=pos)
            opened = [e for e in h.viewport().findChildren(W.QLineEdit, "headerEdit") if e.isVisible()]
            check("theme %d: a field is open in the header" % i, len(opened) == 1, len(opened))
            QtTest.QTest.keyClicks(opened[0], "theme%d" % i)
            set_theme(i)
            open_now = [e for e in h.viewport().findChildren(W.QLineEdit, "headerEdit") if e.isVisible()]
            check("theme %d: the typed name is kept and the field is closed" % i, t.colName(3) == "theme%d" % i and not open_now, (t.colName(3), len(open_now)))

    @case
    def there_and_back():
        for n in range(4):
            set_theme(DARK)
            follows("dark %d" % n, True)
            set_theme(0)
            follows("light %d" % n, False)

    @case
    def every_style():
        """The light theme has the grey of the system in every style, not the beige of Windows 2000."""
        def style(name=None):
            got = []

            def work(d):
                box = [w for n, w in fields(d) if isinstance(w, W.QComboBox) and w.findText("Fusion") >= 0][0]
                show_page(box)
                got.extend([box.currentText()] + [box.itemText(i) for i in range(box.count())])
                if name:
                    box.setCurrentText(name)
                    button(d, "Apply").click()
                    QtTest.QTest.qWait(50)
            with_dialog(lambda: call("showPreferencesDialog"), work)
            return got

        def grey(name):
            c = W.QApplication.palette().color(QtGui.QPalette.ColorRole.Window)
            check(name + ": a neutral background", max(c.red(), c.green(), c.blue()) - min(c.red(), c.green(), c.blue()) <= 4 and c.lightness() > 225, c.name())
        was, *names = style()
        grey("the style at the start")
        for name in names:
            style(name)
            grey(name)
            set_theme(DARK)
            set_theme(0)
            grey(name + ", after the dark theme")
            follows(name, False)
        style(was)

    @case
    def windows_made_and_closed_between():
        n = M.newNote("late.py")
        set_theme(DARK)
        n.confirmClose(False) if hasattr(n, "confirmClose") else None
        n.close()
        QtTest.QTest.qWait(50)
        M.newNote("in_dark.py")
        follows("a note made in the dark theme", True)
        set_theme(0)
        follows("then back", False)

    @case
    def same_theme_twice():
        for i in (DARK, DARK, 0, 0):
            set_theme(i)
        follows("the same theme applied twice", False)

    @case
    def with_a_tool_button_menu_open():
        bars = [b for b in M.app.findChildren(W.QToolBar) if b.isVisible()]
        menus = [a.menu() for b in bars for a in b.actions() if a.menu()][:3]
        for x in menus:
            x.popup(QtCore.QPoint(10, 10))
            QtTest.QTest.qWait(20)
            x.close()
            set_theme(DARK)
            set_theme(0)
        follows("after menus were open", False)


start(tests, None)

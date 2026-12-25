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
    odd = [b.objectName() or b.windowTitle() for b in bars if bool(b.styleSheet()) != dark]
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
    def there_and_back():
        for n in range(4):
            set_theme(DARK)
            follows("dark %d" % n, True)
            set_theme(0)
            follows("light %d" % n, False)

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

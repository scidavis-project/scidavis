"""The IPython console is a plugin: without it nothing of it is left in the program, and it can be switched on again."""
import os, sys, tempfile
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
os.environ["SCIDAVIS_KERNEL_SETTINGS"] = os.path.join(tempfile.mkdtemp(), "kernel.json")
from harness import *
from PyQt6 import QtCore, QtGui, QtTest, QtWidgets

Qt = QtCore.Qt


def wait(ms=300):
    QtTest.QTest.qWait(ms)


def window():
    return [w for w in QtWidgets.QApplication.topLevelWidgets() if w.metaObject().className() == "ApplicationWindow" and w.isVisible()][0]


def action(text):
    return [a for a in window().findChildren(QtGui.QAction) if a.text().replace("&", "").startswith(text)]


def switch(on):
    """Manage plugins..., the tick of the console."""
    found = []
    def tick():
        d = QtWidgets.QApplication.activeModalWidget()
        tree = d.findChild(QtWidgets.QTreeWidget)
        for i in range(tree.topLevelItemCount()):
            it = tree.topLevelItem(i)
            if "IPython console" in it.text(0):
                found.append(it.text(0))
                it.setCheckState(0, Qt.CheckState.Checked if on else Qt.CheckState.Unchecked)
        d.close()
    QtCore.QTimer.singleShot(400, tick)
    action("Manage plugins")[0].trigger()
    wait()
    return found


def seen():
    """What of the console can be seen: its menu, the panel action, the button of a note."""
    menu = [m.menuAction().isVisible() for m in window().findChildren(QtWidgets.QMenu) if m.title().replace("&", "") == "IPython Console"]
    return menu + [a.isVisible() for a in [window().findChild(QtGui.QAction, "showIPythonConsole")] + action("To IPython")]


def tests():
    n = M.newNote("code.py")
    check("with the plugin: the menu, the panel, the button", len(seen()) >= 3 and all(seen()), seen())
    action("In a panel at the bottom")[0].trigger()
    wait()
    import scidavisIPython as S
    where = os.path.normcase(os.path.abspath(S.__file__))
    check("the code is in the plugin", os.path.join("plugins", "console") in where, where)
    dock = window().findChild(QtWidgets.QDockWidget, "ipythonDock")
    check("the console is open", dock.isVisible() and S._is_alive(S._window))

    check("it is in the list of plugins", switch(False))
    check("switched off: nothing is left to see", not any(seen()), seen())
    check("its window is gone", not dock.isVisible() and not S._is_alive(S._window))
    action("In a panel at the bottom")[0].trigger()
    wait()
    check("and does not open", not dock.isVisible() and not S._is_alive(S._window))
    M.newNote("second.py")
    check("a new note has no button of it either", not any(seen()), seen())
    t = M.newTable("T", 2, 3)
    set_formula(t, 2, "i * 2")
    check("scripts and formulas work without it", column(t, 2) == [2, 4, 6], column(t, 2))
    QtCore.QMetaObject.invokeMethod(window(), "syncIPythonNote", Qt.ConnectionType.DirectConnection)

    switch(True)
    check("switched on again", all(seen()), seen())
    action("In a panel at the bottom")[0].trigger()
    wait()
    S._window.execute("print('rows', table('T').numRows())")
    wait()
    check("the console works again", dock.isVisible() and "rows 3" in S._window._control.toPlainText())


start(tests, lang="Python")

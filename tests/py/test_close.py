"""Closing a window: "Save changes?" - "Yes" for a project without a file, and a command of the console that still runs."""
import os, sys, tempfile, threading, time
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
TMP = tempfile.mkdtemp(prefix="scidavis close ")
os.environ["SCIDAVIS_KERNEL_SETTINGS"] = os.path.join(TMP, "kernel.json")
from harness import *
from PyQt6 import QtCore, QtGui, QtTest, QtWidgets


def windows():
    return [w for w in QtWidgets.QApplication.topLevelWidgets() if w.metaObject().className() == "ApplicationWindow" and w.isVisible()]


def drop(w, path):
    m = QtCore.QMimeData()
    m.setUrls([QtCore.QUrl.fromLocalFile(path)])
    a = (QtCore.Qt.DropAction.CopyAction, m, QtCore.Qt.MouseButton.LeftButton, QtCore.Qt.KeyboardModifier.NoModifier)
    enter, e = QtGui.QDragEnterEvent(QtCore.QPoint(5, 5), *a), QtGui.QDropEvent(QtCore.QPointF(5, 5), *a)
    QtWidgets.QApplication.sendEvent(w, enter)
    QtWidgets.QApplication.sendEvent(w, e)


def closing(w, name, cancel=False):
    """Close w, answer "Yes" and give the file a name (or cancel the file dialog)."""
    seen = []
    def answer():
        b = QtWidgets.QApplication.activeModalWidget()
        if isinstance(b, QtWidgets.QFileDialog):
            seen.append("file")
            if cancel:
                b.reject()
            else:
                b.findChild(QtWidgets.QLineEdit).setText(name)
                b.accept()
        elif isinstance(b, QtWidgets.QMessageBox):
            seen.append(b.text())
            [x for x in b.buttons() if x.text().replace("&", "") in ("Yes", "Do not keep")][0].click()
    t = QtCore.QTimer()
    t.timeout.connect(answer)
    t.start(150)
    r = w.close()
    t.stop()
    return r, seen


def tests():
    M.newTable("Data", 2, 5)
    first = windows()[0]
    project = os.path.join(TMP, "p.sciprj")
    M.rootFolder().save(project)
    drop(first, project)              # a second window: the program goes on after the first one is closed
    check("two windows", len(windows()) == 2)
    QtCore.QMetaObject.invokeMethod(first, "modifiedProject", QtCore.Qt.ConnectionType.DirectConnection)
    new = os.path.join(TMP, "new.sciprj").replace("\\", "/")
    r, seen = closing(first, new, cancel=True)
    check("the file dialog is cancelled: the window stays", not r and first.isVisible() and "file" in seen, (r, seen))
    r, seen = closing(first, new)
    check("saved under a new name and closed", r and os.path.isfile(new), (r, seen, os.listdir(TMP)))
    QtTest.QTest.qWait(300)
    check("one window is left", len(windows()) == 1)

    # the start page: the window it was opened in goes, the project has the only window
    old = windows()[0]
    for way in ("start page", "drop on an unused window"):
        QtCore.QMetaObject.invokeMethod(old, "newProject", QtCore.Qt.ConnectionType.DirectConnection)
        QtTest.QTest.qWait(500)
        old = windows()[0]
        check("a new project", len(windows()) == 1 and old.property("projectFile") == "untitled", [w.windowTitle() for w in windows()])
        if way == "start page":
            QtCore.QMetaObject.invokeMethod(old, "showStartPage", QtCore.Qt.ConnectionType.DirectConnection)
            page = [d for d in QtWidgets.QApplication.topLevelWidgets() + old.findChildren(QtWidgets.QWidget) if d.metaObject().className() == "WelcomePage"][-1]
            item = [(l, l.item(i)) for l in page.findChildren(QtWidgets.QListWidget) for i in range(l.count())
                    if os.path.basename(str(l.item(i).data(QtCore.Qt.ItemDataRole.UserRole) or "")) == "p.sciprj"]
            check("the project is on the start page", bool(item))
            if item:
                item[0][0].itemActivated.emit(item[0][1])
        else:
            drop(old, project)
        QtTest.QTest.qWait(800)
        check(way + ": one window, the project", len(windows()) == 1 and windows()[0].property("projectFile").endswith("p.sciprj"),
              [w.windowTitle() for w in windows()])
        old = windows()[0]

    import scidavisIPython as S
    w = S.create()
    if os.name != "nt":
        return
    import ctypes
    main = ctypes.windll.kernel32.GetCurrentThreadId()
    def press(kind, value):
        time.sleep(1.5)
        ctypes.windll.user32.PostThreadMessageW(main, kind, value, 0)
    code = "import time\nend = time.time() + 12\nwhile time.time() < end: time.sleep(.01)\nprint('to the', 'end')"
    for what, kind, value in (("the close button", 0x00A1, 20), ("Alt+F4", 0x0104, 0x73)):
        threading.Thread(target=press, args=(kind, value), daemon=True).start()
        t = time.time()
        w.execute(code)
        QtTest.QTest.qWait(300)
        check("a long command is interrupted by " + what, time.time() - t < 6 and "KeyboardInterrupt" in w._control.toPlainText()[-1500:], time.time() - t)
    threading.Thread(target=press, args=(0x00A1, 9), daemon=True).start()       # the maximize button
    t = time.time()
    w.execute(code.replace("12", "3"))
    QtTest.QTest.qWait(300)
    check("not by another button", time.time() - t > 2.9 and "to the end" in w._control.toPlainText()[-300:], w._control.toPlainText()[-300:])
    w.execute("print(6 * 7)")
    QtTest.QTest.qWait(300)
    check("the console works on", "42" in w._control.toPlainText()[-100:])


start(tests, lang="Python")

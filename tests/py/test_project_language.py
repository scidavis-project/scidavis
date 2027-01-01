"""Only the user changes the language of a project: plugins and the IPython console have their Python beside it.
With Python in place of muParser 2^3 is 1, not 8, and a line of a note prints nothing."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

Q = QtTest.QTest
DIRECT = QtCore.Qt.ConnectionType.DirectConnection
PROJ = tmpfile("language.sciprj")


def tests():
    def language(name):
        QtCore.QMetaObject.invokeMethod(M.app, "setScriptingLang", DIRECT, QtCore.Q_ARG(str, name))
        Q.qWait(50)                                             # the windows are told by events

    def note(name, text):
        n = M.newNote(name)
        n.setText(text)
        n.show(); activate(n); Q.qWait(10)
        return n, [c for c in n.findChildren(W.QWidget) if c.metaObject().className() == "CodeEdit"][0]

    def run(e, slot="execute"):
        QtCore.QMetaObject.invokeMethod(e, "setCursorPosition", DIRECT, QtCore.Q_ARG(int, 0), QtCore.Q_ARG(int, 0))
        QtCore.QMetaObject.invokeMethod(e, slot, DIRECT)

    def still_muparser(what):
        Q.qWait(50)
        t = table("T%d" % len(M.app.windows()), [1, 2], [0, 0])
        set_formula(t, 2, "2^3")
        check(what + ": a formula", column(t, 2) == [8, 8], column(t, 2))
        n, e = note("N%d" % len(M.app.windows()), "1+1")
        run(e)
        check(what + ": a line of a note", n.text().split() == ["1+1", "#>", "2"], n.text())
        M.app.rootFolder().save(PROJ)
        said = [l for l in open(PROJ, encoding="utf-8") if l.startswith("<scripting-lang>")]
        check(what + ": the saved project", said in ([], ["<scripting-lang>\tmuParser\n"]), said)

    def plugin(call):
        return [a for a in M.app.findChildren(QtGui.QAction) if a.property("pluginCall") == call]

    def close_dialogs():
        for w in W.QApplication.topLevelWidgets():
            if isinstance(w, W.QDialog) and w.isVisible():
                w.close()

    @case
    def tool_of_a_plugin():
        language("muParser")
        still_muparser("at first")
        drive([a for a in plugin("show") if a.text().startswith("Error propagation")][0].trigger)
        Q.qWait(100)
        check("the tool was opened", "errprop_plugin" in sys.modules or any("errprop" in m for m in sys.modules))
        close_dialogs()
        still_muparser("after a tool")

    @case
    def console():
        plugin("toggle")[0].trigger()
        Q.qWait(1500)
        dock = M.app.findChild(W.QDockWidget, "ipythonDock")
        check("the console is open", dock is not None and dock.isVisible())
        still_muparser("with the console")
        import scidavisConsole
        seen, real = [], scidavisConsole.theme
        scidavisConsole.theme = lambda: seen.append(1)
        try:
            QtCore.QMetaObject.invokeMethod(M.app, "applyTheme", DIRECT)
        finally:
            scidavisConsole.theme = real
        check("the console hears the events of the program", seen != [])
        plugin("toggle")[0].trigger()
        Q.qWait(100)

    @case
    def python_scripts():
        n, e = note("Script.py", "x = 2^3\nprint(x)")
        run(e, "executeAll")
        still_muparser("after x.py")

    @case
    def journal():
        for on in (True, False):
            QtCore.QMetaObject.invokeMethod(M.app, "setJournalEnabled", DIRECT, QtCore.Q_ARG(bool, on))
            if on:
                t = table("Steps", [1, 2], [0, 0])
                set_formula(t, 2, 'col("1")*2')
        j = [w for w in M.app.windows() if w.name() == "Journal.py"]
        e = [c for c in j[0].findChildren(W.QWidget) if c.metaObject().className() == "CodeEdit"][0] if j else None
        if e:
            t.setCell(2, 1, 0)
            run(e, "executeAll")
        check("the journal is Python in a project of muParser", e is not None and column(t, 2) == [2, 4], (len(j), column(t, 2)))

    @case
    def button_of_a_note():
        """It said "Built-in Python" over a note that muParser calculates."""
        n, e = note("Button", "1+1")
        b = n.findChild(W.QToolButton, "pythonOfNote")
        acts = b.menu().actions()
        check("the language of the project", b.text() == acts[0].text() == "muParser" and "always Python" in b.toolTip(), (b.text(), b.toolTip()))
        language("Python")
        check("another language of the project", b.text() == acts[0].text() == "Built-in Python" and "always Python" not in b.toolTip(), b.text())
        language("muParser")
        check("and back", b.text() == "muParser", b.text())
        acts[1].trigger()
        check("the Python of the console", b.text() == "Python of the console" and acts[0].text() == "muParser", b.text())
        acts[0].trigger()
        M.app.renameWindow(n, "Button.py")
        check("renamed to x.py", b.text() == "Built-in Python", b.text())
        M.app.renameWindow(n, "Button")
        check("renamed back", b.text() == "muParser", b.text())
        s = note("Script2.py", "1")[0].findChild(W.QToolButton, "pythonOfNote")
        check("x.py in a project of muParser", s.text() == "Built-in Python", s.text())
        M.app.switchToLanguage("uk"); Q.qWait(50)
        check("in Ukrainian", b.text() == "muParser" and s.text() == "Вбудований Python" and "завжди працює на Python" in b.toolTip(), (b.text(), s.text(), b.toolTip()))
        M.app.switchToLanguage("en")

    @case
    def font():
        """The characters had styles of Python that were gone: another font, letters over each other."""
        n, e = note("Look", "1+1\nsin(pi/2)\nsqrt(2)  # text\nexp(1)")
        e.clearFocus()
        pic = lambda: e.viewport().grab().toImage()
        before = pic()
        language("Python")
        check("Python has its colours", pic() != before)
        language("muParser")
        check("back to muParser: the text looks as before", pic() == before)
        button = n.findChild(W.QToolButton, "pythonOfNote").menu().actions()
        button[1].trigger()
        check("a note that runs in the console has the colours of Python too", pic() != before)
        button[0].trigger()
        check("and loses them", pic() == before)


start(tests, lang="muParser")

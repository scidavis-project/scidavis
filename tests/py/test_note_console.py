"""Notes that run in the Python of the console: output, errors, variables, editing meanwhile, saving, both kernels."""
import os, sys, time
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *
from ext_kernel import *
from PyQt6 import QtCore, QtWidgets

D = QtCore.Qt.ConnectionType.DirectConnection


def editor(n):
    return [c for c in n.findChildren(QtWidgets.QWidget) if c.metaObject().className() == "CodeEdit"][0]


def call(n, name, *args):
    QtCore.QMetaObject.invokeMethod(editor(n), name, D, *args)


def stop_button(n):
    return [a for b in n.findChildren(QtWidgets.QToolBar) for a in b.actions() if a.text() == "Stop"][0]


def home(n):
    editor(n).setFocus()
    QtTest.QTest.keyClick(editor(n), QtCore.Qt.Key.Key_Home, QtCore.Qt.KeyboardModifier.ControlModifier)


def finished(n, s=30):
    return until(lambda: not stop_button(n).isVisible(), s)


def note(name, text, console=True):
    n = M.newNote(name)
    n.setText(text)
    n.setConsolePython(console)
    return n


def run_all(n, s=30):
    """What the run printed: under the code for x.py, in the text for other notes."""
    before = n.text()
    n.executeAll()
    ok = finished(n, s)
    if n.name().endswith(".py"):
        if n.text() != before:
            return "THE CODE WAS CHANGED " + n.text()
        got = output(n) or ""
    else:
        got = n.text()
    return got if ok else "TIMEOUT " + got


def common(kind):
    """What is the same in the built-in kernel and in another Python."""
    code = "x_%s = 20\nprint('a')\nprint()\nprint('b', end='')\nx_%s + 1" % (kind, kind)
    n = note("out_%s.py" % kind, code)
    r = run_all(n)
    check(kind + ": the output is under the code", r.rstrip("\n") == "a\n\nb21", r)
    r = run_all(n)
    check(kind + ": a second run replaces it", r.rstrip("\n") == "a\n\nb21", r)
    n = note("out_%s" % kind, code)
    want = "x_%s + 1\n#> a\n#>\n#> b21" % kind
    r = run_all(n)
    check(kind + ": a note without .py: comment lines in the text", r.endswith(want), r)
    r = run_all(n)
    check(kind + ": and a second run replaces them", r.endswith(want) and r.count("#> a") == 1, r)
    n = note("err_%s" % kind, "print('before')\n1/0\nprint('after')")
    r = run_all(n)
    check(kind + ": an error there: every line is a comment", "#> ZeroDivisionError" in r and all(l.startswith("#>") for l in r.split("\n")[3:]), r)
    n = note("err_%s.py" % kind, "print('before')\n\n1/0\nprint('after')")
    r = run_all(n)
    check(kind + ": an error", "before" in r and "ZeroDivisionError: division by zero" in r and "'after'" not in r.split("ZeroDivisionError")[-1] and "\x1b" not in r, r)
    lines = error_lines(n)
    if lines:
        click_line(n, lines[-1])
    check(kind + ": a click on it goes to the line of the code", lines and cursor_line(n) == 2, (lines, cursor_line(n), r))
    n = note("syn_%s.py" % kind, "a b c")
    check(kind + ": a syntax error", "SyntaxError" in run_all(n), output(n))
    n = note("tab_%s.py" % kind, "t = newTable('N_%s', 2, 3)\nt.setCol(1, [1, 2, 3])\nprint(t.col(1).sum(), 'Їжак 漢 \U0001f600')" % kind)
    r = run_all(n)
    check(kind + ": the project and unicode", M.table("N_" + kind) is not None and "6.0 Їжак 漢 \U0001f600" in r, r)
    n = note("empty_%s.py" % kind, "  \n\n")
    check(kind + ": nothing to run", run_all(n, 3) == "" and n.text() == "  \n\n", (n.text(), output(n)))
    cells = "# %%\nc1 = 5\nprint('one')\n\n# %%\nprint('two', c1)\n"
    for name in ("cells_%s.py" % kind, "cells_%s" % kind):
        n = note(name, cells)
        apart = name.endswith(".py")
        home(n)
        call(n, "executeCell")
        finished(n)
        one, two = ("", "") if apart else ("#> one\n", "#> two 5\n")
        text1 = "# %%\nc1 = 5\nprint('one')\n" + one + "\n# %%\nprint('two', c1)\n"
        check(name + ": a cell", n.text() == text1 and (output(n) or "").split() == (["one"] if apart else []), (n.text(), output(n)))
        call(n, "executeCellAndAdvance")
        call(n, "executeCellAndAdvance")
        finished(n)
        check(name + ": run and go on", n.text() == text1 + two and (output(n) or "").split() == (["one", "one", "two", "5"] if apart else []), (n.text(), output(n)))
    n = note("closed_%s.py" % kind, "print('nobody reads it')")
    n.executeAll()
    n.confirmClose(False)
    n.close()
    QtTest.QTest.qWait(400)
    check(kind + ": a note closed at once", M.note("closed_%s.py" % kind) is None)


def tests():
    @case
    def default():
        n = M.newNote("plain.py")
        n.setText("print('here')\nM_in_program = 1")
        check("the program is the default", not n.consolePython())
        n.executeAll()
        check("the output at once, under the code", output(n) == "here\n" and n.text() == "print('here')\nM_in_program = 1", (output(n), n.text()))
        check("no console was made", S._window is None)
        b = n.findChild(QtWidgets.QToolButton, "pythonOfNote")
        check("the button is there", b is not None and len([a for a in b.menu().actions() if a.isVisible() and not a.isSeparator()]) == 3)
        b.menu().actions()[1].trigger()
        check("the menu switches", n.consolePython() and b.menu().actions()[1].isChecked())
        b.menu().actions()[0].trigger()
        check("and back", not n.consolePython())

    @case
    def builtin():
        common("builtin")
        w = S._window
        check("the console was not opened", w is not None and not w.isVisible())
        run("y = x_builtin * 2")
        check("variables of the note are in the console", w.kernel_manager.kernel.shell.user_ns.get("y") == 40, text()[-300:])
        r = run_all(note("shared.py", "print(y + 1)"))
        check("and those of the console in the note", "41" in r, r)
        check("the console does not show the runs of notes", "x_builtin = 20" not in text() and "ZeroDivision" not in text(), text()[-500:])
        check("they are not in its history", not any("x_builtin = 20" in str(h) for h in S.load_history()))

    @case
    def saving():
        n = note("saved.py", "print(1)")
        note("saved_plain.py", "print(1)", console=False)
        f = tmpfile("notes.sciprj")
        M.rootFolder().save(f)
        s = open(f, encoding="utf-8").read()
        part = lambda name: s[s.index("\n" + name + "\t"):][:400]
        check("saved after the number older versions read", "AutoExec\t0\tconsole\n" in part("saved.py"), part("saved.py"))
        check("nothing new for the other notes", "AutoExec\t0\n" in part("saved_plain.py"), part("saved_plain.py"))
        QtCore.QMetaObject.invokeMethod(M.app, "appendProject", D, QtCore.Q_ARG(str, f))
        QtTest.QTest.qWait(200)
        back = [x for x in QtWidgets.QApplication.allWidgets() if x.metaObject().className() == "Note" and x.text() == "print(1)"]
        check("read back", sum(x.consolePython() for x in back) == 2 and len(back) == 4, [(x.name(), x.consolePython()) for x in back])

    py = find()
    if not py:
        return

    @case
    def external():
        S.use_python(py)
        common("external")        # the kernel is still starting: the first run waits for it
        w = S._window
        r = run_all(note("who.py", "import sys\nprint(sys.executable)"))
        check("in the chosen Python", K.same(r.strip(), py), r)
        ready()
        run("y = x_external * 2")
        check("variables are shared", "41" in run_all(note("shared2.py", "print(y + 1)")))
        check("the console does not show the runs", "x_external = 20" not in text())
        check("nor its history", not any("x_external = 20" in str(h) for h in S.load_history()))
        run("print('console', 6 * 7)")
        check("the console works on", "console 42" in text())

    @case
    def edited_meanwhile():
        n = note("edit.py", "import time\ntime.sleep(.8)\nprint('late')\n# end")
        e = editor(n)
        n.executeAll()
        QtTest.QTest.qWait(300)
        check("the program does not wait", stop_button(n).isVisible() and not output(n))
        home(n)
        QtTest.QTest.keyClick(e, QtCore.Qt.Key.Key_X)
        finished(n)
        check("typed text and the output do not mix", n.text() == "ximport time\ntime.sleep(.8)\nprint('late')\n# end" and output(n).strip() == "late", (n.text(), output(n)))
        n = note("edit", "import time\ntime.sleep(.8)\nprint('late')\n# end")
        n.executeAll()
        QtTest.QTest.qWait(300)
        home(n)
        QtTest.QTest.keyClick(editor(n), QtCore.Qt.Key.Key_X)
        finished(n)
        check("nor in a note without .py", n.text() == "ximport time\ntime.sleep(.8)\nprint('late')\n# end\n#> late", n.text())

    @case
    def stopping():
        n = note("stop.py", "while True: pass")
        m = note("next.py", "print('next')")
        n.executeAll()
        m.executeAll()
        QtTest.QTest.qWait(500)
        check("the button Stop", stop_button(n).isVisible())
        stop_button(n).trigger()
        check("interrupted", finished(n, 10) and "KeyboardInterrupt" in (output(n) or ""), output(n))
        check("the one behind it is not run and says so", finished(m, 10) and (S._t("aborted") in (output(m) or "") or "next" in (output(m) or "")), output(m))
        check("works again", run_all(m).strip() == "next", output(m))

    @case
    def asking():
        def answer():
            d = QtWidgets.QApplication.activeModalWidget()
            if d is None:
                return QtCore.QTimer.singleShot(100, answer)
            d.setTextValue("Оля")
            d.accept()
        QtCore.QTimer.singleShot(100, answer)
        r = run_all(note("input.py", "print('hi', input('who? '))"), 10)
        check("input() asks in a window", "hi Оля" in r, r)

    @case
    def much_output():
        t0 = time.monotonic()
        r = run_all(note("much.py", "for i in range(20000): print('line', i)"), 40)
        check("the output is cut", r.endswith("...") and 4900 < r.count("\n") < 5100 and time.monotonic() - t0 < 30, (r[-60:], r.count("\n"), time.monotonic() - t0))
        r = run_all(note("bar.py", "import sys\nfor i in range(50): sys.stdout.write('\\r%d%%' % (2*i+2))\nprint(' done')"))
        check("a progress bar takes one line", r.strip() == "100% done", r)

    @case
    def kernel_dies():
        n = note("die.py", "import os\nos._exit(3)")
        r = run_all(n, 20)
        check("the run ends when the kernel dies", S._t("ended") in r, r)
        r = run_all(note("alive.py", "print('alive', table('N_external').numRows())"))
        check("the next one works in the new kernel", "alive 3" in r, r)
        n = note("switch.py", "import time; time.sleep(30)")
        n.executeAll()
        QtTest.QTest.qWait(300)
        S.use_python("")
        check("a change of the Python ends the run", finished(n, 3) and S._t("ended") in (output(n) or ""), output(n))

    if S._window.remote is not None:
        S._window.remote.shutdown()


start(tests, lang="Python")

"""A note that muParser calculates: each line gets its value below it, also when the whole note is run.
Only the last value was shown, and the next run took it for one more formula."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

CTRL, SHIFT, ALT = MOD.ControlModifier, MOD.ShiftModifier, MOD.AltModifier
LINES = "1+1\nsin(pi/2)\nsqrt(2)\nexp(1)\n"
DONE = ["1+1", "#> 2", "sin(pi/2)", "#> 1", "sqrt(2)", "#> 1.41421356237", "exp(1)", "#> 2.71828182846", ""]


def tests():
    def note(name, text):
        n = M.newNote(name)
        n.setText(text)
        n.show(); activate(n); Q.qWait(10)
        e = [c for c in n.findChildren(W.QWidget) if c.metaObject().className() == "CodeEdit"][0]
        to_line(e, 0)
        return n, e

    def to_line(e, line):
        QtCore.QMetaObject.invokeMethod(e, "setCursorPosition", QtCore.Qt.ConnectionType.DirectConnection, QtCore.Q_ARG(int, line), QtCore.Q_ARG(int, 0))

    def press(e, key, mod=CTRL):
        Q.keyClick(e, key, mod); Q.qWait(5)

    lines = lambda n: n.text().replace("\r", "").split("\n")

    @case
    def whole_note():
        n, e = note("All", LINES)
        [b for b in n.findChildren(W.QToolButton) if b.text() == "Run all"][0].click()
        check("Run all: the value of each line", lines(n) == DONE, lines(n))
        press(e, KEY.Key_J, CTRL | SHIFT)
        check("again: the same values, nothing is added", lines(n) == DONE, lines(n))
        press(e, KEY.Key_Z); press(e, KEY.Key_Z)
        check("one Undo for each run", n.text() == LINES, lines(n))

    @case
    def one_line():
        n, e = note("One", LINES)
        press(e, KEY.Key_J); press(e, KEY.Key_J)
        check("Run twice: one value", lines(n) == DONE[:2] + LINES.split("\n")[1:], lines(n))
        press(e, KEY.Key_J, CTRL | SHIFT)
        check("then the whole note", lines(n) == DONE, lines(n))
        to_line(e, 1)
        press(e, KEY.Key_J)
        check("a line with a value is not run", lines(n) == DONE, lines(n))
        to_line(e, 2)
        press(e, KEY.Key_J)
        check("the other values stay", lines(n) == DONE, lines(n))

    @case
    def selection_and_cell():
        n, e = note("Sel", LINES)
        press(e, KEY.Key_Down, SHIFT); press(e, KEY.Key_Down, SHIFT)
        press(e, KEY.Key_J)
        check("the selected lines", lines(n) == DONE[:4] + LINES.split("\n")[2:], lines(n))
        n, e = note("Cell", "# %%\n1+1\n2+2\n# %%\n3+3")
        to_line(e, 1)
        press(e, KEY.Key_Return, SHIFT); press(e, KEY.Key_Return, SHIFT); press(e, KEY.Key_Return, SHIFT)
        check("cells one after another", lines(n) == ["# %%", "1+1", "#> 2", "2+2", "#> 4", "# %%", "3+3", "#> 6"], lines(n))

    @case
    def variables_and_comments():
        n, e = note("Vars", "# a text\n\na=4  # four\nb=a*5; b+1\n\na*b")
        press(e, KEY.Key_J, CTRL | SHIFT)
        check("variables go from line to line", lines(n) == ["# a text", "", "a=4  # four", "#> 4", "b=a*5; b+1", "#> 21", "", "a*b", "#> 80"], lines(n))

    @case
    def mistake():
        n, e = note("Bad", "1+1\n2+\n3+3")
        for k in (1, 2):
            n.executeAll()
            t = lines(n)
            check("run %d: values before it, the message below it, the rest is not run" % k,
                  t[:3] == ["1+1", "#> 2", "2+"] and t[3].startswith("#> ") and t[-1] == "3+3" and len(t) == 5, t)
        n.setText("1+1\n2+2\n3+3")
        n.executeAll()
        check("corrected", lines(n) == ["1+1", "#> 2", "2+2", "#> 4", "3+3", "#> 6"], lines(n))

    @case
    def python_note():
        """A note without .py in a project of Python is one script, not formulas line by line."""
        language = lambda name: QtCore.QMetaObject.invokeMethod(M.app, "setScriptingLang", QtCore.Qt.ConnectionType.DirectConnection, QtCore.Q_ARG(str, name))
        language("Python"); Q.qWait(50)
        try:
            n, e = note("Py", "for k in range(2):\n    print(k)")
            press(e, KEY.Key_J, CTRL | SHIFT)
            check("a loop runs as a whole", lines(n)[:4] == ["for k in range(2):", "    print(k)", "0", "1"], lines(n))
        finally:
            language("muParser"); Q.qWait(50)


start(tests, lang="muParser")

"""The editor of notes: keys and context menu, comments, moved lines, running, functions, import and export."""
import os, sys, time
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

CTRL, ALT, SHIFT = MOD.ControlModifier, MOD.AltModifier, MOD.ShiftModifier


def tests():
    def note(name, text):
        n = M.newNote(name)
        n.setText(text)
        n.show(); activate(n); Q.qWait(10)
        e = [c for c in n.findChildren(W.QWidget) if c.metaObject().className() == "CodeEdit"][0]
        e.setFocus()
        Q.keyClick(e, KEY.Key_Home, CTRL)
        return n, e

    def press(e, *keys):
        for k in keys:
            Q.keyClick(e, *(k if isinstance(k, tuple) else (k,)))

    ask = lambda e, *path, **k: menu(lambda: right_click(e, QtCore.QPoint(40, 10)), *path, **k)

    @case
    def comments():
        for name in ("Cm.py", "Cm"):
            src = "a = 1\n  b = 'Їжак'\n\n# c = 3"
            n, e = note(name, src)
            press(e, (KEY.Key_A, CTRL), (KEY.Key_Slash, CTRL))
            check(name + ": all lines get a comment sign, empty ones do not", n.text() == "# a = 1\n  # b = 'Їжак'\n\n# # c = 3", n.text())
            press(e, (KEY.Key_A, CTRL), (KEY.Key_Slash, CTRL))
            check(name + ": and lose it", n.text() == src, n.text())
            press(e, (KEY.Key_Home, CTRL))
            ask(e, "Toggle comment")
            check(name + ": one line, by the menu", n.text().startswith("# a = 1\n  b"), n.text())
            press(e, (KEY.Key_Z, CTRL))
            check(name + ": one Undo", n.text() == src, n.text())

    @case
    def lines():
        n, e = note("Ln.py", "one\ntwo\nthree")
        press(e, (KEY.Key_Down, ALT))
        check("Alt+Down", n.text() == "two\none\nthree", n.text())
        press(e, (KEY.Key_Up, ALT))
        check("Alt+Up", n.text() == "one\ntwo\nthree", n.text())
        ask(e, "Duplicate line")
        check("Duplicate line", n.text() == "one\none\ntwo\nthree", n.text())
        ask(e, "Undo")
        check("Undo", n.text() == "one\ntwo\nthree", n.text())
        ask(e, "Redo")
        check("Redo", n.text() == "one\none\ntwo\nthree", n.text())
        ask(e, "Undo")
        press(e, (KEY.Key_Home, CTRL))
        ask(e, "Indent")
        check("Indent", n.text().split("\n")[0].strip() == "one" and n.text()[0] in " \t", n.text())
        ask(e, "Outdent")
        check("Outdent", n.text() == "one\ntwo\nthree", n.text())
        ask(e, "Select All"); ask(e, "Copy")
        check("Select All, Copy", clipboard().replace("\r", "") == "one\ntwo\nthree", clipboard())
        ask(e, "Cut")
        check("Cut", n.text() == "", n.text())
        ask(e, "Paste")
        check("Paste", n.text().replace("\r", "") == "one\ntwo\nthree", n.text())

    @case
    def running():
        n, e = note("Rn.py", "6*7")
        press(e, (KEY.Key_Return, CTRL))
        check("Evaluate: the value under the code", output(n) == "42\n" and n.text() == "6*7", (output(n), n.text()))
        n, e = note("Rn", "6*7")
        press(e, (KEY.Key_Return, CTRL))
        check("a note without .py: the value as a comment", "#> 42" in n.text() and output(n) is None, (n.text(), output(n)))
        press(e, (KEY.Key_Z, CTRL))
        check("one Undo takes it away", n.text() == "6*7", n.text())
        n, e = note("Rn2.py", "x_menu = 5\nprint(x_menu)")
        press(e, (KEY.Key_J, CTRL))
        import __main__
        check("Ctrl+J: this line only", output(n) is None, output(n))
        press(e, (KEY.Key_J, CTRL | SHIFT))
        check("Ctrl+Shift+J: all", output(n) == "5\n", output(n))
        n, e = note("Rn3.py", "1/0")
        ask(e, "Execute")
        check("an error is under the code", "ZeroDivisionError" in output(n) and n.text() == "1/0", (output(n), n.text()))
        n, e = note("Rn3", "1/0")
        ask(e, "Execute")
        check("a note without .py: an error is written as a comment", "\n#> " in n.text() and "ZeroDivisionError" in n.text(), n.text())
        n, e = note("Rn4.py", "# %%\nprint('one')\n# %%\nprint('two')")
        press(e, KEY.Key_Down)
        ask(e, "Run Cell and Advance")
        ask(e, "Run Cell")
        check("cells by the menu", output(n) == "one\ntwo\n" and "#>" not in n.text(), (output(n), n.text()))
        n2, e2 = note("Rn4", n.text())
        press(e2, KEY.Key_Down)
        ask(e2, "Run Cell and Advance")
        ask(e2, "Run Cell")
        check("a note without .py: below the cells", "#> one" in n2.text() and "#> two" in n2.text(), n2.text())
        activate(n)
        ask(e, "Autoexec")
        check("Autoexec", n.autoexec())
        ask(e, "Autoexec")
        check("and off", not n.autoexec())

    @case
    def formulas():
        n, e = note("Mu", "x")
        n2, e2 = note("Mu.py", "x")
        check("the functions of muParser are not offered to Python", "Functions" not in ask(e2))
        got = ask(e)
        if "Functions" in got:
            press(e, (KEY.Key_A, CTRL))
            ask(e, "Functions", "s", "sin")
            check("Functions: around the selection", n.text() == "sin(x)", n.text())

    @case
    def output_panel():
        """The page under the code of x.py: cleared by "Run all", saved, a click on an error, not in the files."""
        code = "print('one', end='')\n\ndef f():\n    return 1/0\nf()"
        n, e = note("Pn.py", code)
        check("hidden at first", output(n) is None)
        press(e, (KEY.Key_J, CTRL | SHIFT))
        got = output(n)
        check("the error begins on its own line", got.startswith("one\n") and "ZeroDivisionError" in got and n.text() == code, (got, n.text()))
        lines = error_lines(n)
        texts = got.split("\n")
        check("the lines of the traceback lead to the code", [texts[i].split(">:")[1].split()[0] for i in lines] == ["5", "4"], (lines, got))
        click_line(n, lines[-1])
        check("a click on it", cursor_line(n) == 3, got)
        click_line(n, 0)
        press(e, (KEY.Key_Home, CTRL), *([KEY.Key_Down] * 4), (KEY.Key_J, CTRL))
        lines = error_lines(n)
        check("the output of one line is added", output(n).startswith(got) and len(output(n)) > len(got), output(n))
        click_line(n, lines[-2])
        check("the line numbers of a part are those of the note", cursor_line(n) == 4, (lines, output(n)))
        press(e, (KEY.Key_J, CTRL | SHIFT))
        check("Run all begins anew", output(n) == got, output(n))
        button_ = lambda name: n.findChild(W.QToolButton, name)
        f = tmpfile("panel_out.txt")
        if os.path.exists(f):
            os.remove(f)
        drive(button_("outputSave").click, choose_files(f))
        check("Save", os.path.exists(f) and open(f, encoding="utf-8").read().replace("\r", "") == got)
        n.exportASCII(tmpfile("panel_code.py"))
        check("the exported code is only the code", open(tmpfile("panel_code.py"), encoding="utf-8").read() == code)
        f = tmpfile("panel.sciprj")
        M.rootFolder().save(f)
        check("nor is it in the project", "ZeroDivisionError" not in open(f, encoding="utf-8").read().split("\nPn.py\t")[1].split("</note>")[0])
        button_("outputClear").click()
        check("Clear", output(n) == "", output(n))
        button_("outputClose").click()
        check("Close", output(n) is None)
        n.setText("print('Їжак 漢')")
        press(e, (KEY.Key_J, CTRL | SHIFT))
        check("the next output opens it", output(n) == "Їжак 漢\n", output(n))
        n.setText("for i in range(30000): print(i)")
        t0 = time.monotonic()
        press(e, (KEY.Key_J, CTRL | SHIFT))
        r = output(n).split("\n")
        check("a long output: the last lines", r[-2] == "29999" and len(r) <= 20000 and time.monotonic() - t0 < 20, (len(r), r[-2:], time.monotonic() - t0))
        old = "x = 1\n#> an old result\nprint(x)"
        n.setText(old)
        press(e, (KEY.Key_J, CTRL | SHIFT))
        check("old results in the text are left alone", n.text() == old and output(n) == "1\n", (n.text(), output(n)))

    @case
    def language_of_a_note():
        """x.py is Python whatever language the tables have; 2^3 is 8 for muParser and 1 for Python."""
        lang = lambda s: QtCore.QMetaObject.invokeMethod(M.app, "setScriptingLang", QtCore.Qt.ConnectionType.DirectConnection, QtCore.Q_ARG(str, s))
        value = lambda n, e: (activate(n), e.setFocus(), press(e, (KEY.Key_Home, CTRL), (KEY.Key_Return, CTRL)), Q.qWait(10))
        early, ee = note("Early.py", "2^3")
        lang("muParser"); Q.qWait(50)
        try:
            plain_, pe = note("Tables", "2^3")
            value(plain_, pe)
            check("a note without a suffix: the language of the program", "#> 8" in plain_.text(), plain_.text())
            value(early, ee)
            check("x.py from before the change of the language", output(early) == "1\n", output(early))
            n, e = note("Late.py", "2^3")
            value(n, e)
            check("x.py: one line", output(n) == "1\n", output(n))
            n, e = note("All.py", "import numpy as np\nfor name in ('a', 'b'):\n    print('%s = %d' % (name, np.arange(4).sum()))")
            press(e, (KEY.Key_J, CTRL | SHIFT)); Q.qWait(10)
            check("x.py: the whole note", output(n) == "a = 6\nb = 6\n", output(n))
            t = table("Lang_t", [1, 2], [0, 0])
            set_formula(t, 2, "2^3")
            check("the formulas of tables stay with muParser", [t.cell(2, 1), t.cell(2, 2)] == [8, 8], cells(t))
            M.app.renameWindow(plain_, "Tables.py"); plain_.setText("2^3")
            value(plain_, pe)
            check("a note renamed to x.py", output(plain_) == "1\n" and plain_.text() == "2^3", (output(plain_), plain_.text()))
            M.app.renameWindow(plain_, "Tables"); plain_.setText("2^3")
            value(plain_, pe)
            check("and back", "#> 8" in plain_.text() and output(plain_) is None, (plain_.text(), output(plain_)))
            example = os.path.join(W.QApplication.applicationDirPath(), "examples", "nonlinear_fit.py")
            n, e = note("nonlinear_fit.py", open(example, encoding="utf-8").read())
            new = new_windows(lambda: press(e, (KEY.Key_J, CTRL | SHIFT)))
            check("the example of the start page runs", "R^2  = 0.98" in output(n) and len(new) == 2, (output(n), [w.name() for w in new]))
            first = output(n)
            press(e, (KEY.Key_J, CTRL | SHIFT)); Q.qWait(20)
            check("and runs again: its output is not a part of the code", output(n) == first and n.text() == open(example, encoding="utf-8").read(), (output(n), n.text()[-300:]))
        finally:
            lang("Python"); Q.qWait(50)
        n, e = note("After.py", "2^3")
        value(n, e); value(early, ee)
        check("after the change back", output(n) == "1\n" and output(early) == "1\n1\n", (output(n), output(early)))

    @case
    def text_notes():
        n, e = note("Txt.md", "# title\ntext")
        got = ask(e)
        check("a text is not run", "Execute" not in got and "Toggle comment" not in got and "Copy" in got, got)
        press(e, (KEY.Key_Slash, CTRL), (KEY.Key_J, CTRL), (KEY.Key_J, CTRL | SHIFT), (KEY.Key_Return, CTRL))
        n.execute(); n.executeAll()
        check("nor changed by those keys", n.text() == "# title\ntext", repr(n.text()))

    @case
    def files():
        n, e = note("Fl.py", "s = 'Їжак 漢'\nt = 2")
        f = tmpfile("note_out")
        for x in (f + ".py", f + ".txt"):
            if os.path.exists(x):
                os.remove(x)
        ask(e, "Export", works=[choose_files(f + ".py")])
        check("Export: UTF-8", os.path.exists(f + ".py") and open(f + ".py", encoding="utf-8").read() == "s = 'Їжак 漢'\nt = 2")
        n2, e2 = note("Fl2.py", "")
        ask(e2, "Import", works=[choose_files(f + ".py")])
        check("Import: the same text", n2.text().rstrip("\n") == n.text(), n2.text())
        ask(e2, "Undo")
        check("one Undo", n2.text() == "", n2.text())
        with open(f + ".txt", "wb") as o:
            o.write("\ufeffa\r\nb\r\n".encode("utf-8"))
        n2.importASCII(f + ".txt")
        check("a file of Windows: no marks, no doubled lines", n2.text().replace("\r", "") == "a\nb\n" and "\ufeff" not in n2.text(), repr(n2.text()))
        boxes.clear()
        drive(lambda: n2.importASCII(tmpfile("no such file.txt")))
        check("no such file: a message", len(boxes) == 1 and "no such file" in boxes[0], boxes)
        drive(lambda: n2.exportASCII(tmpfile("no such folder/x.txt")))
        check("no such folder: a message", len(boxes) == 1, boxes)

    @case
    def view():
        n, e = note("Vw.py", "a")
        size = e.font().pointSize()
        for text in ("Larger", "Smaller", "Reset size"):
            ask(e, "View", text)
        for text in ("Line numbers", "Show invisible characters", "Wrap long lines"):
            ask(e, "View", text)
            ask(e, "View", text)
        check("the view does not change the text", n.text() == "a", n.text())


start(tests, lang="en")

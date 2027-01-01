"""A note can be a text only: no commands to run it, its own type and icon in the explorer, saved with the project.
A note whose name tells nothing had "Run" over any text."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

CTRL, SHIFT, ALT = MOD.ControlModifier, MOD.ShiftModifier, MOD.AltModifier
DIRECT = QtCore.Qt.ConnectionType.DirectConnection
TEXT = "1+1\nsome words"


def tests():
    def note(name, text=TEXT):
        n = M.newNote(name)
        n.setText(text)
        n.show(); activate(n); Q.qWait(10)
        return n

    edit = lambda n: [c for c in n.findChildren(W.QWidget) if c.metaObject().className() == "CodeEdit"][0]
    button = lambda n: n.findChild(W.QToolButton, "pythonOfNote")
    on_bar = lambda n: [b.text() for b in n.findChild(W.QToolBar).findChildren(W.QToolButton) if b.isVisible() and b.text()]
    entries = lambda n: [a.text() for a in button(n).menu().actions() if a.isVisible() and not a.isSeparator()]

    def choose(n, text):
        [a for a in button(n).menu().actions() if a.text() == text][0].trigger(); Q.qWait(10)

    def row(n):
        for tree in M.app.findChildren(W.QTreeWidget):
            for i in range(tree.topLevelItemCount()):
                if tree.topLevelItem(i).text(0) == n.name():
                    return tree.topLevelItem(i)

    def scripting():
        m = [a.menu() for a in M.app.menuBar().actions() if plain(a.text()) == "Scripting"][0]
        return [plain(a.text()) for a in m.actions()]

    @case
    def chosen():
        n = note("Memo")
        check("a new note can be run", on_bar(n)[:2] == ["Run", "Run all"] and not n.textOnly() and "Execute All" in scripting(), (on_bar(n), scripting()))
        check("the choice is in the menu of the button", "Text only" in entries(n), entries(n))
        icon = row(n).icon(0).pixmap(32, 32).toImage()
        choose(n, "Text only")
        check("only the button for the way back is left", on_bar(n) == ["Text only"] and n.textOnly(), on_bar(n))
        check("it is marked in the menu", [a.text() for a in button(n).menu().actions() if a.isChecked()] == ["Text only"])
        check("the explorer: type and icon", row(n).text(1) == "Text" and row(n).icon(0).pixmap(32, 32).toImage() != icon, row(n).text(1))
        check("the menu Scripting has nothing to run", "Execute" not in scripting() and "Execute All" not in scripting(), scripting())
        got = menu(lambda: right_click(edit(n), QtCore.QPoint(5, 5)))
        check("nor the context menu", not {"Execute", "Execute All", "Run Cell", "Autoexec", "Functions"} & set(got) and "Copy" in got, got)
        for key, mod in ((KEY.Key_J, CTRL), (KEY.Key_J, CTRL | SHIFT), (KEY.Key_Return, CTRL), (KEY.Key_Return, ALT), (KEY.Key_Slash, CTRL)):
            Q.keyClick(edit(n), key, mod)
        n.execute(); n.executeAll()
        check("keys of code change nothing", n.text() == TEXT, repr(n.text()))
        choose(n, "muParser")
        check("back: it can be run", on_bar(n)[:2] == ["Run", "Run all"] and row(n).text(1) == "Note" and "Execute All" in scripting(), (on_bar(n), row(n).text(1)))
        check("the old icon", row(n).icon(0).pixmap(32, 32).toImage() == icon)
        n.setText("1+1")
        n.executeAll()
        check("and runs", n.text() == "1+1\n#> 2", n.text())

    @case
    def with_other_choices():
        n = note("Auto")
        n.setAutoexec(True)
        n.setTextOnly(True)
        check("a text is not executed when the project is opened", not n.autoexec())
        n.setConsolePython(True)
        check("the Python of the console ends the text", not n.textOnly() and n.consolePython() and "Run" in on_bar(n), on_bar(n))
        n.setTextOnly(True)
        check("and the other way round", n.textOnly() and not n.consolePython(), (n.textOnly(), n.consolePython()))

    @case
    def names():
        n = note("Name")
        n.setTextOnly(True)
        M.app.renameWindow(n, "Name2")
        check("another name: still a text", n.textOnly() and row(n).text(1) == "Text", row(n).text(1))
        M.app.renameWindow(n, "Name2.py")
        check("x.py is a script", not n.textOnly() and row(n).text(1) == "Python script" and "Run" in on_bar(n) and "Text only" not in entries(n), (row(n).text(1), on_bar(n), entries(n)))
        n.setTextOnly(True)
        check("and cannot be a text", not n.textOnly())
        M.app.renameWindow(n, "Name2.md")
        check("x.md is Markdown", row(n).text(1) == "Markdown" and not n.findChild(W.QToolBar).isVisible(), row(n).text(1))
        M.app.renameWindow(n, "Name2")
        check("without the extension a text again", n.textOnly() and on_bar(n) == ["Text only"], on_bar(n))

    @case
    def language_of_the_project():
        lang = lambda name: (QtCore.QMetaObject.invokeMethod(M.app, "setScriptingLang", DIRECT, QtCore.Q_ARG(str, name)), Q.qWait(50))
        n = note("Lang")
        n.setTextOnly(True)
        lang("Python")
        check("another language: still a text", on_bar(n) == ["Text only"] and "Built-in Python" in entries(n), (on_bar(n), entries(n)))
        lang("muParser")
        M.app.switchToLanguage("uk"); Q.qWait(50)
        check("in Ukrainian", on_bar(n) == ["Лише текст"] and "це текст" in button(n).toolTip(), (on_bar(n), button(n).toolTip()))
        M.app.switchToLanguage("en")

    @case
    def saved():
        n = note("Kept", "kept text\n"); n.setTextOnly(True)
        m = note("Counted", "kept sum")
        f = tmpfile("text_note.sciprj")
        M.rootFolder().save(f)
        s = open(f, encoding="utf-8").read()
        part = lambda name: s[s.index("\n" + name + "\t"):][:400]
        check("after the number that older versions read", "AutoExec\t0\ttext\n" in part("Kept"), part("Kept"))
        check("nothing new for other notes", "AutoExec\t0\n" in part("Counted"), part("Counted"))
        QtCore.QMetaObject.invokeMethod(M.app, "appendProject", DIRECT, QtCore.Q_ARG(str, f)); Q.qWait(200)
        notes = [x for x in W.QApplication.allWidgets() if x.metaObject().className() == "Note"]
        back = [x for x in notes if x.text() == "kept text\n" and x is not n]
        check("read back as a text", len(back) >= 1 and all(x.textOnly() for x in back), [(x.name(), x.textOnly()) for x in back])
        check("the other one is not", not any(x.textOnly() for x in notes if x.text() == "kept sum"))


start(tests, lang="muParser")

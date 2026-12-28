"""The search of commands (Ctrl+Shift+P): by name, by key, what cannot be used now, the commands of the context
menus; Help > Keyboard shortcuts."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from menu_case import *
from collections import Counter

Key, Role = QtCore.Qt.Key, QtCore.Qt.ItemDataRole
NAME, MENU, KEYS, NEEDS, GROUP = (int(Role.UserRole) + i for i in (1, 2, 3, 5, 6))
ALL, HOTKEYS = ("CommandPalette", "showCommandPalette"), ("KeyboardShortcuts", "showKeyboardShortcuts")
KINDS = {"a table": "Table", "a matrix": "Matrix", "a graph": "Graph", "a note": "Note"}


class Palette:
    """The open list; it is closed at the end when nothing was chosen."""

    def __init__(self, d):
        self.d, self.edit, self.list = d, d.findChild(W.QLineEdit), d.findChild(W.QListWidget)

    def type(self, text):
        self.edit.setText(text)
        return self.rows()

    def items(self):
        return [self.list.item(i) for i in range(self.list.count())]

    def rows(self):
        """[(path, keys, needs)] without the titles of the groups"""
        return [(i.text(), i.data(KEYS), i.data(NEEDS)) for i in self.items() if not i.data(GROUP)]

    def usable(self):
        return [r[0] for r in self.rows() if not r[2]]

    def key(self, k):
        Q.keyClick(self.edit, k)

    def current(self):
        return self.list.currentItem().text() if self.list.currentItem() else None


def palette(fn, what=ALL):
    """fn(Palette) inside the open list; its result."""
    res = {}

    def go():
        d = [w for w in W.QApplication.topLevelWidgets() if w.objectName() == what[0] and w.isVisible()]
        try:
            res["out"] = fn(Palette(d[0]))
        except Exception:
            res["err"] = traceback.format_exc()
        for w in d:
            if w.isVisible():
                w.reject()
    QtCore.QTimer.singleShot(150, go)
    call(what[1])
    Q.qWait(30)
    if "err" in res or "out" not in res:
        raise AssertionError(res.get("err", "not shown"))
    return res["out"]


def choose(text, what=ALL):
    """Types the text and presses Enter on the first command."""
    def fn(p):
        p.type(text)
        first = p.current()
        p.key(Key.Key_Return)
        return first
    return palette(fn, what)


def last(path):
    return path.split(" > ")[-1]


def close_all():
    for w in list(M.app.windows()):
        w.confirmClose(False)
        w.close()
    Q.qWait(30)


def window(kind):
    """A new window of this kind, active."""
    if kind == "Table":
        w = table("T%d" % len(M.app.windows()), [3, 1, 2], [4, 5, 6])
    elif kind == "Matrix":
        w = matrix("M%d" % len(M.app.windows()), [[1, 2, 3], [4, 5, 6]])
    elif kind == "Note":
        w = M.newNote("N%d" % len(M.app.windows()))
        w.setText("alpha\nbeta\n")
    else:
        w = M.newGraph("G%d" % len(M.app.windows()))
    activate(w)
    Q.qWait(20)
    return w


def chords(keys):
    return [k for k in keys.split(", ") if k]


def keys_of(rows):
    out = {}
    for path, keys, needs in rows:
        if not needs:
            for k in chords(keys):
                out.setdefault(k, set()).add(last(path))
    return out


def bar():
    """[(path, usable, has a key)] of all entries of the menu bar, written as in the list"""
    return [(" > ".join(p), a.isEnabled(), not a.shortcut().isEmpty())
            for title, m in menus() for p, a in entries(m, (title,), closed=True) if a.text()]


def tests():
    @case
    def by_key():
        window("Table")

        def fn(p):
            every = [r for r in p.rows() if r[1] and not r[2]]
            check("many commands have a key", len(every) > 25, len(every))
            bad = {}
            for path, keys, _ in every:
                for k in chords(keys):
                    for typed in (k, k.lower(), k.upper(), k.replace("+", " + ")):
                        if k.endswith("++") and typed != k:
                            continue
                        got = p.type(typed)
                        if not got or k not in chords(got[0][1]):
                            bad[typed] = got[:2]
            check("each key finds its command, in any spelling", not bad, bad)
            everything = {r[0] for r in p.type("")}
            ctrl = {r[0] for r in p.type("") if any("Ctrl+" in k for k in chords(r[1]))}
            got = p.type("ctrl+")
            check("ctrl+ gives all commands with Ctrl, and no other", {r[0] for r in got} == ctrl and len(ctrl) > 20,
                  {r[0] for r in got} ^ ctrl)
            check("ctrl+sh: with Ctrl and Shift", (g := p.type("ctrl+sh")) and all("Ctrl+Shift+" in r[1] for r in g), g)
            check("shift+ctrl+p is Ctrl+Shift+P", "Ctrl+Shift+P" in p.type("shift+ctrl+p")[0][1], p.rows()[:2])
            check("a short key does not hide a longer one: Ctrl+S before Ctrl+Shift+S",
                  p.type("ctrl+s")[0][1] == "Ctrl+S", p.rows()[:3])
            check("a key together with a word", [r for r in p.type("ctrl+ project")]
                  and all("Ctrl" in r[1] and "roject" in r[0] for r in p.rows()), p.rows())
            check("enter means Return", p.type("ctrl+enter") and all("Return" in r[1] for r in p.rows()), p.rows())
            check("F12", p.type("f12") and "F12" in p.rows()[0][1], p.rows()[:2])
            check("a key that nothing has", p.type("ctrl+alt+shift+f9") == [], p.rows())
            for odd in ("+", "++", "+ +", "ctrl+++", " ", "\\", "(", "[a", "ctrl+ +", "+s", "&", ">", "\t", "ї+щ"):
                p.type(odd)
            check("odd texts do no harm", {r[0] for r in p.type("")} == everything)
            check("a name still wins over a key", "Delete" in last(p.type("delete")[0][0]), p.rows()[:3])
        palette(fn)

    @case
    def not_now():
        close_all()
        n = len(M.app.windows())

        def fn(p):
            rows = p.rows()
            grey = [bool(r[2]) for r in rows]
            check("without windows: what cannot be used is at the end", grey == sorted(grey) and any(grey), rows[:3])
            reasons = {r[2] for r in rows if r[2]}
            check("every kind of window is named", {"needs " + k for k in KINDS} <= reasons, reasons)
            check("others say so too", reasons - {"needs " + k for k in KINDS} <= {"not available now"}, reasons)
            for typed in ("sort table", "transpose", "duplicate line", "fft"):
                got = p.type(typed)
                check(typed + ": found, with the reason", got and got[0][2].startswith("needs "), got[:3])
            p.type("sort table")
            p.key(Key.Key_Return)
            check("Enter on it does nothing", p.d.isVisible())
            item = p.list.item(0)
            Q.mouseClick(p.list.viewport(), QtCore.Qt.MouseButton.LeftButton, pos=p.list.visualItemRect(item).center())
            check("a click neither", p.d.isVisible())
            check("words order: the usable ones first", all(not a[2] or b[2] for t in ("table", "e", "ctrl+")
                  for a, b in zip(p.type(t), p.rows()[1:])), p.rows()[:4])
        palette(fn)
        check("nothing was run", len(M.app.windows()) == n)
        check("it is not among the last commands", "ort" not in palette(lambda p: last(p.rows()[0][0])))

    @case
    def each_window():
        close_all()
        for need, kind in KINDS.items():
            for only in (True, False):          # without other windows, then with all of them
                if only:
                    close_all()
                else:
                    for k in KINDS.values():
                        window(k)
                w = window(kind)
                before = sorted(x.name() for x in M.app.windows())
                what = "%s, %s: " % (kind, "alone" if only else "among others")
                rows = palette(lambda p: p.rows())
                needs = {r[2] for r in rows if r[2]}
                check(what + "its commands can be used", "needs " + need not in needs, needs)
                check(what + "the others need their window", {"needs " + k for k in KINDS if k != need} <= needs, needs)
                usable = [r[0] for r in rows if not r[2]]
                double = [k for k, c in Counter(usable).items() if c > 1]
                check(what + "no command twice", not double, double)
                double = [k for k, c in Counter(r[0] for r in rows).items() if c > 1]
                check(what + "nor among the grey ones", not double, double)
                shared = {k: v for k, v in keys_of(rows).items() if len(v) > 1}
                if kind == "Note":              # Ctrl+F is the search in a note, elsewhere a new graph
                    check(what + "Ctrl+F", shared.pop("Ctrl+F", None) == {"Find...", "New Function Plot"}, shared)
                check(what + "one key, one command", not shared, shared)
                check(what + "a look changes nothing", sorted(x.name() for x in M.app.windows()) == before
                      and M.app.findChild(W.QMdiArea).activeSubWindow() is w)

    @case
    def everything_of_the_bar():
        for kind in KINDS.values():
            window(kind)
            menu = bar()
            have = {r[0].replace("&", ""): r[2] for r in palette(lambda p: p.rows())}
            names = {last(p) for p in have}         # the export of a table is in two menus, one line is enough
            missing = [p for p, _, _ in menu if last(p) not in names]
            check(kind + ": every entry of the menus is there", not missing and len(menu) > 60, missing[:8])
            wrong = [p for p, usable, _ in menu if usable and have.get(p)]
            check(kind + ": what is open in the menu can be used", not wrong, wrong[:8])

    @case
    def of_context_menus():
        for kind in ("Table", "Matrix"):
            w = window(kind)
            v = view(w)
            system = {a.text() for a in w.systemMenu().actions()}

            def fn(p):
                return ({a.text().replace("&", "") for o in (v, v.parent(), w) for a in o.actions()
                         if a.text() and a.isVisible() and a.text() not in system},
                        {last(r[0]).replace("&", "") for r in p.rows() if not r[2]})
            texts, have = palette(fn)
            texts -= {"Cut", "Copy", "Paste"}       # "Cut Selection" and others of the Edit menu
            check(kind + ": the commands of the context menus", not texts - have and len(texts) > 15,
                  (texts - have, len(texts)))
        window("Note")
        rows = palette(lambda p: p.rows())
        paste = [r[0] for r in rows if "Ctrl+V" in chords(r[1])]
        check("a note: Paste once, from the Edit menu", len(paste) == 1 and paste[0].startswith("Edit > "), paste)
        t = window("Table")
        cols = t.numCols()
        select(t, (1, 1, 1, 3))
        first = choose("insert empty columns")
        check("a table: insert columns", t.numCols() == cols + 1, (first, t.numCols()))
        m = window("Matrix")
        first = choose("transpose")
        check("a matrix: transpose", (m.numRows(), m.numCols()) == (3, 2), (first, m.numRows(), m.numCols()))
        n = window("Note")
        n.setText("alpha")
        first = choose("duplicate line")
        check("a note: duplicate the line", n.text().split() == ["alpha", "alpha"], (first, n.text()))
        check("and it leads the list next time", palette(lambda p: p.rows()[0][0]) == first, first)
        window("Table")
        check("not while a table is active", palette(lambda p: p.rows()[0][2]) == "")

    @case
    def list_of_keys():
        for kind in (None,) + tuple(KINDS.values()):
            if kind:
                window(kind)
            else:
                close_all()

            def fn(p):
                items = p.items()
                name = str(kind) + ": "
                check(name + "every entry has a key", len(p.rows()) > 60 and all(r[1] for r in p.rows()),
                      [r for r in p.rows() if not r[1]])
                titles = [i.text() for i in items if i.data(GROUP)]
                check(name + "groups, each once", len(titles) == len(set(titles)) and len(titles) > 6, titles)
                group, wrong = None, []
                for i in items:
                    if i.data(GROUP):
                        group = i.text()
                    elif i.text().split(" > ")[0] != group:
                        wrong.append((group, i.text()))
                check(name + "each entry in its group", not wrong and items[0].data(GROUP), wrong)
                check(name + "titles cannot be chosen", all(not i.flags() & QtCore.Qt.ItemFlag.ItemIsSelectable
                                                            for i in items if i.data(GROUP)))
                doubles = [k for k, c in Counter((r[0], r[1]) for r in p.rows()).items() if c > 1]
                check(name + "nothing twice", not doubles, doubles)
                return {r[0] for r in p.rows()}
            shown = palette(fn, HOTKEYS)
            shown = {s.replace("&", "") for s in shown}
            missing = [p for p, _, key in bar() if key and p not in shown]
            check(str(kind) + ": every key of the menus is told", not missing, missing)

    @case
    def keys_without_a_command():
        have = {(last(r[0]), r[1]) for r in palette(lambda p: p.rows(), HOTKEYS)}
        for pair in (("Next layer", "F12"), ("Previous layer", "F10"), ("Menu of the window", "F11"), ("Rename", "F2"),
                     ("New folder", "F7"), ("Find the next one", "F3"), ("Find the previous one", "Shift+F3")):
            check("%s: %s" % pair, pair in have, sorted(have))
        for part in ("Table", "Matrix"):
            check(part + ": Ctrl+A", palette(lambda p: [r for r in p.rows() if r[:2] == (part + " > Select All", "Ctrl+A")], HOTKEYS))
        check("they are not commands", not [r for r in palette(lambda p: p.type("next layer")) if r[1] == "F12"])

        def fn(p):
            p.type("next layer")
            p.key(Key.Key_Return)
            check("Enter on such a key does nothing", p.d.isVisible())
        palette(fn, HOTKEYS)
        g = window("Graph")
        g.addLayer()
        g.setActiveLayer(g.layer(1))
        order = []
        for k in (Key.Key_F12, Key.Key_F12, Key.Key_F10):
            Q.keyClick(g, k)
            order.append([i for i in (1, 2) if g.activeLayer() == g.layer(i)])
        check("F12 and F10 do what is written", order == [[2], [1], [2]], order)

    @case
    def moving_in_the_list():
        window("Table")

        def fn(p):
            titles = [i for i, it in enumerate(p.items()) if it.data(GROUP)]
            check("the first entry is current, not the title", p.list.currentRow() == 1, p.list.currentRow())
            p.key(Key.Key_Up)
            check("Up stays there", p.list.currentRow() == 1, p.list.currentRow())
            seen = [p.list.currentRow()]
            for _ in range(p.list.count() + 3):
                p.key(Key.Key_Down)
                seen.append(p.list.currentRow())
            want = [i for i in range(p.list.count()) if i not in titles]
            check("Down goes over all entries, past the titles", sorted(set(seen)) == want, set(want) ^ set(seen))
            back = [p.list.currentRow()]
            for _ in range(p.list.count() + 3):
                p.key(Key.Key_Up)
                back.append(p.list.currentRow())
            check("Up too", sorted(set(back)) == want, set(want) ^ set(back))
            for k in (Key.Key_PageDown,) * 20 + (Key.Key_PageUp,) * 20:
                p.key(k)
                if p.list.currentRow() in titles:
                    check("PgUp and PgDn never stop on a title", False, p.current())
                    return
            check("PgUp and PgDn never stop on a title", p.list.currentRow() == 1, p.list.currentRow())
            got = p.type("ctrl+t")
            check("the search works here too", got and "Ctrl+T" in got[0][1] and p.items()[0].data(GROUP), got)
            p.type("zzzz")
            check("nothing found", p.list.count() == 0)
            p.key(Key.Key_Return)
            p.key(Key.Key_Down)
            check("Enter and Down on the empty list", p.d.isVisible())
        palette(fn, HOTKEYS)
        n = len(M.app.windows())
        choose("ctrl+t", HOTKEYS)
        check("Enter runs the command (new table)", len(M.app.windows()) == n + 1)

    @case
    def from_the_help_menu():
        a = entry("Help", "Keyboard shortcuts...")
        check("Help has the entry", a is not None and a.isEnabled())

        def opened(action):
            seen = []

            def go():
                for w in W.QApplication.topLevelWidgets():
                    if w.objectName() == HOTKEYS[0] and w.isVisible():
                        seen.append(w)
                        w.reject()
            QtCore.QTimer.singleShot(150, go)
            action.trigger()
            Q.qWait(200)
            return len(seen)
        check("it opens the list", opened(a) == 1)
        search = [x for x in M.app.findChildren(QtGui.QAction) if x.shortcut().toString() == "Ctrl+Shift+P"][0]
        shown = palette(lambda p: [r for r in p.rows() if r[1] == "Ctrl+Shift+P"], HOTKEYS)
        check("Ctrl+Shift+P itself is told", len(shown) == 1 and search.isEnabled(), shown)

    @case
    def translated():
        window("Table")
        for code, title, need in (("uk", "Гарячі клавіші", "потрібен графік"), ("ru", "Горячие клавиши", "нужен график")):
            language(code)
            try:
                got = palette(lambda p: (p.d.windowTitle(), {r[2] for r in p.rows()}, len(p.type("ctrl+"))), HOTKEYS)
                check(code + ": title and reasons", got[0] == title and need in got[1], got)
                check(code + ": the keys are found", got[2] > 20, got)
                english = [s for s in got[1] if s.startswith(("needs", "not "))]
                check(code + ": nothing in English", not english, english)
            finally:
                language("en")


start(tests)

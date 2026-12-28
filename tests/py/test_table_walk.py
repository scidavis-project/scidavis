"""A random walk over one table: rows and columns come and go, cells, names, units, comments and roles change, Undo and Redo
jump back and forth. After each step the table is what a simple model in Python says.
SCIDAVIS_WALK_SEED and SCIDAVIS_WALK_STEPS repeat or prolong a walk."""
import copy, os, random, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

SEED = os.environ.get("SCIDAVIS_WALK_SEED")
LIMIT = int(QtCore.QSettings(os.path.join(os.path.dirname(W.QApplication.applicationFilePath()), "scidavis.ini"), QtCore.QSettings.Format.IniFormat).value("General/UndoLimit", 10))
STEPS = int(os.environ.get("SCIDAVIS_WALK_STEPS", "120"))


class Walk:
    def __init__(self, seed):
        self.rnd = random.Random(seed)
        self.t = table("Walk%d" % seed, *[[self.rnd.randrange(1000) for _ in range(6)] for _ in range(3)])
        self.n = 0
        self.log = []
        self.past = [self.look()]                               # what Undo has to bring back
        self.at = 0
        self.oldest = 0                                         # Undo forgets what is older than UndoLimit

    def look(self):
        t = self.t
        return [[t.colName(k + 1), t.column(k).unit(), t.column(k).comment(), cells(t)[k], str(t.column(k).plotDesignation())] for k in range(t.numCols())]

    def text(self, kind):
        self.n += 1
        return "%s%d" % (kind, self.n)

    def step(self):
        """The model after the step."""
        t, r = self.t, self.rnd
        m = copy.deepcopy(self.past[self.at])
        cols, rows = len(m), len(m[0][3])
        c, c2 = sorted(r.randrange(cols) for _ in range(2))
        a, b = sorted(r.randrange(rows) for _ in range(2))
        do = r.choice(("cell", "cell", "name", "unit", "comment", "role", "page", "insert columns", "remove columns", "insert rows", "remove rows", "clear rows", "undo", "undo", "undo", "redo", "redo"))
        self.log.append("%s c%d-%d r%d-%d" % (do, c + 1, c2 + 1, a + 1, b + 1))
        if do in ("undo", "redo"):
            for _ in range(r.randrange(1, 4)):
                k = self.at + (-1 if do == "undo" else 1)
                if self.oldest <= k < len(self.past):
                    call(do)
                    self.at = k
            return self.past[self.at]
        if do == "cell":
            self.n += 1
            t.setCell(c + 1, a + 1, 1000 + self.n)
            m[c][3][a] = str(1000 + self.n)
        elif do in ("name", "unit", "comment"):
            k = ("name", "unit", "comment").index(do)
            m[c][k] = self.text(do[0])
            getattr(t.column(c), "set" + do.capitalize())(m[c][k])
        elif do == "role":
            m[c][4] = r.choice([x for x in ("X", "Y", "Z", "xErr", "yErr", "noDesignation") if x != m[c][4]])
            t.column(c).setPlotDesignation(m[c][4])
        elif do == "page":
            select(t, (c + 1, a + 1))
            box = t.findChild(W.QWidget, "tab_widget")
            box.parentWidget().show()
            box.setCurrentIndex(0)
            m[c][:3] = [self.text("n"), self.text("u"), self.text("c")]
            t.findChild(W.QWidget, "name_edit").setText(m[c][0])
            t.findChild(W.QWidget, "unit_edit").setText(m[c][1])
            t.findChild(W.QWidget, "comment_box").setPlainText(m[c][2])
            t.findChild(W.QWidget, "button_set_description").click()
        elif do == "insert columns" and cols < 9:
            select(t, (c + 1, 1, c2 + 1, rows))
            entry(t, "Insert Empty Columns")
            new = [[t.colName(k + 1), "", "", [""] * rows, str(t.column(k).plotDesignation())] for k in range(c, c2 + 1)]
            m[c:c] = new
        elif do == "remove columns" and cols - (c2 - c + 1) >= 2:
            select(t, (c + 1, 1, c2 + 1, rows))
            entry(t, "Remove Columns")
            del m[c:c2 + 1]
        elif do in ("insert rows", "remove rows", "clear rows"):
            if do == "remove rows" and rows - (b - a + 1) < 3 or do == "insert rows" and rows > 25:
                return m
            select(t, (1, a + 1, cols, b + 1))
            entry(t, {"i": "Insert Empty Rows", "r": "Remove Rows", "c": "Clear Rows"}[do[0]])
            for x in m:
                if do == "insert rows":
                    x[3][a:a] = [""] * (b - a + 1)
                elif do == "remove rows":
                    del x[3][a:b + 1]
                else:
                    x[3][a:b + 1] = [""] * (b - a + 1)
        else:
            return m
        del self.past[self.at + 1:]
        self.past.append(m)
        self.at += 1
        self.oldest = max(self.oldest, self.at - LIMIT)
        return m

    def wrong(self, want):
        got, bad = self.look(), []
        if got != want:
            bad.append("got %s, want %s" % (got, want))
        names = [x[0] for x in got]
        if len(set(names)) != len(names):
            bad.append("two columns with one name: %s" % names)
        h = view(self.t).horizontalHeader()
        if h.count() != len(got) or view(self.t).verticalHeader().count() != len(got[0][3]):
            bad.append("the header has %d columns, %d rows" % (h.count(), view(self.t).verticalHeader().count()))
        if h.height() != h.sizeHint().height():
            bad.append("the header is %d high, not %d" % (h.height(), h.sizeHint().height()))
        return bad


def tests():
    for seed in [int(SEED)] if SEED else (1, 2, 3):
        w = Walk(seed)
        activate(w.t)
        bad = []
        for k in range(STEPS):
            want = w.step()
            Q.qWait(5)
            bad = w.wrong(want)
            if bad:
                break
        view(w.t).grab()
        check("walk %d, %d steps" % (seed, STEPS), not bad, "step %d: %s; the last steps: %s" % (k + 1, bad, w.log[-6:]))
        while not bad and w.at > w.oldest:                             # all the way back and forth
            call("undo"); w.at -= 1
        Q.qWait(10)
        check("walk %d: Undo as far as it goes" % seed, not bad and not w.wrong(w.past[w.oldest]), w.wrong(w.past[w.oldest]) if not bad else "")
        while not bad and w.at < len(w.past) - 1:
            call("redo"); w.at += 1
        Q.qWait(10)
        check("walk %d: Redo to the end" % seed, not bad and not w.wrong(w.past[-1]), w.wrong(w.past[-1]) if not bad else "")


start(tests, lang="en")

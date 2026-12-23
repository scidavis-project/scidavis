"""IPython console: the commands typed are kept (history file, project note, Up/Down arrows)."""
import os, sys, gzip
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *

HIST = tmpfile("ipython-history.py")
os.environ["SCIDAVIS_IPYTHON_HISTORY"] = HIST      # never touch the user's real history
if os.path.exists(HIST):
    os.remove(HIST)
PROJ = tmpfile("ipython-session.sciprj")


def tests():
    import scidavisIPython as S

    @case
    def parse_cells_rules():
        text = "# header\n# %% session 2026-01-01 10:00\n# %%\na = 1\n\n# %%\n\n# %%\nfor i in range(2):\n    print(i)\n"
        cells = S.parse_cells(text)
        check("empty cells and titled markers are skipped", cells == ["a = 1", "for i in range(2):\n    print(i)"], cells)
        check("'# %%time' is code, not a marker", S.parse_cells("# %%\n%%time\nx=1\n") == ["%%time\nx=1"])
        check("text before the first marker is ignored", S.parse_cells("x = 1\ny = 2\n") == [])

    @case
    def record_writes_history_file():
        check("blank is not recorded", not S.record("  \n ") and not S.record(""))
        check("a command is recorded", S.record("x = 40 + 2"))
        S.record("print(x)")
        S.record("def f(a):\n    return a * 2")
        S.record("from_note_code = 1", from_note=True)
        check("typed commands are pending, note code is not", S.pending_count() == 3, S.pending_count())
        got = S.load_history()
        check("the history file has all four, in order",
              got == ["x = 40 + 2", "print(x)", "def f(a):\n    return a * 2", "from_note_code = 1"], got)
        raw = open(HIST, encoding="utf-8").read()
        check("history file starts a session marker", "# %% session " in raw)
        check("session marker is written once", raw.count("# %% session ") == 1, raw)
        check("history is limited", len(S.load_history(limit=2)) == 2 and S.load_history(limit=2)[-1] == "from_note_code = 1")

    @case
    def history_survives_a_new_start():
        # a fresh start of the program reads the same file: simulate it with a new module state
        before = S.load_history()
        S._session_started = False
        S.record("y = 1")
        after = S.load_history()
        check("old commands are kept, new one appended", after == before + ["y = 1"], after)
        check("a new session gets its own marker", open(HIST, encoding="utf-8").read().count("# %% session ") == 2)

    @case
    def unwritable_history_does_not_break():
        saved = os.environ["SCIDAVIS_IPYTHON_HISTORY"]
        os.environ["SCIDAVIS_IPYTHON_HISTORY"] = os.path.join(tmpfile("no-such-dir"), "x", "h.py")
        try:
            check("record still works", S.record("z = 3"))
        finally:
            os.environ["SCIDAVIS_IPYTHON_HISTORY"] = saved
            S._pending.pop()      # not part of the next checks

    @case
    def magics_are_commented_in_the_note():
        t = S.note_text("", ["%timeit 1+1", "!dir", "x = 1\n%who"])
        check("magic line is a comment", "# %timeit 1+1" in t and "# !dir" in t and "# %who" in t, t)
        check("plain code is untouched", "\nx = 1\n" in t)
        check("the note parses back to cells", len(S.parse_cells(t)) == 3, S.parse_cells(t))
        compile(t, "<note>", "exec")      # the whole note is valid Python, so Execute All works

    @case
    def sync_creates_and_extends_the_note():
        n_before = S.pending_count()
        check("there is something to sync", n_before >= 3)
        check("no note yet", M.note(S.SESSION_NOTE) is None)
        added = S.sync_note()
        check("sync reports the number added", added == n_before, added)
        note = M.note(S.SESSION_NOTE)
        check("note exists", note is not None)
        txt = note.text()
        check("note has the commands", all(c in txt for c in ("x = 40 + 2", "print(x)", "return a * 2")), txt)
        check("note does not have note-origin code", "from_note_code" not in txt)
        check("nothing pending after sync", S.pending_count() == 0)
        check("second sync adds nothing", S.sync_note() == 0 and note.text() == txt)
        S.record("w = 5")
        check("later commands are appended", S.sync_note() == 1)
        txt2 = M.note(S.SESSION_NOTE).text()
        check("old text kept, new at the end", txt2.startswith(txt.rstrip()) and txt2.rstrip().endswith("w = 5"), txt2)
        cells = S.parse_cells(txt2)
        check("cells of the note are the commands in order",
              cells[-5:] == ["x = 40 + 2", "print(x)", "def f(a):\n    return a * 2", "y = 1", "w = 5"], cells)

    @case
    def note_is_saved_with_the_project():
        if os.path.exists(PROJ):
            os.remove(PROJ)
        M.rootFolder().save(PROJ)
        raw = open(PROJ, "rb").read()
        if raw[:2] == b"\x1f\x8b":
            raw = gzip.decompress(raw)
        txt = raw.decode("utf-8", "replace")
        check("project holds the session note", "<note>\n" + S.SESSION_NOTE in txt)
        check("and its commands", "x = 40 + 2" in txt and "w = 5" in txt)

    @case
    def note_runs_as_a_script():
        # "# %%" cells are comments for Python, so the note runs as it is
        note = M.note(S.SESSION_NOTE)
        ns = {}
        exec(compile(note.text(), "<note>", "exec"), ns)
        check("the commands work when run from the note", ns.get("x") == 42 and ns.get("w") == 5, sorted(ns))
        check("function of the session is defined", ns["f"](4) == 8)

    @case
    def console_records_what_is_typed():
        # the real thing: qtconsole + the in-process kernel, a command run as the user would
        S._pending[:] = []
        w = S.create()
        check("console widget exists", w is not None)
        from PyQt5 import QtTest
        import base64
        sh = w.kernel_manager.kernel.shell
        w.execute("answer = 6 * 7")                     # as if typed and Enter pressed
        QtTest.QTest.qWait(2500)
        check("the kernel ran it", sh.user_ns.get("answer") == 42, sh.user_ns.get("answer"))
        check("typed command was recorded", S._pending and S._pending[-1] == "answer = 6 * 7", S._pending)
        S.run_b64(base64.b64encode(b"from_a_note = 1").decode())      # what Ctrl+Alt+Enter in a note does
        QtTest.QTest.qWait(3000)
        check("the note code ran", sh.user_ns.get("from_a_note") == 1)
        check("code sent from a note is not pending", "from_a_note = 1" not in S._pending, S._pending)
        check("but is in the history file", "from_a_note = 1" in S.load_history())
        check("Up/Down list holds earlier sessions", "x = 40 + 2" in w._history, w._history[:3])
        w._set_history(["from the kernel"])
        check("the kernel's own list does not wipe it", "x = 40 + 2" in w._history and "from the kernel" not in w._history)
        check("the pending count is what C++ asks", S.pending_count() >= 1)


start(tests, lang="Python")

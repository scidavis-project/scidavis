"""IPython console for SciDAVis (qtconsole with an in-process kernel).

The kernel runs inside SciDAVis, so the console sees the live objects of the
project: table("Table1"), newTable(...), plot(...), graph(...), np, scidavis.app ...
SciDAVis itself puts the widget into a window, a tab or a dock (see create()/address()).
"""
import __main__
from PyQt6 import QtWidgets

_window = None


# ---- keeping what was typed -------------------------------------------------------------------
# Every command of the console goes (1) to a history file next to the program, so that it survives
# a restart and fills the Up/Down arrows, and (2) to a list of commands that are not yet in the
# project; the program puts them into the note SESSION_NOTE (take_addition()), which is saved with
# the project and shows up in the explorer. Both formats are plain "# %%" cells: the note can be run
# as it is. Each pending command knows the project window it was typed for (its "owner"), so with
# two projects open the commands end up in the right one.
SESSION_NOTE = "IPython_session"
_MARK = "# %%"
_ESC_MARK = "#\u200b %%"   # a line of a command that looks like a marker gets an invisible mark
_HEADER = "# IPython console: the commands typed in the console, one cell each (Ctrl+Alt+Enter sends a cell back)"
_pending = []          # (owner, command): typed in this session, not in a note yet
_session_started = False


def _writable_data_path(filename):
	"""Prefer next to the program (portable), falling back to AppDataLocation if read-only."""
	import os
	from PyQt6 import QtCore
	here = os.path.dirname(os.path.abspath(__file__))
	if os.access(here, os.W_OK):
		return os.path.join(here, filename)
	base = QtCore.QStandardPaths.writableLocation(QtCore.QStandardPaths.StandardLocation.AppDataLocation)
	if base:
		os.makedirs(base, exist_ok=True)
		return os.path.join(base, filename)
	return os.path.join(here, filename)


def history_file():
	"""Path of the history file (SCIDAVIS_IPYTHON_HISTORY overrides it; used by the tests)."""
	import os
	p = os.environ.get("SCIDAVIS_IPYTHON_HISTORY")
	return p or _writable_data_path("ipython-history.py")


def _stamp():
	import time
	return time.strftime("%Y-%m-%d %H:%M")


def _owner():
	"""The project window the commands are for: the one the console works with (as a string)."""
	try:
		import __main__ as M
		return str(M.app.property("ipythonOwner"))
	except Exception:
		return ""


def _is_marker(line):
	t = line.lstrip("\ufeff").rstrip()
	return t == _MARK or t.startswith(_MARK + " ")


def _protect(code):
	"""Lines of a command that would be read as cell markers (inside a long string, say) are marked."""
	return "\n".join(_ESC_MARK + l.strip()[len(_MARK):] if _is_marker(l) else l for l in code.split("\n"))


def _unprotect(code):
	return code.replace(_ESC_MARK, _MARK)


def parse_cells(text):
	"""The non-empty cells of a text made of '# %%' markers (a marker with a title and no code is skipped)."""
	cells, cur, seen = [], [], False
	for line in text.splitlines():
		if _is_marker(line):
			if seen and "".join(cur).strip():
				cells.append("\n".join(cur).strip("\n"))
			cur, seen = [], True
		elif seen:
			cur.append(line)
	if seen and "".join(cur).strip():
		cells.append("\n".join(cur).strip("\n"))
	return cells


def load_history(limit=1000):
	"""Commands of earlier sessions (oldest first), at most `limit`. A damaged file (another encoding,
	a cut character, a BOM) never stops the console: what cannot be read is skipped."""
	try:
		with open(history_file(), "r", encoding="utf-8-sig", errors="replace") as f:
			cells = parse_cells(f.read())
	except (OSError, ValueError):
		return []
	return [_unprotect(c) for c in cells[-limit:]]


def _append_file(chunk):
	try:
		with open(history_file(), "a", encoding="utf-8", newline="\n") as f:
			f.write(chunk)
	except (OSError, ValueError):
		pass      # a read-only folder must not break the console


def record(code, from_note=False, owner=None):
	"""Remember one executed command. Code that came from a note is only kept in the history file:
	it already is in a note."""
	global _session_started
	code = (code or "").strip("\n")
	if not code.strip():
		return False
	prot = _protect(code)
	chunk = ""
	if not _session_started:
		_session_started = True
		chunk += "\n" + _MARK + " session " + _stamp() + "\n"
	chunk += _MARK + "\n" + prot + "\n\n"
	_append_file(chunk)
	if not from_note:
		_pending.append((_owner() if owner is None else owner, prot))
	return True


def pending_count(owner=None):
	"""How many commands wait for a note (only those of one project window if `owner` is given)."""
	return sum(1 for o, _ in _pending if owner is None or o == owner)


def _note_code(code):
	# Magics and shell escapes are not Python: comment them out, so that the note can still be run.
	# Code that compiles as it is has none (a '%x' line at the start is a syntax error), so lines
	# inside long strings are left alone.
	try:
		compile(code, "<cmd>", "exec")
		return code
	except (SyntaxError, ValueError):
		pass
	out = []
	for line in code.split("\n"):
		t = line.lstrip()
		out.append("# " + line if t[:1] in ("%", "!") else line)
	return "\n".join(out)


def note_text(old, commands):
	"""The text of the session note after adding `commands` to the text it has now."""
	old = (old or "").rstrip()
	new = _MARK + " session " + _stamp() + "\n\n" + "\n\n".join(_MARK + "\n" + _note_code(c) for c in commands)
	if not old:
		return _HEADER + "\n\n" + new + "\n"
	return old + "\n\n" + new + "\n"


def take_addition(owner, fresh):
	"""Text to add to the session note of project window `owner` (the whole text if the note is new
	or empty: `fresh`), and those commands are no longer pending. "" if there is nothing."""
	mine = [c for o, c in _pending if o == owner]
	if not mine:
		return ""
	_pending[:] = [(o, c) for o, c in _pending if o != owner]
	text = note_text("" if fresh else "x", mine)
	return text if fresh else text[len("x"):].lstrip("\n")


def sync_note():
	"""For scripts: the same as the program does on saving, for the project the console works with.
	Returns how many commands were added."""
	import __main__ as M
	o = _owner()
	n = M.note(SESSION_NOTE)
	count = pending_count(o)
	if not count:
		return 0
	fresh = n is None or not n.text().strip()
	add = take_addition(o, fresh)
	if n is None:
		n = M.newNote(SESSION_NOTE)
	n.setText(add if fresh else n.text().rstrip() + "\n\n" + add)
	return count


def _is_dark():
	return QtWidgets.QApplication.palette().window().color().lightness() < 128


def _namespace():
	ns = {}
	for name, val in vars(__main__).items():
		if not name.startswith("_"):
			ns[name] = val
	try:
		import numpy
		ns["np"] = numpy
	except ImportError:
		pass
	return ns


def _excepthook(tp, val, tb):
	# PyQt6 aborts the whole program on an unhandled exception inside a Qt callback; log instead
	import traceback
	try:
		with open(_writable_data_path("ipython-errors.log"), "a", encoding="utf-8") as f:
			traceback.print_exception(tp, val, tb, file=f)
	except Exception:
		pass
	# an error of a script or a plugin (nothing of the console in it) is shown as usual
	try:
		names = [f.filename.replace("\\", "/") for f in traceback.extract_tb(tb)]
		if not any(k in n for n in names for k in ("/IPython/", "/ipykernel/", "/qtconsole/", "scidavisIPython.py", "scidavisPanel.py")):
			import scidavisPlugins
			scidavisPlugins._show_error(tp, val, tb)
	except Exception:
		pass


def _is_alive(obj):
	if obj is None:
		return False
	try:
		from PyQt6 import sip
		return not sip.isdeleted(obj)
	except Exception:
		return True


def create():
	"""Create the console widget (once; recreates if C++ parent destroyed it)."""
	global _window
	if not _is_alive(_window):
		import sys
		sys.excepthook = _excepthook
		_window = _create()
		try:
			import scidavisPanel
			scidavisPanel.create(_window)       # the side panel; hidden until it is asked for
		except Exception:
			_excepthook(*__import__("sys").exc_info())
	return _window


def address():
	"""Address of the C++ widget, for SciDAVis to place it (a string: it is 64-bit)."""
	from PyQt6 import sip
	if not _is_alive(_window):
		create()
	return str(int(sip.unwrapinstance(_window)))


def apply_theme():
	"""Refresh console colours/font after a live Light/Dark theme or font change."""
	if not _is_alive(_window):
		return
	try:
		_window.set_default_style(colors="linux" if _is_dark() else "lightbg")
		pal = QtWidgets.QApplication.palette()
		_window.style_sheet = (
			_window.style_sheet + "\nQPlainTextEdit, QTextEdit { background-color: %s; color: %s; "
			"selection-background-color: %s; }"
			% (pal.base().color().name(), pal.text().color().name(), pal.highlight().color().name())
		)
	except Exception:
		_excepthook(*__import__("sys").exc_info())


def _create():
	import os
	os.environ.setdefault("QT_API", "pyqt6")  # qtconsole / qtpy: use PyQt6
	from qtconsole.rich_jupyter_widget import RichJupyterWidget
	from qtconsole.inprocess import QtInProcessKernelManager
	try:
		# the in-process kernel has no separate IO thread to answer flush(); do not wait 10 s for it
		import ipykernel.iostream
		ipykernel.iostream.OutStream.flush_timeout = 0.05
	except Exception:
		pass

	km = QtInProcessKernelManager()
	try:
		# The stock in-process kernel sends the output of print() from a background IO thread to the
		# GUI, and part of it gets lost. Without that thread (never started) every message is sent
		# at once in the calling thread, so the output always arrives, in order.
		from ipykernel.inprocess.ipkernel import InProcessKernel
		from ipykernel.iostream import IOPubThread
		from traitlets import default

		class _SyncKernel(InProcessKernel):
			@default("iopub_thread")
			def _default_iopub_thread(self):
				return IOPubThread(self._underlying_iopub_socket)

		km.kernel = _SyncKernel(parent=km, session=km.session)
	except Exception:
		km.start_kernel(show_banner=False)
	kernel = km.kernel
	kernel.gui = "qt"
	kc = km.client()
	kc.start_channels()

	w = RichJupyterWidget()
	w.kernel_manager = km
	w.kernel_client = kc
	w.set_default_style(colors="linux" if _is_dark() else "lightbg")
	_look(w)
	w.banner = ("IPython console of SciDAVis. The project is live: "
	            "t = table('Table1'); t.col(2); newTable(...); plot(...)\n"
	            "What you type is kept in ipython-history.py and in the note IPython_session "
	            "(right click: save to the note).\n")
	kernel.shell.push(_namespace())
	w.executed.connect(lambda *a: _refocus(w))
	kernel.shell.events.register("post_run_cell", _after_run)
	_restore_history(w)
	return w


def _look(w):
	"""The colours and the font of the program (the stock dark style is pure black with a green prompt)
	and a menu entry that puts the commands into the note."""
	from PyQt6 import QtGui, QtCore
	pal = QtWidgets.QApplication.palette()
	try:
		w.style_sheet = (w.style_sheet + "\nQPlainTextEdit, QTextEdit { background-color: %s; color: %s; "
		                 "selection-background-color: %s; }"
		                 % (pal.base().color().name(), pal.text().color().name(), pal.highlight().color().name()))
		f = QtGui.QFontDatabase.systemFont(QtGui.QFontDatabase.SystemFont.FixedFont)
		f.setPointSize(10)
		w.font = f
	except Exception:
		_excepthook(*__import__("sys").exc_info())
	orig = w._context_menu_make

	def menu(pos):
		m = orig(pos)
		m.addSeparator()
		a = m.addAction("Save the commands to the note " + SESSION_NOTE)
		a.triggered.connect(save_to_note)
		return m
	w._context_menu_make = menu


def save_to_note():
	"""Ask the program to put the commands typed so far into the project note (done from its event loop)."""
	import __main__ as M
	from PyQt6 import QtCore
	QtCore.QMetaObject.invokeMethod(M.app, "saveIPythonSessionToNote", QtCore.Qt.ConnectionType.QueuedConnection)


def _after_run(result):
	try:
		record(result.info.raw_cell, from_note=_keep_focus)
	except Exception:
		_excepthook(*__import__("sys").exc_info())


def _restore_history(w):
	"""Up/Down also reach the commands of earlier sessions. The kernel sends its own (short) history
	after the start and the console replaces its list with it; ours is used instead."""
	old = load_history()
	if not old:
		return
	orig = w._set_history

	def merged(items):      # the kernel's list is only sent once, at the start, before anything is typed
		orig(old)
	w._set_history = merged
	orig(old)


def run_b64(data):
	"""Run code sent from a note (base64 of UTF-8 text): it is shown and executed as if typed.
	The focus stays where it is, so the note can be edited on."""
	import base64
	from PyQt6 import QtCore
	global _first_run
	code = base64.b64decode(data).decode("utf-8")

	def go():
		global _keep_focus
		if not _is_alive(_window):
			return
		_keep_focus = True
		try:
			_window.execute(code, interactive=True)
		except Exception:
			_keep_focus = False
			_excepthook(*__import__("sys").exc_info())

	# Not from inside this call: while a script runs, sys.stdout belongs to the script and the
	# console would lose the output of the code. The first time, the console is still starting.
	QtCore.QTimer.singleShot(1200 if _first_run else 0, go)
	_first_run = False


_keep_focus = False
_first_run = True


def _refocus(w):
	"""A command may open a table or a graph, which takes the focus; give it back to the console."""
	from PyQt6 import QtCore, QtWidgets
	global _keep_focus
	if _keep_focus:      # code sent from a note: leave the focus in the note
		_keep_focus = False
		return

	def back():
		if not _is_alive(w) or not w.isVisible():
			return
		p = QtWidgets.QWidget.parentWidget(w)
		while p is not None and not isinstance(p, QtWidgets.QMdiSubWindow):
			p = p.parentWidget()
		if p is not None and p.mdiArea() is not None:      # console shown as a tab
			p.mdiArea().setActiveSubWindow(p)
		w._control.setFocus()
	QtCore.QTimer.singleShot(0, back)
	QtCore.QTimer.singleShot(200, back)    # once more, after a new window has finished appearing

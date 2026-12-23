"""IPython console for SciDAVis (qtconsole with an in-process kernel).

The kernel runs inside SciDAVis, so the console sees the live objects of the
project: table("Table1"), newTable(...), plot(...), graph(...), np, scidavis.app ...
SciDAVis itself puts the widget into a window, a tab or a dock (see create()/address()).
"""
import __main__
from PyQt5 import QtWidgets

_window = None


# ---- keeping what was typed -------------------------------------------------------------------
# Every command of the console goes (1) to a history file next to the program, so that it survives
# a restart and fills the Up/Down arrows, and (2) to a list of commands that are not yet in the
# project; sync_note() puts them into the note SESSION_NOTE, which is saved with the project and
# shows up in the explorer. Both formats are plain "# %%" cells: the note can be run as it is.
SESSION_NOTE = "IPython_session"
_MARK = "# %%"
_HEADER = "# IPython console: the commands typed in the console, one cell each (Ctrl+Alt+Enter sends a cell back)"
_pending = []          # commands typed in this session that are not in a note yet
_session_started = False


def history_file():
	"""Path of the history file (SCIDAVIS_IPYTHON_HISTORY overrides it; used by the tests)."""
	import os
	p = os.environ.get("SCIDAVIS_IPYTHON_HISTORY")
	return p or os.path.join(os.path.dirname(os.path.abspath(__file__)), "ipython-history.py")


def _stamp():
	import time
	return time.strftime("%Y-%m-%d %H:%M")


def _is_marker(line):
	t = line.rstrip()
	return t == _MARK or t.startswith(_MARK + " ")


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
	"""Commands of earlier sessions (oldest first), at most `limit`."""
	try:
		with open(history_file(), "r", encoding="utf-8") as f:
			cells = parse_cells(f.read())
	except OSError:
		return []
	return cells[-limit:]


def _append_file(chunk):
	try:
		with open(history_file(), "a", encoding="utf-8", newline="\n") as f:
			f.write(chunk)
	except OSError:
		pass      # a read-only folder must not break the console


def record(code, from_note=False):
	"""Remember one executed command. Code that came from a note is only kept in the history file:
	it already is in a note."""
	global _session_started
	code = (code or "").strip("\n")
	if not code.strip():
		return False
	chunk = ""
	if not _session_started:
		_session_started = True
		chunk += "\n" + _MARK + " session " + _stamp() + "\n"
	chunk += _MARK + "\n" + code + "\n\n"
	_append_file(chunk)
	if not from_note:
		_pending.append(code)
	return True


def pending_count():
	return len(_pending)


def _note_code(code):
	# magics and shell escapes are not Python: comment them out, so that the note can still be run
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


def sync_note():
	"""Put the commands that are not yet in the project into the note SESSION_NOTE (made if needed).
	Returns how many were added."""
	if not _pending:
		return 0
	import __main__ as M
	n = M.note(SESSION_NOTE)
	if n is None:
		n = M.newNote(SESSION_NOTE)
	cmds = list(_pending)
	n.setText(note_text(n.text(), cmds))
	del _pending[:]
	return len(cmds)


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
	# PyQt5 aborts the whole program on an unhandled exception inside a Qt callback; log instead
	import traceback
	try:
		import os
		with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ipython-errors.log"), "a") as f:
			traceback.print_exception(tp, val, tb, file=f)
	except Exception:
		pass


def create():
	"""Create the console widget (once)."""
	global _window
	if _window is None:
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
	from PyQt5 import sip
	return str(int(sip.unwrapinstance(_window)))


def _create():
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
	w.banner = ("IPython console of SciDAVis. The project is live: "
	            "t = table('Table1'); t.col(2); newTable(...); plot(...)\n")
	kernel.shell.push(_namespace())
	w.executed.connect(lambda *a: _refocus(w))
	kernel.shell.events.register("post_run_cell", _after_run)
	_restore_history(w)
	return w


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
	from PyQt5 import QtCore
	global _keep_focus, _first_run
	code = base64.b64decode(data).decode("utf-8")
	_keep_focus = True

	def go():
		_window.execute(code, interactive=True)

	# Not from inside this call: while a script runs, sys.stdout belongs to the script and the
	# console would lose the output of the code. The first time, the console is still starting.
	QtCore.QTimer.singleShot(1200 if _first_run else 0, go)
	_first_run = False


_keep_focus = False
_first_run = True


def _refocus(w):
	"""A command may open a table or a graph, which takes the focus; give it back to the console."""
	from PyQt5 import QtCore, QtWidgets
	global _keep_focus
	if _keep_focus:      # code sent from a note: leave the focus in the note
		_keep_focus = False
		return

	def back():
		if not w.isVisible():
			return
		p = QtWidgets.QWidget.parentWidget(w)
		while p is not None and not isinstance(p, QtWidgets.QMdiSubWindow):
			p = p.parentWidget()
		if p is not None and p.mdiArea() is not None:      # console shown as a tab
			p.mdiArea().setActiveSubWindow(p)
		w._control.setFocus()
	QtCore.QTimer.singleShot(0, back)
	QtCore.QTimer.singleShot(200, back)    # once more, after a new window has finished appearing

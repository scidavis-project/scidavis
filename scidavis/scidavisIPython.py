"""IPython console for SciDAVis (qtconsole with an in-process kernel).

The kernel runs inside SciDAVis, so the console sees the live objects of the
project: table("Table1"), newTable(...), plot(...), graph(...), np, scidavis.app ...
SciDAVis itself puts the widget into a window, a tab or a dock (see create()/address()).
"""
import __main__
from PyQt5 import QtWidgets

_window = None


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
	return w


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

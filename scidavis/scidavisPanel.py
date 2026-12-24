"""Side panel next to the IPython console: Project, Variables and Cheat sheet.

Double click inserts the code into the console input line (it is not run, so you can edit it):
  Project      - tables, matrices, graphs and notes of the project with their columns
  Variables    - what the console has defined (name, type, size)
  Cheat sheet  - the commands for tables, graphs, fits and export, grouped by topic
Created by scidavisIPython.create(); shown and hidden from Scripts > IPython Console > Side panel.
"""
import os
import __main__
from PyQt6 import QtCore, QtWidgets

_dock = None
_console = None
_initial = {}      # id() of every name the console had at the start: only new ones are shown

_T = {
	"en": {
		"title": "Helper", "project": "Project", "vars": "Variables", "sheet": "Cheat sheet",
		"name": "Name", "type": "Type", "value": "Value", "filter": "Filter...",
		"hint": "Double click inserts the code into the console.",
		"Table": "Table", "Matrix": "Matrix", "MultiLayer": "Graph", "Note": "Note",
	},
	"ru": {
		"title": "Помощник", "project": "Проект", "vars": "Переменные", "sheet": "Шпаргалка",
		"name": "Имя", "type": "Тип", "value": "Значение", "filter": "Фильтр...",
		"hint": "Двойной щелчок вставляет код в консоль.",
		"Table": "Таблица", "Matrix": "Матрица", "MultiLayer": "График", "Note": "Заметка",
	},
	"uk": {
		"title": "Помічник", "project": "Проєкт", "vars": "Змінні", "sheet": "Шпаргалка",
		"name": "Ім'я", "type": "Тип", "value": "Значення", "filter": "Фільтр...",
		"hint": "Подвійний клік вставляє код у консоль.",
		"Table": "Таблиця", "Matrix": "Матриця", "MultiLayer": "Графік", "Note": "Нотатка",
	},
}

# (topic, [(code, comment in en, ru, uk)])
_SHEET = [
	(("Tables", "Таблицы", "Таблиці"), [
		('t = table("Table1")', "get a table of the project", "взять таблицу проекта", "взяти таблицю проєкту"),
		('t = newTable("data", 3, 100)', "new table: name, columns, rows", "новая таблица: имя, столбцы, строки", "нова таблиця: ім'я, стовпці, рядки"),
		('t.setNames(["x", "y", "err"])', "column names", "имена столбцов", "імена стовпців"),
		('x = t.col(1)', "column as numpy array (number or name)", "столбец как массив numpy (номер или имя)", "стовпець як масив numpy (номер або ім'я)"),
		('t.setCol(2, np.sin(x))', "write a column", "записать столбец", "записати стовпець"),
		('a = t.array()', "whole table as 2-D array", "вся таблица как 2-D массив", "уся таблиця як 2-D масив"),
		('t.setArray(a)', "fill the table from an array", "заполнить таблицу из массива", "заповнити таблицю з масиву"),
		('t.setNumRows(500)', "number of rows", "число строк", "кількість рядків"),
		('t.column(0).setPlotDesignation("X")', "column role X / Y / yErr", "роль столбца X / Y / yErr", "роль стовпця X / Y / yErr"),
		('t.exportASCII("data.csv", ";")', "save as text / CSV", "сохранить как текст / CSV", "зберегти як текст / CSV"),
	]),
	(("Graphs", "Графики", "Графіки"), [
		('g = plot(t, "y", 0)', "plot column y (0 line, 1 symbols, 2 both)", "график столбца y (0 линия, 1 точки, 2 и то и другое)", "графік стовпця y (0 лінія, 1 точки, 2 і те й інше)"),
		('quick(x, y)', "plot two arrays at once", "график по двум массивам сразу", "графік за двома масивами одразу"),
		('g = graph("Graph1")', "get a graph of the project", "взять график проекта", "взяти графік проєкту"),
		('l = g.activeLayer()', "the layer (axes) of a graph", "слой (оси) графика", "шар (осі) графіка"),
		('l.setTitle("Title")', "title", "заголовок", "заголовок"),
		('l.setXTitle("x, s")', "X axis title (also setYTitle/setTopTitle/setRightTitle)", "подпись оси X (также setYTitle/setTopTitle/setRightTitle)", "підпис осі X (також setYTitle/setTopTitle/setRightTitle)"),
		('l.setScale(2, 0, 10)', "axis range: axis, from, to", "диапазон оси: ось, от, до", "діапазон осі: вісь, від, до"),
		('l.setYTitle(r"$\\sin\\,x$")', "LaTeX in labels", "формулы LaTeX в подписях", "формули LaTeX у підписах"),
		('l.replot()', "redraw", "перерисовать", "перемалювати"),
	]),
	(("Fits", "Подгонка", "Апроксимація"), [
		('f = scidavis.LinearFit(l, "t_y")', "linear fit of a curve", "линейная подгонка кривой", "лінійна апроксимація кривої"),
		('f.fit()', "run the fit", "выполнить подгонку", "виконати апроксимацію"),
		('import scipy.optimize as so', "or fit with scipy", "или подгонка через scipy", "або апроксимація через scipy"),
		('p, cov = so.curve_fit(lambda x, a, b: a*np.exp(-b*x), x, y)', "scipy curve_fit", "scipy curve_fit", "scipy curve_fit"),
	]),
	(("Matrices", "Матрицы", "Матриці"), [
		('m = newMatrix("m", 50, 50)', "new matrix", "новая матрица", "нова матриця"),
		('m.setCoordinates(0, 10, 0, 10)', "x from/to, y from/to", "x от/до, y от/до", "x від/до, y від/до"),
		('m.setFormula("sin(x)*cos(y)")', "formula", "формула", "формула"),
		('m.recalculate()', "recompute", "пересчитать", "перерахувати"),
		('g = plotColorMap(m)', "color map plot (also plotContour / plotGrayScale)", "цветовая карта (также plotContour / plotGrayScale)", "кольорова карта (також plotContour / plotGrayScale)"),
	]),
	(("Export", "Экспорт", "Експорт"), [
		('g.exportImage("fig.png")', "save a graph as an image", "сохранить график картинкой", "зберегти графік картинкою"),
		('g.exportVector("fig.pdf")', "PDF / SVG / EPS", "PDF / SVG / EPS", "PDF / SVG / EPS"),
		('g.exportFigure("fig.pdf", 86)', "journal width in mm", "ширина для журнала, мм", "ширина для журналу, мм"),
		('rootFolder().save("project.sciprj")', "save the project", "сохранить проект", "зберегти проєкт"),
	]),
	(("Notes", "Заметки", "Нотатки"), [
		('# %%', "cell separator in a note: Shift+Enter runs a cell", "разделитель ячеек в заметке: Shift+Enter запускает ячейку", "роздільник комірок у нотатці: Shift+Enter запускає комірку"),
		('%matplotlib qt', "matplotlib figures in own windows", "рисунки matplotlib в отдельных окнах", "малюнки matplotlib в окремих вікнах"),
		('?t.col', "help for any object: ? or ??", "справка по любому объекту: ? или ??", "довідка про будь-який об'єкт: ? або ??"),
	]),
]


def _lang():
	"""'ru', 'uk' or 'en' from scidavis.ini next to the program or QSettings."""
	try:
		ini = os.path.join(os.path.dirname(os.path.abspath(__file__)), "scidavis.ini")
		if os.path.exists(ini):
			with open(ini, encoding="utf-8", errors="replace") as f:
				for line in f:
					if line.startswith("Language="):
						v = line.split("=", 1)[1].strip().lower()
						return v if v in ("ru", "uk") else "en"
		v = str(QtCore.QSettings("SciDAVis", "SciDAVis").value("General/Language", "")).strip().lower()
		return v if v in ("ru", "uk") else "en"
	except Exception:
		pass
	return "en"


def _is_alive(obj):
	if obj is None:
		return False
	try:
		from PyQt6 import sip
		return not sip.isdeleted(obj)
	except Exception:
		return True


def _tr(key):
	return _T[_lang()].get(key, _T["en"][key])


def _main_window():
	"""The window of the project (in a test run there can be a second, empty one)."""
	best = None
	for w in QtWidgets.QApplication.topLevelWidgets():
		if isinstance(w, QtWidgets.QMainWindow) and w.metaObject().className() == "ApplicationWindow" and w.isVisible():
			area = w.findChild(QtWidgets.QMdiArea)
			if area is not None and area.subWindowList():
				return w
			best = best or w
	return best


def _insert(text):
	"""Put code into the console input line."""
	if _console is None:
		return
	c = _console._control
	c.insertPlainText(text)
	c.setFocus()


class _Panel(QtWidgets.QTabWidget):
	def __init__(self):
		super().__init__()
		self.setTabPosition(QtWidgets.QTabWidget.TabPosition.South)
		self._sig = None
		self.proj = QtWidgets.QTreeWidget()
		self.proj.setHeaderHidden(True)
		self.proj.setUniformRowHeights(True)
		self.proj.itemDoubleClicked.connect(self._proj_click)
		self.vars = QtWidgets.QTreeWidget()
		self.vars.setRootIsDecorated(False)
		self.vars.itemDoubleClicked.connect(lambda it, c: _insert(it.text(0)))
		self.sheet = QtWidgets.QTreeWidget()
		self.sheet.setHeaderHidden(True)
		self.sheet.itemDoubleClicked.connect(self._sheet_click)
		self.sheet.setWordWrap(True)
		self.sheet.setTextElideMode(QtCore.Qt.TextElideMode.ElideNone)
		self.filter = QtWidgets.QLineEdit()
		self.filter.setClearButtonEnabled(True)
		self.filter.textChanged.connect(self._apply_filter)
		sheet_page = QtWidgets.QWidget()
		lay = QtWidgets.QVBoxLayout(sheet_page)
		lay.setContentsMargins(0, 0, 0, 0)
		lay.addWidget(self.filter)
		lay.addWidget(self.sheet)
		self.note = QtWidgets.QLabel()
		self.note.setWordWrap(True)
		self.note.hide()   # shown only while an item is selected: an empty label took a third of a low panel
		self.note.setAlignment(QtCore.Qt.AlignmentFlag.AlignTop | QtCore.Qt.AlignmentFlag.AlignLeft)
		lay.addWidget(self.note)
		def _show_note(cur, prev):
			text = (cur.data(0, QtCore.Qt.ItemDataRole.UserRole + 1) or "") if cur else ""
			self.note.setText(text)
			self.note.setVisible(bool(text))
		self.sheet.currentItemChanged.connect(_show_note)
		self.addTab(self.proj, "")
		self.addTab(self.vars, "")
		self.addTab(sheet_page, "")
		self.retranslate()
		self.timer = QtCore.QTimer(self)
		self.timer.timeout.connect(self.refresh)
		self.timer.setInterval(1000)

	def showEvent(self, event):
		super().showEvent(event)
		self.refresh()
		self.timer.start()

	def hideEvent(self, event):
		super().hideEvent(event)
		self.timer.stop()

	def retranslate(self):
		self.setTabText(0, _tr("project"))
		self.setTabText(1, _tr("vars"))
		self.setTabText(2, _tr("sheet"))
		self.vars.setHeaderLabels([_tr("name"), _tr("type"), _tr("value")])
		self.filter.setPlaceholderText(_tr("filter"))
		self.proj.setToolTip(_tr("hint"))
		self.vars.setToolTip(_tr("hint"))
		self.sheet.setToolTip(_tr("hint"))
		self._fill_sheet()
		self._sig = None
		self.refresh()

	# ---- Project ----
	def _windows(self):
		try:
			return list(__main__.app.windows())
		except Exception:
			return []

	def _proj_click(self, item, col):
		code = item.data(0, QtCore.Qt.ItemDataRole.UserRole)
		if code:
			_insert(code)

	def refresh(self):
		if not self.isVisible():
			return
		try:
			self._refresh_project()
			self._refresh_vars()
		except Exception:
			pass

	def _refresh_project(self):
		wins = self._windows()
		rows = []
		for w in wins:
			kind = type(w).__name__
			cols = []
			if kind == "Table":
				try:
					cols = w.names()
				except Exception:
					cols = []
			rows.append((kind, w.name(), tuple(cols)))
		sig = tuple(rows)
		if sig == self._sig:
			return
		self._sig = sig
		expanded = {self.proj.topLevelItem(i).text(0) for i in range(self.proj.topLevelItemCount())
		            if self.proj.topLevelItem(i).isExpanded()}
		self.proj.clear()
		fn = {"Table": "table", "Matrix": "matrix", "MultiLayer": "graph", "Note": "note"}
		var = {"Table": "t", "Matrix": "m", "MultiLayer": "g", "Note": "n"}
		for kind, name, cols in rows:
			if kind not in fn:
				continue
			it = QtWidgets.QTreeWidgetItem([name + "   (" + _tr(kind) + ")"])
			it.setData(0, QtCore.Qt.ItemDataRole.UserRole, '%s = %s("%s")' % (var[kind], fn[kind], name))
			self.proj.addTopLevelItem(it)
			for i, c in enumerate(cols):
				ch = QtWidgets.QTreeWidgetItem(["%d  %s" % (i + 1, c)])
				ch.setData(0, QtCore.Qt.ItemDataRole.UserRole, 't.col("%s")' % c)
				it.addChild(ch)
			if it.text(0) in expanded:
				it.setExpanded(True)

	# ---- Variables ----
	def _refresh_vars(self):
		if getattr(_console, "remote", None) is not None:       # a kernel in another Python: it sends the list
			if _console.var_rows is None:
				_console.var_rows = []
				__import__("scidavisIPython").refresh_variables()
			self._show_vars(_console.var_rows)
			return
		try:
			ns = _console.kernel_manager.kernel.shell.user_ns
		except Exception:
			return
		skip = {"In", "Out", "get_ipython", "exit", "quit", "scidavis", "app"}
		import types
		rows = []
		for k, v in list(ns.items()):
			if k.startswith("_") or k in skip or _initial.get(k) == id(v) or isinstance(v, (types.ModuleType, types.FunctionType, types.BuiltinFunctionType, type)):
				continue
			if type(v).__name__ in ("method", "builtin_function_or_method", "sip.wrappertype", "wrappertype"):
				continue
			tn = type(v).__name__
			if hasattr(v, "shape"):
				val = "%s %s" % (getattr(v, "dtype", ""), tuple(v.shape))
			elif isinstance(v, (list, tuple, dict, set, str)):
				val = "len %d" % len(v)
			else:
				try:
					val = repr(v)
				except Exception:
					val = "<unprintable>"
			rows.append((k, tn, val[:80]))
		rows.sort()
		self._show_vars(rows)

	def _show_vars(self, rows):
		if rows == getattr(self, "_vrows", None):
			return
		self._vrows = rows
		self.vars.clear()
		for r in rows:
			self.vars.addTopLevelItem(QtWidgets.QTreeWidgetItem(list(r)))
		self.vars.resizeColumnToContents(0)
		self.vars.resizeColumnToContents(1)

	# ---- Cheat sheet ----
	def _fill_sheet(self):
		li = {"en": 1, "ru": 2, "uk": 3}[_lang()]
		ti = {"en": 0, "ru": 1, "uk": 2}[_lang()]
		self.sheet.clear()
		for topic, items in _SHEET:
			top = QtWidgets.QTreeWidgetItem([topic[ti]])
			f = top.font(0)
			f.setBold(True)
			top.setFont(0, f)
			self.sheet.addTopLevelItem(top)
			for it in items:
				ch = QtWidgets.QTreeWidgetItem([it[0]])
				ch.setToolTip(0, it[li])
				ch.setData(0, QtCore.Qt.ItemDataRole.UserRole, it[0])
				ch.setData(0, QtCore.Qt.ItemDataRole.UserRole + 1, it[li])
				top.addChild(ch)
			top.setExpanded(True)

	def _sheet_click(self, item, col):
		code = item.data(0, QtCore.Qt.ItemDataRole.UserRole)
		if code:
			_insert(code)

	def _apply_filter(self, text):
		text = text.lower()
		for i in range(self.sheet.topLevelItemCount()):
			top = self.sheet.topLevelItem(i)
			any_vis = False
			for j in range(top.childCount()):
				ch = top.child(j)
				vis = (not text) or text in ch.text(0).lower() or text in (ch.data(0, QtCore.Qt.ItemDataRole.UserRole + 1) or "").lower()
				ch.setHidden(not vis)
				any_vis = any_vis or vis
			top.setHidden(not any_vis)


def create(console):
	"""Create the dock (once); it starts hidden. console is the IPython widget."""
	global _dock, _console, _initial
	_console = console
	try:
		_initial = {k: id(v) for k, v in console.kernel_manager.kernel.shell.user_ns.items()}
	except Exception:
		_initial = {}
	if not _is_alive(_dock):
		mw = _main_window()
		if mw is None:
			return None
		_dock = QtWidgets.QDockWidget(_tr("title"), mw)
		_dock.setObjectName("helperDock")
		_dock.setWidget(_Panel())
		mw.addDockWidget(QtCore.Qt.DockWidgetArea.RightDockWidgetArea, _dock)
		mw.resizeDocks([_dock], [280], QtCore.Qt.Orientation.Horizontal)
		_dock.hide()
	return _dock


def toggle():
	"""Show or hide the panel."""
	if not _is_alive(_dock):
		return False
	_dock.setVisible(not _dock.isVisible())
	if _dock.isVisible():
		_dock.widget().retranslate()
	return _dock.isVisible()


def visible():
	return bool(_is_alive(_dock) and _dock.isVisible())

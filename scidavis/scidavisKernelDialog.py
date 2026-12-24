"""The dialog "Python of the IPython console": the built-in one, the user's own, those near the project and in the system."""
from PyQt6 import QtCore, QtGui, QtWidgets

import scidavisIPython as console
import scidavisKernels as K
import scidavisPlugins as sp

Qt = QtCore.Qt
T = lambda en, uk, ru: sp.tr({"en": en, "uk": uk, "ru": ru})


def project_file():
    import __main__
    try:
        return str(__main__.app.property("projectFile") or "")
    except Exception:
        return ""


class KernelDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle(T("Python of the IPython console", "Python консолі IPython", "Python консоли IPython"))
        self.resize(760, 480)
        self.info = {}          # path -> what probe() found
        lay = QtWidgets.QVBoxLayout(self)
        top = QtWidgets.QLabel(T(
            "Any Python with ipykernel can run the console: a venv, uv, conda or a system Python. Its packages work there at once, "
            "and table(), newTable(), plot() work with the open project.",
            "Консоль може працювати на будь-якому Python, де є ipykernel: venv, uv, conda або системному. Його пакети доступні одразу, "
            "а table(), newTable(), plot() працюють із відкритим проєктом.",
            "Консоль может работать на любом Python, где есть ipykernel: venv, uv, conda или системном. Его пакеты доступны сразу, "
            "а table(), newTable(), plot() работают с открытым проектом."))
        top.setWordWrap(True)
        lay.addWidget(top)
        self.tree = QtWidgets.QTreeWidget()
        self.tree.setObjectName("pythons")
        self.tree.setRootIsDecorated(False)
        self.tree.setHeaderLabels([T("Python", "Python", "Python"), T("Version", "Версія", "Версия"), T("Kind", "Вид", "Вид"),
                                   T("Where from", "Звідки", "Откуда"), T("Path", "Шлях", "Путь")])
        lay.addWidget(self.tree, 1)
        row = QtWidgets.QHBoxLayout()
        lay.addLayout(row)
        self.b = {}
        for name, text, fn in (("add", T("&Add...", "&Додати...", "&Добавить..."), self.add_file),
                               ("addFolder", T("Add a &folder...", "Додати &теку...", "Добавить &папку..."), self.add_folder),
                               ("remove", T("&Remove from the list", "&Прибрати зі списку", "&Убрать из списка"), self.remove),
                               ("check", T("&Check", "Пере&вірити", "&Проверить"), self.check)):
            b = QtWidgets.QPushButton(text)
            b.setObjectName(name)
            b.setAutoDefault(False)
            b.clicked.connect(lambda *_, f=fn: f())
            row.addWidget(b)
            self.b[name] = b
        row.addStretch()
        row = QtWidgets.QHBoxLayout()
        lay.addLayout(row)
        s = K.load()
        self.near = QtWidgets.QCheckBox(T("Look next to the project for the folders:", "Шукати поруч із проєктом теки:",
                                          "Искать рядом с проектом папки:"))
        self.near.setObjectName("near")
        self.near.setChecked(s["near"])
        self.names = QtWidgets.QLineEdit(", ".join(s["names"]))
        self.names.setObjectName("names")
        row.addWidget(self.near)
        row.addWidget(self.names)
        self.near.toggled.connect(self.search_changed)
        self.names.editingFinished.connect(self.search_changed)
        self.msg = QtWidgets.QPlainTextEdit()
        self.msg.setObjectName("message")
        self.msg.setReadOnly(True)
        self.msg.setMaximumHeight(110)
        lay.addWidget(self.msg)
        row = QtWidgets.QHBoxLayout()
        lay.addLayout(row)
        note = QtWidgets.QLabel(T("The code of the console runs with your rights. Nothing is installed or downloaded by itself.",
                                  "Код консолі виконується з вашими правами. Саме собою нічого не встановлюється й не завантажується.",
                                  "Код консоли выполняется с вашими правами. Само ничего не устанавливается и не скачивается."))
        note.setWordWrap(True)
        row.addWidget(note, 1)
        self.b["use"] = QtWidgets.QPushButton(T("&Use", "&Використати", "&Использовать"))
        self.b["use"].setObjectName("use")
        self.b["use"].setDefault(True)
        self.b["use"].clicked.connect(lambda *_: self.use())
        row.addWidget(self.b["use"])
        close = QtWidgets.QPushButton(T("Close", "Закрити", "Закрыть"))
        close.setAutoDefault(False)
        close.clicked.connect(self.close)
        row.addWidget(close)
        self.tree.currentItemChanged.connect(lambda *_: self.selected())
        self.tree.itemDoubleClicked.connect(lambda *_: self.use())
        self.fill()

    # ---- the list
    def fill(self, select=None):
        s = K.load()
        now = console.current_python()
        select = now if select is None else select
        rows, seen = [("", "")], set()
        groups = [(T("your list", "ваш список", "ваш список"), [K.python_of(p) or p for p in s["own"]])]
        if s["near"]:
            groups.append((T("near the project", "поруч із проєктом", "рядом с проектом"), K.near_project(project_file(), s["names"])))
        groups.append((T("this computer", "цей комп'ютер", "этот компьютер"), self.system()))
        if now:
            groups.append((T("in use", "використовується", "используется"), [now]))
        for origin, paths in groups:
            for p in paths:
                key = K.os.path.normcase(K.os.path.abspath(p))
                if key not in seen:
                    seen.add(key)
                    rows.append((p, origin))
        self.tree.clear()
        for p, origin in rows:
            gone = bool(p) and not K.python_of(p)
            it = QtWidgets.QTreeWidgetItem(
                [K.label(p) if p else T("Built-in Python", "Вбудований Python", "Встроенный Python"),
                 self.version(p), T("not found", "не знайдено", "не найден") if gone else K.kind_of(p) if p else "", origin, p])
            it.setData(0, Qt.ItemDataRole.UserRole, p)
            it.setToolTip(4, p)
            if p == now or p and now and K.same(p, now):
                f = it.font(0)
                f.setBold(True)
                it.setFont(0, f)
            if gone:
                for c in range(5):
                    it.setForeground(c, self.palette().brush(QtGui.QPalette.ColorGroup.Disabled, QtGui.QPalette.ColorRole.Text))
            self.tree.addTopLevelItem(it)
            if p == select or p and select and K.same(p, select):
                self.tree.setCurrentItem(it)
        for c in range(4):
            self.tree.resizeColumnToContents(c)
        if self.tree.currentItem() is None:
            self.tree.setCurrentItem(self.tree.topLevelItem(0))
        self.selected()

    def system(self):
        if not hasattr(self, "_system"):
            self._system = K.installed()
        return self._system

    def version(self, p):
        if not p:
            return "%d.%d.%d" % K.sys.version_info[:3]
        v = self.info.get(p, {}).get("version")
        return ".".join(map(str, v)) if v else K.version_text(p)

    def path(self):
        it = self.tree.currentItem()
        return it.data(0, Qt.ItemDataRole.UserRole) if it is not None else ""

    def selected(self):
        p = self.path()
        self.b["remove"].setEnabled(any(K.same(p, q) or K.same(p, K.python_of(q) or q) for q in K.load()["own"]) if p else False)
        self.b["check"].setEnabled(bool(p))
        self.show_info(p)

    def show_info(self, p):
        if not p:
            self.msg.setPlainText(T("Numpy, scipy and the packages of the program. Works without anything else.",
                                    "Numpy, scipy і пакети програми. Працює без нічого іншого.",
                                    "Numpy, scipy и пакеты программы. Работает без ничего другого."))
            return
        i = self.info.get(p)
        if i is None:
            self.msg.setPlainText(T("Not checked yet: this Python has not been started. \"Check\" or \"Use\" starts it.",
                                    "Ще не перевірено: цей Python не запускався. Його запустить «Перевірити» або «Використати».",
                                    "Ещё не проверено: этот Python не запускался. Его запустит «Проверить» или «Использовать»."))
            return
        why = K.problem(i)
        if why == "error":
            text = T("It does not start:", "Не запускається:", "Не запускается:") + "\n" + i["error"]
        elif why == "old":
            text = T("Python %s is too old, 3.8 or newer is needed.", "Python %s застарий, потрібен 3.8 або новіший.",
                     "Python %s слишком старый, нужен 3.8 или новее.") % self.version(p)
        elif why:
            text = T("ipykernel is needed there. Type in a terminal, then press \"Check\":",
                     "Там потрібен ipykernel. Виконайте в терміналі, потім натисніть «Перевірити»:",
                     "Там нужен ipykernel. Выполните в терминале, затем нажмите «Проверить»:") + "\n" + K.install_command(p, i)
            if i.get("why"):
                text = i["why"] + "\n" + text
        else:
            text = T("Ready: Python %s, ipykernel %s, numpy %s", "Готовий: Python %s, ipykernel %s, numpy %s",
                     "Готов: Python %s, ipykernel %s, numpy %s") % (self.version(p), i["ipykernel"], i["numpy"] or T("none", "немає", "нет"))
        self.msg.setPlainText(text)

    # ---- buttons
    def check(self):
        """Start the chosen Python and look what it has. Returns True if it can run the console."""
        p = self.path()
        if not p:
            return True
        if not K.python_of(p):
            self.msg.setPlainText(T("There is no Python there.", "Там немає Python.", "Там нет Python."))
            return False
        QtWidgets.QApplication.setOverrideCursor(Qt.CursorShape.WaitCursor)
        try:
            self.info[p] = K.probe(p)
        finally:
            QtWidgets.QApplication.restoreOverrideCursor()
        self.tree.currentItem().setText(1, self.version(p))
        self.show_info(p)
        return not K.problem(self.info[p])

    def use(self):
        p = self.path()
        if not self.check():
            return
        if console.use_python(p):
            self.fill(p)
            if p:
                self.msg.setPlainText(T("The console uses this Python now.", "Консоль тепер використовує цей Python.",
                                        "Консоль теперь использует этот Python."))

    def add(self, path):
        p = K.python_of(path)
        if not p:
            self.msg.setPlainText(T("There is no Python there: %s", "Там немає Python: %s", "Там нет Python: %s") % path)
            return
        own = K.load()["own"]
        if not any(K.same(p, q) for q in own):
            K.save(own=own + [p])
        self.fill(p)

    def add_file(self):
        f = "python.exe (python*.exe)" if K.WINDOWS else "Python (python*)"
        path, _ = QtWidgets.QFileDialog.getOpenFileName(self, self.windowTitle(), "", f)
        if path:
            self.add(path)

    def add_folder(self):
        path = QtWidgets.QFileDialog.getExistingDirectory(self, self.windowTitle(), K.os.path.dirname(project_file()))
        if path:
            self.add(path)

    def remove(self):
        p = self.path()
        K.save(own=[q for q in K.load()["own"] if not (K.same(p, q) or K.same(p, K.python_of(q) or q))])
        self.fill()

    def search_changed(self, *_):
        names = [n.strip() for n in self.names.text().split(",") if n.strip()]
        K.save(near=self.near.isChecked(), names=names)
        self.fill(self.path())


def show():
    import scidavisPluginUi as ui
    return ui.show_once("kernels", lambda: KernelDialog(sp.main_window()))

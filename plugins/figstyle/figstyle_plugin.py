"""Look of a journal figure for the active graph window, labels (a), (b), (c) of its panels."""
from PyQt6 import QtCore, QtGui, QtWidgets

import scidavisPluginMath as pm
import scidavisPluginUi as ui
import scidavisPlugins as sp

T = lambda en, uk, ru: sp.tr({"en": en, "uk": uk, "ru": ru})
# generic looks, not the official rules of a journal: font, sizes in points (axis title, numbers), line width, symbol, colours
STYLES = {
    "column": (("One column of a journal", "Одна колонка журналу", "Одна колонка журнала"), "Arial", 9, 8, 1.5, 6, "color"),
    "bw": (("Black and white print", "Чорно-білий друк", "Чёрно-белая печать"), "Times New Roman", 10, 9, 1.5, 7, "bw"),
    "book": (("Textbook", "Підручник", "Учебник"), "Times New Roman", 12, 11, 2, 8, "color"),
    "slides": (("Slides", "Слайди", "Слайды"), "Arial", 18, 16, 3, 11, "color"),
}
# readable for colour-blind people (Okabe and Ito)
PALETTE = ["#0072B2", "#D55E00", "#009E73", "#CC79A7", "#E69F00", "#56B4E9", "#000000"]
PENS = [QtCore.Qt.PenStyle.SolidLine, QtCore.Qt.PenStyle.DashLine, QtCore.Qt.PenStyle.DotLine, QtCore.Qt.PenStyle.DashDotLine]
_labels = {}      # graph name -> its panel labels, so that a second run replaces them


def active_graph():
    w = sp.main_window()
    area = w.findChild(QtWidgets.QMdiArea) if w is not None else None
    sub = area.currentSubWindow() if area is not None else None
    return sub if type(sub).__name__ == "Graph" else None


def apply_style(graph, key, colors=True):
    _, family, title, numbers, width, symbol, mode = STYLES[key]
    for layer in graph.layers():
        layer.setAutoscaleFonts(False)
        for axis in range(4):
            layer.setAxisTitleFont(axis, QtGui.QFont(family, title))
            layer.setAxisFont(axis, QtGui.QFont(family, numbers))
        layer.setTitleFont(QtGui.QFont(family, title, QtGui.QFont.Weight.Bold))
        if layer.legend() is not None:
            layer.legend().setFont(QtGui.QFont(family, numbers))
        for i, c in enumerate(layer.curves()):
            pen = QtGui.QPen(c.pen())
            pen.setWidthF(width)
            col = None
            if colors:
                col = QtGui.QColor("#000000" if mode == "bw" else PALETTE[i % len(PALETTE)])
                pen.setColor(col)
                if mode == "bw":
                    pen.setStyle(PENS[i % len(PENS)])
            c.setPen(pen)
            c.setSymbolLook(symbol, col if col is not None else QtGui.QColor())
        layer.replot()


def label_panels(graph, fmt="(%s)", family="Arial", size=12, upper=False):
    for m in _labels.pop(graph.name(), []):
        try:
            m.setText("")
        except RuntimeError:
            pass
    marks = []
    layers = graph.layers()
    for i, layer in enumerate(layers):
        m = layer.newLegend(fmt % chr((65 if upper else 97) + i % 26))
        m.setFrameStyle(0)
        m.setFont(QtGui.QFont(family, size, QtGui.QFont.Weight.Bold))
        m.setBackgroundColor(QtGui.QColor(0, 0, 0, 0))
        m.setOrigin(QtCore.QPoint(5, 5))
        if layer.legend() is not None:       # below the label, not under it
            h = QtGui.QFontMetrics(QtGui.QFont(family, size, QtGui.QFont.Weight.Bold)).height()
            layer.legend().setOrigin(QtCore.QPoint(10, 10 + 2 * h))
        layer.replot()
        marks.append(m)
    _labels[graph.name()] = marks
    return len(layers)


def axis_titles(graph):
    """Axis titles "column, unit" from the data; the unit is [in brackets] in the column comment.

    An axis with curves of different columns gets all their names, the unit only if it is the same for all."""
    done = 0
    for layer in graph.layers():
        xs, ys = {}, {}
        for curve in layer.curveNames():
            for t in sp.tables():
                col = next((c for c in t.names() if t.name() + "_" + c == curve), None)
                if col is None:
                    continue
                y = t.column(col)
                ys[col] = pm.unit_from_comment(y.comment())
                x = y.x()
                if x is not None:
                    xs[x.name()] = pm.unit_from_comment(x.comment())
                break
        for cols, put in ((xs, layer.setXTitle), (ys, layer.setYTitle)):
            if cols:
                units = set(cols.values())
                unit = units.pop() if len(units) == 1 else None
                put(", ".join(cols) + (", " + unit if unit else ""))
                done += 1
        layer.replot()
    return done


class StyleDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle(T("Figure style and panel labels", "Стиль рисунка й мітки панелей", "Стиль рисунка и метки панелей"))
        lay = QtWidgets.QVBoxLayout(self)
        self.target = QtWidgets.QLabel()
        lay.addWidget(self.target)
        box = QtWidgets.QGroupBox(T("Style", "Стиль", "Стиль"))
        lay.addWidget(box)
        v = QtWidgets.QVBoxLayout(box)
        self.style_box = QtWidgets.QComboBox()
        self.style_box.setObjectName("style")
        for k, s in STYLES.items():
            self.style_box.addItem("%s: %s %d/%d pt" % (T(*s[0]), s[1], s[2], s[3]), k)
        v.addWidget(self.style_box)
        self.colors = QtWidgets.QCheckBox(T("Also change the colours of the curves", "Змінити також кольори кривих", "Изменить также цвета кривых"))
        self.colors.setChecked(True)
        v.addWidget(self.colors)
        b = QtWidgets.QPushButton(T("&Apply the style", "&Застосувати стиль", "&Применить стиль"))
        b.setObjectName("applyStyle")
        b.clicked.connect(lambda: self.do(lambda g: apply_style(g, self.style_box.currentData(), self.colors.isChecked())))
        v.addWidget(b)
        b = QtWidgets.QPushButton(T("Axis &titles with units", "Підписи &осей з одиницями", "Подписи &осей с единицами"))
        b.setObjectName("axisTitles")
        b.setToolTip(T("Name of the column and its unit, written in brackets in the column comment: voltage [mV]",
                       "Назва стовпця та його одиниця, записана в дужках у коментарі стовпця: напруга [мВ]",
                       "Имя столбца и его единица, записанная в скобках в комментарии столбца: напряжение [мВ]"))
        b.clicked.connect(lambda: self.do(axis_titles))
        v.addWidget(b)
        box = QtWidgets.QGroupBox(T("Panels", "Панелі", "Панели"))
        lay.addWidget(box)
        f = QtWidgets.QFormLayout(box)
        self.label = QtWidgets.QComboBox()
        for text, val in (("(a), (b), (c)", ("(%s)", False)), ("a), b), c)", ("%s)", False)), ("a, b, c", ("%s", False)), ("A, B, C", ("%s", True))):
            self.label.addItem(text, val)
        f.addRow(T("Labels", "Мітки", "Метки"), self.label)
        self.ncols = QtWidgets.QSpinBox()
        self.ncols.setRange(1, 8)
        self.ncols.setValue(2)
        f.addRow(T("Panels in a row", "Панелей у рядку", "Панелей в ряду"), self.ncols)
        row = QtWidgets.QHBoxLayout()
        b = QtWidgets.QPushButton(T("A&rrange", "Роз&ставити", "Рас&ставить"))
        b.setObjectName("arrange")
        b.clicked.connect(lambda: self.do(self.arrange))
        row.addWidget(b)
        b = QtWidgets.QPushButton(T("Add &labels", "Додати &мітки", "Добавить &метки"))
        b.setObjectName("labels")
        b.clicked.connect(lambda: self.do(self.add_labels))
        row.addWidget(b)
        f.addRow(row)
        close = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Close)
        close.rejected.connect(self.close)
        lay.addWidget(close)
        self.timer = QtCore.QTimer(self)
        self.timer.timeout.connect(self.refresh)
        self.timer.start(500)
        self.refresh()

    def refresh(self):
        g = active_graph()
        self.target.setText(T("Graph: %s", "Графік: %s", "График: %s") % g.name() if g is not None else
                            T("Open the graph that you want to change.", "Відкрийте графік, який треба змінити.",
                              "Откройте график, который нужно изменить."))
        return g

    def do(self, fn):
        g = self.refresh()
        if g is not None:
            fn(g)

    def arrange(self, g):
        n = g.numLayers()
        c = min(self.ncols.value(), n)
        g.setCols(c)
        g.setRows((n + c - 1) // c)
        g.arrangeLayers(True)

    def add_labels(self, g):
        fmt, upper = self.label.currentData()
        s = STYLES[self.style_box.currentData()]
        label_panels(g, fmt, s[1], s[2] + 2, upper)


def show():
    return ui.show_once("figstyle", lambda: StyleDialog(sp.main_window()))

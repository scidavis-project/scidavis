"""Import of Excel (.xlsx), HDF5, NumPy, MATLAB (.mat), NetCDF (.nc), FITS (.fits), JSON, and Excel (.xlsx) export.

In a script:
    import scidavisImport
    scidavisImport.sources("data.xlsx")                  names of the sheets (sets, arrays)
    scidavisImport.load("data.xlsx", "Sheet1")           a new table (or matrix) with this sheet
    scidavisImport.read("data.xlsx", "Sheet1").columns   only the values
    scidavisImport.export_xlsx(table, "out.xlsx")        export one or more tables to Excel
"""
import datetime as dt
import math
import os
import posixpath
import re
import warnings
import zipfile
from xml.etree import ElementTree

import numpy as np
from PyQt6 import QtCore, QtWidgets

import scidavisPlugins as sp
import scidavisTables as st
from scidavisTables import TIME_ONLY, Column
from scidavisFormats import (
    FitsSource,
    JsonSource,
    _apply_cf_attrs,
    _unit_from_attrs,
    load_matlab_source,
    load_netcdf_source,
)
from scidavisXlsxExport import ExportXlsxDialog, export_dialog, export_xlsx

Qt = QtCore.Qt
T = sp.translator(__file__)
PREVIEW = 60        # rows


class ImportFailed(ValueError):
    """The file cannot be read; the text tells the user why."""


class Frame:
    def __init__(self, columns, array=None):
        self.columns = columns
        self.array = array              # 2-D numbers: may become a matrix

    @property
    def rows(self):
        return max((len(c.values) for c in self.columns), default=0)


# ---- Excel ----------------------------------------------------------------------------------------------
DATE_IDS = set(range(14, 23)) | set(range(27, 37)) | set(range(45, 48)) | set(range(50, 59))


class Duration(float):
    """Hours: a cell with the format [h]:mm"""


def _format_kind(code):
    """"date", "duration" or "" for a number format of Excel"""
    s = re.sub(r'"[^"]*"|\\.|_.|\*.', "", code.split(";")[0])
    if re.search(r"\[(h+|m+|s+)\]", s, re.I):
        return "duration"
    s = re.sub(r"\[[^\]]*\]", "", s)
    return "date" if re.search(r"[ymdhs]", re.sub(r"general|e[+-]", "", s, flags=re.I), re.I) else ""


def _tag(e):
    return e.tag.rsplit("}", 1)[-1]


def _attr(e, name):
    """An attribute whatever its namespace is (r:id has two of them)"""
    for k, v in e.attrib.items():
        if k.rsplit("}", 1)[-1] == name:
            return v
    return None


def _column_index(ref):
    n = 0
    for ch in ref:
        if not ch.isalpha():
            break
        n = n * 26 + ord(ch.upper()) - 64
    return n - 1


class Workbook:
    """The sheets of an .xlsx file, read without other libraries: it is a zip of XML files."""

    def __init__(self, path):
        with open(path, "rb") as f:
            head = f.read(8)
        if head.startswith(b"\xd0\xcf\x11\xe0"):
            raise ImportFailed(T("This is an old .xls workbook or a workbook with a password. Save it in Excel as .xlsx without a password."))
        try:
            self.zip = zipfile.ZipFile(path)
            names = set(self.zip.namelist())
            book = self._xml("xl/workbook.xml")
            rels = {_attr(e, "Id"): _attr(e, "Target") for e in self._xml("xl/_rels/workbook.xml.rels")}
        except (zipfile.BadZipFile, KeyError, ElementTree.ParseError):
            raise ImportFailed(T("This is not a workbook of Excel, or the file is damaged.")) from None
        self.epoch = dt.datetime(1899, 12, 30)
        self.parts, self._cells = {}, {}
        for e in book.iter():
            if _tag(e) == "workbookPr" and _attr(e, "date1904") in ("1", "true"):
                self.epoch = dt.datetime(1904, 1, 1)
            elif _tag(e) == "sheet":
                target = rels.get(_attr(e, "id")) or ""
                part = target.lstrip("/") if target.startswith("/") else posixpath.normpath("xl/" + target)
                if part in names and "chartsheet" not in part:
                    self.parts[_attr(e, "name")] = part
        self.texts, self.formats = None, None

    def close(self):
        self.zip.close()

    def _xml(self, part):
        with self.zip.open(part) as f:
            return ElementTree.parse(f).getroot()

    def _load_common(self):
        if self.texts is not None:
            return
        self.texts, self.formats = [], []
        names = {n.lower(): n for n in self.zip.namelist()}
        if "xl/sharedstrings.xml" in names:
            with self.zip.open(names["xl/sharedstrings.xml"]) as f:
                for _, e in ElementTree.iterparse(f):
                    if _tag(e) == "si":
                        self.texts.append(self._text(e))
                        e.clear()
        if "xl/styles.xml" in names:
            root = self._xml(names["xl/styles.xml"])
            own = {_attr(e, "numFmtId"): _format_kind(_attr(e, "formatCode") or "") for e in root.iter() if _tag(e) == "numFmt"}
            for block in root:
                if _tag(block) == "cellXfs":
                    for xf in block:
                        n = _attr(xf, "numFmtId") or "0"
                        self.formats.append(own.get(n, "duration" if n == "46" else "date" if int(n) in DATE_IDS else ""))

    @staticmethod
    def _text(e):
        """The text of a cell from its runs, without the phonetic hints (rPh) of Japanese"""
        out = []
        for child in e:
            tag = _tag(child)
            if tag == "t":
                out.append(child.text or "")
            elif tag == "r":
                out += [t.text or "" for t in child if _tag(t) == "t"]
        return "".join(out)

    def _date(self, serial):
        if self.epoch.year == 1899 and serial < 60:         # 1900 was no leap year, Excel thinks it was
            serial += 1
        if 0 <= serial < 2 and serial % 1 and self.epoch.year == 1899 or 0 <= serial < 1 and self.epoch.year == 1904:
            day = dt.datetime.combine(TIME_ONLY, dt.time())  # only a time
            serial %= 1
        else:
            day = self.epoch
        try:
            t = day + dt.timedelta(milliseconds=round(serial * 86400000))
        except OverflowError:
            return None
        return t

    def _value(self, kind, style, text, inline):
        if kind == "inlineStr":
            return inline or None
        if text is None or text == "":
            return None
        if kind == "s":
            return self.texts[int(text)] or None
        if kind == "str":
            return text
        if kind == "b":
            return float(text == "1" or text == "true")
        if kind == "e":                                     # #DIV/0!, #N/A
            return None
        if kind == "d":
            try:
                return dt.datetime.fromisoformat(text.replace("Z", "")).replace(tzinfo=None)
            except ValueError:
                return text
        v = float(text)
        fmt = self.formats[style] if 0 <= style < len(self.formats) else ""
        return self._date(v) if fmt == "date" else Duration(v * 24) if fmt == "duration" else v

    def cells(self, sheet):
        """Rows of the sheet as lists of None, float, str, datetime; empty rows at the end are left out."""
        if sheet in self._cells:
            return self._cells[sheet]
        self._load_common()
        rows, at = [], -1
        try:
            with self.zip.open(self.parts[sheet]) as f:
                row, text, inline = [], None, None
                for event, e in ElementTree.iterparse(f, events=("start", "end")):
                    tag = _tag(e)
                    if event == "start":
                        if tag == "row":
                            r = e.get("r")
                            at = int(r) - 1 if r else at + 1
                            row = []
                        continue
                    if tag == "v":
                        text = e.text
                    elif tag == "is":
                        inline = self._text(e)
                    elif tag == "c":
                        ref = e.get("r")
                        col = _column_index(ref) if ref else len(row)
                        v = self._value(e.get("t", "n"), int(e.get("s", 0)), text, inline)
                        text = inline = None
                        if v is not None:
                            if isinstance(v, str) and not v.strip():
                                continue
                            row += [None] * (col - len(row))
                            row.append(v)
                    elif tag == "row":
                        if row:
                            rows += [[] for _ in range(at - len(rows))]
                            rows.append(row)
                        e.clear()
        except (ElementTree.ParseError, ValueError, IndexError, zipfile.BadZipFile):
            raise ImportFailed(T("The sheet %s is damaged.", sheet)) from None
        self._cells[sheet] = rows
        return rows

    def guess(self, sheet):
        """(row of the names, row of the units, first row of the data), from 1; 0: there is none."""
        rows = self.cells(sheet)
        width = max((sum(v is not None for v in r) for r in rows[:200]), default=0)

        def numbers(r):
            return sum(v is not None and not isinstance(v, str) for v in r)

        def filled(r):
            return sum(v is not None for v in r)
        first = next((i for i, r in enumerate(rows[:200]) if numbers(r) and filled(r) * 2 >= width), None)
        if first is None:                                   # only texts
            first = next((i for i, r in enumerate(rows) if filled(r) * 2 >= width), 0)
            return (first + 1, 0, first + 2) if len(rows) > first + 1 else (0, 0, first + 1)
        width = filled(rows[first])

        def words(i):
            return i >= 0 and filled(rows[i]) > 0 and not numbers(rows[i])

        def full(i):
            return words(i) and (filled(rows[i]) * 2 > width or width == 1)
        above = first - 1
        # units are short, and not every column has one
        if words(above) and full(above - 1) and all(len(v) <= 12 for v in rows[above] if v is not None):
            return above, above + 1, first + 1
        return (above + 1 if full(above) else 0), 0, first + 1

    def frame(self, sheet, names=None, units=0, data=1, limit=None):
        """names, units, data: rows from 1, 0: there is no such row; names=None: guessed"""
        if names is None:
            names, units, data = self.guess(sheet)
        rows = self.cells(sheet)
        body = rows[data - 1:]
        if limit:
            body = body[:limit]
        width = max((len(r) for r in body), default=0)
        head = rows[names - 1] if 0 < names <= len(rows) else []
        unit = rows[units - 1] if 0 < units <= len(rows) else []
        width = max(width, len(head))
        columns = []
        for j in range(width):
            values = [r[j] if j < len(r) else None for r in body]
            title = _plain(head[j]) if j < len(head) and head[j] is not None else ""
            if not title and all(v is None for v in values):
                continue                                    # an empty column between two blocks
            c = _column(title, values)
            if j < len(unit) and unit[j] is not None:
                c.unit = _plain(unit[j]).strip("[]() ")
            columns.append(c)
        return Frame(columns)


def _plain(v):
    if isinstance(v, dt.datetime):
        return v.isoformat(" ")
    if isinstance(v, float):
        return str(int(v)) if v == int(v) and abs(v) < 1e15 else repr(float(v))
    return re.sub(r"\s+", " ", str(v)).strip()


def _column(title, values):
    """The type follows from the cells: a few remarks in a column of numbers do not make it a text"""
    m = re.fullmatch(r"(.+?)\s*(?:\[([^\[\]]{1,12})\]|\(([^()]{1,12})\))", title)
    name, unit = (m[1], m[2] or m[3]) if m else (title, "")
    filled = [v for v in values if v is not None]
    n_num = sum(isinstance(v, float) for v in filled)
    n_date = sum(isinstance(v, dt.datetime) for v in filled)
    if n_date and n_date * 2 > len(filled):
        return Column(name, "d", [v if isinstance(v, dt.datetime) else None for v in values], unit, lost=len(filled) - n_date)
    if n_num * 2 > len(filled) or not filled:
        if not unit and any(isinstance(v, Duration) for v in filled):
            unit = "h"
        return Column(name, "n", np.array([v if isinstance(v, float) else math.nan for v in values], dtype=float), unit,
                      lost=len(filled) - n_num)
    return Column(name, "t", [None if v is None else v if isinstance(v, str) else _plain(v) for v in values], unit)


# ---- arrays ---------------------------------------------------------------------------------------------
def _array_columns(name, a, unit=""):
    a = np.asarray(a)
    if a.dtype.names:
        out = []
        for field in a.dtype.names:
            v = a[field]
            if v.ndim > 1:
                out += _array_columns(field, v.reshape(len(v), -1))
            else:
                out += _array_columns(field, v)
        return out
    if a.ndim == 0:
        a = a.reshape(1)
    if a.ndim == 2:
        out = []
        for j in range(a.shape[1]):
            out += _array_columns("%s_%d" % (name, j + 1) if a.shape[1] > 1 else name, a[:, j], unit)
        return out
    kind = a.dtype.kind
    if kind == "c":
        return [Column(name + "_re", "n", a.real.astype(float), unit), Column(name + "_im", "n", a.imag.astype(float), unit)]
    if kind in "biuf":
        return [Column(name, "n", a.astype(float), unit)]
    if kind == "m":
        return [Column(name, "n", a / np.timedelta64(1, "s"), "s")]
    if kind == "M":
        values = a.astype("datetime64[ms]").tolist()
        return [Column(name, "d", [v if isinstance(v, dt.datetime) else None for v in values])]
    if kind in "SUO":
        return [Column(name, "t", [v.decode("utf-8", "replace") if isinstance(v, bytes) else str(v) for v in a.tolist()])]
    raise ImportFailed(T("The type %s cannot be read.", str(a.dtype)))


class Arrays:
    """The arrays of a .npy, .npz or HDF5 file: {name: shape and type}, read when they are needed."""

    def __init__(self, path):
        self.path, self.file, self.sets = path, None, {}
        ext = os.path.splitext(path)[1].lower()
        try:
            if ext == ".npy":
                a = np.load(path, mmap_mode="r", allow_pickle=False)
                self.sets[os.path.splitext(os.path.basename(path))[0]] = a
            elif ext == ".npz":
                self.file = np.load(path, allow_pickle=False)
                for name in self.file.files:
                    self.sets[name] = None
            elif ext == ".mat":
                self.file, self.sets = load_matlab_source(path, ImportFailed)
            elif ext in (".nc", ".cdf"):
                self.file, self.sets = load_netcdf_source(path, ImportFailed)
            else:
                self._hdf5(path)
        except (ValueError, OSError, EOFError, zipfile.BadZipFile) as e:
            if isinstance(e, ImportFailed):
                raise
            raise ImportFailed(self._why(e)) from None

    @staticmethod
    def _why(e):
        if "pickle" in str(e).lower():
            return T("The file holds Python objects, not numbers. Such files can run foreign code and are not opened.")
        return T("The file cannot be read: %s", str(e))

    def _hdf5(self, path):
        try:
            with warnings.catch_warnings():
                warnings.simplefilter("ignore")             # the version of the library, nothing for the user
                import h5py
        except ImportError:
            raise ImportFailed(T("The package h5py is not installed in the Python of the program.")) from None
        self.file = h5py.File(path, "r")

        def visit(name, obj):
            if isinstance(obj, h5py.Dataset) and obj.shape is not None:
                self.sets[name] = obj
        self.file.visititems(visit)

    def close(self):
        self.sets = {}
        if self.file is not None:
            self.file.close()

    def shape(self, name):
        a = self.sets[name]
        if a is None:
            a = self.sets[name] = self._load(name)
        return tuple(a.shape)

    def _load(self, name):
        try:
            return self.file[name]
        except ValueError as e:
            raise ImportFailed(self._why(e)) from None

    def frame(self, name, limit=None, wide=False):
        shape = self.shape(name)
        a = self.sets[name]
        if len(shape) > 2:
            raise ImportFailed(T("%s has %d dimensions; only one or two can be imported.", name, len(shape)))
        if len(shape) == 2 and shape[1] > 2000 and not wide:
            raise ImportFailed(T("%s has %d columns; import it as a matrix.", name, shape[1]))
        attrs = getattr(a, "attrs", None)
        unit = _unit_from_attrs(attrs)
        values = np.asarray(a[:limit] if shape else a[()])
        if attrs is not None:
            values = _apply_cf_attrs(values, attrs)
        numbers = values.ndim == 2 and values.dtype.names is None and values.dtype.kind in "biuf"
        if wide:                                            # only for a matrix
            return Frame([], values.astype(float))
        return Frame(_array_columns(posixpath.basename(name) or name, values, unit), values.astype(float) if numbers else None)

    def is_grid(self, name):
        """Numbers in two dimensions: may become a matrix"""
        shape = self.shape(name)
        a = self.sets[name]
        return len(shape) == 2 and shape[0] > 0 and shape[1] > 0 and a.dtype.names is None and a.dtype.kind in "biuf"


# ---- for scripts ----------------------------------------------------------------------------------------
def open_source(path):
    if not os.path.isfile(path):
        raise ImportFailed(T("There is no file %s", path))
    ext = os.path.splitext(path)[1].lower()
    if ext.startswith(".xl"):
        return Workbook(path)
    if ext in (".fits", ".fit", ".fts"):
        return FitsSource(path, Frame, _array_columns, ImportFailed)
    if ext in (".json", ".ndjson", ".jsonl"):
        return JsonSource(path, Frame, _column, _array_columns, ImportFailed)
    return Arrays(path)


def _names(src):
    return list(src.parts) if isinstance(src, Workbook) else list(src.sets)


def sources(path):
    """Names of the sheets (sets, arrays) of the file."""
    src = open_source(path)
    try:
        return _names(src)
    finally:
        src.close()


def _pick(src, name):
    names = _names(src)
    if not names:
        raise ImportFailed(T("There is no data in the file."))
    if name is None:
        return names[0]
    if name not in names:
        raise ImportFailed(T("There is no %s in the file.", name))
    return name


def read(path, name=None, **rows):
    """The sheet (set, array) as a Frame: .columns with .name, .unit, .kind and .values. For Excel names=1,
    units=2, data=3 are the rows with names, units and the first data, without them they are guessed."""
    src = open_source(path)
    try:
        return src.frame(_pick(src, name), **rows)
    finally:
        src.close()


def load(path, name=None, matrix=False, table="", **rows):
    """A new table with the sheet (set, array); matrix=True: a new matrix. Returns the window."""
    src = open_source(path)
    try:
        name = _pick(src, name)
        title = table or _title(path, name, len(_names(src)))
        if matrix:
            if isinstance(src, Workbook) or not src.is_grid(name):
                raise ImportFailed(T("%s is not a matrix of numbers.", name))
            return make_matrix(title, src.frame(name, wide=True).array)
        return make_table(title, src.frame(name, **rows), path)
    finally:
        src.close()


def _title(path, name, count):
    base = os.path.splitext(os.path.basename(path))[0]
    leaf = posixpath.basename(name)
    return base if count == 1 or leaf == base else "%s-%s" % (base, leaf)


def _app():
    import __main__
    return __main__.app


def make_table(title, frame, path=""):
    """A new table from a Frame"""
    if not frame.columns:
        raise ImportFailed(T("There is no data in %s.", title))
    t = st.make_table(title, frame.columns)
    if path:
        t.setWindowLabel(os.path.abspath(path))
    return t


def make_matrix(title, a):
    a = np.asarray(a, dtype=float)
    m = _app().newMatrix(st.free_name(title), a.shape[0], a.shape[1])
    m.setDimensions(a.shape[0], a.shape[1])
    for i in range(a.shape[0]):
        m.setRow(i, 0, a[i].tolist())
    return m


# ---- the dialog -----------------------------------------------------------------------------------------
class ImportDialog(QtWidgets.QDialog):
    """What to take from one file"""

    def __init__(self, path, src, parent=None):
        super().__init__(parent)
        self.path, self.src = path, src
        self.excel = isinstance(src, Workbook)
        self.rows = {}                                      # sheet -> rows of names, units and data
        self.setObjectName("ImportDataDialog")
        self.setWindowTitle(T("Import of %s", os.path.basename(path)))
        self.resize(860, 520)
        lay = QtWidgets.QVBoxLayout(self)
        split = QtWidgets.QSplitter()
        lay.addWidget(split, 1)
        self.list = QtWidgets.QListWidget()
        self.list.setObjectName("sets")
        split.addWidget(self.list)
        right = QtWidgets.QWidget()
        split.addWidget(right)
        split.setSizes([230, 630])
        rl = QtWidgets.QVBoxLayout(right)
        rl.setContentsMargins(0, 0, 0, 0)
        self.spins = {}
        if self.excel:
            line = QtWidgets.QHBoxLayout()
            for key, label in (("names", T("Row with the names")), ("units", T("Row with the units")), ("data", T("Data from the row"))):
                line.addWidget(QtWidgets.QLabel(label))
                s = self.spins[key] = QtWidgets.QSpinBox()
                s.setObjectName(key)
                s.setRange(1 if key == "data" else 0, 1048576)
                if key != "data":
                    s.setSpecialValueText(T("none"))
                s.valueChanged.connect(self.rows_changed)
                line.addWidget(s)
            line.addStretch()
            rl.addLayout(line)
        self.view = QtWidgets.QTableWidget()
        self.view.setObjectName("preview")
        self.view.setEditTriggers(QtWidgets.QAbstractItemView.EditTrigger.NoEditTriggers)
        rl.addWidget(self.view, 1)
        self.note = QtWidgets.QLabel()
        self.note.setObjectName("note")
        self.note.setWordWrap(True)
        rl.addWidget(self.note)
        line = QtWidgets.QHBoxLayout()
        self.together = QtWidgets.QCheckBox(T("&Columns of one length into one table"))
        self.together.setObjectName("together")
        self.together.setChecked(True)
        self.matrix = QtWidgets.QCheckBox(T("Two-dimensional sets as &matrices"))
        self.matrix.setObjectName("matrix")
        self.together.setVisible(not self.excel)
        self.matrix.setVisible(not self.excel)
        line.addWidget(self.together)
        line.addWidget(self.matrix)
        line.addStretch()
        lay.addLayout(line)
        box = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Cancel)
        self.ok = box.addButton(T("&Import"), QtWidgets.QDialogButtonBox.ButtonRole.AcceptRole)
        self.ok.setObjectName("import")
        lay.addWidget(box)
        self.ok.setDefault(True)                            # after the box is in the dialog, or Cancel gets it
        box.button(QtWidgets.QDialogButtonBox.StandardButton.Cancel).setAutoDefault(False)
        for i, name in enumerate(_names(src)):
            text, usable = name, True
            if not self.excel:
                try:
                    shape = src.shape(name)
                    text += "   " + (" \u00d7 ".join(map(str, shape)) or "1")
                    usable = len(shape) < 3 and 0 not in shape
                except ImportFailed:
                    usable = False
            it = QtWidgets.QListWidgetItem(text)
            it.setData(Qt.ItemDataRole.UserRole, name)
            flags = Qt.ItemFlag.ItemIsSelectable | Qt.ItemFlag.ItemIsUserCheckable
            it.setFlags(flags | Qt.ItemFlag.ItemIsEnabled if usable else flags)
            it.setCheckState(Qt.CheckState.Checked if usable and (i == 0 or not self.excel and len(src.sets) <= 20)
                             else Qt.CheckState.Unchecked)
            self.list.addItem(it)
        self.list.itemChanged.connect(lambda *_: self.ok.setEnabled(bool(self.chosen())))
        self.list.currentItemChanged.connect(lambda *_: self.preview())
        self.matrix.toggled.connect(lambda *_: self.preview())
        box.accepted.connect(self.accept)
        box.rejected.connect(self.reject)
        first = next((i for i in range(self.list.count()) if self.list.item(i).flags() & Qt.ItemFlag.ItemIsEnabled), -1)
        self.list.setCurrentRow(first)
        self.ok.setEnabled(bool(self.chosen()))

    def chosen(self):
        items = [self.list.item(i) for i in range(self.list.count())]
        return [i.data(Qt.ItemDataRole.UserRole) for i in items
                if i.checkState() == Qt.CheckState.Checked and i.flags() & Qt.ItemFlag.ItemIsEnabled]

    def current(self):
        it = self.list.currentItem()
        return it.data(Qt.ItemDataRole.UserRole) if it else None

    def rows_of(self, name):
        if name not in self.rows:
            self.rows[name] = self.src.guess(name)
        return dict(zip(("names", "units", "data"), self.rows[name]))

    def rows_changed(self):
        self.rows[self.current()] = tuple(self.spins[k].value() for k in ("names", "units", "data"))
        self.preview()

    def preview(self):
        name = self.current()
        self.view.setRowCount(0)
        self.view.setColumnCount(0)
        if name is None:
            self.note.setText(T("There is no data in the file."))
            return
        QtWidgets.QApplication.setOverrideCursor(Qt.CursorShape.WaitCursor)
        try:
            if self.excel:
                rows = self.rows_of(name)
                for k, s in self.spins.items():
                    s.blockSignals(True)
                    s.setValue(rows[k])
                    s.blockSignals(False)
                f = self.src.frame(name, **rows)            # all rows: the type of a column depends on them
                total = f.rows
            else:
                shape = self.src.shape(name)
                total = shape[0] if shape else 1
                wide = len(shape) == 2 and shape[1] > 2000
                f = self.src.frame(name, limit=PREVIEW, wide=wide)
                if wide and f.array is not None:
                    f = Frame(_array_columns("", f.array[:, :100]))
        except ImportFailed as e:
            self.note.setText(str(e))
            return
        finally:
            QtWidgets.QApplication.restoreOverrideCursor()
        self.view.setColumnCount(min(len(f.columns), 200))
        self.view.setRowCount(min(f.rows, PREVIEW))
        for j, c in enumerate(f.columns[:200]):
            head = QtWidgets.QTableWidgetItem((c.name or str(j + 1)) + ("\n" + c.unit if c.unit else ""))
            self.view.setHorizontalHeaderItem(j, head)
            for i, v in enumerate(c.values[:PREVIEW]):
                if c.kind == "n":
                    text = "" if math.isnan(v) else "%.10g" % v
                elif c.kind == "d":
                    text = "" if v is None else v.strftime("%H:%M:%S") if v.date() == TIME_ONLY else v.isoformat(" ")
                else:
                    text = v or ""
                self.view.setItem(i, j, QtWidgets.QTableWidgetItem(text))
        texts = [T("%d rows, %d columns", total, len(f.columns))]
        lost = ["%s (%d)" % (c.name or j + 1, c.lost) for j, c in enumerate(f.columns) if c.lost]
        if lost:
            texts.append(T("These columns have cells of another type, they will be empty: %s", ", ".join(lost)))
        self.note.setText("\n".join(texts))

    def make(self):
        """The new windows"""
        out, one, src = [], {}, self.src
        chosen = self.chosen()
        count = len(_names(src))
        for name in chosen:
            title = _title(self.path, name, count)
            if self.excel:
                out.append(make_table(title, src.frame(name, **self.rows_of(name)), self.path))
                continue
            if self.matrix.isChecked() and src.is_grid(name):
                out.append(make_matrix(title, src.frame(name, wide=True).array))
                continue
            f = src.frame(name)
            if self.together.isChecked() and len(src.shape(name)) == 1:
                key = (posixpath.dirname(name), f.rows)
                if key not in one:
                    one[key] = Frame([])
                    out.append((key, title))
                one[key].columns += f.columns
            else:
                out.append(make_table(title, f, self.path))
        for i, w in enumerate(out):
            if isinstance(w, tuple):
                key, title = w
                if len(one[key].columns) > 1:               # not the name of one of its columns
                    base = os.path.splitext(os.path.basename(self.path))[0]
                    title = "-".join(filter(None, (base, posixpath.basename(key[0]))))
                out[i] = make_table(title, one[key], self.path)
        return out


def open_files(files):
    """The dialog for each of the files"""
    out = []
    for path in files:
        parent = sp.window()
        try:
            src = open_source(path)
        except ImportFailed as e:
            QtWidgets.QMessageBox.warning(parent, T("Import"), "%s\n\n%s" % (os.path.basename(path), e))
            continue
        try:
            d = ImportDialog(path, src, parent)
            if d.exec() != QtWidgets.QDialog.DialogCode.Accepted:
                continue
            QtWidgets.QApplication.setOverrideCursor(Qt.CursorShape.WaitCursor)
            try:
                out += d.make()
            finally:
                QtWidgets.QApplication.restoreOverrideCursor()
        except ImportFailed as e:
            QtWidgets.QMessageBox.warning(parent, T("Import"), str(e))
        finally:
            src.close()
    return out


_folder = ""


def choose():
    """File > Import Excel, HDF5, NumPy, MATLAB, FITS, NetCDF, JSON..."""
    global _folder
    files, _ = QtWidgets.QFileDialog.getOpenFileNames(
        sp.window(), T("Import Scientific & Spreadsheet Data"), _folder,
        T("Data files") + " (*.xlsx *.xlsm *.h5 *.hdf5 *.he5 *.hdf *.npy *.npz *.mat *.nc *.cdf *.fits *.fit *.fts *.json *.ndjson *.jsonl);;"
        + T("All files") + " (*)")
    if files:
        _folder = os.path.dirname(files[0])
        open_files(files)

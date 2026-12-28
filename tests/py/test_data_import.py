"""Import of Excel workbooks, HDF5 files and NumPy arrays: values, types, names, the dialog, wrong files, drag and drop."""
import os, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from context_menu import Q
import datetime as dt
import zipfile
import numpy as np
from PyQt6 import QtGui
import scidavisImport as si

NS = 'xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"'
HEAD = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
DATE, TIME, OWN, HOURS = 1, 2, 3, 4                         # styles of the cells


def workbook(file, sheets, date1904=False):
    """An .xlsx file. sheets: {name: XML of the rows}. Shared strings: "alpha", "be" + "ta", "x"."""
    p = tmpfile(file)
    with zipfile.ZipFile(p, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("xl/workbook.xml", HEAD + "<workbook %s><workbookPr%s/><sheets>%s</sheets></workbook>" % (
            NS, ' date1904="1"' if date1904 else "", "".join('<sheet name="%s" sheetId="%d" r:id="rId%d"/>' % (n, i + 1, i + 1) for i, n in enumerate(sheets))))
        z.writestr("xl/_rels/workbook.xml.rels", HEAD + '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">%s</Relationships>' % "".join(
            '<Relationship Id="rId%d" Type="t" Target="worksheets/sheet%d.xml"/>' % (i + 1, i + 1) for i in range(len(sheets))))
        z.writestr("xl/sharedStrings.xml", HEAD + "<sst %s><si><t>alpha</t></si><si><r><t>be</t></r><r><t>ta</t></r><rPh><t>no</t></rPh></si><si><t>x</t></si></sst>" % NS)
        z.writestr("xl/styles.xml", HEAD + '<styleSheet %s><numFmts><numFmt numFmtId="164" formatCode="dd\\.mm\\.yyyy\\ hh:mm"/></numFmts><cellXfs>'
                   '<xf numFmtId="0"/><xf numFmtId="14"/><xf numFmtId="21"/><xf numFmtId="164"/><xf numFmtId="46"/></cellXfs></styleSheet>' % NS)
        for i, rows in enumerate(sheets.values()):
            z.writestr("xl/worksheets/sheet%d.xml" % (i + 1), HEAD + "<worksheet %s><sheetData>%s</sheetData></worksheet>" % (NS, rows))
    return p


def cell(ref, v, style=0, kind=""):
    if isinstance(v, str) and not kind:
        return '<c r="%s" t="inlineStr"><is><t>%s</t></is></c>' % (ref, v)
    return '<c r="%s"%s%s><v>%s</v></c>' % (ref, ' s="%d"' % style if style else "", ' t="%s"' % kind if kind else "", v)


def rows(*lines):
    """Rows of plain cells; None is no cell, a pair is (value, style)"""
    out = ""
    for i, line in enumerate(lines):
        cs = [cell("%s%d" % (chr(65 + j), i + 1), *(v if isinstance(v, tuple) else (v,))) for j, v in enumerate(line) if v is not None]
        out += '<row r="%d">%s</row>' % (i + 1, "".join(cs)) if cs else ""
    return out


def import_dialog(path, work):
    """The new windows after work(dialog)"""
    return new_windows(lambda: drive(lambda: si.open_files([path]), work))


def press(d):
    d.findChild(W.QPushButton, "import").click()


BOOK = workbook("My_book.xlsx", {
    "Sheet1": rows(["time (s)", "U", "note"], [None, "mV"], [0, 1.5, "alpha"], [1, None, "b &amp; c"], [2.5, -3e-5]),
    "Two": rows(["day"], [(45000, DATE)], [(45001, DATE)])})


def tests():
    @case
    def excel_values():
        check("names of the sheets", si.sources(BOOK) == ["Sheet1", "Two"])
        t = si.load(BOOK, "Sheet1", names=1, units=2, data=3)
        check("names", t.names() == ["time", "U", "note"], t.names())
        check("units from the name and from the row", [t.column(i).unit() for i in range(3)] == ["s", "mV", ""], [t.column(i).unit() for i in range(3)])
        check("numbers", list(t.col(1)) == [0, 1, 2.5] and t.cell(2, 1) == 1.5 and t.cell(2, 3) == -3e-5, t.col(1))
        check("an empty cell", t.column(1).isInvalid(1) and not t.column(1).isInvalid(2))
        check("texts", [t.text(3, r) for r in (1, 2, 3)] == ["alpha", "b & c", ""], [t.text(3, r) for r in (1, 2, 3)])
        check("the name of the window", "_" not in t.name() and t.name().endswith("My-book-Sheet1"), t.name())
        check("where it is from", t.windowLabel().endswith("My_book.xlsx"), t.windowLabel())

    @case
    def excel_types():
        xml = ('<row r="1">' + cell("A1", 0, kind="s") + cell("B1", 1, kind="s") + cell("C1", "flag") + cell("D1", "err") + "</row>"
               '<row r="2">' + cell("A2", 60 + 1, DATE) + cell("B2", 0.75, TIME) + cell("C2", 1, kind="b") + cell("D2", "#DIV/0!", kind="e") + cell("E2", "sum", kind="str") + cell("F2", 1.5, HOURS) + "</row>"
               '<row r="5">' + cell("A5", 45000.5, OWN) + cell("B5", 0.5, TIME) + cell("C5", 0, kind="b") + cell("D5", 7) + "</row>")
        p = workbook("types.xlsx", {"S": xml})
        f = si.read(p, "S")
        c = f.columns
        check("shared strings, also of several runs", [x.name for x in c][:2] == ["alpha", "beta"], [x.name for x in c])
        check("dates", c[0].kind == "d" and c[0].values[0] == dt.datetime(1900, 3, 1) and c[0].values[-1] == dt.datetime(2023, 3, 15, 12), c[0].values)
        check("times", c[1].kind == "d" and c[1].values[0].time() == dt.time(18) and c[1].date_format() == "hh:mm:ss", c[1].values)
        check("yes and no", list(c[2].values)[0] == 1 and list(c[2].values)[-1] == 0)
        check("an error of Excel is an empty cell", math.isnan(c[3].values[0]) and c[3].values[-1] == 7)
        check("rows that are not in the file are empty", f.rows == 4 and c[0].values[1] is None, f.rows)
        check("a duration is in hours", c[5].values[0] == 36 and c[5].unit == "h", (c[5].values[0], c[5].unit))
        t = si.load(p, "S")
        check("the table shows the dates", t.text(1, 1) == "1900-03-01 00:00:00" and t.text(1, 2) == "" and t.text(2, 1) == "18:00:00", (t.text(1, 1), t.text(2, 1)))
        mac = si.read(workbook("mac.xlsx", {"S": rows(["d"], [(1, DATE)])}, date1904=True), "S")
        check("workbooks of the old Mac", mac.columns[0].values[0] == dt.datetime(1904, 1, 2), mac.columns[0].values)

    @case
    def excel_guess():
        def guess(*lines):
            b = si.Workbook(workbook("guess.xlsx", {"S": rows(*lines)}))
            try:
                return b.guess("S")
            finally:
                b.close()
        for name, lines, want in (("names", (["a", "b"], [1, 2], [3, 4]), (1, 0, 2)),
                                  ("names and units", (["a", "b"], ["s", "V"], [1, 2], [3, 4]), (1, 2, 3)),
                                  ("only numbers", ([1, 2], [3, 4]), (0, 0, 1)),
                                  ("a title above", (["Measurement of May"], [None], ["a", "b"], [1, 2], [3, 4]), (3, 0, 4)),
                                  ("units of some columns", (["a", "b", "c"], [None, "V"], [1, 2, 3]), (1, 2, 3)),
                                  ("only texts", (["name", "town"], ["Ann", "Kyiv"], ["Bob", "Lviv"]), (1, 0, 2))):
            got = guess(*lines)
            check("guessed: " + name, got == want, (got, want))
        check("an empty sheet", guess()[2] >= 1)

    @case
    def excel_wrong():
        old = tmpfile("old.xls")
        open(old, "wb").write(b"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1" + bytes(600))
        text = tmpfile("text.xlsx")
        open(text, "w").write("1;2;3")
        empty = workbook("empty.xlsx", {"S": ""})
        cut = tmpfile("cut.xlsx")
        b = open(BOOK, "rb").read()
        open(cut, "wb").write(b[:len(b) // 2])
        for name, work, word in (("old .xls", lambda: si.load(old), ".xls"), ("a text", lambda: si.load(text), "not a workbook"),
                                 ("half of a file", lambda: si.load(cut), "damaged"), ("no such file", lambda: si.load(tmpfile("none.xlsx")), "no file"),
                                 ("no such sheet", lambda: si.load(BOOK, "Three"), "Three"), ("an empty sheet", lambda: si.load(empty), "no data")):
            n = len(windows())
            try:
                work()
                check(name, False, "no error")
            except ValueError as e:
                check(name, word in str(e) and len(windows()) == n, e)
        n = len(windows())
        drive(lambda: si.open_files([old, text]))
        check("the user gets a message", len(boxes) == 2 and len(windows()) == n, boxes)

    @case
    def dialog_excel():
        seen = []

        def work(d):
            v = d.findChild(W.QTableWidget, "preview")
            seen.append((v.columnCount(), v.rowCount(), v.horizontalHeaderItem(0).text()))
            d.findChild(W.QSpinBox, "names").setValue(0)
            d.findChild(W.QSpinBox, "data").setValue(3)
            seen.append((v.rowCount(), v.horizontalHeaderItem(0).text(), v.item(0, 1).text()))
            lst = d.findChild(W.QListWidget, "sets")
            lst.item(1).setCheckState(QtCore.Qt.CheckState.Checked)
            lst.setCurrentRow(1)
            seen.append(v.item(0, 0).text())
            seen.append(d.findChild(W.QPushButton, "import").isDefault())
            press(d)
        new = import_dialog(BOOK, work)
        check("the preview", seen[0][0] == 3 and seen[0][2].startswith("time"), seen)
        check("other rows chosen", seen[1] == (3, "1", "1.5"), seen)
        check("another sheet", seen[2].startswith("2023-03-15"), seen)
        check("Enter imports", seen[3] is True, seen)
        check("a table for each chosen sheet", len(new) == 2, [w.name() for w in new])
        check("the rows of the dialog are used", new[0].cell(1, 1) == 0 and new[0].numRows() == 3, cells(new[0]))
        check("Cancel: nothing", import_dialog(BOOK, lambda d: d.reject()) == [])
        off = []

        def none(d):
            lst = d.findChild(W.QListWidget, "sets")
            for i in range(lst.count()):
                lst.item(i).setCheckState(QtCore.Qt.CheckState.Unchecked)
            off.append(d.findChild(W.QPushButton, "import").isEnabled())
            d.reject()
        import_dialog(BOOK, none)
        check("nothing is chosen: no import", off == [False], off)

    @case
    def numpy_files():
        one = tmpfile("wave_1.npy")
        np.save(one, np.array([1.5, np.nan, 3]))
        t = si.load(one)
        check(".npy, one dimension", t.numCols() == 1 and t.cell(1, 3) == 3 and t.column(0).isInvalid(1), cells(t))
        two = tmpfile("grid.npy")
        a = np.arange(12.0).reshape(3, 4)
        np.save(two, a)
        t = si.load(two)
        check(".npy, two dimensions as a table", t.numCols() == 4 and (t.array() == a).all(), t.array())
        m = si.load(two, matrix=True)
        check("as a matrix", (m.numRows(), m.numCols()) == (3, 4) and values(m) == a.tolist(), values(m))
        mixed = tmpfile("mixed.npz")
        rec = np.array([(1, "a"), (2, "b")], dtype=[("n", "i4"), ("s", "U3")])
        np.savez(mixed, t=np.array(["2026-01-02T03:04", "NaT"], "datetime64[s]"), z=np.array([1 + 2j, 3]), rec=rec, cube=np.zeros((2, 2, 2)), flag=np.array([True, False]))
        check("names in .npz", sorted(si.sources(mixed)) == ["cube", "flag", "rec", "t", "z"])
        t = si.load(mixed, "t")
        check("dates, NaT is empty", t.text(1, 1) == "2026-01-02 03:04:00" and t.column(0).isInvalid(1), cells(t))
        t = si.load(mixed, "z")
        check("complex numbers", t.names() == ["z_re", "z_im"] and list(t.col(2)) == [2, 0], t.names())
        t = si.load(mixed, "rec")
        check("records", t.names() == ["n", "s"] and cells(t) == [["1", "2"], ["a", "b"]], cells(t))
        big = tmpfile("big-endian.npy")
        np.save(big, np.array([1, 2], dtype=">i2"))
        check("another order of bytes", list(si.load(big).col(1)) == [1, 2])
        evil = tmpfile("evil.npy")
        np.save(evil, np.array([{"a": 1}], dtype=object), allow_pickle=True)
        for name, work, word in (("three dimensions", lambda: si.load(mixed, "cube"), "dimensions"), ("objects of Python are not opened", lambda: si.load(evil), "Python"),
                                 ("a matrix of one dimension", lambda: si.load(one, matrix=True), "matrix")):
            try:
                work()
                check(name, False, "no error")
            except ValueError as e:
                check(name, word in str(e), e)

    @case
    def dialog_npz():
        p = tmpfile("sets.npz")
        np.savez(p, x=np.arange(5.0), y=np.arange(5.0) ** 2, short=np.arange(2.0), grid=np.ones((3, 2)), cube=np.zeros((2, 2, 2)))
        new = import_dialog(p, press)
        shapes = sorted((w.numRows(), w.numCols()) for w in new)
        check("sets of one length are one table", shapes == [(2, 1), (3, 2), (5, 2)], shapes)

        def apart(d):
            d.findChild(W.QCheckBox, "together").setChecked(False)
            d.findChild(W.QCheckBox, "matrix").setChecked(True)
            press(d)
        new = import_dialog(p, apart)
        kinds = sorted(w.metaObject().className() for w in new)
        check("each its own table, a grid is a matrix", kinds == ["Matrix", "Table", "Table", "Table"], kinds)

    @case
    def hdf5():
        import warnings
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            import h5py
        p = tmpfile("run.h5")
        with h5py.File(p, "w") as f:
            g = f.create_group("scan/one")
            g["t"] = np.arange(4.0)
            g["U"] = np.array([1, 2, 3, 4], "i2")
            g["U"].attrs["units"] = "mV"
            g["name"] = np.array(["a", "b", "c", "d"], dtype=h5py.string_dtype())
            f["grid"] = np.arange(6.0).reshape(2, 3)
            f["scalar"] = 5.0
            f["nothing"] = h5py.Empty("f")
            f["wide"] = np.zeros((2, 2500))
        check("sets of the file", set(si.sources(p)) == {"scan/one/t", "scan/one/U", "scan/one/name", "grid", "scalar", "wide"}, si.sources(p))
        t = si.load(p, "scan/one/U")
        check("numbers and units", t.names() == ["U"] and t.column(0).unit() == "mV" and list(t.col(1)) == [1, 2, 3, 4], cells(t))
        check("texts", cells(si.load(p, "scan/one/name")) == [["a", "b", "c", "d"]])
        check("one number", si.load(p, "scalar").cell(1, 1) == 5)
        check("a matrix", values(si.load(p, "grid", matrix=True)) == [[0, 1, 2], [3, 4, 5]])
        try:
            si.load(p, "wide")
            check("too many columns for a table", False)
        except ValueError as e:
            check("too many columns for a table", "2500" in str(e), e)

        def work(d):
            lst = d.findChild(W.QListWidget, "sets")
            for i in range(lst.count()):
                on = "scan/one" in lst.item(i).text()
                lst.item(i).setCheckState(QtCore.Qt.CheckState.Checked if on else QtCore.Qt.CheckState.Unchecked)
            press(d)
        new = import_dialog(p, work)
        check("the sets of a group in one table", len(new) == 1 and sorted(new[0].names()) == ["U", "name", "t"], [w.names() for w in new])
        bad = tmpfile("bad.h5")
        open(bad, "wb").write(b"no HDF5 at all" * 100)
        drive(lambda: si.open_files([bad]))
        check("a wrong file: a message", len(boxes) == 1, boxes)
        os.remove(p)
        check("the file is closed after the import", not os.path.exists(p))

    @case
    def ways_in():
        got = drive(lambda: (M.app.open(BOOK), Q.qWait(300)), lambda d: (d.objectName(), press(d))[0])
        check("opened as a file", got == ["ImportDataDialog"], got)
        md = QtCore.QMimeData()
        md.setUrls([QtCore.QUrl.fromLocalFile(BOOK)])
        left, none, copy = QtCore.Qt.MouseButton.LeftButton, QtCore.Qt.KeyboardModifier.NoModifier, QtCore.Qt.DropAction.CopyAction

        def drop():
            W.QApplication.sendEvent(M.app, QtGui.QDragEnterEvent(QtCore.QPoint(5, 5), copy, md, left, none))
            W.QApplication.sendEvent(M.app, QtGui.QDropEvent(QtCore.QPointF(5, 5), copy, md, left, none))
            Q.qWait(300)
        new = new_windows(lambda: drive(drop, press))
        check("dropped on the window", len(new) == 1 and new[0].names() == ["time", "U", "note"], [w.name() for w in new])
        file = [a.menu() for a in M.app.menuBar().actions() if a.text().replace("&", "") == "File"][0]
        texts = [a.text().replace("&", "") for a in file.actions()]
        i = next((k for k, x in enumerate(texts) if x.startswith("Import Excel")), -1)
        check("in the File menu after the import of text", i > 0 and texts[i - 1].startswith("Import text"), texts)
        new = new_windows(lambda: drive(file.actions()[i].trigger, choose_files(BOOK), press))
        check("File > Import Excel", len(new) == 1, [w.name() for w in new])

    @case
    def large_sheet():
        import time
        n = 20000
        p = workbook("large.xlsx", {"S": rows(["a", "b", "c", "d", "e"], *([i, i * .5, i * .25, 1, 2] for i in range(n)))})
        now = time.perf_counter()
        t = si.load(p)
        d = time.perf_counter() - now
        check("%d rows, 5 columns: %.2f s" % (n, d), t.numRows() == n and t.cell(2, n) == (n - 1) * .5 and d < 15, d)


start(tests)

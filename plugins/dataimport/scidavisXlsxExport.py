"""Pure-Python OOXML (.xlsx) workbook exporter for SciDAVis 3.x (zero external dependencies).

Scriptable API:
    import scidavisImport
    scidavisImport.export_xlsx(table_or_list, "out.xlsx", include_units=True, skip_masked=False)
"""
import datetime as dt
import math
import os
import re
import zipfile
from xml.sax.saxutils import escape

from PyQt6 import QtCore, QtWidgets

import scidavisPlugins as sp
import scidavisTables as st
from scidavisTables import TIME_ONLY

Qt = QtCore.Qt
T = sp.translator(__file__)

_NS_MAIN = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
_NS_REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
_NS_PKG = "http://schemas.openxmlformats.org/package/2006/relationships"
_NS_CT = "http://schemas.openxmlformats.org/package/2006/content-types"
_XML_HEAD = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'

# Style indices in xl/styles.xml:
#   0 = general
#   1 = bold header cell
#   2 = italic unit cell
#   3 = date (yyyy-mm-dd)
#   4 = datetime (yyyy-mm-dd hh:mm:ss)
#   5 = time (hh:mm:ss)
_STYLES_XML = (
    _XML_HEAD
    + f'<styleSheet xmlns="{_NS_MAIN}">'
    + '<numFmts count="3">'
    + '<numFmt numFmtId="164" formatCode="yyyy\\-mm\\-dd"/>'
    + '<numFmt numFmtId="165" formatCode="yyyy\\-mm\\-dd\\ hh:mm:ss"/>'
    + '<numFmt numFmtId="166" formatCode="hh:mm:ss"/>'
    + "</numFmts>"
    + '<fonts count="3">'
    + '<font><sz val="11"/><name val="Calibri"/></font>'
    + '<font><b/><sz val="11"/><name val="Calibri"/></font>'
    + '<font><i/><sz val="10"/><color rgb="FF556070"/><name val="Calibri"/></font>'
    + "</fonts>"
    + '<fills count="3">'
    + '<fill><patternFill patternType="none"/></fill>'
    + '<fill><patternFill patternType="gray125"/></fill>'
    + '<fill><patternFill patternType="solid"><fgColor rgb="FFEEF2F7"/><bgColor indexed="64"/></patternFill></fill>'
    + "</fills>"
    + '<borders count="2">'
    + "<border><left/><right/><top/><bottom/><diagonal/></border>"
    + '<border><left/><right/><top/><bottom style="thin"><color rgb="FFCBD5E1"/></bottom><diagonal/></border>'
    + "</borders>"
    + '<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>'
    + '<cellXfs count="6">'
    + '<xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>'
    + '<xf numFmtId="0" fontId="1" fillId="2" borderId="1" xfId="0" applyFont="1" applyFill="1" applyBorder="1"/>'
    + '<xf numFmtId="0" fontId="2" fillId="0" borderId="1" xfId="0" applyFont="1" applyBorder="1"/>'
    + '<xf numFmtId="164" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/>'
    + '<xf numFmtId="165" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/>'
    + '<xf numFmtId="166" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/>'
    + "</cellXfs>"
    + "</styleSheet>"
)


def _col_letters(idx):
    """0-based column index -> Excel column letters (0 -> 'A', 26 -> 'AA')."""
    out = []
    n = idx + 1
    while n > 0:
        n, rem = divmod(n - 1, 26)
        out.append(chr(65 + rem))
    return "".join(reversed(out))


def _sanitize_sheet_name(name, used):
    clean = re.sub(r"[\[\]:*?/\\]", "_", (name or "").strip()).strip("'")
    clean = (clean or "Sheet")[:31]
    cand = clean
    k = 2
    while cand.lower() in used:
        suffix = f"_{k}"
        cand = clean[:31 - len(suffix)] + suffix
        k += 1
    used.add(cand.lower())
    return cand


def _xml_text(s):
    """Escape XML special characters and strip characters that XML 1.0 does not have."""
    cleaned = re.sub("[\x00-\x08\x0b\x0c\x0e-\x1f\ud800-\udfff\ufffe\uffff]", "", str(s))
    return escape(cleaned)


def _excel_serial(value):
    """Convert datetime.datetime to (excel_serial, style_id); the number is below 1 for a date before 1900,
    which Excel does not have."""
    if value.date() == TIME_ONLY:
        secs = value.hour * 3600 + value.minute * 60 + value.second + value.microsecond / 1e6
        return secs / 86400.0, 5
    delta = value - dt.datetime(1899, 12, 30)
    serial = delta.days + (delta.seconds + delta.microseconds / 1e6) / 86400.0
    if serial < 61.0:       # Excel has a 29 February 1900: the days before it are one less
        serial -= 1.0
    style = 3 if (value.hour == 0 and value.minute == 0 and value.second == 0 and value.microsecond == 0) else 4
    return serial, style


class _SharedStrings:
    def __init__(self):
        self._map = {}
        self._items = []
        self._total = 0

    def add(self, text):
        self._total += 1
        s = str(text)
        idx = self._map.get(s)
        if idx is None:
            idx = len(self._items)
            self._map[s] = idx
            self._items.append(s)
        return idx

    def to_xml(self):
        parts = [
            _XML_HEAD,
            f'<sst xmlns="{_NS_MAIN}" count="{self._total}" uniqueCount="{len(self._items)}">',
        ]
        for s in self._items:
            esc = _xml_text(s)
            preserve = ' xml:space="preserve"' if (s and (s[0].isspace() or s[-1].isspace())) else ""
            parts.append(f"<si><t{preserve}>{esc}</t></si>")
        parts.append("</sst>")
        return "".join(parts)


def _sheet_xml(table, sst, include_units=True, skip_masked=False):
    ncols = int(table.numCols())
    nrows = int(table.numRows())
    cols = [st.read_column(table, j + 1) for j in range(ncols)]
    has_units = include_units and any(c.unit for c in cols)
    if nrows + 1 + has_units > 1048576 or ncols > 16384:
        raise ValueError(T("The table %s is too large for a sheet of Excel: 1048576 rows and 16384 columns at most.",
                           table.name()))
    widths = [max(len(c.name or ""), len(c.unit or ""), 8) for c in cols]

    rows_xml = []
    # Row 1: column names
    head_cells = []
    for j, c in enumerate(cols):
        ref = f"{_col_letters(j)}1"
        si = sst.add(c.name or str(j + 1))
        head_cells.append(f'<c r="{ref}" s="1" t="s"><v>{si}</v></c>')
    if head_cells:
        rows_xml.append(f'<row r="1">{"".join(head_cells)}</row>')

    data_row_start = 2
    if has_units:
        unit_cells = []
        for j, c in enumerate(cols):
            if c.unit:
                ref = f"{_col_letters(j)}2"
                si = sst.add(c.unit)
                unit_cells.append(f'<c r="{ref}" s="2" t="s"><v>{si}</v></c>')
        if unit_cells:
            rows_xml.append(f'<row r="2">{"".join(unit_cells)}</row>')
        data_row_start = 3

    for i in range(nrows):
        rnum = data_row_start + i
        cells = []
        for j, c in enumerate(cols):
            if skip_masked and c.masked is not None and i < len(c.masked) and bool(c.masked[i]):
                continue
            if i >= len(c.values):
                continue
            v = c.values[i]
            ref = f"{_col_letters(j)}{rnum}"
            if c.kind == "n":
                fv = float(v)
                if math.isfinite(fv):
                    sval = repr(fv)
                    cells.append(f'<c r="{ref}"><v>{sval}</v></c>')
                    widths[j] = max(widths[j], min(18, len(sval)))
            elif c.kind == "d":
                if isinstance(v, dt.datetime):
                    ser, style = _excel_serial(v)
                    if ser < 1.0 and style != 5:
                        cells.append(f'<c r="{ref}" t="s"><v>{sst.add(v.isoformat(sep=" "))}</v></c>')
                    else:
                        cells.append(f'<c r="{ref}" s="{style}"><v>{ser:.15g}</v></c>')
                    widths[j] = max(widths[j], 19 if style == 4 else 11)
            else:
                if v is not None and str(v) != "":
                    if len(str(v)) > 32767:
                        raise ValueError(T("The text in column %s, row %d is too long for a cell of Excel (32767 characters).",
                                           c.name, i + 1))
                    si = sst.add(v)
                    cells.append(f'<c r="{ref}" t="s"><v>{si}</v></c>')
                    widths[j] = max(widths[j], min(40, len(str(v))))
        if cells:
            rows_xml.append(f'<row r="{rnum}">{"".join(cells)}</row>')

    cols_xml = ""
    if widths:
        col_defs = [
            f'<col min="{j + 1}" max="{j + 1}" width="{min(45, w + 3)}" customWidth="1"/>'
            for j, w in enumerate(widths)
        ]
        cols_xml = f"<cols>{''.join(col_defs)}</cols>"

    return (
        _XML_HEAD
        + f'<worksheet xmlns="{_NS_MAIN}">'
        + cols_xml
        + "<sheetData>"
        + "".join(rows_xml)
        + "</sheetData></worksheet>"
    )


def export_xlsx(tables, path, include_units=True, skip_masked=False):
    """Export one Table or a sequence of Tables to an Excel (.xlsx) workbook."""
    if not isinstance(tables, (list, tuple)):
        tables = [tables]
    tables = [t for t in tables if t is not None]
    if not tables:
        raise ValueError(T("Select at least one table to export."))
    if not path:
        raise ValueError(T("Specify a destination .xlsx file path."))
    if not path.lower().endswith(".xlsx"):
        path = path + ".xlsx"

    sst = _SharedStrings()
    used_names = set()
    sheet_entries = []
    for idx, tbl in enumerate(tables, start=1):
        sname = _sanitize_sheet_name(tbl.name(), used_names)
        xml_data = _sheet_xml(tbl, sst, include_units=include_units, skip_masked=skip_masked)
        sheet_entries.append((idx, sname, xml_data))

    ct_overrides = [
        '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>',
        '<Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>',
        '<Override PartName="/xl/sharedStrings.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml"/>',
    ]
    wb_sheets = []
    wb_rels = [
        '<Relationship Id="rIdStyles" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>',
        '<Relationship Id="rIdStrings" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/sharedStrings" Target="sharedStrings.xml"/>',
    ]
    for idx, sname, _ in sheet_entries:
        ct_overrides.append(
            f'<Override PartName="/xl/worksheets/sheet{idx}.xml" '
            'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        )
        wb_sheets.append(f'<sheet name="{_xml_text(sname)}" sheetId="{idx}" r:id="rId{idx}"/>')
        wb_rels.append(
            f'<Relationship Id="rId{idx}" '
            'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" '
            f'Target="worksheets/sheet{idx}.xml"/>'
        )

    content_types = (
        _XML_HEAD
        + f'<Types xmlns="{_NS_CT}">'
        + '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        + '<Default Extension="xml" ContentType="application/xml"/>'
        + "".join(ct_overrides)
        + "</Types>"
    )
    root_rels = (
        _XML_HEAD
        + f'<Relationships xmlns="{_NS_PKG}">'
        + '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>'
        + "</Relationships>"
    )
    workbook_xml = (
        _XML_HEAD
        + f'<workbook xmlns="{_NS_MAIN}" xmlns:r="{_NS_REL}">'
        + "<sheets>"
        + "".join(wb_sheets)
        + "</sheets></workbook>"
    )
    workbook_rels = (
        _XML_HEAD
        + f'<Relationships xmlns="{_NS_PKG}">'
        + "".join(wb_rels)
        + "</Relationships>"
    )

    out_dir = os.path.dirname(os.path.abspath(path))
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir, exist_ok=True)

    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("[Content_Types].xml", content_types.encode("utf-8"))
        zf.writestr("_rels/.rels", root_rels.encode("utf-8"))
        zf.writestr("xl/workbook.xml", workbook_xml.encode("utf-8"))
        zf.writestr("xl/_rels/workbook.xml.rels", workbook_rels.encode("utf-8"))
        zf.writestr("xl/styles.xml", _STYLES_XML.encode("utf-8"))
        zf.writestr("xl/sharedStrings.xml", sst.to_xml().encode("utf-8"))
        for idx, _, xml_data in sheet_entries:
            zf.writestr(f"xl/worksheets/sheet{idx}.xml", xml_data.encode("utf-8"))

    return os.path.abspath(path)


class ExportXlsxDialog(QtWidgets.QDialog):
    """Select one or more project tables and export them to a multi-sheet .xlsx workbook."""

    def __init__(self, tables, active_table=None, parent=None):
        super().__init__(parent)
        self.setObjectName("ExportXlsxDialog")
        self.setWindowTitle(T("Export Tables to Excel (.xlsx)"))
        self.resize(440, 360)
        self._tables = list(tables)

        lay = QtWidgets.QVBoxLayout(self)
        lay.addWidget(QtWidgets.QLabel(T("Select tables to export (each becomes a worksheet):")))

        self.list = QtWidgets.QListWidget()
        self.list.setObjectName("exportTables")
        for tbl in self._tables:
            it = QtWidgets.QListWidgetItem(f"{tbl.name()}  ({tbl.numRows()} \u00d7 {tbl.numCols()})")
            it.setFlags(Qt.ItemFlag.ItemIsSelectable | Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsUserCheckable)
            checked = (tbl is active_table) or (active_table is None)
            it.setCheckState(Qt.CheckState.Checked if checked else Qt.CheckState.Unchecked)
            self.list.addItem(it)
        lay.addWidget(self.list, 1)

        sel_row = QtWidgets.QHBoxLayout()
        btn_all = QtWidgets.QPushButton(T("Select all"))
        btn_none = QtWidgets.QPushButton(T("Select none"))
        btn_all.clicked.connect(lambda: self._set_all(True))
        btn_none.clicked.connect(lambda: self._set_all(False))
        sel_row.addWidget(btn_all)
        sel_row.addWidget(btn_none)
        sel_row.addStretch()
        lay.addLayout(sel_row)

        self.include_units = QtWidgets.QCheckBox(T("Include column units row"))
        self.include_units.setObjectName("includeUnits")
        self.include_units.setChecked(True)
        lay.addWidget(self.include_units)

        self.skip_masked = QtWidgets.QCheckBox(T("Skip masked cells"))
        self.skip_masked.setObjectName("skipMasked")
        lay.addWidget(self.skip_masked)

        box = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Cancel)
        self.ok = box.addButton(T("&Export..."), QtWidgets.QDialogButtonBox.ButtonRole.AcceptRole)
        self.ok.setObjectName("export")
        self.ok.setDefault(True)
        box.accepted.connect(self.accept)
        box.rejected.connect(self.reject)
        lay.addWidget(box)

        self.list.itemChanged.connect(self._update_ok)
        self._update_ok()

    def _set_all(self, on):
        state = Qt.CheckState.Checked if on else Qt.CheckState.Unchecked
        for i in range(self.list.count()):
            self.list.item(i).setCheckState(state)

    def _update_ok(self):
        self.ok.setEnabled(bool(self.selected_tables()))

    def selected_tables(self):
        return [
            self._tables[i]
            for i in range(self.list.count())
            if self.list.item(i).checkState() == Qt.CheckState.Checked
        ]


_export_folder = ""


def export_dialog():
    """File > Export Tables to Excel (.xlsx)..."""
    global _export_folder
    import __main__
    parent = sp.window()
    tables = sp.tables()
    if not tables:
        QtWidgets.QMessageBox.information(parent, T("Export to Excel"), T("There are no tables in the project."))
        return ""
    area = parent.findChild(QtWidgets.QMdiArea) if parent is not None else None
    sub = area.activeSubWindow() if area is not None else None
    active = next((t for t in tables if sub is not None and (t is sub or t is sub.widget())), None)
    dlg = ExportXlsxDialog(tables, active_table=active, parent=parent)
    if dlg.exec() != QtWidgets.QDialog.DialogCode.Accepted:
        return ""
    chosen = dlg.selected_tables()
    if not chosen:
        return ""
    default_name = (chosen[0].name() if len(chosen) == 1 else "tables") + ".xlsx"
    start_path = os.path.join(_export_folder, default_name) if _export_folder else default_name
    path, _ = QtWidgets.QFileDialog.getSaveFileName(
        parent, T("Export Tables to Excel (.xlsx)"), start_path,
        T("Excel workbooks") + " (*.xlsx);;" + T("All files") + " (*)",
    )
    if not path:
        return ""
    _export_folder = os.path.dirname(path)
    try:
        saved = export_xlsx(
            chosen, path,
            include_units=dlg.include_units.isChecked(),
            skip_masked=dlg.skip_masked.isChecked(),
        )
    except Exception as exc:
        QtWidgets.QMessageBox.warning(parent, T("Export to Excel"), str(exc))
        return ""
    return saved

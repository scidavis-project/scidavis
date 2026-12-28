"""Columns of numbers, texts and dates between Python and the tables of the program (for the plugins)."""
import datetime as dt
import math
import re

import numpy as np
from PyQt6 import QtCore

import scidavisPlugins as sp

T = sp.translator()
TIME_ONLY = dt.date(1900, 1, 1)      # the date of a value that is only a time


class Column:
    """kind: "n" numbers (NaN = empty), "t" texts, "d" dates (None = empty)"""

    def __init__(self, name, kind, values, unit="", comment="", role="", fmt="", masked=None, lost=0):
        self.name, self.kind, self.values, self.unit, self.comment = name, kind, values, unit, comment
        self.role = role                # plotDesignation(): "X", "Y", "yErr" ...
        self.format = fmt               # of dates
        self.masked = masked            # excluded cells: array of True and False
        self.lost = lost                # cells of another type that became empty

    def empty(self):
        """Which cells have no value"""
        if self.kind == "n":
            return np.isnan(self.values)
        return np.array([v is None for v in self.values], dtype=bool)

    def take(self, rows, name=None):
        """The same column with other rows; -1 is an empty cell"""
        rows = np.asarray(rows, dtype=int)
        if self.kind == "n":
            source = np.append(self.values, math.nan)
            values = source[rows]
        else:
            source = list(self.values) + [None]
            values = [source[i] for i in rows]
        masked = None if self.masked is None else np.append(self.masked, False)[rows]
        return Column(name or self.name, self.kind, values, self.unit, self.comment, self.role, self.format, masked)

    def date_format(self):
        if self.format:
            return self.format
        filled = [v for v in self.values if v is not None]
        if filled and all(v.date() == TIME_ONLY for v in filled):
            return "hh:mm:ss"
        if all(v.time() == dt.time() for v in filled):
            return "yyyy-MM-dd"
        return "yyyy-MM-dd hh:mm:ss.zzz" if any(v.microsecond for v in filled) else "yyyy-MM-dd hh:mm:ss"


def read_column(t, name):
    """A column of a table (name or number from 1) as a Column"""
    if isinstance(name, int):
        name = t.names()[name - 1]
    col = t.column(name)
    if col is None:
        raise ValueError(T("There is no column %s in table %s.", name, t.name()))
    n, have, mode = t.numRows(), col.rowCount(), col.columnMode()
    if mode == "Numeric":
        kind, values = "n", t.col(name)[:n]
    elif mode == "Text":
        kind = "t"
        values = [(col.textAt(i) or None) if i < have and not col.isInvalid(i) else None for i in range(n)]
    else:
        kind = "d"
        values = []
        for i in range(n):
            v = col.dateTimeAt(i) if i < have and not col.isInvalid(i) else None
            values.append(v.toPyDateTime() if v is not None and v.isValid() else None)
    return Column(name, kind, values, col.unit(), col.comment(), col.plotDesignation(), col.columnFormat(), t.excluded(name))


def free_name(name):
    """A name for a new window. No underscore: "table_column" is the name of a curve."""
    import __main__
    name = re.sub(r"[^\w.\- ]|_", "-", name).strip() or "Table"
    used = {w.name() for w in __main__.app.windows()}
    k, final = 1, name
    while final in used:
        k += 1
        final = "%s-%d" % (name, k)
    return final


def make_table(title, columns):
    """A new table with these columns"""
    import __main__
    if not columns:
        raise ValueError(T("There is no data in %s.", title))
    rows = max(len(c.values) for c in columns)
    t = __main__.app.newTable(free_name(title), len(columns), max(1, rows))
    used = set()
    for j, c in enumerate(columns):
        col = t.column(j)
        base = name = c.name.replace('"', "'") or str(j + 1)
        k = 1
        while name in used:
            k += 1
            name = "%s-%d" % (base, k)
        used.add(name)
        col.setName(name)
        if c.kind == "n":
            t.setCol(j + 1, c.values)
        elif c.kind == "t":
            col.setColumnMode("Text")
            if c.values:
                col.replaceTexts(0, [v or "" for v in c.values])
        else:
            col.setColumnMode("DateTime")
            col.setColumnFormat(c.date_format())
            some = next((v for v in c.values if v is not None), dt.datetime(2000, 1, 1))
            if c.values:
                col.replaceDateTimes(0, [QtCore.QDateTime(
                    QtCore.QDate(v.year, v.month, v.day), QtCore.QTime(v.hour, v.minute, v.second, v.microsecond // 1000))
                    for v in (x or some for x in c.values)])
            col.setInvalidRows([i for i, v in enumerate(c.values) if v is None])
        if c.unit:
            col.setUnit(c.unit)
        if c.comment:
            col.setComment(c.comment)
        if c.role:
            col.setPlotDesignation(c.role)
        if c.masked is not None and np.any(c.masked):
            col.setMaskedRows(np.nonzero(c.masked)[0].tolist())
    return t

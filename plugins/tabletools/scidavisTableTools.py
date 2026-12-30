"""Groups of rows and joined tables.

In a script:
    import scidavisTableTools as tt
    tt.group(app.table("Data"), ["sample"], ["U", "I"], ["mean", "se", "n"])
    tt.join(app.table("A"), app.table("B"), "time", "t", how="left", tolerance=0.5)
Both return the new table. Excluded rows (Table > Filter rows ...) are not used.
"""
import bisect
import math

import numpy as np
from PyQt6 import QtCore, QtWidgets

import scidavisPlugins as sp
import scidavisPluginUi as ui
import scidavisTables as st

Qt = QtCore.Qt
T, N = sp.translator(__file__), sp.mark
MAX_ROWS = 5000000


def _sd(v):
    return float(np.std(v, ddof=1)) if len(v) > 1 else math.nan


STATS = {"mean": np.mean, "sd": _sd, "se": lambda v: _sd(v) / math.sqrt(len(v)), "median": np.median,
         "min": np.min, "max": np.max, "sum": np.sum, "n": len}
STAT_TEXTS = [("mean", N("Mean")), ("sd", N("Standard deviation (sd)")), ("se", N("Standard error of the mean (se)")),
              ("median", N("Median")), ("min", N("Minimum")), ("max", N("Maximum")), ("sum", N("Sum")),
              ("n", N("Number of values (n)"))]


def _same(v):
    """Values that differ only by rounding are the same"""
    return float("%.12g" % v) + 0.0 if isinstance(v, float) else v


def _keys(col):
    """The values to compare, None for empty and excluded cells"""
    values = [float(v) for v in col.values] if col.kind == "n" else col.values
    out = [None if v is None or v != v else _same(v) for v in values]
    return [None if m else v for v, m in zip(out, col.masked)] if col.masked is not None else out


# ---- groups ---------------------------------------------------------------------------------------------
def grouped(t, keys, values, stats=("mean", "se", "n")):
    """The columns of the result, the number of rows without a group"""
    if not keys or not values or not stats:
        raise ValueError(T("Choose the columns and what to calculate."))
    bad = [s for s in stats if s not in STATS]
    if bad:
        raise ValueError(T("Unknown: %s", ", ".join(bad)))
    kcols = [st.read_column(t, k) for k in keys]
    vcols = [st.read_column(t, v) for v in values]
    for c in vcols:
        if c.kind != "n":
            raise ValueError(T("Column %s has no numbers.", c.name))
    klists = [_keys(c) for c in kcols]
    groups, skipped = {}, 0
    out = t.excluded()
    # rows with values, but without a group
    have = ~np.logical_and.reduce([c.empty() | c.masked for c in vcols]) & ~out
    for i, key in enumerate(zip(*klists)):
        if any(k is None for k in key):
            skipped += bool(have[i])
            continue
        if not out[i]:
            groups.setdefault(key, []).append(i)
    if not groups:
        raise ValueError(T("There are no rows with a group."))
    # numbers and dates in rising order, texts as they come in the table
    places = [{k: n for n, k in enumerate(dict.fromkeys(kl))} if c.kind == "t" else None for c, kl in zip(kcols, klists)]
    order = sorted(groups, key=lambda key: [p[k] if p else k for p, k in zip(places, key)])
    first = [groups[k][0] for k in order]
    result = []
    for j, c in enumerate(kcols):
        col = c.take(first)
        col.role, col.masked = "X" if j == 0 else "noDesignation", None
        result.append(col)
    for c in vcols:
        v = np.where(c.masked, math.nan, c.values)
        cells = [v[groups[k]] for k in order]
        cells = [a[np.isfinite(a)] for a in cells]
        mean = False
        for s, _ in STAT_TEXTS:
            if s not in stats:
                continue
            numbers = [len(a) if s == "n" else float(STATS[s](a)) if len(a) else math.nan for a in cells]
            # the error belongs to the column of mean values before it
            role = "Y" if s in ("mean", "median") else "yErr" if s in ("sd", "se") and mean else "noDesignation"
            if s == "mean":
                mean = True
            result.append(st.Column("%s_%s" % (c.name, s), "n", np.array(numbers, dtype=float),
                                    "" if s == "n" else c.unit, role=role))
    return result, skipped


def group(t, keys, values, stats=("mean", "se", "n"), name=""):
    """A new table with one row for each group; keys, values: names of columns or lists of names"""
    keys, values = ([k] if isinstance(k, (str, int)) else list(k) for k in (keys, values))
    return st.make_table(name or t.name() + "-groups", grouped(t, keys, values, stats)[0])


def plot_groups(t):
    """The mean values against the first column, with their errors"""
    import __main__
    names = t.names()
    curves = [n for n in names if t.column(n).plotDesignation() == "Y"]
    if not curves:
        return None
    g = __main__.app.plot(t, tuple(curves), 1)
    layer = g.activeLayer()
    for n in curves:
        base = n.rsplit("_", 1)[0]
        err = next((base + e for e in ("_se", "_sd") if n.endswith("_mean") and base + e in names), None)
        if err:
            layer.addErrorBars(t.name() + "_" + n, t, err)
    return g


# ---- join -----------------------------------------------------------------------------------------------
def _pairs(a, b, how, tolerance):
    """Rows (of the first, of the second table); -1: there is none"""
    left, right = [], []

    def add(i, j):
        left.append(i)
        right.append(j)
        if len(left) > MAX_ROWS:
            raise ValueError(T("The same values repeat too often in both columns: the result has more than %d rows.", MAX_ROWS))
    where = {}
    for j, k in enumerate(b):
        if k is not None:
            where.setdefault(k, []).append(j)
    line = sorted(where) if tolerance > 0 else []
    used = set()
    for i, k in enumerate(a):
        if k is None:
            continue
        found = k if k in where else None
        if found is None and line:
            p = bisect.bisect_left(line, k)
            near = min(line[max(0, p - 1):p + 1], key=lambda v: abs(v - k))
            found = near if abs(near - k) <= tolerance * (1 + 1e-12) else None
        if found is not None:
            used.add(found)
            for j in where[found]:
                add(i, j)
        elif how != "inner":
            add(i, -1)
    if how == "outer":
        for j, k in enumerate(b):
            if k is not None and k not in used:
                add(-1, j)
    return left, right


def joined(t1, t2, key1, key2, how="inner", tolerance=0.0):
    """The columns of the result"""
    if how not in ("inner", "left", "outer"):
        raise ValueError(T("Unknown: %s", how))
    one = [st.read_column(t1, n) for n in t1.names()]
    two = [st.read_column(t2, n) for n in t2.names()]
    key1, key2 = (t.names()[k - 1] if isinstance(k, int) else k for t, k in ((t1, key1), (t2, key2)))
    ka, kb = st.read_column(t1, key1), st.read_column(t2, key2)
    a, b = _keys(ka), _keys(kb)
    if ka.kind != kb.kind:
        if "d" in (ka.kind, kb.kind):
            raise ValueError(T("One column has dates and the other has not."))
        a, b = ([None if v is None else "%.12g" % v if isinstance(v, float) else v.strip() for v in k] for k in (a, b))
    if tolerance > 0 and not ka.kind == kb.kind == "n":
        raise ValueError(T("A tolerance needs two columns with numbers."))
    for k, t in ((a, t1), (b, t2)):
        for i in np.nonzero(t.excluded())[0]:
            k[i] = None
    left, right = _pairs(a, b, how, tolerance)
    if not left:
        raise ValueError(T("The columns %s and %s have no common values.", key1, key2))
    if how == "outer":                  # the rows of the second table go to their places
        keys = [a[i] if i >= 0 else b[j] for i, j in zip(left, right)]
        if ka.kind == kb.kind != "t":
            order = sorted(range(len(keys)), key=lambda n: keys[n])
            left, right = [left[n] for n in order], [right[n] for n in order]
    result = [c.take(left) for c in one]
    for c in result:
        if c.name == key1 and how == "outer":
            missing = [n for n, i in enumerate(left) if i < 0]
            other = kb.values
            for n in missing:
                v = other[right[n]]
                c.values[n] = v if ka.kind == kb.kind else _convert(v, ka.kind)
    names = {c.name for c in result}
    for c in two:
        if c.name == key2:
            continue
        result.append(c.take(right, c.name + "-" + t2.name() if c.name in names else None))
    return result


def _convert(v, kind):
    if kind == "t":
        return "%.12g" % v
    try:
        return float(v)
    except ValueError:
        return math.nan


def join(t1, t2, key1, key2=None, how="inner", tolerance=0.0, name=""):
    """A new table; how: "inner" - rows that both have, "left" - all rows of the first, "outer" - all rows.
    Equal values that repeat give all their pairs. tolerance: numbers that differ by not more than this belong
    together, the nearest one is taken."""
    return st.make_table(name or "%s-%s" % (t1.name(), t2.name()),
                         joined(t1, t2, key1, key1 if key2 is None else key2, how, tolerance))


# ---- dialogs --------------------------------------------------------------------------------------------
def _error_line():
    note = QtWidgets.QLabel()
    note.setObjectName("note")
    note.setWordWrap(True)
    return note


def _buttons(dialog, text, work):
    box = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Close)
    ok = box.addButton(text, QtWidgets.QDialogButtonBox.ButtonRole.ActionRole)
    ok.setObjectName("ok")
    ok.clicked.connect(work)
    box.rejected.connect(dialog.reject)
    dialog.layout().addWidget(box)
    ok.setDefault(True)                 # after the box is in the dialog, or Close gets it
    box.button(QtWidgets.QDialogButtonBox.StandardButton.Close).setAutoDefault(False)


def _names(t, numbers=False):
    return [n for n in t.names() if not numbers or t.column(n).columnMode() == "Numeric"] if t is not None else []


class GroupDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("GroupDialog")
        self.setWindowTitle(T("Group rows"))
        self.resize(560, 470)
        lay = QtWidgets.QVBoxLayout(self)
        form = QtWidgets.QFormLayout()
        lay.addLayout(form)
        self.pick = ui.ColumnPicker(form, [], self)
        lists = QtWidgets.QHBoxLayout()
        lay.addLayout(lists, 1)
        self.keys, self.values = QtWidgets.QListWidget(), QtWidgets.QListWidget()
        for w, name, title in ((self.keys, "keys", T("Rows with equal values here are a group")),
                               (self.values, "values", T("Calculate for these columns"))):
            col = QtWidgets.QVBoxLayout()
            label = QtWidgets.QLabel(title)
            label.setWordWrap(True)
            label.setBuddy(w)
            w.setObjectName(name)
            col.addWidget(label)
            col.addWidget(w, 1)
            lists.addLayout(col)
        grid = QtWidgets.QGridLayout()
        lay.addLayout(grid)
        self.stats = {}
        for i, (key, text) in enumerate(STAT_TEXTS):
            c = self.stats[key] = QtWidgets.QCheckBox(T(text))
            c.setObjectName(key)
            c.setChecked(key in ("mean", "se", "n"))
            grid.addWidget(c, i % 4, i // 4)
        self.plot = QtWidgets.QCheckBox(T("&Plot the mean values with their errors"))
        self.plot.setObjectName("plot")
        self.plot.setChecked(True)
        lay.addWidget(self.plot)
        self.note = _error_line()
        lay.addWidget(self.note)
        _buttons(self, T("&Calculate"), self.work)
        self.keys.itemChanged.connect(self.check)
        self.stats["mean"].toggled.connect(self.check)
        self.pick.changed.connect(self.fill)
        self.fill()

    def fill(self):
        t = self.pick.table()
        texts = [n for n in _names(t) if n not in _names(t, True)]
        for w, names in ((self.keys, _names(t)), (self.values, _names(t, True))):
            w.blockSignals(True)
            w.clear()
            for n in names:
                it = QtWidgets.QListWidgetItem(n)
                it.setFlags(Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsSelectable | Qt.ItemFlag.ItemIsUserCheckable)
                # a column of texts names the groups, without one the first column does
                key = n == (texts or names)[0]
                on = key if w is self.keys else t.column(n).plotDesignation() == "Y" and (texts or n != names[0])
                it.setCheckState(Qt.CheckState.Checked if on else Qt.CheckState.Unchecked)
                w.addItem(it)
            w.blockSignals(False)
        self.note.setText("")
        self.check()

    @staticmethod
    def chosen(w):
        return [w.item(i).text() for i in range(w.count()) if w.item(i).checkState() == Qt.CheckState.Checked]

    def check(self, *_):
        self.plot.setEnabled(self.stats["mean"].isChecked() and len(self.chosen(self.keys)) == 1)

    def work(self):
        t = self.pick.table()
        if t is None:
            self.note.setText(T("There is no table."))
            return
        try:
            columns, skipped = grouped(t, self.chosen(self.keys), self.chosen(self.values),
                                       [k for k, c in self.stats.items() if c.isChecked()])
            new = st.make_table(t.name() + "-groups", columns)
            if self.plot.isEnabled() and self.plot.isChecked():
                plot_groups(new)
        except ValueError as e:
            self.note.setText(str(e))
            return
        text = T("Table %s: %d groups.", new.name(), len(columns[0].values))
        if skipped:
            text += " " + T("%d rows have no group and are left out.", skipped)
        self.note.setText(text)


class JoinDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("JoinDialog")
        self.setWindowTitle(T("Join two tables"))
        lay = QtWidgets.QVBoxLayout(self)
        row = QtWidgets.QHBoxLayout()
        lay.addLayout(row)
        self.picks = []
        for i, title in enumerate((T("First table"), T("Second table"))):
            box = QtWidgets.QGroupBox(title)
            box.setObjectName("table%d" % (i + 1))
            form = QtWidgets.QFormLayout(box)
            self.picks.append(ui.ColumnPicker(form, [("key", T("Common column"), 0)], self))
            row.addWidget(box, 1)
        second = self.picks[1].cb_table
        if second.count() > 1 and second.currentIndex() == self.picks[0].cb_table.currentIndex():
            second.setCurrentIndex((second.currentIndex() + 1) % second.count())
        self._common()
        form = QtWidgets.QFormLayout()
        lay.addLayout(form)
        self.how = QtWidgets.QComboBox()
        self.how.setObjectName("how")
        for key, text in (("inner", T("Only rows that are in both tables")), ("left", T("All rows of the first table")),
                          ("outer", T("All rows of both tables"))):
            self.how.addItem(text, key)
        form.addRow(T("&Rows"), self.how)
        self.tolerance = QtWidgets.QLineEdit("0")
        self.tolerance.setObjectName("tolerance")
        self.tolerance.setToolTip(T("Numbers that differ by not more than this belong together, the nearest one is taken"))
        form.addRow(T("&Tolerance"), self.tolerance)
        self.note = _error_line()
        lay.addWidget(self.note)
        _buttons(self, T("&Join"), self.work)
        for p in self.picks:
            p.cb_table.currentIndexChanged.connect(self._common)

    def _common(self, *_):
        """A column that has the same name in both tables"""
        a, b = (_names(p.table()) for p in self.picks)
        same = next((n for n in a if n in b), None)
        if same is not None:
            for p in self.picks:
                p.cb["key"].setCurrentText(same)

    def work(self):
        a, b = self.picks
        t1, t2 = a.table(), b.table()
        if t1 is None or t2 is None:
            self.note.setText(T("There is no table."))
            return
        try:
            tolerance = float(self.tolerance.text().strip() or 0)
            if not 0 <= tolerance < math.inf:
                raise ValueError
        except ValueError:
            self.note.setText(T("The tolerance must be a number, 0 or more."))
            return
        try:
            new = join(t1, t2, a.name("key"), b.name("key"), self.how.currentData(), tolerance)
        except ValueError as e:
            self.note.setText(str(e))
            return
        self.note.setText(T("Table %s: %d rows.", new.name(), new.numRows()))


def show_group():
    return ui.show_once("tabletools.group", lambda: GroupDialog(sp.window()))


def show_join():
    return ui.show_once("tabletools.join", lambda: JoinDialog(sp.window()))


# ---- pivot table ----------------------------------------------------------------------------------------
def pivoted(t, row_keys, col_key, value_col, agg="mean"):
    """Cross-tabulate table t by row_keys x col_key aggregating value_col with agg."""
    if not row_keys or not col_key or not value_col:
        raise ValueError(T("Choose row key, column key, and value column."))
    if agg not in STATS:
        raise ValueError(T("Unknown: %s", agg))
    if isinstance(row_keys, (str, int)):
        row_keys = [row_keys]
    rcols = [st.read_column(t, k) for k in row_keys]
    ccol = st.read_column(t, col_key)
    vcol = st.read_column(t, value_col)
    if vcol.kind != "n":
        raise ValueError(T("Column %s has no numbers.", vcol.name))

    rlists = [_keys(c) for c in rcols]
    clist = _keys(ccol)
    vals = np.where(vcol.masked, math.nan, vcol.values)
    out = t.excluded()

    buckets = {}
    row_first = {}
    col_seen = {}
    for i in range(len(clist)):
        if out[i]:
            continue
        rk = tuple(rl[i] for rl in rlists)
        ck = clist[i]
        v = float(vals[i])
        if any(x is None for x in rk) or ck is None or not math.isfinite(v):
            continue
        row_first.setdefault(rk, i)
        col_seen.setdefault(ck, len(col_seen))
        buckets.setdefault((rk, ck), []).append(v)

    if not row_first or not col_seen:
        raise ValueError(T("There are no valid rows to pivot."))

    # Order rows & columns cleanly
    r_places = [{k: n for n, k in enumerate(dict.fromkeys(kl))} if c.kind == "t" else None
                for c, kl in zip(rcols, rlists)]
    row_order = sorted(row_first, key=lambda key: [p[k] if p else k for p, k in zip(r_places, key)])
    if ccol.kind == "t":
        col_order = list(col_seen.keys())
    else:
        col_order = sorted(col_seen.keys())

    first_indices = [row_first[rk] for rk in row_order]
    result = []
    for j, rc in enumerate(rcols):
        c = rc.take(first_indices)
        c.role = "X" if j == 0 else "noDesignation"
        c.masked = None
        result.append(c)

    fn = STATS[agg]
    used_names = {c.name for c in result}
    for ck in col_order:
        label = ("%.12g" % ck) if isinstance(ck, float) else str(ck)
        cname = "%s_%s" % (vcol.name, label)
        if cname in used_names:
            k = 2
            while "%s_%d" % (cname, k) in used_names:
                k += 1
            cname = "%s_%d" % (cname, k)
        used_names.add(cname)
        arr = []
        for rk in row_order:
            cell = buckets.get((rk, ck), [])
            if not cell:
                arr.append(0.0 if agg == "n" else math.nan)
            elif agg == "n":
                arr.append(float(len(cell)))
            else:
                arr.append(float(fn(np.array(cell, dtype=float))))
        result.append(st.Column(cname, "n", np.array(arr, dtype=float),
                                "" if agg == "n" else vcol.unit, role="Y"))
    return result, len(row_order), len(col_order)


def pivot(t, row_keys, col_key, value_col, agg="mean", name=""):
    """Create a cross-tabulated pivot table from t."""
    cols, _, _ = pivoted(t, row_keys, col_key, value_col, agg)
    return st.make_table(name or (t.name() + "-pivot"), cols)


class PivotDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("PivotDialog")
        self.setWindowTitle(T("Pivot Table"))
        self.resize(440, 290)
        lay = QtWidgets.QVBoxLayout(self)
        form = QtWidgets.QFormLayout()
        lay.addLayout(form)

        self.pick = ui.ColumnPicker(form, [], self)
        self.row_box = QtWidgets.QComboBox()
        self.row_box.setObjectName("row_key")
        self.col_box = QtWidgets.QComboBox()
        self.col_box.setObjectName("col_key")
        self.val_box = QtWidgets.QComboBox()
        self.val_box.setObjectName("val_col")
        self.agg_box = QtWidgets.QComboBox()
        self.agg_box.setObjectName("agg")
        for key, text in STAT_TEXTS:
            self.agg_box.addItem(T(text), key)

        form.addRow(T("Row key"), self.row_box)
        form.addRow(T("Column key"), self.col_box)
        form.addRow(T("Value column"), self.val_box)
        form.addRow(T("Aggregation"), self.agg_box)

        self.note = _error_line()
        lay.addWidget(self.note)
        _buttons(self, T("&Create Pivot"), self.work)

        self.pick.changed.connect(self.fill)
        self.fill()

    def fill(self):
        t = self.pick.table()
        all_names = _names(t, False)
        num_names = _names(t, True)
        for box, items in ((self.row_box, all_names), (self.col_box, all_names), (self.val_box, num_names)):
            box.clear()
            box.addItems(items)
        if len(all_names) >= 2:
            self.col_box.setCurrentIndex(1)
        if num_names:
            self.val_box.setCurrentIndex(len(num_names) - 1)
        self.note.setText("")

    def work(self):
        t = self.pick.table()
        if t is None:
            self.note.setText(T("There is no table."))
            return
        try:
            cols, nrows, ncols = pivoted(t, [self.row_box.currentText()],
                                         self.col_box.currentText(),
                                         self.val_box.currentText(),
                                         self.agg_box.currentData())
            new = st.make_table(t.name() + "-pivot", cols)
        except ValueError as e:
            self.note.setText(str(e))
            return
        self.note.setText(T("Table %s: %d rows x %d columns.", new.name(), nrows, ncols))


def show_pivot():
    return ui.show_once("tabletools.pivot", lambda: PivotDialog(sp.window()))

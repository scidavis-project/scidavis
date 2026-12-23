"""Rewrite PyQt5 scripts for PyQt6: imports, scoped enums (Qt.AlignTop -> Qt.AlignmentFlag.AlignTop,
QMessageBox.Yes -> QMessageBox.StandardButton.Yes ...), exec_ -> exec.
Usage (with a Python that has PyQt6, e.g. the MSYS2 one):  python tools/pyqt5to6.py file.py ...
Names that are not enum members, or are ambiguous, are left alone and printed."""
import enum, importlib, re, sys

mods = {}
for name in ("QtCore", "QtGui", "QtWidgets", "QtPrintSupport", "QtTest", "QtSvg", "QtNetwork"):
    mods[name] = importlib.import_module("PyQt6." + name)

def enums_of(cls):
    """member name -> [enum class names] for a class (or the Qt namespace)"""
    out = {}
    for an in dir(cls):
        try:
            a = getattr(cls, an)
        except Exception:
            continue
        if isinstance(a, type) and issubclass(a, enum.Enum) and a.__module__.startswith("PyQt6"):
            for m in a.__members__:
                out.setdefault(m, set()).add(an)
    return out

QT = enums_of(mods["QtCore"].Qt)
CLASSES = {}
for mn, m in mods.items():
    for cn in dir(m):
        c = getattr(m, cn)
        if isinstance(c, type) and cn.startswith("Q") and cn != "Qt":
            e = enums_of(c)
            if e:
                CLASSES[cn] = e

def fix(text, path):
    note = []
    text = text.replace("PyQt5", "PyQt6")
    text = re.sub(r"\.exec_\(", ".exec(", text)
    def qt(m):
        pre, name = m.group(1), m.group(2)
        e = QT.get(name)
        if not e:
            return m.group(0)
        if len(e) > 1:
            note.append("ambiguous Qt.%s %s" % (name, sorted(e)))
            return m.group(0)
        return "%s.%s.%s" % (pre, next(iter(e)), name)
    text = re.sub(r"\b((?:QtCore\.)?Qt)\.([A-Za-z_]\w*)\b(?!\s*\()", lambda m: qt(m) if not re.match(r"[A-Z]\w*Enum$", m.group(2)) else m.group(0), text)
    def cls(m):
        pre, cn, name = m.group(1) or "", m.group(2), m.group(3)
        e = CLASSES.get(cn, {}).get(name)
        if not e:
            return m.group(0)
        if len(e) > 1:
            note.append("ambiguous %s.%s %s" % (cn, name, sorted(e)))
            return m.group(0)
        return "%s%s.%s.%s" % (pre, cn, next(iter(e)), name)
    text = re.sub(r"\b((?:Qt\w+\.)?)(Q[A-Z]\w+)\.([A-Za-z_]\w*)\b(?!\s*\()", cls, text)
    return text, note

for p in sys.argv[1:]:
    s = open(p, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in s else "\n"
    new, notes = fix(s.replace("\r\n", "\n"), p)
    if new != s.replace("\r\n", "\n"):
        open(p, "w", encoding="utf-8", newline="").write(new.replace("\n", nl))
        print("changed", p)
    for n in notes:
        print("  ", p, n)

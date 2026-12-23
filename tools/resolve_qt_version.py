"""Resolve '#if QT_VERSION <op> <version>' blocks for Qt 6 (the version below): keeps the branch that applies,
drops the directives and the other branches. Other #if/#ifdef blocks are passed through untouched.
Usage: python tools/resolve_qt_version.py file...   (prints what it did, edits in place)"""
import re, sys
QT = (6, 12, 1)
QV = QT[0] << 16 | QT[1] << 8 | QT[2]
COND = re.compile(r'^\s*#\s*(if|elif)\s+(.*?)\s*$')
def ev(expr):
    e = re.sub(r'//.*$|/\*.*?\*/', '', expr).strip()
    if 'QT_VERSION' not in e:
        return None
    e = re.sub(r'QT_VERSION_CHECK\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)', lambda m: str(int(m[1]) << 16 | int(m[2]) << 8 | int(m[3])), e)
    e = e.replace('QT_VERSION', str(QV))
    if not re.fullmatch(r'[0-9xXa-fA-F\s<>=!&|()]+', e):
        return None
    e = re.sub(r'0[xX][0-9a-fA-F]+', lambda m: str(int(m[0], 16)), e).replace('&&', ' and ').replace('||', ' or ')
    try:
        return bool(eval(e))
    except Exception:
        return None
def process(text):
    out, stack = [], []   # frame: ('opaque',) or ['qt', taken, active, parent_active]
    active = lambda: all(f[0] == 'opaque' or f[2] for f in stack)
    changed = 0
    for line in text.split('\n'):
        s = line.strip()
        m = COND.match(line)
        if re.match(r'#\s*(if|ifdef|ifndef)\b', s):
            v = ev(s.split(None, 1)[1]) if re.match(r'#\s*if\s', s) else None
            if v is None:
                stack.append(('opaque',)); 
                if active(): out.append(line)
            else:
                stack.append(['qt', v, v]); changed += 1
            continue
        if re.match(r'#\s*elif\b', s):
            f = stack[-1]
            if f[0] == 'opaque':
                if active(): out.append(line)
                continue
            v = ev(s.split(None, 1)[1])
            if v is None:
                raise SystemExit('unsupported #elif: ' + line)
            f[2] = (not f[1]) and v; f[1] = f[1] or v
            continue
        if re.match(r'#\s*else\b', s):
            f = stack[-1]
            if f[0] == 'opaque':
                if active(): out.append(line)
                continue
            f[2] = not f[1]; f[1] = True
            continue
        if re.match(r'#\s*endif\b', s):
            if not stack:      # an #endif that belongs to a directive inside a comment
                if active(): out.append(line)
                continue
            f = stack.pop()
            if f[0] == 'opaque' and active(): out.append(line)
            continue
        if active(): out.append(line)
    assert not stack, 'unbalanced'
    return '\n'.join(out), changed
for p in sys.argv[1:]:
    raw = open(p, encoding='utf-8', newline='').read()
    nl = '\r\n' if '\r\n' in raw else '\n'
    new, n = process(raw.replace('\r\n', '\n'))
    if n:
        open(p, 'w', encoding='utf-8', newline='').write(new.replace('\n', nl)); print(p, n)

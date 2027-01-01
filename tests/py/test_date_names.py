"""Names of months and days: in the language of the program in tables, on axes and when they are typed; the page "Type"
offers names for the types "Month names" and "Day names", and numbers of days are those of the week."""
import os, re, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from dialog_fields import with_dialog

Q = QtTest.QTest
D = QtCore.QDateTime
UK = {"month": ["січень", "лютий", "березень"], "short": ["січ.", "лют.", "бер."], "day": ["середа", "субота", "субота"]}
EN = {"month": ["January", "February", "March"], "short": ["Jan", "Feb", "Mar"], "day": ["Wednesday", "Saturday", "Saturday"]}


def language(code):
    call("switchToLanguage", QtCore.Q_ARG(str, code))
    Q.qWait(60)


def dates(name, mode="DateTime", form=None):
    """The 28th of January, February and March 2026: a Wednesday and two Saturdays."""
    t = M.newTable(name, 2, 3)
    c = t.column(0)
    c.setColumnMode("DateTime")
    for r in range(3):
        c.setDateTimeAt(r, D(2026, r + 1, 28, 6 + r, 15, 0))
        t.setCell(2, r + 1, r + 1)
    if mode != "DateTime":
        c.setColumnMode(mode)
    if form:
        c.setColumnFormat(form)
    return t


def close(*ws):
    for w in ws:
        w.confirmClose(False); w.close()
    Q.qWait(5)


def column(t):
    return cells(t)[0]


def typed(name, mode, texts, form=None):
    t = M.newTable(name, 1, len(texts))
    t.column(0).setColumnMode(mode)
    if form:                                            # by the page "Type": for the cells and for what is typed
        select_columns(t, [1])
        t.findChild(W.QComboBox, "type_box").setCurrentIndex(4)
        t.findChild(W.QLineEdit, "formatLineEdit").setText(form)
        t.findChild(W.QPushButton, "button_set_type").click()
    for r, s in enumerate(texts):
        t.setText(1, r + 1, s)
    return t


def tests():
    @case
    def page_type():
        """The steps of the video of 2027-01-01."""
        for code, names in (("en", EN), ("uk", UK)):
            language(code)
            t = dates("P" + code, "Month")
            kind, form = t.findChild(W.QComboBox, "type_box"), t.findChild(W.QComboBox, "format_box")
            apply = t.findChild(W.QPushButton, "button_set_type")
            example = lambda: t.findChild(W.QTextEdit, "type_info").toPlainText()
            select_columns(t, [1])
            check(code + ": the page shows the type", (kind.currentIndex(), form.currentData()) == (2, "MMMM"), (kind.currentText(), form.currentText()))
            kind.setCurrentIndex(3)
            check(code + ": days get names", form.currentData() == "dddd", form.currentText())
            check(code + ": the example is a name", {"en": "Monday", "uk": "понеділок"}[code] in example(), example())
            apply.click()
            check(code + ": month names to day names", column(t) == names["day"], column(t))
            kind.setCurrentIndex(2); apply.click()
            check(code + ": and back", column(t) == names["month"], column(t))
            call("undo")
            check(code + ": Undo", column(t) == names["day"], column(t))
            select_columns(t, [1])
            for data, want in (("d", ["3", "6", "6"]), ("dd", ["03", "06", "06"])):
                form.setCurrentIndex(form.findData(data)); apply.click()
                check("%s: days as numbers, %s" % (code, data), column(t) == want, column(t))
            kind.setCurrentIndex(0); apply.click()
            check(code + ": the numbers are the same in a column of numbers", [t.cell(1, r) for r in (1, 2, 3)] == [3, 6, 6], column(t))
        language("en")

    @case
    def table_follows_the_language():
        m, s, d, full = dates("M", "Month"), dates("S", "Month", "MMM"), dates("W", "Day"), dates("F", form="d MMMM yyyy, hh ap")
        alone, quoted = dates("A", form="MMMM yyyy"), dates("Qt", form="ddd 'MMMM' d")
        plain = dates("N", form="yyyy-MM-dd hh:mm")
        look = lambda: [column(t) for t in (m, s, d)] + [column(t)[0] for t in (full, alone, quoted, plain)]
        en = [EN["month"], EN["short"], EN["day"], "28 January 2026, 06 am", "January 2026", "Wed MMMM 28", "2026-01-28 06:15"]
        uk = [UK["month"], UK["short"], UK["day"], "28 січня 2026, 06 am", "січень 2026", "ср MMMM 28", "2026-01-28 06:15"]
        check("English", look() == en, look())
        language("uk")
        check("Ukrainian", look() == uk, look())
        language("ru")
        check("Russian", look()[0] == ["январь", "февраль", "март"] and look()[3] == "28 января 2026, 06 am", look())
        language("en")
        check("English again", look() == en, look())

    @case
    def every_language():
        t, d = dates("L", "Month"), dates("L2", "Day")
        for code in ("cs", "cs-alt", "de", "es", "fr", "ja", "pl", "pt-br", "ru", "sv", "uk", "zh-cn", "zh-tw"):
            language(code)
            got = [column(x) for x in (t, d)]
            back = [column(typed("T", mode, texts)) for mode, texts in (("Month", got[0]), ("Day", got[1]))]
            check(code + ": names are there and are read back", back == got and all(all(g) for g in got) and got[0] != EN["month"], (got, back))
        language("en")

    @case
    def typed_names():
        language("uk")
        march = ["березень", "Березня", "бер.", "БЕР", " березень ", "March", "mar", "3"]
        got = column(typed("Tm", "Month", march + ["март ", "x", ""]))
        check("months", got == ["березень"] * len(march) + [""] * 3, got)
        friday = ["пʼятниця", "п'ятниця", "П’ЯТНИЦЯ", "пт", "Friday", "fri", "5"]
        got = column(typed("Td", "Day", friday + ["x", ""]))
        check("days", got == ["пʼятниця"] * len(friday) + ["", ""], got)
        for form, texts, want in (("d MMMM yyyy", ["28 січня 2026", "28 січень 2026", "28 January 2026", "28 СІЧНЯ 2026", "28 січня", "31 лютого 2026"], ["28 січня 2026"] * 4 + ["", ""]),
                                  ("MMMM yyyy", ["січень 2026", "January 2026"], ["січень 2026"] * 2),
                                  ("ddd, d MMM yyyy", ["ср, 28 січ. 2026", "ср, 28 січ 2026", "Wed, 28 Jan 2026"], ["ср, 28 січ. 2026"] * 3),
                                  ("dddd d.M.yyyy", ["п'ятниця 2.1.2026"], ["пʼятниця 2.1.2026"])):
            got = column(typed("Tf", "DateTime", texts, form))
            check("dates as " + form, got == want, got)
        t = dates("Tt", "Month")
        t.column(0).setColumnMode("Text")
        check("names as a text", column(t) == UK["month"], column(t))
        t.column(0).setColumnMode("Month")
        check("and back", column(t) == UK["month"], column(t))
        language("en")
        got = column(typed("Te", "Month", ["March", "MAR", "3", "березень", "x"]))
        check("English", got == ["March"] * 3 + ["", ""], got)

    @case
    def saved_project():
        """A project has dates, not names: it can be opened with another language."""
        close(*M.app.windows())
        language("uk")
        dates("Sm", "Month"); dates("Sd", "Day", "d"); dates("Sf", form="d MMMM yyyy")
        f = tmpfile("date-names.sciprj")
        M.rootFolder().save(f)
        language("en")
        M.app.setActiveFolder(M.rootFolder())
        new = {n.name(): column(n) for n in new_windows(lambda: M.app.appendProject(f), "Table")}
        got = sorted(new.values())
        check("opened in English", got == sorted([EN["month"], ["3", "6", "6"], ["28 January 2026", "28 February 2026", "28 March 2026"]]), new)

    def drawn(w):
        """All texts of the picture."""
        f = tmpfile("date-names.svg")
        w.export(f)
        return re.findall(r">([^<>\n]+)</text>", open(f, encoding="utf-8").read())

    @case
    def axes():
        close(*M.app.windows())
        t = table("K", [1, 2, 3], [1, 4, 9])
        w = M.plot(t, "2", 0); w.show(); activate(w); Q.qWait(20)
        w.activeLayer().setScale(2, 1, 3, 1.0)
        f = tmpfile("date-axes.sciprj")
        M.rootFolder().save(f)
        source = open(f, encoding="utf-8").read()
        line = re.search(r"AxisType\t.*", source).group(0)
        kinds = {"2;0": ("Mon", "пн"), "2;1": ("Monday", "понеділок"), "2;2": ("M", "П"), "3;0": ("Jan", "січ."), "3;1": ("January", "січень"), "3;2": ("J", "С"),
                 "5;1900-01-01T00:00:00;d MMMM": ("2 January", "2 січня")}
        graphs = {}
        for k in kinds:
            p = line.split("\t"); p[3] = k
            open(f, "w", encoding="utf-8").write(source.replace(line, "\t".join(p)))
            M.app.setActiveFolder(M.rootFolder())
            graphs[k] = new_windows(lambda: M.app.appendProject(f), "MultiLayer")[-1]
            Q.qWait(10)
        for code, i in (("en", 0), ("uk", 1), ("en", 0)):
            language(code)
            for k, want in kinds.items():
                got = drawn(graphs[k])
                check("%s: axis %s" % (code, k), want[i] in got and want[1 - i] not in got, got)

    points = lambda c: [(c.x(i), c.y(i)) for i in range(c.dataSize())]

    def block(w, f=tmpfile("date-graph.sciprj")):
        M.rootFolder().save(f)
        text = open(f, encoding="utf-8").read()
        b = [b for b in text.split("<multiLayer>")[1:] if b.lstrip().startswith(w.name() + "\t")][0].split("</multiLayer>")[0]
        return re.search(r"AxisType\t(.*)", b).group(1).split("\t")[2]       # the lower axis

    def reopened(w):
        f = tmpfile("date-graph.sciprj")
        M.rootFolder().save(f)
        M.app.setActiveFolder(M.rootFolder())
        new = new_windows(lambda: M.app.appendProject(f), "MultiLayer")
        Q.qWait(10)
        return [n for n in new if n.activeLayer().curve(0).dataSize() == w.activeLayer().curve(0).dataSize()][-1]

    @case
    def graph_of_a_column():
        """A column of months or days as X: every point was at 0."""
        close(*M.app.windows())
        t = dates("G", "Month")
        for style, name in ((0, "line"), (1, "points"), (4, "bars")):
            t.column(0).setColumnMode("Month")
            w = M.plot(t, "2", style); w.show(); activate(w); Q.qWait(20)
            c = w.activeLayer().curve(0)
            check(name + ": months are 1 to 12", points(c) == [(1, 1), (2, 2), (3, 3)], points(c))
            got = [x for x in drawn(w) if x in EN["short"]]
            check(name + ": a name for each month", got == EN["short"], drawn(w))
            t.column(0).setColumnMode("Day"); Q.qWait(20)
            check(name + ": days of the week after the change of the type", points(c) == [(3, 1), (6, 2), (6, 3)], points(c))
            check(name + ": names of days", "Wed" in drawn(w) and "Sat" in drawn(w) and "Mar" not in drawn(w), drawn(w))
            close(w)
        t.column(0).setColumnMode("Month")
        w = M.plot(t, "2", 0); w.show(); activate(w); Q.qWait(20)
        language("uk")
        check("names in Ukrainian", [x for x in drawn(w) if x in UK["short"]] == UK["short"], drawn(w))
        language("en")
        n = reopened(w)
        check("the same after opening", points(n.activeLayer().curve(0)) == [(1, 1), (2, 2), (3, 3)] and [x for x in drawn(n) if x in EN["short"]] == EN["short"], drawn(n))
        close(n)
        t.setCell(2, 1, 7); Q.qWait(20)
        check("a change of the data", points(w.activeLayer().curve(0))[0] == (1, 7) and block(w) == "3;0", (points(w.activeLayer().curve(0)), block(w)))

    @case
    def whole_year():
        t = M.newTable("Y", 2, 12); t.column(0).setColumnMode("Month")
        for r in range(12):
            t.column(0).setDateTimeAt(r, D(1900, r + 1, 1, 0, 0, 0)); t.setCell(2, r + 1, r * r)
        names = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()
        for style in (0, 1, 4):
            w = M.plot(t, "2", style); w.show(); activate(w); Q.qWait(20)
            got = " ".join(x for x in drawn(w) if x in names)                   # there may be a tick before and after the year
            check("all months have names, style %d" % style, " ".join(names) in got, got)
        w = M.plot(t, "2", 0); w.show(); activate(w)
        w.activeLayer().setScale(2, 1, 3, 0.5)
        check("no name between two months", [x for x in drawn(w) if x in names] == ["Jan", "Feb", "Mar"], drawn(w))

    @case
    def numbers_at_the_axis():
        """Cells that are numbers give an axis of numbers, and the choice of the user stays."""
        t = dates("Nu", "Month", "M")
        w = M.plot(t, "2", 0); w.show(); activate(w); Q.qWait(20)
        check("cells are numbers: so is the axis", block(w) == "0" and points(w.activeLayer().curve(0))[2] == (3, 3), (block(w), drawn(w)))
        t = dates("Ch", "Month")
        w = M.plot(t, "2", 0); w.show(); activate(w); Q.qWait(20)

        def numeric(d):
            tabs = d.findChildren(W.QTabWidget)[0]
            tabs.setCurrentIndex([tabs.tabText(i) for i in range(tabs.count())].index("Axis"))
            tabs.currentWidget().findChildren(W.QListWidget)[0].setCurrentRow(0); Q.qWait(5)
            box = [b for b in tabs.currentWidget().findChildren(W.QComboBox) if b.findText("Day of the week") >= 0][0]
            box.setCurrentIndex(box.findText("Numeric")); box.activated.emit(box.currentIndex())
            [b for b in d.findChildren(W.QPushButton) if b.text().replace("&", "") == "Apply"][0].click()
        with_dialog(lambda: call("showAxisDialog"), numeric)
        check("numbers are chosen", block(w) == "0", block(w))
        t.setCell(2, 1, 9); Q.qWait(20)
        check("and stay when the data change", block(w) == "0" and points(w.activeLayer().curve(0))[0] == (1, 9), block(w))
        n = reopened(w)
        check("and in a project", block(n) == "0" and "Jan" not in drawn(n), (block(n), drawn(n)))

    @case
    def numbers_of_names():
        """What is calculated takes the same numbers."""
        t = dates("Cn", "Month")
        t.addCol()
        M.app.setScriptingLang("muParser") if hasattr(M.app, "setScriptingLang") else None
        check("cells for Python", [t.cell(1, r) for r in (1, 2, 3)] == [1, 2, 3] and [t.column(0).valueAt(r) for r in range(3)] == [1, 2, 3], [t.cell(1, r) for r in (1, 2, 3)])
        set_formula(t, 3, 'col("1")*10')
        check("a formula", [t.cell(3, r) for r in (1, 2, 3)] == [10, 20, 30], cells(t))
        t.column(0).setColumnMode("Day"); Q.qWait(20)
        check("days", [t.cell(1, r) for r in (1, 2, 3)] == [3, 6, 6], [t.cell(1, r) for r in (1, 2, 3)])
        t.column(0).clear()
        check("an empty cell", t.cell(1, 1) == 0 and t.column(0).isInvalid(0), t.cell(1, 1))

    @case
    def labels_of_points():
        n = table("Ln", [1, 2, 3], [1, 2, 3])
        n.addCol(); n.column(2).setColumnMode("Month")
        for r in range(3):
            n.column(2).setDateTimeAt(r, D(2026, r + 1, 28, 0, 0, 0))
        w = M.plot(n, "2", 0); w.show(); activate(w); Q.qWait(20)
        check("labels are set", w.activeLayer().setCurveDataLabels(0, 5, "3"))
        language("uk")
        check("labels of points", "лютий" in drawn(w), drawn(w))
        language("en")
        check("labels of points in English", "February" in drawn(w), drawn(w))


start(tests, lang="en")

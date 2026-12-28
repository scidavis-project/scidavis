"""Units and roles of the columns: the Description page, the header, Undo, projects, copies, templates and the titles of the axes.
And what is typed in the header or on the page while something else happens: saving, removing the column, closing."""
import os, re, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

P = QtCore.QPoint
A, B, C = [1, 2, 3], [10, 20, 30], [5, 6, 7]


def tests():
    field = lambda t, name: t.findChild(W.QWidget, name)
    header = lambda t: view(t).horizontalHeader()

    def described(t):
        return [(t.colName(k + 1), t.column(k).unit(), t.column(k).comment()) for k in range(t.numCols())]

    def page(t):
        box = field(t, "tab_widget")
        box.parentWidget().show()
        box.setCurrentIndex(0)

    def named(title, *cols):
        """cols: (name, unit, values)"""
        t = table(title, *(c[2] for c in cols))
        for k, (name, unit, _) in enumerate(cols):
            t.column(k).setName(name)
            t.column(k).setUnit(unit)
        Q.qWait(30)
        return t

    def field_of(t):
        found = [e for e in header(t).viewport().findChildren(W.QLineEdit, "headerEdit") if e.isVisible()]
        return found[0] if found else None

    def double_click(t, col, part):
        """part: how far down the header, 0 to 1"""
        h = header(t)
        pos = P(h.sectionViewportPosition(col - 1) + 20, int(h.height() * part))
        Q.mouseClick(h.viewport(), BTN.LeftButton, pos=pos)
        Q.mouseDClick(h.viewport(), BTN.LeftButton, pos=pos)
        Q.qWait(30)
        return field_of(t)

    def opened(f):
        return new_windows(lambda: M.app.appendProject(f), "Table")

    @case
    def on_the_page():
        t = table("Up", A, B)
        select(t, (2, 1))
        page(t)
        was, low = described(t), header(t).height()
        field(t, "name_edit").setText("speed")
        field(t, "unit_edit").setText("  m/s ")
        field(t, "comment_box").setPlainText("mean")
        field(t, "button_set_description").click()
        Q.qWait(30)
        check("name, unit and comment", described(t) == [was[0], ("speed", "m/s", "mean")], described(t))
        high = header(t).height()
        undone("name, unit and comment, one step", t, described, was)
        Q.qWait(30)
        call("undo"); Q.qWait(30)
        only_comment = header(t).height()
        check("without units the header has no line for them", only_comment < high, (low, only_comment, high))
        call("redo"); Q.qWait(30)
        check("with a unit the line is there again", header(t).height() == high, header(t).height())
        select(t, (1, 1))
        Q.qWait(30)
        check("the field follows the column", field(t, "unit_edit").text() == "", field(t, "unit_edit").text())
        select(t, (2, 1))
        Q.qWait(30)
        check("and shows the unit", field(t, "unit_edit").text() == "m/s", field(t, "unit_edit").text())
        t.show(); view(t).grab()
        select(t, (2, 1, 2, 3))
        entry(t, "Remove Columns")
        Q.qWait(50)
        check("the only column with a unit is removed: the line goes", header(t).height() == only_comment, (header(t).height(), only_comment))
        call("undo"); Q.qWait(50)
        check("and comes back with Undo", header(t).height() == high and described(t)[1][1] == "m/s", (header(t).height(), described(t)))

    @case
    def in_the_header():
        t = named("Uh", ("x", "s", A), ("y", "", B))
        activate(t); Q.qWait(30)
        was = described(t)
        lines = 3 if header(t).height() > 2.5 * (QtGui.QFontMetrics(header(t).font()).height() + 4) else 2
        e = double_click(t, 2, 1.5 / lines)
        check("the line of the units is edited", e is not None and e.text() == "", e and e.text())
        Q.keyClicks(e, "kg")
        Q.keyClick(e, KEY.Key_Return)
        Q.qWait(30)
        check("the unit is kept", described(t) == [was[0], ("y", "kg", "")], described(t))
        e = double_click(t, 1, 0.5 / lines)
        check("the line of the names is still the first one", e is not None and e.text() == "x", e and e.text())
        Q.keyClick(e, KEY.Key_Escape)
        e = double_click(t, 1, 1.5 / lines)
        check("a unit that is there is shown", e is not None and e.text() == "s", e and e.text())
        e.clear()
        Q.keyClick(e, KEY.Key_Return)
        Q.qWait(30)
        check("a unit can be taken away", described(t)[0] == ("x", "", ""), described(t))
        tip = view(t).model().headerData(1, QtCore.Qt.Orientation.Horizontal, QtCore.Qt.ItemDataRole.ToolTipRole)
        check("the unit is in the tooltip", "(kg)" in tip, tip)

    @case
    def kept():
        t = named("Uk", ("time", "s", A), ("force \"F\"", "kg·m/s² <&>", B), ("n", "", C))
        t.column(1).setComment("measured")
        want = described(t)
        f = tmpfile("units.sciprj")
        M.rootFolder().save(f)
        tags = [x for x in re.findall("<column [^>]*>", open(f, encoding="utf-8").read()) if 'name="n"' in x or 'name="time"' in x]
        check("a column without a unit is written as before", sorted(' unit="' in x for x in tags) == [False, True], tags)
        mine = [n for n in opened(f) if n.numCols() == 3 and n.colName(1) == "time"]
        check("units after opening", len(mine) == 1 and described(mine[0]) == want, [described(n) for n in mine])
        activate(t)
        c = new_windows(lambda: (activate(t), call("clone")), "Table")[0]
        check("a copy has the units and the comments", described(c) == want, described(c))
        f = tmpfile("units.qtt")
        activate(t)
        drive(lambda: call("saveAsTemplate"), choose_files(f))
        n = new_windows(lambda: drive(lambda: call("openTemplate"), choose_files(f)), "Table")
        check("a template has the units", len(n) == 1 and [d[1] for d in described(n[0])] == [d[1] for d in want], [described(x) for x in n])
        lines = [x for x in open(f, encoding="utf-8").read().split("\n") if not x.startswith("Units\t")]
        open(f, "w", encoding="utf-8", newline="\n").write("\n".join(lines))
        n = new_windows(lambda: drive(lambda: call("openTemplate"), choose_files(f)), "Table")
        check("a template of an older version opens", len(n) == 1 and [d[1] for d in described(n[0])] == [""] * 3, [described(x) for x in n])

    @case
    def titles_of_axes():
        def titles(*cols, style=1):
            t = named("Ua%d" % len(windows()), *cols)
            l = M.plot(t, tuple(t.colName(k) for k in range(2, t.numCols() + 1)), style).activeLayer()
            return l.axisTitle(2), l.axisTitle(0)
        plain = titles(("1", "", A), ("2", "", B))
        check("no names, no units: as before", "Title" in plain[0] and "Title" in plain[1], plain)
        for name, cols, want in (
                ("names and units", (("time", "s", A), ("speed", "m/s", B)), ("time (s)", "speed (m/s)")),
                ("names only", (("time", "", A), ("speed", "", B)), ("time", "speed")),
                ("units of columns without names", (("1", "s", A), ("2", "V", B)), ("s", "V")),
                ("two curves with one unit", (("t", "s", A), ("u", "V", B), ("v", "V", C)), ("t (s)", "u, v (V)")),
                ("two curves with two units", (("t", "s", A), ("u", "V", B), ("i", "A", C)), ("t (s)", "u (V), i (A)")),
                ("one of two curves has a unit", (("t", "s", A), ("u", "V", B), ("i", "", C)), ("t (s)", "u (V), i"))):
            got = titles(*cols)
            check("titles: " + name, got == want, got)

    @case
    def roles():
        t = named("Ur", ("a", "", A), ("b", "", B), ("c", "", C))
        role = lambda: [str(t.column(k).plotDesignation()).split(".")[-1] for k in range(t.numCols())]
        select(t, (3, 1))
        page(t)
        Q.qWait(30)
        box, name = field(t, "role_box"), field(t, "name_edit")
        check("the list has all roles and shows the one of the column", box.count() == 6 and box.currentIndex() == 1, (box.count(), box.currentText()))
        was = role()
        box.setCurrentIndex(4)
        name.setText("dy")
        field(t, "button_set_description").click()
        Q.qWait(30)
        check("role and name with Apply", role() == ["X", "Y", "yErr"] and t.colName(3) == "dy", (role(), t.colName(3)))
        undone("role and name, one step", t, lambda t: (role(), t.colName(3)), (was, "c"))
        call("undo"); Q.qWait(30)
        check("the list follows Undo", box.currentIndex() == 1, box.currentText())
        box.setFocus()
        Q.keyClick(box, KEY.Key_Down)
        select(t, (1, 1))
        Q.qWait(30)
        check("a chosen role is kept when another column is chosen", role() == ["X", "Y", "Z"], role())
        check("the list shows the role of the other column", box.currentIndex() == 0, box.currentText())
        now = role()
        for k in (1, 2, 3):
            select(t, (k, 1)); Q.qWait(10)
        check("going through the columns changes nothing", role() == now, role())

    @case
    def role_letter():
        t = named("Ul", ("a", "", A), ("b", "", B), ("c", "", C))
        activate(t); Q.qWait(30)
        h = header(t)
        role = lambda: [str(t.column(k).plotDesignation()).split(".")[-1] for k in range(t.numCols())]
        letter = lambda col: P(h.sectionViewportPosition(col - 1) + h.sectionSize(col - 1) - 9, 7)
        click = lambda col, **k: Q.mouseClick(h.viewport(), BTN.LeftButton, pos=letter(col), **k)
        picked = lambda: [k + 1 for k in range(3) if view(t).selectionModel().isColumnSelected(k, QtCore.QModelIndex())]

        def none_open(what, action):
            """An open menu waits in its own loop: a timer closes it."""
            seen = []

            def look():
                p = W.QApplication.activePopupWidget()
                if p:
                    seen.append(p)
                    p.close()
            timer = QtCore.QTimer()
            timer.timeout.connect(look)
            timer.start(20)
            action()
            Q.qWait(80)
            timer.stop()
            check(what, not seen, len(seen))
        view(t).selectionModel().clear()
        got = menu(lambda: (click(2), Q.qWait(30)), "Z")
        check("a click on the letter opens the roles", [x for x in got if x] == ["X", "Y", "Z", "X Error", "Y Error", "None"], got)
        check("the role of this column is changed", role() == ["X", "Z", "Y"] and picked() == [2], (role(), picked()))
        call("undo"); Q.qWait(30)
        check("Undo of the role", role() == ["X", "Y", "Y"], role())
        select(t, (2, 1, 3, 3))
        menu(lambda: (click(3), Q.qWait(30)), "Y Error")
        check("all selected columns get the role", role() == ["X", "yErr", "yErr"] and picked() == [2, 3], (role(), picked()))
        call("undo"); Q.qWait(30)
        t.column(1).setPlotDesignation("noDesignation"); Q.qWait(30)
        none_open("a column without a role has no letter to click", lambda: click(2))
        none_open("a click on the name only selects", lambda: Q.mouseClick(h.viewport(), BTN.LeftButton, pos=P(h.sectionViewportPosition(2) + 25, 7)))
        none_open("Ctrl and a click on the letter only selects", lambda: Q.mouseClick(h.viewport(), BTN.LeftButton, MOD.ControlModifier, letter(3)))
        view(t).selectionModel().clear()

        def drag():
            Q.mousePress(h.viewport(), BTN.LeftButton, pos=letter(1))
            Q.mouseMove(h.viewport(), letter(3)); Q.qWait(20)
            Q.mouseRelease(h.viewport(), BTN.LeftButton, pos=letter(3))
        none_open("dragging from letter to letter opens nothing", drag)
        h.resizeSection(2, 14)
        none_open("a very narrow column has no letter to click", lambda: click(3))

    @case
    def saved_while_typing():
        t = named("Us", ("a", "", A), ("b", "", B))
        f = tmpfile("typed.sciprj")
        drive(lambda: call("saveProjectAs"), choose_files(f))
        on_disk = lambda text: text in open(f, encoding="utf-8").read()
        select(t, (1, 1))
        page(t)
        box = field(t, "comment_box")
        Q.keyClicks(box, "typed_on_the_page")
        call("saveProject")
        check("text without Apply goes into the project", on_disk("typed_on_the_page") and described(t)[0][2] == "typed_on_the_page", described(t))
        e = double_click(t, 2, 0.1)
        Q.keyClicks(e, "typed_in_header")
        call("saveProject")
        Q.qWait(30)
        check("so does the text of the open field in the header", on_disk("typed_in_header") and described(t)[1][0] == "typed_in_header" and field_of(t) is None, described(t))
        now = described(t)
        call("saveProject")
        check("saving again changes nothing", described(t) == now, described(t))
        select(t, (1, 1))
        Q.keyClicks(box, "for_the_folder_")
        g = tmpfile("typed-folder.sciprj")
        drive(lambda: call("saveAsProject"), choose_files(g))
        check("a folder saved as a project has it too", "for_the_folder_" in open(g, encoding="utf-8").read(), described(t))

    @case
    def column_or_table_goes():
        t = named("Ug", ("a", "", A), ("b", "", B), ("c", "", C))
        e = double_click(t, 2, 0.1)
        Q.keyClicks(e, "lost")
        t.removeCol(["b"])
        Q.qWait(30)
        view(t).setFocus()
        Q.qWait(30)
        check("the column is removed while its name is edited", [d[0] for d in described(t)] == ["a", "c"], described(t))
        call("undo"); Q.qWait(30)
        check("Undo brings it back", len(described(t)) == 3, described(t))
        e = double_click(t, 1, 0.1)
        Q.keyClicks(e, "gone")
        other = M.newTable("Uo", 1, 1)
        activate(other)
        Q.qWait(50)
        check("another tab is chosen: the text is kept", described(t)[0][0] == "gone" and field_of(t) is None, described(t))
        activate(t)
        e = double_click(t, 1, 0.1)
        Q.keyClicks(e, "closing")
        t.confirmClose(False)
        t.close()
        Q.qWait(100)
        check("the table is closed while a name is edited", M.table("Ug") is None)
        call("undo"); Q.qWait(30)
        check("the program goes on", M.table("Uo") is not None)

    @case
    def renamed_in_header():
        t = named("Un", ("x", "", A), ("old", "", B), ("f", "", C))
        select(t, (3, 1, 3, 3))
        set_formula(t, 3, 'col("old")*2')
        check("the formula works", cells(t)[2] == ["20", "40", "60"], cells(t))
        l = M.plot(t, "old", 1).activeLayer()
        activate(t); Q.qWait(30)
        e = double_click(t, 2, 0.1)
        Q.keyClicks(e, "new")
        Q.keyClick(e, KEY.Key_Return)
        Q.qWait(50)
        check("the formula has the new name", t.column(2).formula(0) == 'col("new")*2', t.column(2).formula(0))
        check("the curve has the new name", l.curve("Un_new") is not None and l.curve("Un_old") is None)
        t.setCell(2, 1, 77)
        Q.qWait(50)
        check("the curve still follows the column", l.curve(0).y(0) == 77, l.curve(0).y(0))
        call("undo"); call("undo"); Q.qWait(50)
        check("Undo: the old name in the curve and the formula", l.curve("Un_old") is not None and t.column(2).formula(0) == 'col("old")*2', t.column(2).formula(0))

    @case
    def undo_and_redo_with_a_formula():
        # the formulas follow the name of a column: this was a command of its own, also in the middle of
        # Undo and Redo, and the next Redo crashed the program
        t = named("Uf", ("a", "", A), ("f", "", B), ("g", "", C))
        other = named("Uf2", ("a", "", A))
        set_formula(t, 2, 'col("a")*2')
        set_formula(t, 3, 'tablecol("Uf2","a")+tablecol("Uf","a")')
        activate(t)
        look = lambda: (t.colName(1), t.column(0).unit(), t.column(0).comment(), t.column(1).formula(0), t.column(2).formula(0))
        states = [look()]
        for step in (lambda: t.column(0).setUnit("s"), lambda: t.column(0).setComment("c"), lambda: t.column(0).setName("time"), lambda: t.column(0).setName("t2")):
            step(); Q.qWait(10)
            states.append(look())
        check("the formulas follow the name", states[-1] == ("t2", "s", "c", 'col("t2")*2', 'tablecol("Uf2","a")+tablecol("Uf","t2")'), states[-1])
        for walk in range(3):
            back, again = [], []
            for k in range(4):
                call("undo"); Q.qWait(10)
                back.append(look())
            for k in range(4):
                call("redo"); Q.qWait(10)
                again.append(look())
            check("Undo step by step, round %d" % walk, back == states[-2::-1], back)
            check("Redo step by step, round %d" % walk, again == states[1:], again)

    @case
    def histogram():
        t = named("Uh", ("a", "", A), ("speed", "m/s", B))
        l = M.plot(t, "speed", 9).activeLayer()
        check("the values and their unit are on the X axis", l.axisTitle(2) == "speed (m/s)" and "speed" not in l.axisTitle(0), (l.axisTitle(0), l.axisTitle(2)))

    @case
    def legend_of_another_graph():
        t = named("Ul1", ("a", "", A), ("b", "", B))
        l = M.plot(t, "b", 1).activeLayer()
        l.setLegend("first\n\nUl1_b")

        def legend():
            """The lines of the legend as they are in the project file."""
            f = tmpfile("legend.sciprj")
            M.app.rootFolder().save(f)
            return [x for x in open(f, encoding="utf-8").read().split("\n") if x.startswith("<legend>") and "\tfirst" in x][0].split("</legend>")[0].split("\t")[-3:]
        u = named("Ul2", ("c", "", C))
        u.column(0).setName("d")
        check("a renamed column leaves other legends alone", legend() == ["first", "", "Ul1_b"], legend())
        t.column(1).setName("e")
        check("an empty line of the legend stays", legend() == ["first", "", "Ul1_e"], legend())

    @case
    def multi_column_description():
        t = named("Um", ("a", "s", A), ("b", "m", B), ("c", "m", C))
        t.column(0).setComment("c1")
        t.column(2).setComment("c3")
        role = lambda: [str(t.column(k).plotDesignation()).split(".")[-1] for k in range(t.numCols())]
        select(t, (1, 1))
        page(t)
        Q.qWait(30)
        lbl = field(t, "column_label")
        name_e, unit_e, role_b, comm_b, apply_b = (
            field(t, "name_edit"), field(t, "unit_edit"), field(t, "role_box"),
            field(t, "comment_box"), field(t, "button_set_description"))
        check("single column indicator and Apply disabled until edited",
              lbl.text() == "Column 1" and name_e.isEnabled() and not apply_b.isEnabled(),
              (lbl.text(), name_e.isEnabled(), apply_b.isEnabled()))
        unit_e.setFocus()
        unit_e.selectAll()
        Q.keyClicks(unit_e, "ms")
        check("Apply enabled when unit edited", apply_b.isEnabled())
        Q.keyClick(unit_e, KEY.Key_Return)
        Q.qWait(30)
        check("Enter in unit field applies and disables Apply",
              described(t)[0] == ("a", "ms", "c1") and not apply_b.isEnabled(),
              (described(t)[0], apply_b.isEnabled()))

        # Select columns 1 and 2 (different units, roles, comments)
        select(t, (1, 1, 2, 3))
        Q.qWait(30)
        check("multi-column mode disables name and marks mixed fields",
              lbl.text() == "2 columns selected" and not name_e.isEnabled()
              and unit_e.text() == "" and unit_e.placeholderText() == "(varies)"
              and role_b.currentIndex() == -1 and comm_b.toPlainText() == ""
              and not apply_b.isEnabled(),
              (lbl.text(), name_e.isEnabled(), unit_e.text(), unit_e.placeholderText(),
               role_b.currentIndex(), apply_b.isEnabled()))

        was_desc, was_role = described(t), role()
        unit_e.setText("km")
        check("Apply enabled for multi-column unit edit", apply_b.isEnabled())
        apply_b.click()
        Q.qWait(30)
        check("unit applied to both selected columns, names/comments/roles preserved",
              described(t) == [("a", "km", "c1"), ("b", "km", ""), ("c", "m", "c3")]
              and role() == was_role and not apply_b.isEnabled(),
              (described(t), role(), apply_b.isEnabled()))
        call("undo"); Q.qWait(30)
        check("Undo reverts both columns in one step", described(t) == was_desc, described(t))
        call("redo"); Q.qWait(30)
        check("Redo restores both columns", [d[1] for d in described(t)] == ["km", "km", "m"], described(t))

        # Select columns 2 and 3 (both Y) and change role together
        select(t, (2, 1, 3, 3))
        Q.qWait(30)
        check("shared role shown for multi-column selection", role_b.currentIndex() == 1, role_b.currentIndex())
        role_b.setCurrentIndex(2)  # Z
        apply_b.click()
        Q.qWait(30)
        check("role applied to all selected columns", role() == ["X", "Z", "Z"], role())
        call("undo"); Q.qWait(30)
        check("Undo reverts multi-column role in one step", role() == ["X", "Y", "Y"], role())

        # Unapplied multi-column comment edit is kept when switching selection
        select(t, (1, 1, 2, 3))
        Q.qWait(30)
        comm_b.setPlainText("shared")
        select(t, (3, 1))
        Q.qWait(30)
        check("typed multi-column comment kept on selection change",
              [d[2] for d in described(t)] == ["shared", "shared", "c3"], described(t))


start(tests)

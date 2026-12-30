"""Plot details (Line + Symbol tabs always available for XY curves, Plot type switching)
and Origin-like curve selection highlighting on the graph canvas, plus a random-walk monkey test."""
import math, os, random, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

INT = lambda v: QtCore.Q_ARG(int, v)
SEED = os.environ.get("SCIDAVIS_WALK_SEED")
STEPS = int(os.environ.get("SCIDAVIS_WALK_STEPS", "90"))


def make_table(name, n=25):
    t = M.newTable(name, 4, n)
    t.setNumRows(n)
    t.setNumCols(4)
    for r in range(n):
        x = r * 0.4
        t.setCell(1, r + 1, x)
        t.setCell(2, r + 1, math.exp(-0.2 * x) * math.cos(2.0 * x))
        t.setCell(3, r + 1, math.exp(-0.2 * x))
        t.setCell(4, r + 1, -math.exp(-0.2 * x))
    return t


def find_plot_dialog():
    dlgs = [w for w in W.QApplication.topLevelWidgets()
            if w.isVisible() and w.metaObject().className() == "PlotDialog"]
    return dlgs[-1] if dlgs else None


def plot_type_combo(d):
    for lbl in d.findChildren(W.QLabel):
        if lbl.text() == "Plot type":
            return lbl.parentWidget().findChild(W.QComboBox)
    return None


def connect_combo(d):
    for lbl in d.findChildren(W.QLabel):
        if lbl.text() == "Connect":
            return lbl.parentWidget().findChild(W.QComboBox)
    return None


def symbol_style_combo(d):
    tabs = d.findChild(W.QTabWidget)
    for i in range(tabs.count()):
        if tabs.tabText(i) == "Symbol":
            page = tabs.widget(i)
            for lbl in page.findChildren(W.QLabel):
                if lbl.text() == "Style":
                    return lbl.parentWidget().findChild(W.QComboBox)
    return None


def tab_names(d):
    tabs = d.findChild(W.QTabWidget)
    return [tabs.tabText(i) for i in range(tabs.count())]


def canvas_of(ml):
    # QwtPlotCanvas inside MultiLayer -> Graph -> Plot
    for w in ml.findChildren(W.QWidget):
        if "Canvas" in w.metaObject().className() and w.isVisible():
            return w
    return None


def count_highlight_pixels(img):
    """Count pixels matching the Origin-style selection blue accent (30, 136, 229)."""
    cnt = 0
    w, h = img.width(), img.height()
    for y in range(h):
        for x in range(w):
            c = img.pixelColor(x, y)
            if abs(c.red() - 30) <= 10 and abs(c.green() - 136) <= 10 and abs(c.blue() - 229) <= 10:
                cnt += 1
    return cnt


def canvas_point(layer, canvas, x_val, y_val):
    """Approximate canvas pixel position of (x_val, y_val) on the active layer."""
    x0, x1 = layer.axisScale(2) if hasattr(layer, "axisScale") else (0.0, 10.0)
    # Use plot axis limits via Qwt or fallback to canvas center proportions
    return QtCore.QPoint(canvas.width() // 2, canvas.height() // 2)


def tests():
    @case
    def small_offset_of_a_curve():
        """The Y offset 3e-7 is shown as it is, and another setting of the page does not make a zero of it."""
        ml = M.plot(make_table("Off"), ("2",), 0)
        ml.show()
        activate(ml)
        layer = ml.activeLayer()
        layer.setCurveYOffset(0, 3e-7)
        call("showPlotDialog", INT(1))
        Q.qWait(60)
        d = find_plot_dialog()
        box = d.findChild(W.QDoubleSpinBox, "boxYOffset")
        for tabs in d.findChildren(W.QTabWidget):
            for i in range(tabs.count()):
                if tabs.widget(i).isAncestorOf(box):
                    tabs.setCurrentIndex(i)
                    page = tabs.widget(i)
        Q.qWait(20)
        check("the offset in the dialog", abs(box.value() - 3e-7) < 1e-18 and float(box.text()) == 3e-7, box.text())
        other = page.findChildren(W.QSpinBox)[0]
        other.setValue(other.value() + 1)
        Q.qWait(20)
        check("the offset after another setting", abs(layer.curveYOffset(0) - 3e-7) < 1e-18, layer.curveYOffset(0))
        d.close()
        ml.confirmClose(False); ml.close()

    @case
    def scatter_has_line_tab_and_switches():
        t = make_table("Ps")
        ml = M.plot(t, ("2", "3"), 1)  # Scatter
        ml.show()
        activate(ml)
        Q.qWait(80)
        layer = ml.activeLayer()
        # Curve 0 and 1 start as Scatter; make curve 1 Line so we test switching between Scatter and Line
        call("showPlotDialog", INT(1))
        Q.qWait(80)
        d = find_plot_dialog()
        check("PlotDialog opens for scatter curve", d is not None)
        names = tab_names(d)
        check("Scatter curve shows BOTH Line and Symbol tabs",
              "Axes" in names and "Line" in names and "Symbol" in names, names)
        bpt = plot_type_combo(d)
        check("Plot type combo populated and set to Scatter",
              bpt is not None and bpt.count() == 3 and bpt.currentIndex() == 1,
              (bpt.count() if bpt else None, bpt.currentText() if bpt else None))

        # Turn on line directly from the Line tab (Scatter -> Line + Symbol)
        tabs = d.findChild(W.QTabWidget)
        tabs.setCurrentIndex(names.index("Line"))
        conn = connect_combo(d)
        check("Scatter starts with Connect = No line (0)", conn.currentIndex() == 0, conn.currentIndex())
        conn.setCurrentIndex(1)  # Lines
        conn.activated.emit(1)
        Q.qWait(50)
        check("Enabling line on Line tab updates Plot type to Line + Symbol",
              bpt.currentIndex() == 2, (bpt.currentIndex(), bpt.currentText()))

        # Turn off symbol directly on Symbol tab (-> Line)
        tabs.setCurrentIndex(names.index("Symbol"))
        sym = symbol_style_combo(d)
        sym.setCurrentIndex(0)  # No symbol
        sym.activated.emit(0)
        Q.qWait(50)
        check("Choosing No symbol updates Plot type to Line",
              bpt.currentIndex() == 0, (bpt.currentIndex(), bpt.currentText()))

        # Switch via Plot type combo: Line -> Scatter -> Line + Symbol -> Line
        for idx, want_conn_zero, want_sym_zero in ((1, True, False), (2, False, False), (0, False, True)):
            bpt.setCurrentIndex(idx)
            Q.qWait(50)
            check("Plot type combo index %d keeps both Line and Symbol tabs" % idx,
                  "Line" in tab_names(d) and "Symbol" in tab_names(d), tab_names(d))
            check("Plot type combo index %d sets connect & symbol properly" % idx,
                  (connect_combo(d).currentIndex() == 0) == want_conn_zero
                  and (symbol_style_combo(d).currentIndex() == 0) == want_sym_zero,
                  (connect_combo(d).currentIndex(), symbol_style_combo(d).currentIndex()))

        # Switch between Curve 0 (Line) and Curve 1 (Scatter) in the tree: Plot type always updates, never empty
        tree = d.findChild(W.QTreeWidget)
        layer_item = tree.topLevelItem(0).child(0)
        tree.setCurrentItem(layer_item.child(1))
        Q.qWait(50)
        check("Switching to Curve 1 updates Plot type to Scatter (not empty)",
              bpt.count() == 3 and bpt.currentIndex() == 1, (bpt.count(), bpt.currentIndex()))
        tree.setCurrentItem(layer_item.child(0))
        Q.qWait(50)
        check("Switching back to Curve 0 updates Plot type to Line",
              bpt.count() == 3 and bpt.currentIndex() == 0, (bpt.count(), bpt.currentIndex()))
        d.close()
        Q.qWait(50)

    @case
    def curve_highlight_and_export():
        t = make_table("Ph", n=15)
        ml = M.plot(t, ("2", "3"), 1)  # Scatter
        ml.show()
        ml.resize(520, 420)
        activate(ml)
        Q.qWait(100)
        cv = canvas_of(ml)
        check("graph canvas found", cv is not None)
        img_plain = cv.grab().toImage()
        plain_hl = count_highlight_pixels(img_plain)
        check("no highlight markers initially", plain_hl == 0, plain_hl)

        # Open PlotDialog on curve 1 -> curve is highlighted on canvas!
        call("showPlotDialog", INT(1))
        Q.qWait(80)
        d = find_plot_dialog()
        img_dlg = cv.grab().toImage()
        dlg_hl = count_highlight_pixels(img_dlg)
        check("PlotDialog highlights active curve on the canvas", dlg_hl > 20, dlg_hl)

        # Export PNG while highlighted -> highlight markers MUST NOT appear in exported image!
        png = tmpfile("highlighted_export.png")
        ml.activeLayer().exportImage(png)
        img_exp = QtGui.QImage(png)
        exp_hl = count_highlight_pixels(img_exp)
        check("exported image has NO highlight markers", exp_hl == 0, exp_hl)

        # Close PlotDialog -> highlight clears!
        d.close()
        Q.qWait(80)
        img_after = cv.grab().toImage()
        after_hl = count_highlight_pixels(img_after)
        check("closing PlotDialog clears curve highlight", after_hl == 0, after_hl)

        # Click directly on a curve point (skip top-left legend box; convert device -> logical px)
        dpr = img_after.devicePixelRatio() or 1.0
        click_pos = None
        y_start = int(img_after.height() * 0.45)
        for y in range(y_start, img_after.height() - 15, 2):
            for x in range(15, img_after.width() - 15, 2):
                c = img_after.pixelColor(x, y)
                if (c.red() < 80 and c.green() < 80 and c.blue() < 80) or (c.red() > 180 and c.green() < 60 and c.blue() < 60):
                    click_pos = QtCore.QPoint(int(round(x / dpr)), int(round(y / dpr)))
                    break
            if click_pos:
                break
        check("found a plotted curve pixel to click", click_pos is not None)
        if click_pos:
            Q.mouseClick(cv, BTN.LeftButton, pos=click_pos)
            Q.qWait(80)
            clicked_hl = count_highlight_pixels(cv.grab().toImage())
            check("single left-click on curve highlights its points", clicked_hl > 20, clicked_hl)

            # Find an empty white pixel far from curves and legend and click to deselect
            empty_pos = None
            margin = int(round(12 * dpr))
            for y in range(y_start, img_after.height() - margin - 5, max(8, int(8 * dpr))):
                for x in range(margin + 5, img_after.width() - margin - 5, max(8, int(8 * dpr))):
                    ok = True
                    for dy in (-margin, 0, margin):
                        for dx in (-margin, 0, margin):
                            c = img_after.pixelColor(x + dx, y + dy)
                            if c.red() < 245 or c.green() < 245 or c.blue() < 245:
                                ok = False
                                break
                        if not ok:
                            break
                    if ok:
                        empty_pos = QtCore.QPoint(int(round(x / dpr)), int(round(y / dpr)))
                        break
                if empty_pos:
                    break
            if empty_pos:
                Q.mouseClick(cv, BTN.LeftButton, pos=empty_pos)
                Q.qWait(80)
                cleared_hl = count_highlight_pixels(cv.grab().toImage())
                check("clicking empty canvas clears curve highlight", cleared_hl == 0, cleared_hl)

    @case
    def highlight_all_points_and_tracker_repaint():
        t = M.newTable("P30", 2, 30)
        t.setNumRows(30)
        t.setNumCols(2)
        for r in range(30):
            t.setCell(1, r + 1, r + 1)
            t.setCell(2, r + 1, (r + 1) ** 2)
        ml = M.plot(t, "2", 1)
        g = ml.activeLayer()
        g.setAntialiasing(True)
        g.setCanvasBackground(QtGui.QColor("#eef5fc"))
        M.app.raise_()
        M.app.activateWindow()
        ml.show()
        ml.resize(760, 560)
        activate(ml)
        Q.qWait(150)
        cv = canvas_of(ml)
        check("P30 canvas found", cv is not None)
        scr = QtGui.QGuiApplication.primaryScreen()

        def grab_screen():
            p = cv.mapToGlobal(QtCore.QPoint(0, 0))
            return scr.grabWindow(0, p.x(), p.y(), cv.width(), cv.height()).toImage()

        im1 = cv.grab().toImage()
        dpr = im1.devicePixelRatio() or 1.0
        dots = []
        for y in range(int(im1.height() * 0.25), im1.height() - 15, 2):
            for x in range(15, im1.width() - 15, 2):
                c = im1.pixelColor(x, y)
                if c.red() < 40 and c.green() < 40 and c.blue() < 40:
                    if not any(abs(x - dx) < 12 * dpr and abs(y - dy) < 12 * dpr for dx, dy in dots):
                        dots.append((x, y))
        check("found plotted dots for 30-pt curve", len(dots) >= 20, len(dots))

        # 1) Highlight curve via PlotDialog -> EVERY plotted dot (not 28 of 30) must have blue marker
        call("showPlotDialog", INT(1))
        Q.qWait(80)
        d = find_plot_dialog()
        im_hl = cv.grab().toImage()
        unhighlighted = 0
        for dx, dy in dots:
            has_blue = False
            for yy in range(max(0, dy - 8), min(im_hl.height(), dy + 9)):
                for xx in range(max(0, dx - 8), min(im_hl.width(), dx + 9)):
                    c = im_hl.pixelColor(xx, yy)
                    if abs(c.red() - 30) <= 15 and abs(c.green() - 136) <= 15 and abs(c.blue() - 229) <= 15:
                        has_blue = True
                        break
                if has_blue:
                    break
            if not has_blue:
                unhighlighted += 1
        check("all visible dots on 30-pt curve are highlighted (0 skipped)", unhighlighted == 0, unhighlighted)
        if d:
            d.close()
            Q.qWait(60)

        # 2) DataPickerTool tracker sweep with Antialiasing=True must NOT chop/erase any dots
        im_before = grab_screen()
        call("showCursor")
        Q.qWait(80)
        sample_dots = dots[3:min(18, len(dots))]
        for dx, dy in reversed(sample_dots):
            lx, ly = int(round(dx / dpr)), int(round(dy / dpr))
            for off in (12, 6, 0):
                QtGui.QCursor.setPos(cv.mapToGlobal(QtCore.QPoint(lx - 15, ly + off)))
                Q.qWait(14)
        QtGui.QCursor.setPos(cv.mapToGlobal(QtCore.QPoint(35, cv.height() - 25)))
        Q.qWait(80)
        im_after = grab_screen()
        damaged = 0
        for dx, dy in sample_dots:
            b = sum(1 for yy in range(dy - 6, dy + 7) for xx in range(dx - 6, dx + 7)
                    if im_before.pixelColor(xx, yy).red() < 50)
            a = sum(1 for yy in range(dy - 6, dy + 7) for xx in range(dx - 6, dx + 7)
                    if im_after.pixelColor(xx, yy).red() < 50)
            if a < b:
                damaged += 1
        check("DataPickerTool tracker sweep leaves 0 dots damaged/erased", damaged == 0, damaged)

        # 3) Click a point so the red crosshair + yellow circle appear, then press Esc -> must clear immediately
        def count_red_crosshair(img):
            # Crosshair lines are 1px wide; probe every single y/x (step=1) along 12 columns & 12 rows
            # so odd pixel coordinates are never skipped on any DPI/window size.
            w, h = img.width(), img.height()
            xs = [20 + (w - 40) * i // 11 for i in range(12)]
            ys = [20 + (h - 40) * i // 11 for i in range(12)]
            cnt = 0
            for x in xs:
                for y in range(20, h - 20):
                    c = img.pixelColor(x, y)
                    if c.red() > 200 and c.green() < 60 and c.blue() < 60:
                        cnt += 1
            for y in ys:
                for x in range(20, w - 20):
                    c = img.pixelColor(x, y)
                    if c.red() > 200 and c.green() < 60 and c.blue() < 60:
                        cnt += 1
            return cnt

        dx0, dy0 = dots[len(dots) // 2]
        Q.mouseClick(cv, BTN.LeftButton, pos=QtCore.QPoint(int(round(dx0 / dpr)), int(round(dy0 / dpr))))
        Q.qWait(60)
        red_shown = count_red_crosshair(cv.grab().toImage())
        check("DataPickerTool shows red crosshair when point clicked", red_shown >= 12, red_shown)
        Q.keyClick(cv, QtCore.Qt.Key.Key_Escape)
        Q.qWait(80)
        red_after_esc = count_red_crosshair(cv.grab().toImage())
        check("Esc exits DataPickerTool and immediately clears crosshair without extra click",
              red_after_esc == 0, red_after_esc)

        # 4) Clicking curve highlights it; activating Data Reader clears highlight;
        #    triggering the already-active Data Reader action toggles it OFF back to Pointer.
        Q.mouseClick(cv, BTN.LeftButton, pos=QtCore.QPoint(int(round(dx0 / dpr)), int(round(dy0 / dpr))))
        Q.qWait(60)
        check("curve highlighted before activating tool", count_highlight_pixels(cv.grab().toImage()) > 20)
        data_reader_act = next(
            (a for a in M.app.findChildren(QtGui.QAction)
             if a.isCheckable() and "Data Reader" in a.text().replace("&", "")),
            None,
        )
        pointer_act = next(
            (a for a in M.app.findChildren(QtGui.QAction)
             if a.isCheckable() and "Disable tools" in a.text().replace("&", "")),
            None,
        )
        check("found Data Reader and Pointer actions", data_reader_act is not None and pointer_act is not None)
        if data_reader_act and pointer_act:
            data_reader_act.trigger()
            Q.qWait(60)
            check("activating Data Reader clears blue curve highlight",
                  count_highlight_pixels(cv.grab().toImage()) == 0)
            Q.mouseClick(cv, BTN.LeftButton, pos=QtCore.QPoint(int(round(dx0 / dpr)), int(round(dy0 / dpr))))
            Q.qWait(60)
            red_before_toggle = count_red_crosshair(cv.grab().toImage())
            check("crosshair shown before toggling tool off", red_before_toggle >= 12, red_before_toggle)
            data_reader_act.trigger()
            Q.qWait(60)
            red_after_toggle = count_red_crosshair(cv.grab().toImage())
            check("re-triggering already-active tool toggles it OFF to Pointer and clears crosshair",
                  pointer_act.isChecked() and red_after_toggle == 0,
                  (pointer_act.isChecked(), red_after_toggle))

    @case
    def origin_ux_polish():
        """Line-segment picking, Esc/Enter/Legend/multi-layer highlight cleanup,
        Shift+Arrow move + single Undo, Delete remove + single Undo, Symbol live preview,
        and PlotPropertyPanel All properties curve targeting."""
        def call_confirm(name, answer=0):
            asked = []
            def reply():
                m = W.QApplication.activeModalWidget()
                if isinstance(m, W.QMessageBox):
                    asked.append(m.text())
                    m.buttons()[answer].click()
            tm = QtCore.QTimer()
            tm.timeout.connect(reply)
            tm.start(40)
            call(name)
            tm.stop()
            return asked

        # 1) Line-segment clicking (midpoint between 2 distant vertices) + Esc + Enter + Legend click
        t2 = M.newTable("Seg", 2, 2)
        t2.setNumRows(2)
        t2.setNumCols(2)
        t2.setCell(1, 1, 0.0); t2.setCell(2, 1, 0.0)
        t2.setCell(1, 2, 10.0); t2.setCell(2, 2, 10.0)
        ml = M.plot(t2, "2", 0)  # Line only, 2 endpoints far apart
        g = ml.activeLayer()
        g.enableAutoscaling(False)
        g.setScale(2, 0, 10)
        g.setScale(0, 0, 10)
        g.replot()
        ml.show()
        ml.resize(620, 460)
        activate(ml)
        Q.qWait(100)
        cv = g.canvas()
        mid = QtCore.QPoint(cv.width() // 2, cv.height() // 2)  # (5, 5) — >150px from both vertices!
        Q.mouseClick(cv, BTN.LeftButton, pos=mid)
        Q.qWait(60)
        check("clicking midpoint of a 2-point line segment highlights the curve",
              count_highlight_pixels(cv.grab().toImage()) > 10)

        # Enter opens PlotDialog for the highlighted curve
        Q.keyClick(cv, QtCore.Qt.Key.Key_Return)
        Q.qWait(80)
        d = find_plot_dialog()
        check("Enter on highlighted curve opens PlotDialog with Line/Symbol tabs",
              d is not None and "Line" in tab_names(d) and "Symbol" in tab_names(d),
              tab_names(d) if d else None)
        if d:
            d.close()
            Q.qWait(50)

        # Esc clears curve highlight
        Q.mouseClick(cv, BTN.LeftButton, pos=mid)
        Q.qWait(60)
        check("curve re-highlighted before Esc", count_highlight_pixels(cv.grab().toImage()) > 10)
        Q.keyClick(cv, QtCore.Qt.Key.Key_Escape)
        Q.qWait(60)
        check("Esc clears curve highlight", count_highlight_pixels(cv.grab().toImage()) == 0)

        # Clicking Legend clears curve highlight (no simultaneous legend + blue squares)
        Q.mouseClick(cv, BTN.LeftButton, pos=mid)
        Q.qWait(60)
        # Legend is in the top-left of the canvas; find a dark pixel in top-left quadrant
        img_leg = cv.grab().toImage()
        dpr = img_leg.devicePixelRatio() or 1.0
        leg_pos = None
        for y in range(6, img_leg.height() // 3, 2):
            for x in range(6, img_leg.width() // 2, 2):
                c = img_leg.pixelColor(x, y)
                if c.red() < 80 and c.green() < 80 and c.blue() < 80:
                    leg_pos = QtCore.QPoint(int(round(x / dpr)), int(round(y / dpr)))
                    break
            if leg_pos:
                break
        if leg_pos:
            Q.mouseClick(cv, BTN.LeftButton, pos=leg_pos)
            Q.qWait(60)
            check("clicking legend clears curve highlight",
                  count_highlight_pixels(cv.grab().toImage()) == 0)

        # Multi-layer: switching active layer clears highlight on sibling layer
        Q.mouseClick(cv, BTN.LeftButton, pos=mid)
        Q.qWait(60)
        check("layer 1 highlighted before switching layer",
              count_highlight_pixels(cv.grab().toImage()) > 10)
        g2 = ml.addLayer()
        ml.setActiveLayer(g2)
        Q.qWait(60)
        check("switching to layer 2 clears highlight on layer 1",
              count_highlight_pixels(cv.grab().toImage()) == 0)

        # 2) Move with Shift+Right / Ctrl+Shift+Up + single Undo macro + Remove with Delete + single Undo
        tm = M.newTable("Mv", 2, 5)
        tm.setNumRows(5)
        tm.setNumCols(2)
        for i in range(5):
            tm.setCell(1, i + 1, float(i + 1) * 2.0)
            tm.setCell(2, i + 1, float(i + 1) * 2.0)
        ml2 = M.plot(tm, "2", 1)
        gm = ml2.activeLayer()
        gm.enableAutoscaling(False)
        gm.setScale(2, 0, 12)
        gm.setScale(0, 0, 12)
        gm.replot()
        ml2.show()
        ml2.resize(620, 460)
        activate(ml2)
        Q.qWait(100)
        cvm = gm.canvas()
        r = cvm.contentsRect()
        pt3 = QtCore.QPoint(r.left() + round(6.0 / 12.0 * (r.width() - 1)),
                            r.top() + round((1.0 - 6.0 / 12.0) * (r.height() - 1)))
        orig_x, orig_y = tm.cell(1, 3), tm.cell(2, 3)

        call_confirm("movePoints", 0)
        Q.qWait(60)
        # Click 7px off-center (tests new 10px tolerance!)
        Q.mouseClick(cvm, BTN.LeftButton, pos=pt3 + QtCore.QPoint(7, 0))
        Q.qWait(40)
        Q.keyClick(cvm, QtCore.Qt.Key.Key_Right, QtCore.Qt.KeyboardModifier.ShiftModifier)
        Q.qWait(40)
        Q.keyClick(cvm, QtCore.Qt.Key.Key_Up,
                   QtCore.Qt.KeyboardModifier.ShiftModifier | QtCore.Qt.KeyboardModifier.ControlModifier)
        Q.qWait(40)
        moved_x, moved_y = tm.cell(1, 3), tm.cell(2, 3)
        check("Shift+Right & Ctrl+Shift+Up nudge selected point (with 10px grab radius)",
              moved_x > orig_x + 0.01 and moved_y > orig_y + 0.005,
              (orig_x, orig_y, moved_x, moved_y))
        Q.keyClick(cvm, QtCore.Qt.Key.Key_Escape)
        Q.qWait(40)

        # Single Undo on the last nudge step reverts BOTH X and Y together (verify undo macro!)
        # First do a single diagonal drag so BOTH x and y change in one macro, then 1 Undo!
        activate(ml2)
        Q.qWait(40)
        call_confirm("movePoints", 0)
        Q.qWait(40)
        pt2 = QtCore.QPoint(r.left() + round(4.0 / 12.0 * (r.width() - 1)),
                            r.top() + round((1.0 - 4.0 / 12.0) * (r.height() - 1)))
        ox2, oy2 = tm.cell(1, 2), tm.cell(2, 2)
        Q.mousePress(cvm, BTN.LeftButton, QtCore.Qt.KeyboardModifier.NoModifier, pt2)
        ev = QtGui.QMouseEvent(QtCore.QEvent.Type.MouseMove, QtCore.QPointF(pt2 + QtCore.QPoint(25, -25)),
                               QtCore.QPointF(cvm.mapToGlobal(pt2 + QtCore.QPoint(25, -25))),
                               QtCore.Qt.MouseButton.NoButton, BTN.LeftButton,
                               QtCore.Qt.KeyboardModifier.NoModifier)
        W.QApplication.sendEvent(cvm, ev)
        Q.mouseRelease(cvm, BTN.LeftButton, QtCore.Qt.KeyboardModifier.NoModifier, pt2 + QtCore.QPoint(25, -25))
        Q.qWait(40)
        check("diagonal drag changed both X and Y",
              abs(tm.cell(1, 2) - ox2) > 0.1 and abs(tm.cell(2, 2) - oy2) > 0.1,
              (tm.cell(1, 2), tm.cell(2, 2)))
        Q.keyClick(cvm, QtCore.Qt.Key.Key_Escape)
        Q.qWait(30)
        activate(tm)
        Q.qWait(40)
        call("undo")
        Q.qWait(40)
        check("single Undo after Move reverts BOTH X and Y",
              abs(tm.cell(1, 2) - ox2) < 1e-6 and abs(tm.cell(2, 2) - oy2) < 1e-6,
              (tm.cell(1, 2), tm.cell(2, 2), ox2, oy2))

        # Remove via Delete key + single Undo restores value
        activate(ml2)
        Q.qWait(40)
        call_confirm("removePoints", 0)
        Q.qWait(40)
        pt4 = QtCore.QPoint(r.left() + round(8.0 / 12.0 * (r.width() - 1)),
                            r.top() + round((1.0 - 8.0 / 12.0) * (r.height() - 1)))
        ox4 = tm.cell(2, 4)
        Q.mouseClick(cvm, BTN.LeftButton, pos=pt4)
        Q.qWait(40)
        Q.keyClick(cvm, QtCore.Qt.Key.Key_Delete)
        Q.qWait(50)
        check("Delete key in Remove mode invalidates selected point", tm.column(1).isInvalid(3))
        Q.keyClick(cvm, QtCore.Qt.Key.Key_Escape)
        Q.qWait(30)
        activate(tm)
        Q.qWait(40)
        call("undo")
        Q.qWait(40)
        check("single Undo after Remove restores valid cell and exact value",
              not tm.column(1).isInvalid(3) and abs(tm.cell(2, 4) - ox4) < 1e-6,
              (tm.column(1).isInvalid(3), tm.cell(2, 4), ox4))

        # 3) Symbol tab live preview (size change updates canvas immediately without clicking Apply)
        activate(ml2)
        Q.qWait(60)
        call("showPlotDialog", INT(1))
        Q.qWait(80)
        d = find_plot_dialog()
        check("PlotDialog opened for live preview check", d is not None)
        if d:
            tabs = d.findChild(W.QTabWidget)
            tabs.setCurrentIndex(tab_names(d).index("Symbol"))
            Q.qWait(30)
            def dark_cnt(im):
                return sum(1 for y in range(15, im.height() - 15, 2)
                           for x in range(15, im.width() - 15, 2)
                           if im.pixelColor(x, y).red() < 60 and im.pixelColor(x, y).green() < 60 and im.pixelColor(x, y).blue() < 60)
            before_px = dark_cnt(cvm.grab().toImage())
            sym_page = tabs.currentWidget()
            size_spin = sym_page.findChildren(W.QSpinBox)[0]
            size_spin.setValue(9)
            Q.qWait(60)
            after_px = dark_cnt(cvm.grab().toImage())
            check("Symbol size change live-previews on canvas without clicking Apply",
                  after_px > before_px + 20, (before_px, after_px))
            d.close()
            Q.qWait(40)

        # 4) PlotPropertyPanel 'All properties...' opens PlotDialog directly on the selected curve
        t3 = make_table("Pp", n=10)
        ml3 = M.plot(t3, ("2", "3"), 1)
        ml3.show()
        activate(ml3)
        Q.qWait(80)
        call("showPropertyPanel", QtCore.Q_ARG(bool, True))
        Q.qWait(80)
        panel = M.app.findChild(W.QWidget, "PlotPropertyPanel")
        check("PlotPropertyPanel visible", panel is not None and panel.isVisible())
        if panel:
            curve_cb = panel.findChild(W.QComboBox, "curve")
            curve_cb.setCurrentIndex(1)
            curve_cb.activated.emit(1)
            Q.qWait(50)
            all_btn = [b for b in panel.findChildren(W.QPushButton) if "All properties" in b.text()][0]
            all_btn.click()
            Q.qWait(80)
            d = find_plot_dialog()
            tree = d.findChild(W.QTreeWidget) if d else None
            cur_it = tree.currentItem() if tree else None
            check("PlotPropertyPanel 'All properties...' opens PlotDialog on selected curve",
                  d is not None and cur_it is not None and cur_it.type() == 1002
                  and "3(Y)" in cur_it.text(0),
                  cur_it.text(0) if cur_it else None)
            if d:
                d.close()
                Q.qWait(40)
            call("showPropertyPanel", QtCore.Q_ARG(bool, False))
            Q.qWait(40)

    @case
    def monkey_walk():
        """Random walk over PlotDialog, curve types, Line/Symbol tabs, canvas clicks,
        PlotPropertyPanel, and adding/removing curves."""
        seeds = [int(SEED)] if SEED else (1, 2, 3)
        for seed in seeds:
            rnd = random.Random(seed)
            t = make_table("Pm%d" % seed, n=20)
            # Put a NaN in one cell to stress-test CurveHighlightItem::draw
            t.column(1).setInvalid(5, True)
            ml = M.plot(t, ("2", "3", "4"), rnd.choice((0, 1, 2)))
            ml.show()
            ml.resize(480, 360)
            activate(ml)
            Q.qWait(50)
            cv = canvas_of(ml)
            log = []
            bad = []
            d = None
            for step in range(STEPS):
                layer = ml.activeLayer()
                ncurves = layer.numCurves()
                actions = ["click_canvas", "open_or_close_dlg", "grab_canvas", "export_check"]
                if d and d.isVisible():
                    actions += ["tree_pick", "plot_type", "edit_line", "edit_symbol", "toggle_more", "apply_dlg"]
                if ncurves > 1:
                    actions.append("remove_curve")
                if ncurves < 3:
                    actions.append("add_curve")
                act = rnd.choice(actions)
                log.append("%d:%s(n=%d)" % (step, act, ncurves))
                try:
                    if act == "click_canvas" and cv:
                        px = rnd.randrange(10, max(11, cv.width() - 10))
                        py = rnd.randrange(10, max(11, cv.height() - 10))
                        Q.mouseClick(cv, BTN.LeftButton, pos=QtCore.QPoint(px, py))
                    elif act == "open_or_close_dlg":
                        if d and d.isVisible():
                            d.close()
                            d = None
                        else:
                            activate(ml)
                            if ncurves > 0 and rnd.random() < 0.7:
                                call("showPlotDialog", INT(rnd.randrange(1, 20)))
                            else:
                                call("showGeneralPlotDialog")
                            Q.qWait(20)
                            d = find_plot_dialog()
                    elif act == "tree_pick" and d and d.isVisible():
                        tree = d.findChild(W.QTreeWidget)
                        top = tree.topLevelItem(0)
                        li = top.child(0) if top and top.childCount() else None
                        choices = [top] if top else []
                        if li:
                            choices.append(li)
                            for k in range(li.childCount()):
                                choices.append(li.child(k))
                        if choices:
                            pick = rnd.choice(choices)
                            tree.setCurrentItem(pick)
                            Q.qWait(10)
                            if pick.type() == 1002:  # PlotCurveTreeItem
                                bpt = plot_type_combo(d)
                                tn = tab_names(d)
                                if not bpt or bpt.count() == 0:
                                    bad.append("step %d: empty Plot type combo" % step)
                                if "Line" not in tn or "Symbol" not in tn:
                                    bad.append("step %d: missing Line/Symbol tabs: %s" % (step, tn))
                    elif act == "plot_type" and d and d.isVisible():
                        bpt = plot_type_combo(d)
                        if bpt and bpt.isVisible() and bpt.count() == 3:
                            idx = rnd.randrange(3)
                            bpt.setCurrentIndex(idx)
                            Q.qWait(10)
                            tn = tab_names(d)
                            if "Line" not in tn or "Symbol" not in tn:
                                bad.append("step %d: after plot_type=%d tabs=%s" % (step, idx, tn))
                    elif act == "edit_line" and d and d.isVisible():
                        tabs = d.findChild(W.QTabWidget)
                        tn = tab_names(d)
                        if "Line" in tn:
                            tabs.setCurrentIndex(tn.index("Line"))
                            conn = connect_combo(d)
                            if conn and conn.count() > 0:
                                v = rnd.randrange(conn.count())
                                conn.setCurrentIndex(v)
                                conn.activated.emit(v)
                    elif act == "edit_symbol" and d and d.isVisible():
                        tabs = d.findChild(W.QTabWidget)
                        tn = tab_names(d)
                        if "Symbol" in tn:
                            tabs.setCurrentIndex(tn.index("Symbol"))
                            sym = symbol_style_combo(d)
                            if sym and sym.count() > 0:
                                v = rnd.randrange(sym.count())
                                sym.setCurrentIndex(v)
                                sym.activated.emit(v)
                    elif act == "toggle_more" and d and d.isVisible():
                        for b in d.findChildren(W.QPushButton):
                            if "<<" in b.text() or ">>" in b.text():
                                b.click()
                                break
                    elif act == "apply_dlg" and d and d.isVisible():
                        for b in d.findChildren(W.QPushButton):
                            if b.text().replace("&", "") == "Apply":
                                b.click()
                                break
                    elif act == "remove_curve" and ncurves > 1:
                        layer.removeCurve(rnd.randrange(ncurves))
                    elif act == "add_curve" and ncurves < 3:
                        col_name = "Pm%d_%d" % (seed, rnd.choice((2, 3, 4)))
                        layer.insertCurve(t, col_name, rnd.choice((0, 1, 2)))
                    elif act == "grab_canvas" and cv:
                        cv.grab()
                    elif act == "export_check":
                        png = tmpfile("walk_exp_%d.png" % seed)
                        layer.exportImage(png)
                        if count_highlight_pixels(QtGui.QImage(png)) != 0:
                            bad.append("step %d: highlight leaked into export" % step)
                except Exception as ex:
                    bad.append("step %d (%s): %r" % (step, act, ex))
                Q.qWait(5)
                if bad:
                    break
            if d and d.isVisible():
                d.close()
                Q.qWait(30)
            if cv and not bad:
                rem = count_highlight_pixels(cv.grab().toImage())
                if rem != 0:
                    bad.append("highlight remained after closing dialog: %d px" % rem)
            check("monkey walk seed %d (%d steps)" % (seed, STEPS), not bad,
                  "; ".join(bad) + " | last: " + ", ".join(log[-8:]))


start(tests, lang="en")

"""Tests for Graph wheel zoom & middle-button pan, scale-axis wheel zoom,
right-click curve segment hit-testing, Esc/Delete canvas & plot-tool polish,
TranslateCurve single-step Undo, Table Ctrl+D Fill Down & Ctrl+Wheel zoom & live status stats,
expanded PlotPropertyPanel (Plot type, Symbol fill, Grid X/Y, Legend),
and a seeded randomized monkey stress test."""
import math, os, random, re, sys
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from context_menu import *

BOOL = lambda v: QtCore.Q_ARG(bool, v)
SEED = int(os.environ.get("SCIDAVIS_POLISH_SEED", "20261229"))


def canvas_of(ml):
    for w in ml.findChildren(W.QWidget):
        if "Canvas" in w.metaObject().className() and w.isVisible():
            return w
    return None


def scales_of(ml):
    """Return dict mapping axis index (0=yLeft, 1=yRight, 2=xBottom, 3=xTop) -> QwtScaleWidget."""
    out = {}
    widgets = [w for w in ml.findChildren(W.QWidget) if w.metaObject().className() == "QwtScaleWidget" and w.isVisible()]
    if not widgets:
        return out
    cv = canvas_of(ml)
    if not cv:
        return out
    cr = QtCore.QRect(cv.mapTo(ml, QtCore.QPoint(0, 0)), cv.size())
    for s in widgets:
        sr = QtCore.QRect(s.mapTo(ml, QtCore.QPoint(0, 0)), s.size())
        cx, cy = sr.center().x(), sr.center().y()
        if sr.width() > sr.height():
            out[2 if cy >= cr.center().y() else 3] = s
        else:
            out[0 if cx <= cr.center().x() else 1] = s
    return out


def axis_bounds(layer, axis):
    """Read (lo, hi) for Qwt axis (0=yLeft, 1=yRight, 2=xBottom, 3=xTop) from layer.saveToString()."""
    for line in layer.saveToString().splitlines():
        if line.startswith("scale\t"):
            parts = line.split("\t")
            if len(parts) >= 4 and int(parts[1]) == axis:
                return float(parts[2]), float(parts[3])
    return None, None


def send_wheel(widget, pos, delta_y, mod=Qt.KeyboardModifier.NoModifier):
    p = QtCore.QPointF(pos)
    gp = QtCore.QPointF(widget.mapToGlobal(pos))
    ev = QtGui.QWheelEvent(
        p, gp, QtCore.QPoint(), QtCore.QPoint(0, delta_y),
        Qt.MouseButton.NoButton, mod, Qt.ScrollPhase.NoScrollPhase, False
    )
    W.QApplication.sendEvent(widget, ev)
    Q.qWait(30)


def send_move(w, pos, btns):
    ev = QtGui.QMouseEvent(
        QtCore.QEvent.Type.MouseMove, QtCore.QPointF(pos),
        QtCore.QPointF(w.mapToGlobal(pos)), Qt.MouseButton.NoButton,
        btns, Qt.KeyboardModifier.NoModifier
    )
    W.QApplication.sendEvent(w, ev)
    Q.qWait(20)


def status_label():
    # First QLabel in statusBar (d_status_info)
    sb = M.app.statusBar()
    for lbl in sb.findChildren(W.QLabel):
        if lbl.objectName() != "selectionInfo":
            return lbl
    return None


def selection_info_label():
    return M.app.findChild(W.QLabel, "selectionInfo")


def pointer_action():
    for a in M.app.findChildren(QtGui.QAction):
        if "Disable" in a.text().replace("&", "") and "Tool" in a.text().replace("&", ""):
            return a
    return None


def active_plot_tools(ml):
    return [o for o in ml.findChildren(QtCore.QObject)
            if o.metaObject().className() in (
                "DataPickerTool", "ScreenPickerTool", "RangeSelectorTool",
                "TranslateCurveTool", "MultiPeakFitTool", "LineProfileTool", "InsetTool")]


def make_xy(name, n=11):
    t = M.newTable(name, 2, n)
    t.setNumRows(n)
    t.setNumCols(2)
    for i in range(n):
        t.setCell(1, i + 1, float(i))
        t.setCell(2, i + 1, float(i * 2 + 1))
    return t


def tests():
    @case
    def graph_wheel_zoom_linear_log_and_scales():
        t = make_xy("WZoom", 11)
        ml = M.plot(t, "2", 0)  # Line
        ml.show()
        activate(ml)
        Q.qWait(80)
        layer = ml.activeLayer()
        layer.setScale(2, 0.0, 10.0)
        layer.setScale(0, 0.0, 25.0)
        Q.qWait(60)
        cv = canvas_of(ml)
        check("canvas found", cv is not None)

        x0, x1 = axis_bounds(layer, 2)
        y0, y1 = axis_bounds(layer, 0)
        center = QtCore.QPoint(cv.width() // 2, cv.height() // 2)
        send_wheel(cv, center, 120)
        nx0, nx1 = axis_bounds(layer, 2)
        ny0, ny1 = axis_bounds(layer, 0)
        check("wheel up zooms IN both X and Y",
              (nx1 - nx0) < (x1 - x0) and (ny1 - ny0) < (y1 - y0),
              ((x0, x1), (nx0, nx1), (y0, y1), (ny0, ny1)))
        # Center stays anchored
        check("wheel zoom keeps cursor center anchored",
              abs((nx0 + nx1) * 0.5 - (x0 + x1) * 0.5) < 0.25
              and abs((ny0 + ny1) * 0.5 - (y0 + y1) * 0.5) < 0.5,
              ((nx0, nx1), (ny0, ny1)))

        send_wheel(cv, center, -120)
        bx0, bx1 = axis_bounds(layer, 2)
        by0, by1 = axis_bounds(layer, 0)
        check("wheel down zooms OUT back toward original span",
              abs((bx1 - bx0) - (x1 - x0)) < 1e-3 and abs((by1 - by0) - (y1 - y0)) < 1e-3,
              ((bx0, bx1), (by0, by1)))

        # Scale-only wheel zoom: X axis scale zooms ONLY X; Y axis scale zooms ONLY Y
        sc = scales_of(ml)
        check("found bottom and left scale widgets", 2 in sc and 0 in sc, list(sc.keys()))
        if 2 in sc and 0 in sc:
            sx0, sx1 = axis_bounds(layer, 2)
            sy0, sy1 = axis_bounds(layer, 0)
            send_wheel(sc[2], QtCore.QPoint(sc[2].width() // 2, sc[2].height() // 2), 120)
            ax0, ax1 = axis_bounds(layer, 2)
            ay0, ay1 = axis_bounds(layer, 0)
            check("wheel on bottom scale zooms X only",
                  (ax1 - ax0) < (sx1 - sx0) and abs(ay0 - sy0) < 1e-9 and abs(ay1 - sy1) < 1e-9,
                  ((ax0, ax1), (ay0, ay1), (sy0, sy1)))

            send_wheel(sc[0], QtCore.QPoint(sc[0].width() // 2, sc[0].height() // 2), 120)
            bx0, bx1 = axis_bounds(layer, 2)
            by0, by1 = axis_bounds(layer, 0)
            check("wheel on left scale zooms Y only",
                  (by1 - by0) < (ay1 - ay0) and abs(bx0 - ax0) < 1e-9 and abs(bx1 - ax1) < 1e-9,
                  ((bx0, bx1), (by0, by1), (ax0, ax1)))

        # Logarithmic Y axis wheel zoom
        layer.setScale(0, 1.0, 1000.0, 0.0, 5, 5, 1)  # Log10
        Q.qWait(50)
        ly0, ly1 = axis_bounds(layer, 0)
        send_wheel(cv, center, 120)
        nly0, nly1 = axis_bounds(layer, 0)
        check("log Y wheel zoom keeps strictly positive bounds and shrinks log span",
              nly0 > 0 and nly1 > nly0 and (math.log10(nly1) - math.log10(nly0)) < (math.log10(ly1) - math.log10(ly0)),
              ((ly0, ly1), (nly0, nly1)))

        ml.confirmClose(False)
        ml.close()
        t.confirmClose(False)
        t.close()

    @case
    def graph_middle_pan_and_autoscale():
        t = make_xy("MPan", 11)
        ml = M.plot(t, "2", 0)
        ml.show()
        activate(ml)
        Q.qWait(80)
        layer = ml.activeLayer()
        layer.setScale(2, 0.0, 10.0)
        layer.setScale(0, 0.0, 20.0)
        Q.qWait(60)
        cv = canvas_of(ml)

        x0, x1 = axis_bounds(layer, 2)
        y0, y1 = axis_bounds(layer, 0)
        p0 = QtCore.QPoint(cv.width() // 2, cv.height() // 2)
        p1 = QtCore.QPoint(p0.x() + 50, p0.y() + 40)

        Q.mousePress(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, p0)
        send_move(cv, p1, Qt.MouseButton.MiddleButton)
        Q.mouseRelease(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, p1)
        Q.qWait(40)

        px0, px1 = axis_bounds(layer, 2)
        py0, py1 = axis_bounds(layer, 0)
        check("middle-drag right shifts X bounds left (preserves span)",
              px0 < x0 and abs((px1 - px0) - (x1 - x0)) < 1e-3,
              ((x0, x1), (px0, px1)))
        check("middle-drag down shifts Y bounds up (preserves span)",
              py0 > y0 and abs((py1 - py0) - (y1 - y0)) < 1e-3,
              ((y0, y1), (py0, py1)))

        # Log-axis pan preserves positive bounds and multiplicative ratio
        layer.setScale(0, 1.0, 1000.0, 0.0, 5, 5, 1)
        Q.qWait(40)
        ly0, ly1 = axis_bounds(layer, 0)
        Q.mousePress(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, p0)
        send_move(cv, QtCore.QPoint(p0.x(), p0.y() + 30), Qt.MouseButton.MiddleButton)
        Q.mouseRelease(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(p0.x(), p0.y() + 30))
        Q.qWait(40)
        nly0, nly1 = axis_bounds(layer, 0)
        check("middle-drag on log Y stays positive and shifts upward",
              nly0 > ly0 and nly1 > ly1 and abs(math.log10(nly1 / nly0) - math.log10(ly1 / ly0)) < 0.05,
              ((ly0, ly1), (nly0, nly1)))

        # Middle double-click resets autoscale
        layer.setScale(2, 3.0, 4.0)
        layer.setScale(0, 5.0, 6.0, 0.0, 5, 5, 0)
        Q.qWait(40)
        Q.mouseDClick(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, p0)
        Q.qWait(60)
        rx0, rx1 = axis_bounds(layer, 2)
        ry0, ry1 = axis_bounds(layer, 0)
        check("middle double-click autoscales to full data",
              rx0 <= 0.0 and rx1 >= 10.0 and ry0 <= 1.0 and ry1 >= 21.0,
              ((rx0, rx1), (ry0, ry1)))

        ml.confirmClose(False)
        ml.close()
        t.confirmClose(False)
        t.close()

    @case
    def right_click_segment_delete_and_escape_modes():
        # Sparse 2-point line from (0, 0) to (10, 10) -> midpoint (5, 5) is far from vertices
        t = M.newTable("SegT", 2, 2)
        t.setNumRows(2)
        t.setNumCols(2)
        t.setCell(1, 1, 0.0); t.setCell(2, 1, 0.0)
        t.setCell(1, 2, 10.0); t.setCell(2, 2, 10.0)
        ml = M.plot(t, "2", 0)  # Line
        ml.show()
        activate(ml)
        Q.qWait(80)
        layer = ml.activeLayer()
        layer.setScale(2, 0.0, 10.0)
        layer.setScale(0, 0.0, 10.0)
        Q.qWait(60)
        cv = canvas_of(ml)
        mid = QtCore.QPoint(cv.width() // 2, cv.height() // 2)

        # Right-click on the line segment midpoint opens the CURVE context menu (not generic graph menu)
        seen = []
        def grab_menu():
            m = W.QApplication.activePopupWidget()
            if isinstance(m, W.QMenu):
                seen[:] = [a.text().replace("&", "") for a in m.actions() if a.text()]
                m.close()
        timer = QtCore.QTimer()
        timer.timeout.connect(grab_menu)
        timer.start(30)
        ev = QtGui.QContextMenuEvent(QtGui.QContextMenuEvent.Reason.Mouse, mid, cv.mapToGlobal(mid))
        W.QApplication.sendEvent(layer, QtGui.QContextMenuEvent(
            QtGui.QContextMenuEvent.Reason.Mouse, cv.mapTo(layer, mid), cv.mapToGlobal(mid)))
        Q.qWait(120)
        timer.stop()
        check("right-click on sparse line midpoint opens curve menu",
              "Delete" in seen and ("Plot Details..." in seen or "Worksheet" in seen),
              seen)

        # Highlight curve by clicking segment midpoint, then press Delete -> removes curve
        Q.mouseClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, mid)
        Q.qWait(50)
        check("curve exists before Delete", layer.numCurves() == 1)
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Delete)
        Q.qWait(60)
        check("Delete removes highlighted curve on canvas", layer.numCurves() == 0, layer.numCurves())

        # Esc cancels drawLine and zoomIn modes cleanly
        call("drawLine")
        Q.qWait(40)
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Escape)
        Q.qWait(60)
        pa = pointer_action()
        check("Esc exits drawLine mode and restores Pointer",
              pa is None or pa.isChecked())

        call("zoomIn")
        Q.qWait(40)
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Escape)
        Q.qWait(60)
        check("Esc exits zoomIn mode and restores Pointer",
              pa is None or pa.isChecked())

        ml.confirmClose(False)
        ml.close()
        t.confirmClose(False)
        t.close()

    @case
    def plot_tools_escape_and_translate_undo():
        t = make_xy("ToolsT", 10)
        ml = M.plot(t, "2", 0)
        ml.show()
        activate(ml)
        Q.qWait(80)
        layer = ml.activeLayer()
        layer.setScale(2, 0.0, 10.0)
        layer.setScale(0, 0.0, 22.0)
        Q.qWait(60)
        cv = canvas_of(ml)
        pa = pointer_action()
        st = status_label()

        # 1) ScreenPickerTool Esc
        call("showScreenReader")
        Q.qWait(40)
        check("ScreenPickerTool active", any(o.metaObject().className() == "ScreenPickerTool" for o in active_plot_tools(ml)))
        Q.mouseClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(cv.width() // 2, cv.height() // 2))
        Q.qWait(40)
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Escape)
        Q.qWait(80)
        check("Esc exits ScreenPickerTool", not active_plot_tools(ml), active_plot_tools(ml))
        check("Esc clears status text and restores Pointer",
              (st is None or st.text() == "") and (pa is None or pa.isChecked()),
              st.text() if st else None)

        # 2) RangeSelectorTool Esc
        call("showRangeSelectors")
        Q.qWait(40)
        check("RangeSelectorTool active", any(o.metaObject().className() == "RangeSelectorTool" for o in active_plot_tools(ml)))
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Escape)
        Q.qWait(80)
        check("Esc exits RangeSelectorTool", not active_plot_tools(ml), active_plot_tools(ml))

        # 3) TranslateCurveTool Esc in Phase 1 (DataPickerTool sub-tool)
        call("translateCurveVert")
        Q.qWait(40)
        check("TranslateCurveTool active (DataPickerTool sub-tool)",
              any(o.metaObject().className() in ("TranslateCurveTool", "DataPickerTool") for o in active_plot_tools(ml)))
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Escape)
        Q.qWait(80)
        check("Esc exits TranslateCurveTool in Phase 1", not active_plot_tools(ml), active_plot_tools(ml))

        # 3b) TranslateCurveTool Esc in Phase 2 (ScreenPickerTool sub-tool)
        orig_y = [t.cell(2, r + 1) for r in range(10)]
        px_x = int(cv.width() * 0.5)
        px_y = int(cv.height() * (1.0 - 11.0 / 22.0))
        call("translateCurveVert")
        Q.qWait(40)
        Q.mouseClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(px_x, px_y))
        Q.qWait(30)
        Q.mouseDClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(px_x, px_y))
        Q.qWait(50)
        check("TranslateCurveTool entered Phase 2 (ScreenPickerTool)",
              any(o.metaObject().className() == "ScreenPickerTool" for o in active_plot_tools(ml)))
        cv.setFocus()
        Q.keyClick(cv, Qt.Key.Key_Escape)
        Q.qWait(80)
        check("Esc exits TranslateCurveTool in Phase 2 without changing data",
              not active_plot_tools(ml) and [t.cell(2, r + 1) for r in range(10)] == orig_y,
              active_plot_tools(ml))

        # 4) TranslateCurveTool actual translation + SINGLE-STEP UNDO
        call("translateCurveVert")
        Q.qWait(40)
        # Click on curve point (x=5, y=11 -> mid canvas) then double-click to confirm point,
        # then move up and double-click destination.
        dst_y = int(cv.height() * (1.0 - 16.0 / 22.0))
        Q.mouseClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(px_x, px_y))
        Q.qWait(30)
        Q.mouseDClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(px_x, px_y))
        Q.qWait(50)
        Q.mouseClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(px_x, dst_y))
        Q.qWait(30)
        Q.mouseDClick(cv, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QtCore.QPoint(px_x, dst_y))
        Q.qWait(80)
        moved_y = [t.cell(2, r + 1) for r in range(10)]
        delta = moved_y[0] - orig_y[0]
        check("TranslateCurveTool shifted all 10 points by ~+5",
              delta > 2.0 and all(abs((moved_y[i] - orig_y[i]) - delta) < 1e-6 for i in range(10)),
              (orig_y[:3], moved_y[:3]))
        check("TranslateCurveTool cleans up tool and status after completion",
              not active_plot_tools(ml), active_plot_tools(ml))

        # Activate table and trigger ONE Undo -> ALL 10 points must revert at once!
        activate(t)
        Q.qWait(50)
        call("undo")
        Q.qWait(80)
        undone_y = [t.cell(2, r + 1) for r in range(10)]
        check("SINGLE Undo reverts ALL 10 translated points",
              all(abs(undone_y[i] - orig_y[i]) < 1e-6 for i in range(10)),
              (orig_y[:4], undone_y[:4]))

        ml.confirmClose(False)
        ml.close()
        t.confirmClose(False)
        t.close()

    @case
    def table_ctrl_d_fill_down_ctrl_wheel_and_live_stats():
        t = M.newTable("TabUX", 2, 6)
        t.setNumRows(6)
        t.setNumCols(2)
        t.column(1).setColumnMode("Text")
        t.setCell(1, 1, 42.5)
        t.setText(2, 1, "hello")
        t.show()
        activate(t)
        Q.qWait(80)
        tv = t.findChildren(W.QTableView)[0]
        sm = tv.selectionModel()
        mod = tv.model()

        # Select rows 0..4 in both columns (numeric & text) and press Ctrl+D
        sel = QtCore.QItemSelection(mod.index(0, 0), mod.index(4, 1))
        sm.select(sel, QtCore.QItemSelectionModel.SelectionFlag.ClearAndSelect)
        tv.setFocus()
        Q.qWait(40)
        Q.keyClick(tv, Qt.Key.Key_D, Qt.KeyboardModifier.ControlModifier)
        Q.qWait(150)  # allow 80ms selectionInfo timer to fire

        vals = [t.cell(1, r + 1) for r in range(5)]
        txts = [t.text(2, r + 1) for r in range(5)]
        check("Ctrl+D fills numeric values down rows 1..4",
              all(abs(v - 42.5) < 1e-9 for v in vals), vals)
        check("Ctrl+D fills text values down rows 1..4",
              txts == ["hello"] * 5, txts)
        check("row 5 outside selection untouched",
              t.text(1, 6) == "" and t.text(2, 6) == "")

        # Live selection statistics updated immediately via dataChanged
        sinfo = selection_info_label()
        check("live selectionInfo updates after Ctrl+D",
              sinfo is not None and sinfo.isVisible() and "n = 5" in sinfo.text() and "mean = 42.5" in sinfo.text(),
              sinfo.text() if sinfo else None)

        # Single Undo reverts entire Fill Down
        call("undo")
        Q.qWait(120)
        check("single Undo reverts entire Ctrl+D fill down",
              t.text(1, 2) == "" and t.text(1, 5) == "" and t.text(2, 2) == "" and t.text(2, 5) == ""
              and abs(t.cell(1, 1) - 42.5) < 1e-9 and t.text(2, 1) == "hello",
              ([t.text(1, r + 1) for r in range(5)], [t.text(2, r + 1) for r in range(5)]))

        # Single-cell Ctrl+D copies from row above
        sm.select(QtCore.QItemSelection(mod.index(1, 0), mod.index(1, 0)),
                  QtCore.QItemSelectionModel.SelectionFlag.ClearAndSelect)
        tv.setCurrentIndex(mod.index(1, 0))
        tv.setFocus()
        Q.qWait(30)
        Q.keyClick(tv, Qt.Key.Key_D, Qt.KeyboardModifier.ControlModifier)
        Q.qWait(50)
        check("single-cell Ctrl+D copies cell directly above",
              abs(t.cell(1, 2) - 42.5) < 1e-9, t.text(1, 2))

        # Ctrl+Wheel font zoom on TableViewWidget
        base_pt = tv.font().pointSize()
        vp = tv.viewport()
        pt = QtCore.QPoint(vp.width() // 2, vp.height() // 2)
        send_wheel(vp, pt, 120, Qt.KeyboardModifier.ControlModifier)
        send_wheel(vp, pt, 120, Qt.KeyboardModifier.ControlModifier)
        bigger_pt = tv.font().pointSize()
        check("Ctrl+Wheel up increases table font size",
              bigger_pt > base_pt, (base_pt, bigger_pt))

        send_wheel(vp, pt, -120, Qt.KeyboardModifier.ControlModifier)
        send_wheel(vp, pt, -120, Qt.KeyboardModifier.ControlModifier)
        back_pt = tv.font().pointSize()
        check("Ctrl+Wheel down restores table font size",
              back_pt == base_pt, (base_pt, back_pt))

        # Clamp check: zoom way down and way up
        for _ in range(40):
            send_wheel(vp, pt, -120, Qt.KeyboardModifier.ControlModifier)
        check("table font zoom clamped >= 6 pt", tv.font().pointSize() >= 6, tv.font().pointSize())
        for _ in range(50):
            send_wheel(vp, pt, 120, Qt.KeyboardModifier.ControlModifier)
        check("table font zoom clamped <= 36 pt", tv.font().pointSize() <= 36, tv.font().pointSize())

        t.confirmClose(False)
        t.close()

    @case
    def plot_property_panel_expanded():
        t = make_xy("PanelT", 10)
        ml = M.plot(t, "2", 0)  # Line
        ml.show()
        activate(ml)
        Q.qWait(80)
        call("showPropertyPanel", BOOL(True))
        Q.qWait(150)

        p = M.app.findChild(W.QWidget, "PlotPropertyPanel")
        f = lambda cls, n: p.findChild(cls, n)
        pt = f(W.QComboBox, "plotType")
        sf = f(W.QCheckBox, "symbolFill")
        sfc = f(W.QToolButton, "symbolFillColor")
        gx = f(W.QCheckBox, "gridX")
        gy = f(W.QCheckBox, "gridY")
        lg = f(W.QCheckBox, "showLegend")

        check("all expanded PlotPropertyPanel widgets exist",
              all(w is not None for w in (pt, sf, sfc, gx, gy, lg)))

        layer = ml.activeLayer()
        ls = f(W.QComboBox, "lineStyle")
        sym = f(W.QComboBox, "symbol")

        def saved_curve_type():
            for line in layer.saveToString().splitlines():
                if line.startswith("curve\t"):
                    parts = line.split("\t")
                    if len(parts) >= 4:
                        return int(parts[3])
            return -1

        # Switch plot types via plotType combo
        def pick_type(label):
            for i in range(pt.count()):
                if pt.itemText(i) == label:
                    pt.setCurrentIndex(i)
                    pt.activated.emit(i)
                    Q.qWait(50)
                    return True
            return False

        check("switch Line -> Scatter via panel",
              pick_type("Scatter") and saved_curve_type() == 1 and ls.currentIndex() == 0 and sym.currentIndex() > 0,
              (saved_curve_type(), ls.currentIndex(), sym.currentIndex()))
        check("switch Scatter -> Line + Symbol via panel",
              pick_type("Line + Symbol") and saved_curve_type() == 2 and ls.currentIndex() > 0 and sym.currentIndex() > 0,
              (saved_curve_type(), ls.currentIndex(), sym.currentIndex()))
        check("switch Line + Symbol -> Spline via panel",
              pick_type("Spline") and saved_curve_type() == 7, saved_curve_type())
        check("switch Spline -> Vertical Bars via panel",
              pick_type("Vertical Bars") and saved_curve_type() == 3, saved_curve_type())
        check("switch Vertical Bars -> Line via panel",
              pick_type("Line") and saved_curve_type() == 0, saved_curve_type())

        # Symbol fill toggle
        pick_type("Line + Symbol")
        sf.setChecked(False)
        Q.qWait(40)
        check("unchecking symbolFill disables fill color button and sets NoBrush",
              not sfc.isEnabled() and layer.curve(0).symbol().brush().style() == Qt.BrushStyle.NoBrush)
        sf.setChecked(True)
        Q.qWait(40)
        check("checking symbolFill enables fill color button and sets SolidPattern",
              sfc.isEnabled() and layer.curve(0).symbol().brush().style() == Qt.BrushStyle.SolidPattern)

        # Grid X / Y toggles
        def grid_xy():
            for line in layer.saveToString().splitlines():
                if line.startswith("grid\t"):
                    parts = line.split("\t")
                    if len(parts) >= 4:
                        return int(parts[1]) != 0, int(parts[3]) != 0
            return False, False

        gx.setChecked(True)
        gy.setChecked(True)
        Q.qWait(40)
        check("Grid X/Y enabled via panel", grid_xy() == (True, True), grid_xy())
        gx.setChecked(False)
        gy.setChecked(False)
        Q.qWait(40)
        check("Grid X/Y disabled via panel", grid_xy() == (False, False), grid_xy())

        # Legend toggle
        check("legend initially shown", lg.isChecked() and "<legend>" in layer.saveToString())
        lg.setChecked(False)
        Q.qWait(40)
        check("legend removed via panel", not lg.isChecked() and "<legend>" not in layer.saveToString())
        lg.setChecked(True)
        Q.qWait(40)
        check("legend restored via panel", lg.isChecked() and "<legend>" in layer.saveToString())

        call("showPropertyPanel", BOOL(False))
        ml.confirmClose(False)
        ml.close()
        t.confirmClose(False)
        t.close()

    @case
    def monkey_ui_polish():
        rng = random.Random(SEED)
        t = make_xy("MonkeyT", 20)
        ml = M.plot(t, "2", 2)  # Line + Symbol
        ml.show()
        activate(ml)
        Q.qWait(80)
        call("showPropertyPanel", BOOL(True))
        Q.qWait(100)

        layer = ml.activeLayer()
        cv = canvas_of(ml)
        sc = scales_of(ml)
        p = M.app.findChild(W.QWidget, "PlotPropertyPanel")
        pt = p.findChild(W.QComboBox, "plotType")
        sf = p.findChild(W.QCheckBox, "symbolFill")
        gx = p.findChild(W.QCheckBox, "gridX")
        gy = p.findChild(W.QCheckBox, "gridY")
        lg = p.findChild(W.QCheckBox, "showLegend")

        for step in range(80):
            act = rng.choice([
                "wheel_canvas", "wheel_scale", "pan", "mid_dbl",
                "panel_type", "panel_toggles", "tool_esc", "draw_esc"
            ])
            if act == "wheel_canvas":
                pos = QtCore.QPoint(rng.randint(10, max(11, cv.width() - 10)),
                                    rng.randint(10, max(11, cv.height() - 10)))
                send_wheel(cv, pos, rng.choice([-120, 120]))
            elif act == "wheel_scale" and sc:
                ax = rng.choice(list(sc.keys()))
                sw = sc[ax]
                send_wheel(sw, QtCore.QPoint(sw.width() // 2, sw.height() // 2), rng.choice([-120, 120]))
            elif act == "pan":
                p0 = QtCore.QPoint(cv.width() // 2, cv.height() // 2)
                p1 = QtCore.QPoint(p0.x() + rng.randint(-40, 40), p0.y() + rng.randint(-40, 40))
                Q.mousePress(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, p0)
                send_move(cv, p1, Qt.MouseButton.MiddleButton)
                Q.mouseRelease(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier, p1)
            elif act == "mid_dbl":
                Q.mouseDClick(cv, Qt.MouseButton.MiddleButton, Qt.KeyboardModifier.NoModifier,
                              QtCore.QPoint(cv.width() // 2, cv.height() // 2))
            elif act == "panel_type" and pt and pt.isEnabled():
                idx = rng.randrange(pt.count())
                pt.setCurrentIndex(idx)
                pt.activated.emit(idx)
            elif act == "panel_toggles":
                rng.choice([sf, gx, gy, lg]).toggle()
            elif act == "tool_esc":
                call(rng.choice(["showScreenReader", "showRangeSelectors", "showCursor", "translateCurveVert"]))
                Q.qWait(15)
                cv.setFocus()
                Q.keyClick(cv, Qt.Key.Key_Escape)
            elif act == "draw_esc":
                call(rng.choice(["drawLine", "zoomIn"]))
                Q.qWait(15)
                cv.setFocus()
                Q.keyClick(cv, Qt.Key.Key_Escape)
            Q.qWait(10)

            x0, x1 = axis_bounds(layer, 2)
            y0, y1 = axis_bounds(layer, 0)
            if not (x0 is not None and math.isfinite(x0) and math.isfinite(x1) and x0 != x1
                    and y0 is not None and math.isfinite(y0) and math.isfinite(y1) and y0 != y1):
                check("monkey step %d valid finite bounds" % step, False, ((x0, x1), (y0, y1)))
                break
        else:
            check("80 randomized graph polish monkey steps stayed finite & crash-free", True)

        # Table monkey steps
        activate(t)
        Q.qWait(50)
        tv = t.findChildren(W.QTableView)[0]
        sm = tv.selectionModel()
        mod = tv.model()
        vp = tv.viewport()
        for _ in range(30):
            op = rng.choice(["fill", "undo", "zoom"])
            if op == "fill":
                r1 = rng.randint(0, 15)
                r2 = rng.randint(r1, 19)
                sm.select(QtCore.QItemSelection(mod.index(r1, 0), mod.index(r2, 1)),
                          QtCore.QItemSelectionModel.SelectionFlag.ClearAndSelect)
                tv.setFocus()
                Q.keyClick(tv, Qt.Key.Key_D, Qt.KeyboardModifier.ControlModifier)
            elif op == "undo":
                call("undo")
            else:
                send_wheel(vp, QtCore.QPoint(vp.width() // 2, vp.height() // 2),
                           rng.choice([-120, 120]), Qt.KeyboardModifier.ControlModifier)
            Q.qWait(10)
        check("30 randomized table monkey steps stayed crash-free", 6 <= tv.font().pointSize() <= 36)

        call("showPropertyPanel", BOOL(False))
        ml.confirmClose(False)
        ml.close()
        t.confirmClose(False)
        t.close()


start(tests, None)

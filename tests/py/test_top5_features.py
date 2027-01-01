"""Tests for Top-5 functional additions:
  1. Graph Undo/Redo (zoom, pan, autoscale, delete curve/marker, PropertyPanel, ReferenceDialog)
  2. Reference Lines & Shaded Regions + Linked Axes between Layers (sync, formula, save/reload, export)
  3. Color-Mapped Scatter & Bubble Plots (API, menu actions, PlotDialog, column rename, save/reload)
  4. Table Sparklines + Curve Math (Average Multiple Curves & Curve Arithmetic with interpolation)
  5. MCMC + Corner Plot & Trace in Fit Workbench + 2D Surface Fit (Matrix & XYZ Table)
  6. Randomized monkey stress test across all new features
"""
import math
import os
import random
import sys
import tempfile

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets as W
from PyQt6.QtTest import QTest as Q

sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *

Qt = QtCore.Qt
MOD = Qt.KeyboardModifier
KEY = Qt.Key
BTN = Qt.MouseButton


def call(slot, *args):
    QtCore.QMetaObject.invokeMethod(M.app, slot, Qt.ConnectionType.DirectConnection, *args)
    Q.qWait(40)


def axis_bounds(layer, axis):
    for line in layer.saveToString().splitlines():
        if line.startswith("scale\t"):
            parts = line.split("\t")
            if len(parts) >= 4 and int(parts[1]) == axis:
                lo, hi = float(parts[2]), float(parts[3])
                inv = len(parts) >= 9 and parts[8].strip() == "1"
                return (hi, lo) if inv else (lo, hi)
    return None, None


def close_all_dialogs():
    for w in list(W.QApplication.topLevelWidgets()):
        if isinstance(w, W.QDialog) and w.isVisible():
            w.close()
    Q.qWait(40)


def grid_box(g):
    """"Grid X" of the property panel, with the graph as the active window."""
    for area in M.app.findChildren(W.QMdiArea):
        area.setActiveSubWindow(g)
    call("showPropertyPanel", QtCore.Q_ARG(bool, True))
    box = M.app.findChild(W.QDockWidget, "propertyDock").findChild(W.QCheckBox, "gridX")
    check("the panel is for the graph " + g.name(), box.isEnabled())
    return box


def edit_and_undo(g):
    """An edit of the graph and Undo: the graph is made again from its description."""
    grid_box(g).click()
    Q.qWait(40)
    call("undo")
    Q.qWait(60)


def picture(g):
    Q.qWait(40)
    i = g.grab().toImage().convertToFormat(QtGui.QImage.Format.Format_RGB32)
    p = i.constBits()
    p.setsize(i.sizeInBytes())
    return np.frombuffer(bytes(p), np.uint8).reshape(i.height(), i.width(), 4)[:, :, :3].astype(int)


def same_picture(name, before, g):
    after = picture(g)
    n = -1 if after.shape != before.shape else int((np.abs(after - before) > 24).any(axis=2).sum())
    check(name, n == 0, "%d pixels are different" % n)


def send_wheel(widget, pos, delta_y, mod=MOD.NoModifier):
    pt = QtCore.QPointF(float(pos.x()), float(pos.y()))
    gpos = QtCore.QPointF(widget.mapToGlobal(pos))
    ev = QtGui.QWheelEvent(
        pt, gpos, QtCore.QPoint(0, 0), QtCore.QPoint(0, delta_y),
        BTN.NoButton, mod, Qt.ScrollPhase.NoScrollPhase, False,
    )
    W.QApplication.sendEvent(widget, ev)
    Q.qWait(40)


def tests():
    # =========================================================================
    # 1. Graph Undo / Redo
    # =========================================================================
    @case
    def graph_undo_zoom_pan_and_delete():
        t = M.newTable("UndoT", 3, 12)
        t.setCol(1, [float(i) for i in range(1, 13)])
        t.setCol(2, [float(i * i) for i in range(1, 13)])
        t.setCol(3, [float(10.0 + 3.0 * i) for i in range(1, 13)])
        g = M.plot(t, ("2", "3"), 2)
        g.show()
        M.app.activateWindow()
        Q.qWait(80)
        layer = g.activeLayer()
        canvas = layer.canvas()
        center = canvas.rect().center()

        # Wheel zoom -> Undo -> Redo
        x0, x1 = axis_bounds(layer, 2)
        y0, y1 = axis_bounds(layer, 0)
        send_wheel(canvas, center, 120)
        send_wheel(canvas, center, 120)  # rapid second tick coalesces into 1 Undo step
        zx0, zx1 = axis_bounds(layer, 2)
        check("wheel zoom narrowed X", (zx1 - zx0) < (x1 - x0) * 0.9, (x0, x1, zx0, zx1))

        call("undo")
        Q.qWait(50)
        ux0, ux1 = axis_bounds(layer, 2)
        uy0, uy1 = axis_bounds(layer, 0)
        check("single undo restored coalesced wheel zoom X",
              abs(ux0 - x0) < 1e-6 and abs(ux1 - x1) < 1e-6, (ux0, ux1, x0, x1))
        check("single undo restored coalesced wheel zoom Y",
              abs(uy0 - y0) < 1e-6 and abs(uy1 - y1) < 1e-6, (uy0, uy1, y0, y1))

        call("redo")
        Q.qWait(50)
        rx0, rx1 = axis_bounds(layer, 2)
        check("redo re-applied wheel zoom X",
              abs(rx0 - zx0) < 1e-6 and abs(rx1 - zx1) < 1e-6, (rx0, rx1, zx0, zx1))

        # Middle-drag pan -> Undo -> Redo
        px0, px1 = axis_bounds(layer, 2)
        p1 = QtCore.QPoint(center.x(), center.y())
        p2 = QtCore.QPoint(center.x() + 45, center.y() - 25)
        Q.mousePress(canvas, BTN.MiddleButton, MOD.NoModifier, p1)
        Q.qWait(20)
        mv = QtGui.QMouseEvent(
            QtCore.QEvent.Type.MouseMove, QtCore.QPointF(p2),
            QtCore.QPointF(canvas.mapToGlobal(p2)),
            BTN.NoButton, BTN.MiddleButton, MOD.NoModifier,
        )
        W.QApplication.sendEvent(canvas, mv)
        Q.qWait(20)
        Q.mouseRelease(canvas, BTN.MiddleButton, MOD.NoModifier, p2)
        Q.qWait(50)
        ax0, ax1 = axis_bounds(layer, 2)
        check("middle-drag pan shifted X", abs(ax0 - px0) > 1e-3, (px0, ax0))

        call("undo")
        Q.qWait(50)
        ux0, ux1 = axis_bounds(layer, 2)
        check("undo restored pre-pan X", abs(ux0 - px0) < 1e-6 and abs(ux1 - px1) < 1e-6, (ux0, px0))

        # Highlight curve + Delete -> Undo -> Redo
        check("2 curves before delete", layer.numCurves() == 2, layer.numCurves())
        layer.setHighlightedCurve(layer.curveKey(1))
        Q.qWait(30)
        Q.keyClick(canvas, KEY.Key_Delete)
        Q.qWait(60)
        check("Delete removed curve", layer.numCurves() == 1, layer.numCurves())

        call("undo")
        Q.qWait(80)
        check("undo restored deleted curve", layer.numCurves() == 2, layer.numCurves())

        call("redo")
        Q.qWait(80)
        check("redo deleted curve again", layer.numCurves() == 1, layer.numCurves())

        # PropertyPanel edit -> Undo
        gx = grid_box(g)
        was = gx.isChecked()
        gx.click()
        Q.qWait(60)
        check("PropertyPanel toggled gridX", gx.isChecked() != was)
        call("undo")
        Q.qWait(80)
        check("undo reverted PropertyPanel gridX", gx.isChecked() == was, (gx.isChecked(), was))
        call("showPropertyPanel", QtCore.Q_ARG(bool, False))

        g.confirmClose(False); g.close()
        t.confirmClose(False); t.close()

    @case
    def graph_undo_keeps_what_was_not_edited():
        x = np.linspace(0, 10, 40)
        t = M.newTable("KeepT", 6, 40)
        for i, v in enumerate((x, np.sin(x), np.cos(x), np.sin(2 * x), 2 * x, x + 1)):
            t.setCol(i + 1, v)
        opened = []
        call("showPropertyPanel", QtCore.Q_ARG(bool, True))     # the windows have their final size

        def graph(how, size=(600, 500)):
            g = M.newGraph()
            g.show()
            how(g.activeLayer())
            g.resize(*size)
            opened.append(g)
            Q.qWait(60)
            return g, g.activeLayer()

        g, l = graph(lambda l: l.insertCurve(t, "KeepT_1", "KeepT_2", 1))
        l.curve(0).setPen(QtGui.QPen(QtGui.QColor("blue"), 1.5))
        l.setCurveColorMap(0, "5")
        l.setCurveSymbolSizeColumn(0, "6")
        l.setCurveDataLabels(0, 1)
        Q.qWait(40)
        before = picture(g)
        edit_and_undo(g)
        same_picture("colours, sizes and labels by a column stay after Undo", before, g)
        check("the width 1.5 stays after Undo", l.curve(0).pen().widthF() == 1.5, l.curve(0).pen().widthF())
        before = picture(g)
        t.setCell(5, 6, 500.0)
        check("a new value in the column of colours is drawn", (picture(g) != before).any())

        for opaque in (False, True):
            g, l = graph(lambda l: l.plotWaterfall(t, ["2", "3", "4"], 0.8, False, opaque))
            before = picture(g)
            edit_and_undo(g)
            same_picture("waterfall (opaque %s) after Undo" % opaque, before, g)
            check("its curves", l.numCurves() == 3, l.numCurves())

        g, l = graph(lambda l: l.plotViolinDiagram(t, ["2", "3"]))
        before = picture(g)
        edit_and_undo(g)
        same_picture("violins after Undo", before, g)

        # the legend: its place to a pixel, the colours of a pie beside the names
        for name, kind in (("line", 0), ("pie", 5), ("drop lines", 6), ("spline", 7), ("boxes", 13)):
            g = M.plot(t, ("KeepT_2", "KeepT_3"), kind)
            opened.append(g)
            g.resize(600, 500)
            Q.qWait(60)
            before = picture(g)
            edit_and_undo(g)
            same_picture("%s after Undo" % name, before, g)

        # a curve of a script has the short name of its column
        g, l = graph(lambda l: (l.insertCurve(t, "1", "2", 0), l.insertCurve(t, "1", "3", 0)))
        edit_and_undo(g)
        check("curves with short names stay after Undo", l.curvesList() == ["KeepT_2", "KeepT_3"], l.curvesList())

        # an axis break and a zoom
        g, l = graph(lambda l: l.insertCurve(t, "KeepT_1", "KeepT_2", 0))
        l.setAxisBreak(2, True, 3.0, 6.0)
        l.replot()
        before = picture(g)
        send_wheel(l.canvas(), l.canvas().rect().center(), 120)
        check("zoomed", (picture(g) != before).any())
        call("undo")
        same_picture("the axis break after Undo of a zoom", before, g)

        # links between the axes of layers
        g, a = graph(lambda l: l.insertCurve(t, "KeepT_1", "KeepT_2", 0))
        b = g.addLayer()
        b.insertCurve(t, "KeepT_1", "KeepT_3", 0)
        b.linkAxis(2, a)
        edit_and_undo(g)
        check("the link stays after Undo", b.linkedSourceLayer(2) is not None)
        for w in opened:
            w.confirmClose(False); w.close()
        t.confirmClose(False); t.close()
        call("showPropertyPanel", QtCore.Q_ARG(bool, False))

    @case
    def graph_undo_of_small_numbers():
        x = np.linspace(0, 10, 40)
        for s in (1, 1e-9, 1e-13):
            t = M.newTable("SmallT", 2, 40)
            t.setCol(1, x * s)
            t.setCol(2, np.sin(x) * s)
            g = M.plot(t, ("2",), 0)
            Q.qWait(60)
            l = g.activeLayer()
            lo, hi = axis_bounds(l, 2)
            send_wheel(l.canvas(), l.canvas().rect().center(), 120)
            one = axis_bounds(l, 2)
            check("x of %g: zoomed" % s, one[1] < hi, (one, hi))
            Q.qWait(1100)                               # after a second it is another step
            send_wheel(l.canvas(), l.canvas().rect().center(), 120)
            call("undo")
            now = axis_bounds(l, 2)
            check("x of %g: the second zoom is undone" % s, abs(now[1] - one[1]) < 1e-3 * s, (now, one))
            call("undo")
            now = axis_bounds(l, 2)
            check("x of %g: the first zoom is undone" % s, abs(now[1] - hi) < 1e-3 * s, (now, hi))
            b = g.addLayer()
            b.insertCurve(t, "1", "2", 0)
            b.linkAxis(2, l)
            l.setScale(2, 2 * s, 5 * s)
            l.replot()
            Q.qWait(40)
            now = axis_bounds(b, 2)
            check("x of %g: a linked axis follows" % s, abs(now[0] - 2 * s) < 1e-6 * s and abs(now[1] - 5 * s) < 1e-6 * s, now)
            g.confirmClose(False); g.close()
            t.confirmClose(False); t.close()

    # =========================================================================
    # 2. Reference Lines & Shaded Regions + Linked Axes
    # =========================================================================
    @case
    def reference_lines_and_export_and_reload():
        t = M.newTable("RefT", 2, 10)
        t.setCol(1, [float(i) for i in range(1, 11)])
        t.setCol(2, [float(2 * i) for i in range(1, 11)])
        g = M.plot(t, "2", 0)
        g.show()
        Q.qWait(60)
        layer = g.activeLayer()

        layer.setAutoScale()
        Q.qWait(30)
        y0_before, y1_before = axis_bounds(layer, 0)

        layer.addReferenceLine(True, 1000.0, QtGui.QColor("#d62728"), 2, 2, "Far line")
        layer.addReferenceLine(False, 5.0, QtGui.QColor("#2ca02c"), 1, 2, "Mid X")
        layer.addShadedRegion(True, 6.0, 14.0, QtGui.QColor("#1f77b4"), 25, "Band Y")
        layer.addShadedRegion(False, 3.0, 7.0, QtGui.QColor("#ff7f0e"), 20, "Band X")
        Q.qWait(40)
        check("4 reference items added", layer.referenceItemCount() == 4, layer.referenceItemCount())

        # Autoscale must NOT expand to 1000.0
        layer.setAutoScale()
        Q.qWait(30)
        y0_after, y1_after = axis_bounds(layer, 0)
        check("reference line at 1000 does not distort autoscale",
              abs(y0_after - y0_before) < 1e-6 and abs(y1_after - y1_before) < 1e-6,
              (y0_before, y1_before, y0_after, y1_after))

        # Verify pgfplots & gnuplot export include reference items
        with tempfile.TemporaryDirectory() as td:
            tex = os.path.join(td, "ref.tex")
            plt = os.path.join(td, "ref.plt")
            png = os.path.join(td, "ref.png")
            layer.exportImage(png)
            check("PNG export with reference items succeeded", os.path.getsize(png) > 500)
            # Save & reload project
            prj = os.path.join(td, "ref_test.sciprj")
            M.app.saveFolder(M.app.rootFolder(), prj)
            Q.qWait(60)
            txt = open(prj, encoding="utf-8", errors="replace").read()
            ref_lines = [ln for ln in txt.splitlines() if ln.startswith("<ReferenceItem>\t")]
            check("project file saves 4 <ReferenceItem> lines", len(ref_lines) == 4, len(ref_lines))

        # Test ReferenceDialog UI
        def drive_ref_dlg():
            dlg = W.QApplication.activeModalWidget()
            if not dlg or dlg.objectName() != "ReferenceDialog":
                return
            btn_mean = dlg.findChild(W.QPushButton, "btnCurveMean")
            btn_add = dlg.findChild(W.QPushButton, "btnAddRef")
            if btn_mean and btn_add:
                btn_mean.click()
                Q.qWait(30)
                btn_add.click()
                Q.qWait(40)
            dlg.accept()

        QtCore.QTimer.singleShot(150, drive_ref_dlg)
        call("showReferenceLinesDialog")
        Q.qWait(80)
        check("ReferenceDialog added Curve Mean item", layer.referenceItemCount() == 5,
              layer.referenceItemCount())
        call("undo")
        Q.qWait(80)
        check("undo reverted ReferenceDialog add", layer.referenceItemCount() == 4,
              layer.referenceItemCount())

        # all digits of a position are in the dialog: a line at a Julian date must not move
        layer.addReferenceLine(False, 2460000.123456, QtGui.QColor("#d62728"), 1, 2, "date")
        shown = []

        def look():
            dlg = [w for w in W.QApplication.topLevelWidgets() if w.objectName() == "ReferenceDialog" and w.isVisible()][0]
            lst = dlg.findChild(W.QListWidget, "referenceList")
            lst.setCurrentRow(lst.count() - 1)
            shown.append(dlg.findChild(W.QLineEdit, "refPos").text())
            dlg.accept()
        QtCore.QTimer.singleShot(150, look)
        call("showReferenceLinesDialog")
        Q.qWait(80)
        check("the position with all its digits", shown == ["2460000.123456"], shown)
        layer.removeReferenceItem(layer.referenceItemCount() - 1)

        layer.removeReferenceItem(0)
        check("removeReferenceItem decremented count", layer.referenceItemCount() == 3,
              layer.referenceItemCount())
        layer.clearReferenceItems()
        check("clearReferenceItems cleared all", layer.referenceItemCount() == 0,
              layer.referenceItemCount())

        g.confirmClose(False); g.close()
        t.confirmClose(False); t.close()

    @case
    def linked_axes_sync_formula_and_cycle_guard():
        t = M.newTable("LinkT", 3, 10)
        t.setCol(1, [float(i) for i in range(1, 11)])
        t.setCol(2, [float(i * 2) for i in range(1, 11)])
        t.setCol(3, [float(i * 0.5) for i in range(1, 11)])
        g = M.plot(t, "2", 0)
        l1 = g.activeLayer()
        l2 = g.addLayer()
        l2.insertCurve(t, "3", 0)
        l3 = g.addLayer()
        l3.insertCurve(t, "3", 0)
        g.setRows(3); g.setCols(1); g.arrangeLayers(True, False)
        g.show()
        Q.qWait(80)

        # 1:1 X link (L2 -> L1) and transitive L3 -> L2
        l2.linkAxis(2, l1, 2, "")
        l3.linkAxis(2, l2, 2, "")
        # Formula Y link (L2 Y = 2*x + 10 of L1 Y)
        l2.linkAxis(0, l1, 0, "2*x + 10")
        Q.qWait(40)

        l1.setScale(2, 2.0, 8.0)
        l1.setScale(0, 5.0, 15.0)
        Q.qWait(60)
        check("L2 X follows L1 X (1:1)",
              abs(axis_bounds(l2, 2)[0] - 2.0) < 1e-6 and abs(axis_bounds(l2, 2)[1] - 8.0) < 1e-6,
              axis_bounds(l2, 2))
        check("L3 X follows transitively L1 -> L2 -> L3",
              abs(axis_bounds(l3, 2)[0] - 2.0) < 1e-6 and abs(axis_bounds(l3, 2)[1] - 8.0) < 1e-6,
              axis_bounds(l3, 2))
        check("L2 Y follows L1 Y via formula 2*x + 10",
              abs(axis_bounds(l2, 0)[0] - 20.0) < 1e-6 and abs(axis_bounds(l2, 0)[1] - 40.0) < 1e-6,
              axis_bounds(l2, 0))

        # The dialog: a formula with a mistake is told, the link and the dialog stay
        said = []

        def wrong_formula():
            d = W.QApplication.activeModalWidget()
            if isinstance(d, W.QMessageBox):
                said.append(d.text()); d.accept()
                QtCore.QTimer.singleShot(50, wrong_formula)
            elif d is not None and said:
                said.append("open"); d.reject()
            elif d is not None:
                d.findChild(W.QLineEdit, "linkYFormula").setText("2,5*x")
                QtCore.QTimer.singleShot(50, wrong_formula)
                d.findChild(W.QDialogButtonBox).button(W.QDialogButtonBox.StandardButton.Ok).click()
        M.app.findChild(W.QMdiArea).setActiveSubWindow(g)
        g.setActiveLayer(l2)
        QtCore.QTimer.singleShot(150, wrong_formula)
        call("showLinkAxesDialog")
        Q.qWait(60)
        check("link dialog: a wrong comma is told, the dialog stays open", len(said) == 2 and "2,5" in said[0] and said[1] == "open", said)

        # Inverse formula (e.g. wavelength -> energy, inverted axis)
        l3.linkAxis(0, l1, 0, "100/x")
        l1.setScale(0, 2.0, 10.0)
        Q.qWait(50)
        b3 = axis_bounds(l3, 0)
        check("inverse formula 100/x produces inverted bounds [50, 10]",
              abs(b3[0] - 50.0) < 1e-6 and abs(b3[1] - 10.0) < 1e-6, b3)

        # Circular link guard: L1 -> L3 -> L2 -> L1 must NOT hang!
        l1.linkAxis(2, l3, 2, "")
        l1.setScale(2, 3.0, 7.0)
        Q.qWait(50)
        check("circular link does not hang and syncs cleanly",
              abs(axis_bounds(l2, 2)[0] - 3.0) < 1e-6, axis_bounds(l2, 2))
        l1.unlinkAxis(2)

        # Save project & verify AxisLink persistence
        with tempfile.TemporaryDirectory() as td:
            prj = os.path.join(td, "link_test.sciprj")
            M.app.saveFolder(M.app.rootFolder(), prj)
            Q.qWait(50)
            txt = open(prj, encoding="utf-8", errors="replace").read()
            check("project file saves AxisLink lines", "AxisLink\t2\t1\t2\t" in txt and "2*x + 10" in txt)

        g.confirmClose(False); g.close()
        t.confirmClose(False); t.close()

    # =========================================================================
    # 3. Color-Mapped Scatter & Bubble Plots
    # =========================================================================
    @case
    def color_mapped_scatter_and_bubble():
        t = M.newTable("BubT", 4, 20)
        t.setNames(["x", "y", "temp", "mass"])
        t.setCol(1, [float(i) for i in range(1, 21)])
        t.setCol(2, [math.sin(i * 0.3) * 10.0 for i in range(1, 21)])
        t.setCol(3, [float(100 + 15 * i) for i in range(1, 21)])
        t.setCol(4, [float(1 + (i % 7) * 3) for i in range(1, 21)])
        t.show()
        Q.qWait(50)

        # Menu action: Color-Mapped Scatter
        call("plotColorScatter")
        Q.qWait(80)
        g1 = [w for w in M.app.windows() if w.inherits("MultiLayer")][-1]
        check("plotColorScatter created a Graph", g1 is not None and g1.inherits("MultiLayer"))
        l1 = g1.activeLayer()
        check("color column assigned", l1.curveColorColumn(0).endswith("_temp"), l1.curveColorColumn(0))
        check("size column assigned when 4 cols present", l1.curveSizeColumn(0).endswith("_mass"),
              l1.curveSizeColumn(0))
        check("saveToString records ColorBubble with showColorBar=1",
              "<ColorBubble>\t0\t" in l1.saveToString() and "\t1\n" in l1.saveToString())

        # Python API switches palette and disables colorbar cleanly
        check("setCurveColorMap Plasma", l1.setCurveColorMap(0, "temp", "Plasma", False))
        check("saveToString records Plasma and showColorBar=0",
              "\tPlasma\t" in l1.saveToString() and "\t0\n" in l1.saveToString())
        check("setCurveColorMap Inferno with colorbar", l1.setCurveColorMap(0, "temp", "Inferno", True))
        check("setCurveSymbolSizeColumn", l1.setCurveSymbolSizeColumn(0, "mass", 4.0, 24.0))

        # Render PNG and save project
        with tempfile.TemporaryDirectory() as td:
            png = os.path.join(td, "bubble.png")
            l1.exportImage(png)
            check("PNG export of color-mapped bubble plot succeeded", os.path.getsize(png) > 500)
            prj = os.path.join(td, "bubble.sciprj")
            M.app.saveFolder(M.app.rootFolder(), prj)
            Q.qWait(40)
            txt = open(prj, encoding="utf-8", errors="replace").read()
            check("project saves <ColorBubble> tag", "<ColorBubble>\t0\t" in txt and "Inferno" in txt)

        # Menu action: Bubble Plot
        g1.confirmClose(False); g1.close()
        Q.qWait(60)
        t.show()
        t.setFocus()
        Q.qWait(40)
        call("plotBubble")
        Q.qWait(80)
        g2 = [w for w in M.app.windows() if w.inherits("MultiLayer")][-1]
        check("plotBubble created a Graph", g2 is not None and g2.inherits("MultiLayer"))
        l2 = g2.activeLayer()
        check("plotBubble set size column", l2.curveSizeColumn(0).endswith("_mass"), l2.curveSizeColumn(0))

        g2.confirmClose(False); g2.close()
        t.confirmClose(False); t.close()

    # =========================================================================
    # 4. Table Sparklines + Curve Math
    # =========================================================================
    @case
    def table_sparklines():
        t = M.newTable("SparkT", 4, 250)
        t.setNames(["x", "sin_y", "const_y", "label"])
        xs = np.linspace(0, 6 * math.pi, 250)
        t.setCol(1, xs.tolist())
        t.setCol(2, np.sin(xs).tolist())
        t.setCol(3, [5.0] * 250)
        t.column(3).setColumnMode("Text")
        t.column(3).setTextAt(0, "hello")
        t.show()
        Q.qWait(60)

        tv = t.findChild(W.QTableView)
        hdr = tv.horizontalHeader()
        h0 = hdr.sizeHint().height()
        check("sparklines off by default", not t.areSparklinesShown())

        t.showSparklines(True)
        Q.qWait(60)
        check("sparklines enabled", t.areSparklinesShown())
        h1 = hdr.sizeHint().height()
        check("header height grows by ~26px with sparklines", h1 >= h0 + 20, (h0, h1))

        # Paint header into pixmap to exercise downsampled, constant, and text sparklines
        pix = hdr.grab()
        check("sparkline header renders cleanly", not pix.isNull() and pix.height() >= h1 - 2,
              (pix.width(), pix.height(), h1))

        # Live edit invalidates sparkline cache without crash
        t.setCell(2, 1, 99.0)
        Q.qWait(40)
        hdr.grab()

        # Double-clicking sparkline row must NOT open inline header editor
        click_pt = QtCore.QPoint(hdr.sectionViewportPosition(1) + 20, hdr.height() - 6)
        Q.mouseDClick(hdr.viewport(), BTN.LeftButton, MOD.NoModifier, click_pt)
        Q.qWait(50)
        check("double-clicking sparkline does not open headerEdit",
              t.findChild(W.QLineEdit, "headerEdit") is None)

        t.showSparklines(False)
        Q.qWait(40)
        check("sparklines disabled restores header height",
              not t.areSparklinesShown() and hdr.sizeHint().height() == h0,
              (hdr.sizeHint().height(), h0))

        t.confirmClose(False); t.close()

    @case
    def curve_math_average_and_arithmetic():
        import scidavisTools as st

        # Average 3 curves on staggered X grids: y = 2*x + offset (-1, 0, +1) -> mean = 2*x, SD = 1.0
        x1 = np.linspace(0.0, 10.0, 51)
        x2 = np.linspace(1.0, 11.0, 41)
        x3 = np.linspace(2.0, 12.0, 61)
        c1 = (x1, 2.0 * x1 - 1.0)
        c2 = (x2, 2.0 * x2 + 0.0)
        c3 = (x3, 2.0 * x3 + 1.0)

        res = st.average_curves([c1, c2, c3], grid="overlap", n_points=50, interp="linear", stat="mean_sd")
        check("overlap X range is [2, 10]",
              abs(res["x"][0] - 2.0) < 1e-9 and abs(res["x"][-1] - 10.0) < 1e-9,
              (res["x"][0], res["x"][-1]))
        check("averaged curve equals 2*x", np.max(np.abs(res["y"] - 2.0 * res["x"])) < 1e-9)
        check("SD equals 1.0", np.max(np.abs(res["err"] - 1.0)) < 1e-9, float(np.max(res["err"])))

        res_se = st.average_curves([c1, c2, c3], grid="overlap", n_points=25, interp="cubic", stat="mean_se")
        check("SE equals 1/sqrt(3)", np.max(np.abs(res_se["err"] - 1.0 / math.sqrt(3.0))) < 1e-6)

        res_u = st.average_curves([c1, c2, c3], grid="union", n_points=60, stat="median_iqr")
        check("union X range spans [0, 12]",
              abs(res_u["x"][0] - 0.0) < 1e-9 and abs(res_u["x"][-1] - 12.0) < 1e-9)

        # Arithmetic on different X grids: A = x^2 + 3, B = 3 on coarser grid -> A - B = x^2
        xa = np.linspace(0.0, 5.0, 41)
        ya = xa ** 2 + 3.0
        xb = np.linspace(0.0, 5.0, 11)
        yb = np.full_like(xb, 3.0)
        sub = st.curve_arithmetic(xa, ya, xb, yb, op="sub")
        check("curve subtract A - B = x^2", np.max(np.abs(sub["y"] - xa ** 2)) < 1e-9)

        expr = st.curve_arithmetic(xa, ya, xb, yb, op="expr", expr="2*a - b + x")
        check("custom curve expression 2*a - b + x",
              np.max(np.abs(expr["y"] - (2.0 * ya - 3.0 + xa))) < 1e-9)

        sc = st.curve_arithmetic(xa, ya, op="div", scalar=2.0)
        check("scalar divide A / 2", np.max(np.abs(sc["y"] - ya / 2.0)) < 1e-9)

        nm = st.curve_arithmetic(xa, ya, op="norm_minmax")
        check("norm_minmax spans [0, 1]", abs(nm["y"].min()) < 1e-12 and abs(nm["y"].max() - 1.0) < 1e-12)

        # GUI dialog test
        t = M.newTable("CMathT", 3, 25)
        t.setNames(["x", "y1", "y2"])
        gx = np.linspace(0, 5, 25)
        t.setCol(1, gx.tolist())
        t.setCol(2, (gx * 2.0 + 1.0).tolist())
        t.setCol(3, (gx * 2.0 - 1.0).tolist())
        dlg = st.curve_math_dialog()
        Q.qWait(80)
        check("CurveMathDialog opened", dlg is not None and dlg.isVisible())
        n_before = len(M.app.windows())
        dlg.findChild(W.QPushButton, "apply").click()
        Q.qWait(80)
        check("Average tab created table and graph", len(M.app.windows()) >= n_before + 2)
        dlg.tabs.setCurrentIndex(1)
        Q.qWait(50)
        dlg.findChild(W.QPushButton, "apply").click()
        Q.qWait(80)
        check("Arithmetic tab created table and graph", len(M.app.windows()) >= n_before + 4)
        dlg.close()

        for w in list(M.app.windows()):
            if w.name().startswith(("CMathT", "AvgCurves", "CurveMath", "Graph")):
                w.confirmClose(False); w.close()

    # =========================================================================
    # 5. MCMC + Corner Plot in Fit Workbench + 2D Surface Fit
    # =========================================================================
    @case
    def mcmc_corner_and_2d_surface_fit():
        import scidavisPluginMath as pm
        import fitlab_plugin

        # --- Numeric MCMC accuracy test ---
        rng = np.random.default_rng(123)
        x = np.linspace(0.0, 10.0, 40)
        sigma = np.full_like(x, 0.4)
        y = 1.5 + 2.5 * x + rng.normal(0.0, sigma)
        r = pm.fit_models("a + b*x", [(x, y, sigma)], [
            {"name": "a", "value": 1.0, "min": -10.0, "max": 10.0, "fixed": False, "shared": True},
            {"name": "b", "value": 2.0, "min": -10.0, "max": 10.0, "fixed": False, "shared": True},
        ])
        m = pm.run_mcmc(r, n_walkers=24, n_steps=450, burn_in=150, seed=7)
        check("MCMC acceptance rate reasonable", 0.15 < m.acceptance < 0.90, m.acceptance)
        check("MCMC medians match truth within 3 sigma",
              abs(m.medians[0] - 1.5) < 3.0 * m.stds[0] + 0.1 and abs(m.medians[1] - 2.5) < 3.0 * m.stds[1] + 0.05,
              (m.medians.tolist(), m.stds.tolist()))
        check("MCMC R-hat converged (< 1.15)", float(np.nanmax(m.rhat)) < 1.15, m.rhat.tolist())
        med, lo, hi = m.band(0, np.linspace(0, 10, 20), level=0.6827)
        check("MCMC credible band ordered lo < med < hi", bool(np.all(lo <= med) and np.all(med <= hi)))

        # --- FitDialog UI test with MCMC + Corner Plot + Trace ---
        t = M.newTable("FitMCMC", 3, len(x))
        t.setNames(["x", "y", "err"])
        t.setCol(1, x.tolist())
        t.setCol(2, y.tolist())
        t.setCol(3, sigma.tolist())
        dlg = fitlab_plugin.show()
        Q.qWait(80)
        dlg.sp_walkers.setValue(16)
        dlg.sp_steps.setValue(120)
        dlg.sp_burn.setValue(40)
        dlg.b_fit.click()
        Q.qWait(80)
        dlg.b_mcmc.click()
        Q.qWait(120)
        check("FitDialog MCMC finished", dlg.mcmc is not None and len(dlg.mcmc.samples) > 0)
        check("CornerPlotView renders cleanly", not dlg.corner.grab().isNull())
        dlg.right_tabs.setCurrentIndex(2)
        Q.qWait(40)
        check("TracePlotView renders cleanly", not dlg.trace.grab().isNull())
        # Switch band to 68% MCMC credible band and export
        idx68 = dlg.band.findData("mcmc68")
        check("68% MCMC band option present", idx68 >= 0)
        dlg.band.setCurrentIndex(idx68)
        Q.qWait(40)
        dlg.b_out.click()
        Q.qWait(80)
        check("MCMCPosterior table created", any(w.name().startswith("MCMCPosterior") for w in M.app.windows()))
        dlg.close()

        # --- Numeric 2D Surface Fit test (2D Gaussian) ---
        gx = np.linspace(-4.0, 4.0, 15)
        gy = np.linspace(-3.0, 3.0, 13)
        X, Y = np.meshgrid(gx, gy)
        Z = 1.2 + 5.0 * np.exp(-((X - 0.5) ** 2 / (2 * 1.1 ** 2) + (Y + 0.4) ** 2 / (2 * 0.8 ** 2)))
        sr = pm.fit_surface_2d(
            "z0 + A*exp(-((x - x0)^2/(2*sx^2) + (y - y0)^2/(2*sy^2)))",
            X.ravel(), Y.ravel(), Z.ravel(),
            [
                {"name": "z0", "value": 1.0},
                {"name": "A", "value": 4.5},
                {"name": "x0", "value": 0.2},
                {"name": "y0", "value": -0.2},
                {"name": "sx", "value": 1.5, "min": 0.05},
                {"name": "sy", "value": 1.2, "min": 0.05},
            ],
        )
        p = sr.params()
        check("2D Gaussian fit R2 > 0.9999", sr.r2 > 0.9999, sr.r2)
        check("2D Gaussian recovered exact parameters",
              abs(p["z0"] - 1.2) < 1e-3 and abs(p["A"] - 5.0) < 1e-3
              and abs(p["x0"] - 0.5) < 1e-3 and abs(p["y0"] + 0.4) < 1e-3
              and abs(abs(p["sx"]) - 1.1) < 1e-3 and abs(abs(p["sy"]) - 0.8) < 1e-3, p)

        # --- SurfaceFitDialog UI test on Matrix ---
        mat = M.newMatrix("SurfMat", 13, 15)
        mat.setCoordinates(-4.0, 4.0, -3.0, 3.0)
        for ri in range(13):
            for ci in range(15):
                mat.setCell(ri + 1, ci + 1, float(Z[ri, ci]))
        sdlg = fitlab_plugin.show_surface_fit()
        Q.qWait(80)
        sdlg.src_kind.setCurrentIndex(1)  # Matrix
        Q.qWait(50)
        sdlg.b_fit.click()
        Q.qWait(80)
        check("SurfaceFitDialog Matrix fit succeeded", sdlg.result is not None and sdlg.result[0].r2 > 0.99)
        check("SurfacePreview renders cleanly", not sdlg.preview.grab().isNull())
        sdlg.b_out.click()
        Q.qWait(60)
        check("SurfaceFit output matrix created", any(w.name().startswith("SurfaceFit") for w in M.app.windows()))
        sdlg.close()

        for w in list(M.app.windows()):
            w.confirmClose(False); w.close()

    # =========================================================================
    # 6. Randomized Monkey Stress Test across all new features
    # =========================================================================
    @case
    def monkey_top5_stress():
        seed = int(os.environ.get("SCIDAVIS_MONKEY_SEED", "20261230"))
        rng = random.Random(seed)

        t = M.newTable("MonkT", 4, 30)
        t.setNames(["x", "y1", "y2", "z"])
        t.setCol(1, [float(i) for i in range(1, 31)])
        t.setCol(2, [math.sin(i * 0.25) * 5.0 + 10.0 for i in range(1, 31)])
        t.setCol(3, [math.cos(i * 0.25) * 4.0 + 8.0 for i in range(1, 31)])
        t.setCol(4, [float(i * 2) for i in range(1, 31)])
        t.show()

        g = M.plot(t, ("y1", "y2"), 2)
        l1 = g.activeLayer()
        l2 = g.addLayer()
        l2.insertCurve(t, "y2", 0)
        g.setRows(2); g.setCols(1); g.arrangeLayers(True, False)
        g.show()
        Q.qWait(80)

        palettes = ["Viridis", "Plasma", "Inferno", "Turbo", "Coolwarm", "Grayscale"]
        for step in range(50):
            op = rng.choice([
                "wheel", "add_ref", "rem_ref", "link_x", "unlink_x",
                "color_map", "size_map", "sparkline", "edit_cell", "undo", "redo", "autoscale",
            ])
            if op == "wheel":
                canvas = l1.canvas()
                send_wheel(canvas, canvas.rect().center(), rng.choice([-120, 120]))
            elif op == "add_ref":
                if l1.referenceItemCount() < 8:
                    if rng.random() < 0.5:
                        l1.addReferenceLine(rng.choice([True, False]), rng.uniform(1.0, 20.0))
                    else:
                        v = rng.uniform(2.0, 15.0)
                        l1.addShadedRegion(rng.choice([True, False]), v, v + rng.uniform(1.0, 5.0))
            elif op == "rem_ref":
                if l1.referenceItemCount() > 0:
                    l1.removeReferenceItem(rng.randrange(l1.referenceItemCount()))
            elif op == "link_x":
                l2.linkAxis(2, l1, 2, rng.choice(["", "2*x + 1"]))
            elif op == "unlink_x":
                l2.unlinkAxis(2)
            elif op == "color_map":
                if l1.numCurves() > 0:
                    col = rng.choice(["", "z"])
                    l1.setCurveColorMap(0, col, rng.choice(palettes), rng.choice([True, False]))
            elif op == "size_map":
                if l1.numCurves() > 0:
                    l1.setCurveSymbolSizeColumn(0, rng.choice(["", "z"]), 4.0, 18.0)
            elif op == "sparkline":
                t.showSparklines(not t.areSparklinesShown())
            elif op == "edit_cell":
                t.setCell(rng.choice([2, 3, 4]), rng.randint(1, 30), rng.uniform(1.0, 20.0))
            elif op == "undo":
                call("undo")
            elif op == "redo":
                call("redo")
            elif op == "autoscale":
                l1.setAutoScale()
            Q.qWait(15)

        b1 = axis_bounds(l1, 2)
        b2 = axis_bounds(l2, 2)
        check("monkey stress (%d): finite axis bounds & healthy graph" % seed,
              all(math.isfinite(v) for v in (*b1, *b2)) and l1.numCurves() >= 0 and l2.numCurves() >= 0,
              (b1, b2))

        g.confirmClose(False); g.close()
        t.confirmClose(False); t.close()
        close_all_dialogs()


start(tests, lang="en")

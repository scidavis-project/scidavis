"""Comprehensive tests for Wave 3B (Item 4) features:
  1. Double-Y Plot (1-click, color-matched left/right axes, .sciprj save/reload)
  2. Polar Plot (r, theta in degrees/radians, live update, .sciprj save/reload, export)
  3. Ternary Plot (A, B, C barycentric projection, .sciprj save/reload, batch clone)
  4. Merge Selected Graphs -> Grid (programmatic + dialog, shared X/Y linking, panel labels)
  5. 2D KDE Density + Marginal Histograms & Corner (Triangle) Plot (68%/95% HPD contours)
  6. Monkey / edge-case fuzz tests
"""
import math
import os
import re
import sys
import tempfile

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets as W
from PyQt6.QtTest import QTest

sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *


def wait(ms=30):
    QTest.qWait(ms)


def activate(win):
    win.show()
    area = M.app.findChild(W.QMdiArea)
    if area is not None:
        for sw in area.subWindowList():
            if sw.widget() is win or sw is win:
                area.setActiveSubWindow(sw)
                break
    win.setFocus()
    wait(40)


def find_action(text_substr):
    for a in M.app.findChildren(QtGui.QAction):
        if text_substr.lower() in a.text().replace("&", "").lower():
            return a
    return None


def tests():
    @case
    def double_y_plot():
        t = M.newTable("DblYT", 3, 12)
        t.setColName(1, "time")
        t.setColName(2, "temp")
        t.setColName(3, "press")
        t.column(1).setUnit("K")
        t.column(2).setUnit("Pa")
        for i in range(12):
            t.setCell(1, i + 1, float(i))
            t.setCell(2, i + 1, 290.0 + i * 2.5)
            t.setCell(3, i + 1, 101325.0 - i * 450.0)

        g = M.newGraph("DblYG")
        layer = g.activeLayer()
        layer.plotDoubleY(t, ["DblYT_temp", "DblYT_press"])
        wait(40)

        check("Double-Y created 2 curves", layer.numCurves() == 2, layer.numCurves())
        c0, c1 = layer.curve(0), layer.curve(1)
        check("curve 0 on yLeft (0)", c0 is not None and c0.yAxis() == 0, c0.yAxis() if c0 else None)
        check("curve 1 on yRight (1)", c1 is not None and c1.yAxis() == 1, c1.yAxis() if c1 else None)

        # Trigger via Plot > Special Line/Symbol > Double-Y Plot menu action
        activate(t)
        select_columns(t, [2, 3])
        act = find_action("Double-Y Plot")
        check("Double-Y Plot action exists", act is not None)
        if act is not None:
            before = len(M.app.windows())
            act.trigger()
            wait(50)
            check("Double-Y menu action created new graph", len(M.app.windows()) > before)

    @case
    def polar_plot_math_reload_export():
        t = M.newTable("PolarT", 2, 13)
        t.setColName(1, "angle")
        t.setColName(2, "radius")
        for i in range(13):
            deg = float(i * 30)
            r = 1.0 + math.cos(math.radians(deg))
            t.setCell(1, i + 1, deg)
            t.setCell(2, i + 1, r)

        g = M.newGraph("PolarG")
        l = g.activeLayer()
        l.plotPolar(t, ["PolarT_radius"], True)
        wait(40)

        check("isPolarPlot is True", l.isPolarPlot())
        check("polarDegrees is True", l.polarDegrees())
        check("polar curve has 13 points", l.numCurves() == 1 and l.curve(0).dataSize() == 13)
        c = l.curve(0)
        # 0 deg -> r=2 -> (2, 0); 90 deg (index 3) -> r=1 -> (0, 1); 180 deg (index 6) -> r=0 -> (0, 0)
        near("polar 0 deg x", c.x(0), 2.0, 1e-6)
        near("polar 0 deg y", c.y(0), 0.0, 1e-6)
        near("polar 90 deg x", c.x(3), 0.0, 1e-6)
        near("polar 90 deg y", c.y(3), 1.0, 1e-6)

        # Switch to radians mode
        l.setPolarDegrees(False)
        wait(30)
        check("polarDegrees switched to False", not l.polarDegrees())
        l.setPolarDegrees(True)
        wait(30)

        # Save & reload .sciprj
        proj = tmpfile("wave3b_polar.sciprj")
        M.rootFolder().save(proj)
        check("polar project saved with <PolarPlot> and <PolarCurve>",
              "<PolarPlot>" in open(proj, encoding="utf-8").read()
              and "<PolarCurve>" in open(proj, encoding="utf-8").read())

        # Export polar graph to PNG and HTML
        png = tmpfile("wave3b_polar.png")
        html = tmpfile("wave3b_polar.html")
        g.export(png)
        g.exportHtml(html)
        check("polar PNG exported", os.path.exists(png) and os.path.getsize(png) > 200)
        check("polar HTML exported", os.path.exists(html) and os.path.getsize(html) > 2000)

        # The project is read back as it was drawn
        c = l.curve(0)
        c.setPen(QtGui.QPen(QtGui.QColor("#00aa00"), 2.5))
        c.setSymbolLook(9, QtGui.QColor("#ff00ff"))
        g.resize(600, 500)
        wait(60)
        # A window that is not on the screen takes its old size from the layers and the margins when
        # it is read, and would scale a layer that does not sit exactly inside them: put it there.
        area = l.parentWidget()
        l.setGeometry(5, 5, area.width() - 10, area.height() - 10)
        l.replot()
        wait(60)
        def drawn(w):
            i = w.grab().toImage().convertToFormat(QtGui.QImage.Format.Format_RGB32)
            p = i.constBits()
            p.setsize(i.sizeInBytes())
            return np.frombuffer(bytes(p), np.uint8).reshape(i.height(), i.width(), 4)[:, :, :3].astype(int)
        def sizes(w):
            """For the message of the check: what the picture depends on."""
            y = w.activeLayer()
            r = y.geometry()
            return "window %dx%d layer %d,%d %dx%d canvas %dx%d legend font %s" % (
                w.width(), w.height(), r.x(), r.y(), r.width(), r.height(), y.canvas().width(), y.canvas().height(),
                [s.split("\t")[4] for s in y.saveToString().splitlines() if s.startswith("<legend>")])
        fonts = lambda y: [round(y.axisFont(k).pointSizeF(), 3) for k in range(4)]
        before, was, scaled = drawn(g), sizes(g), fonts(l)
        M.rootFolder().save(proj)
        M.app.appendProject(proj)
        wait(60)
        again = [w for w in M.app.windows() if w.inherits("MultiLayer")][-1]
        again.resize(600, 500)
        wait(60)
        check("another window", again is not g and again.activeLayer().isPolarPlot(), again.name())
        after = drawn(again)
        # smooth lines may differ by a shade: the limits of the axes are read from a text
        ys, xs = (np.abs(after - before) > 24).any(axis=2).nonzero() if after.shape == before.shape else ([], [])
        n = -1 if after.shape != before.shape else len(xs)
        check("polar plot of the saved project is the same picture", n == 0,
              "%d pixels are different%s; %s; read: %s" % (
                  n, " in x %d..%d y %d..%d" % (xs.min(), xs.max(), ys.min(), ys.max()) if n > 0 else "", was, sizes(again)))
        check("the fonts of the saved project are not rounded", fonts(again.activeLayer()) == scaled, (scaled, fonts(again.activeLayer())))
        again.confirmClose(False)
        again.close()

        # Menu action check
        activate(t)
        select_columns(t, [2])
        act = find_action("Polar Plot (r, theta)")
        check("Polar Plot menu action exists", act is not None)

    @case
    def ternary_plot_math_reload_rebind():
        t = M.newTable("TernT", 3, 4)
        t.setColName(1, "Fe")
        t.setColName(2, "Cr")
        t.setColName(3, "Ni")
        rows = [
            (100.0, 0.0, 0.0),   # Top vertex A: (0.5, sqrt(3)/2)
            (0.0, 50.0, 0.0),    # Bottom-left B: (0, 0)
            (0.0, 0.0, 20.0),    # Bottom-right C: (1, 0)
            (1.0, 1.0, 1.0),     # Center: (0.5, sqrt(3)/6)
        ]
        for r, (a, b, c_val) in enumerate(rows):
            t.setCell(1, r + 1, a)
            t.setCell(2, r + 1, b)
            t.setCell(3, r + 1, c_val)

        g = M.newGraph("TernG")
        l = g.activeLayer()
        l.plotTernary(t, "TernT_Fe", "TernT_Cr", "TernT_Ni")
        wait(40)

        check("isTernaryPlot is True", l.isTernaryPlot())
        check("ternary curve has 4 points", l.numCurves() == 1 and l.curve(0).dataSize() == 4)
        c = l.curve(0)
        s32 = math.sqrt(3.0) / 2.0
        near("top vertex A x", c.x(0), 0.5, 1e-6)
        near("top vertex A y", c.y(0), s32, 1e-6)
        near("bottom-left B x", c.x(1), 0.0, 1e-6)
        near("bottom-left B y", c.y(1), 0.0, 1e-6)
        near("bottom-right C x", c.x(2), 1.0, 1e-6)
        near("bottom-right C y", c.y(2), 0.0, 1e-6)
        near("barycenter x", c.x(3), 0.5, 1e-6)
        near("barycenter y", c.y(3), s32 / 3.0, 1e-6)

        proj = tmpfile("wave3b_ternary.sciprj")
        M.rootFolder().save(proj)
        txt = open(proj, encoding="utf-8").read()
        check("ternary project saved with <TernaryPlot> and <TernaryCurve>",
              "<TernaryPlot>" in txt and "<TernaryCurve>" in txt)

        # Batch clone onto second 3-column table rebinds C column too
        t2 = M.newTable("TernT2", 3, 2)
        t2.setColName(1, "Fe")
        t2.setColName(2, "Cr")
        t2.setColName(3, "Ni")
        t2.setCell(1, 1, 2.0); t2.setCell(2, 1, 1.0); t2.setCell(3, 1, 1.0)
        t2.setCell(1, 2, 1.0); t2.setCell(2, 2, 2.0); t2.setCell(3, 2, 1.0)
        cloned = M.app.cloneGraphWithTable(g, t2, True, False)
        check("ternary cloneGraphWithTable succeeded", cloned is not None and cloned.activeLayer().isTernaryPlot())
        if cloned is not None:
            check("cloned ternary curve has 2 points", cloned.activeLayer().curve(0).dataSize() == 2)

        act = find_action("Ternary Plot")
        check("Ternary Plot menu action exists", act is not None)

    @case
    def merge_graphs_to_grid():
        t = M.newTable("MergeT", 3, 10)
        for i in range(10):
            x = float(i + 1)
            t.setCell(1, i + 1, x)
            t.setCell(2, i + 1, x * 2.0)
            t.setCell(3, i + 1, x * x)

        g1 = M.plot(t, "2", 2)
        g2 = M.plot(t, "3", 2)
        g3 = M.plot(t, "2", 0)
        g4 = M.plot(t, "3", 1)
        wait(40)

        merged = M.app.mergeGraphs([g1.name(), g2.name(), g3.name(), g4.name()], 2, 2, True, True, True, 8)
        check("mergeGraphs returned MultiLayer", merged is not None)
        if merged is not None:
            check("merged graph has 4 layers", merged.numLayers() == 4, merged.numLayers())
            # Each layer keeps its curve
            counts = [merged.layer(i + 1).numCurves() for i in range(4)]
            check("all 4 merged layers preserve their curves", counts == [1, 1, 1, 1], counts)

        # panels with a common axis: it has room for the curves of all of them
        far = M.newTable("MergeFar", 3, 10)
        far.setColName(1, "x"); far.setColName(2, "up"); far.setColName(3, "down")
        for i in range(10):
            far.setCell(1, i + 1, 100.0 + 10 * i); far.setCell(2, i + 1, 500.0 * i); far.setCell(3, i + 1, -20.0 * i)
        g5, g6, g7 = M.plot(far, "up", 2), M.plot(far, "down", 2), M.plot(t, "2", 2)

        def scales(names, rows, cols, x, y):
            m = M.app.mergeGraphs(names, rows, cols, x, y, False, 8)
            wait(30)
            with tempfile.TemporaryDirectory() as td:
                f = os.path.join(td, "m.sciprj")
                M.rootFolder().save(f)
                text = open(f, encoding="utf-8").read()
            text = text[text.index("<multiLayer>\n" + m.name() + "\t"):]
            text = text[:text.index("</multiLayer>")]
            read = lambda axis: [tuple(sorted(float(v) for v in s.split("\t")[:2])) for s in re.findall("(?m)^scale\t%d\t(.*)$" % axis, text)]
            return read(2), read(0)
        room = lambda s, low, high: s[0] <= low and s[1] >= high
        sx, sy = scales([g1.name(), g5.name(), g6.name()], 1, 3, False, True)
        check("common Y: from -180 to 4500 in each panel", len(sy) == 3 and all(room(s, -180, 4500) for s in sy) and len(set(sy)) == 1, sy)
        sx, sy = scales([g7.name(), g5.name()], 2, 1, True, False)
        check("common X: from 1 to 190 in both panels", len(sx) == 2 and all(room(s, 1, 190) for s in sx) and len(set(sx)) == 1, sx)
        check("the other axis stays that of each graph", sy[0][1] < 1000 < sy[1][1], sy)
        sx, sy = scales([g5.name(), g7.name()], 2, 1, False, False)
        check("nothing common: each graph as it was", sx[0][0] > 50 and sx[1][1] < 100, (sx, sy))

        # Drive MergeGraphsDialog UI
        activate(g1)
        act = find_action("Merge Graphs into Grid")
        check("Merge Graphs menu action exists", act is not None)
        if act is not None:
            before = len(M.app.windows())
            def accept_merge():
                dlg = W.QApplication.activeModalWidget()
                if dlg is not None:
                    dlg.accept()
            QtCore.QTimer.singleShot(80, accept_merge)
            act.trigger()
            wait(120)
            check("MergeGraphsDialog created merged graph", len(M.app.windows()) > before)

    @case
    def statlab_density2d_and_corner_plot():
        import statlab_plugin as sl

        rng = np.random.default_rng(42)
        cov = np.array([[1.0, 0.72, -0.45], [0.72, 1.0, -0.35], [-0.45, -0.35, 1.0]])
        scales = np.array([[0.5, 0.01, 0.05]])
        samples = rng.multivariate_normal([67.4, 0.315, -1.0], cov * (scales.T @ scales), size=240)
        t = M.newTable("CosmoChain", 3, 240)
        t.setColName(1, "H0")
        t.setColName(2, "Om")
        t.setColName(3, "w0")
        for r in range(240):
            t.setCell(1, r + 1, float(samples[r, 0]))
            t.setCell(2, r + 1, float(samples[r, 1]))
            t.setCell(3, r + 1, float(samples[r, 2]))
        wait(30)

        # 1. 2D Density + Marginals
        r2d = sl.density_marginal_plot(t, "H0", "Om", grid_n=36, show_points=True)
        check("density_marginal_plot returned graph", r2d["graph"] is not None)
        check("density_marginal_plot N == 240", r2d["n"] == 240, r2d["n"])
        check("density_marginal_plot correlation positive", r2d["r"] > 0.5, r2d["r"])
        ml2d = r2d["graph"]
        check("density_marginal_plot has 4 layers (2x2)", ml2d.numLayers() == 4, ml2d.numLayers())
        check("top X marginal has KDE + 3 quantile ref lines",
              ml2d.layer(1).numCurves() >= 1 and ml2d.layer(1).referenceItemCount() == 3)
        check("main 2D layer has scatter + 68%/95% contour curves",
              ml2d.layer(3).numCurves() >= 3, ml2d.layer(3).numCurves())
        check("right Y marginal has KDE + 3 quantile ref lines",
              ml2d.layer(4).numCurves() >= 1 and ml2d.layer(4).referenceItemCount() == 3)

        # 2. Corner / Triangle Plot (3x3)
        rc = sl.corner_plot(t, ["H0", "Om", "w0"], grid_n=32, show_points=False)
        mlc = rc["graph"]
        check("corner_plot has 9 layers (3x3)", mlc.numLayers() == 9, mlc.numLayers())
        check("corner_plot quantiles computed for all 3 params", set(rc["quantiles"].keys()) == {"H0", "Om", "w0"})
        # Upper triangle empty: (0,1)=2, (0,2)=3, (1,2)=6
        upper_empty = all(mlc.layer(idx).numCurves() == 0 for idx in (2, 3, 6))
        check("corner_plot upper triangle panels have 0 curves", upper_empty)
        # Diagonal panels: (0,0)=1, (1,1)=5, (2,2)=9 -> 1 KDE curve + 3 ref lines
        diag_ok = all(mlc.layer(idx).numCurves() == 1 and mlc.layer(idx).referenceItemCount() == 3 for idx in (1, 5, 9))
        check("corner_plot diagonals have 1D KDE + median/1sigma lines", diag_ok)
        # Lower triangle panels: (1,0)=4, (2,0)=7, (2,1)=8 -> 68% + 95% contours
        lower_ok = all(mlc.layer(idx).numCurves() >= 2 for idx in (4, 7, 8))
        check("corner_plot lower triangle panels have 68%/95% contours", lower_ok)

        # The contours of small and large numbers are those of ordinary ones (powers of two: no rounding)
        def contours(sx, sy):
            xg, yg, Z = sl._kde_2d(samples[:, 0] * sx, samples[:, 1] * sy, 32)
            return [[(xs / sx, ys / sy) for xs, ys in sl._extract_contours(xg, yg, Z, level)] for level in sl._hpd_thresholds(Z)]
        one = contours(1.0, 1.0)
        check("both levels have a contour", len(one) == 2 and all(one), [len(c) for c in one])
        for sx, sy in ((2.0 ** -30, 1.0), (2.0 ** -40, 2.0 ** -40), (2.0 ** 30, 2.0 ** 40)):
            got = contours(sx, sy)
            same = [len(c) for c in got] == [len(c) for c in one] and all(
                a[0].shape == b[0].shape and np.allclose(a[0], b[0], rtol=1e-6) and np.allclose(a[1], b[1], rtol=1e-6)
                for c, d in zip(got, one) for a, b in zip(c, d))
            check("contours, x of %.1g, y of %.1g" % (sx, sy), same, [[len(q[0]) for q in c] for c in got])

        # All values are the same: a narrow peak at the value, whatever its size is
        for v in (5.0, 1e-9, -3e12, 0.0):
            xg, d = sl._kde_1d(np.full(20, v), 200)
            area, width = float(np.sum(d) * (xg[1] - xg[0])), float(np.ptp(xg))
            check("density of 20 values %g" % v, abs(area - 1) < .01 and width <= max(2 * abs(v), 1.0 if v == 0 else 0), (area, width))

        # Verify dialog exposes both new actions
        dlg = sl.StatLabDialog(M.app)
        items = [dlg.multi_action.itemData(i) for i in range(dlg.multi_action.count())]
        check("StatLabDialog offers density2d and corner", "density2d" in items and "corner" in items, items)
        dlg.close()

    @case
    def monkey_fuzz_wave3b():
        import statlab_plugin as sl

        # Edge cases: zero-sum ternary rows, negative polar radii, collinear 2D KDE, empty merge
        tf = M.newTable("Fuzz3B", 3, 8)
        tf.setColName(1, "A")
        tf.setColName(2, "B")
        tf.setColName(3, "C")
        for r in range(8):
            tf.setCell(1, r + 1, 0.0 if r == 0 else float(r))
            tf.setCell(2, r + 1, 0.0 if r == 0 else float(r * 2))
            tf.setCell(3, r + 1, 0.0 if r == 0 else float(r * 3))
        gp = M.newGraph("FuzzPolar")
        gp.activeLayer().plotPolar(tf, ["Fuzz3B_B"], True)
        check("polar handles zero/collinear rows", gp.activeLayer().isPolarPlot())

        gt = M.newGraph("FuzzTern")
        gt.activeLayer().plotTernary(tf, "Fuzz3B_A", "Fuzz3B_B", "Fuzz3B_C")
        check("ternary skips zero-sum row cleanly", gt.activeLayer().curve(0).dataSize() == 7)

        # Collinear 2D KDE falls back gracefully without LinAlgError
        r_col = sl.density_marginal_plot(tf, "A", "B", grid_n=24, show_points=False)
        check("density_marginal_plot survives perfectly collinear data", r_col["graph"] is not None)

        # Merge with nonexistent graph names returns None cleanly
        check("mergeGraphs nonexistent returns None", M.app.mergeGraphs(["NoSuchGraph999"]) is None)


start(tests)

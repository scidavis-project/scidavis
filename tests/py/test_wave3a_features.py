import base64
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *
from PyQt6 import QtCore, QtGui, QtWidgets as W
from PyQt6.QtTest import QTest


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


def invoke_app(slot):
    QtCore.QMetaObject.invokeMethod(M.app, slot, QtCore.Qt.ConnectionType.DirectConnection)
    wait(40)


def extract_html_json(html_text):
    m = re.search(
        r'<script\s+id="scidavis-data"\s+type="application/json">\s*(.*?)\s*</script>',
        html_text,
        re.S,
    )
    assert m, "scidavis-data JSON block not found"
    raw = m.group(1).replace("<\\/", "</").replace("<\\!--", "<!--")
    return json.loads(raw)


def find_action(text_substr):
    for a in M.app.findChildren(QtGui.QAction):
        if text_substr.lower() in a.text().replace("&", "").lower():
            return a
    return None


def tests():
    @case
    def mask_points_rect_and_undo():
        t = M.newTable("MaskT", 2, 20)
        for i in range(20):
            t.setCell(1, i + 1, float(i + 1))
            t.setCell(2, i + 1, float((i + 1) ** 2))
        g = M.plot(t, "2", 2)
        layer = g.activeLayer()
        wait(40)

        n_masked = layer.maskPointsInRect(5.0, 10.0, 20.0, 110.0, False)
        check("maskPointsInRect masked 6 points (x=5..10)", n_masked == 6, n_masked)
        col_y = t.column("2")
        masked_rows = [r for r in range(20) if col_y.isMasked(r)]
        check("exact rows 4..9 masked in table", masked_rows == [4, 5, 6, 7, 8, 9], masked_rows)

        # Single undo on table should revert all 6 masked points at once
        activate(t)
        invoke_app("undo")
        masked_after_undo = [r for r in range(20) if col_y.isMasked(r)]
        check("single Undo restores all 6 masked points", masked_after_undo == [], masked_after_undo)

        # Re-mask, then unmask subset, then unmaskAllPoints
        n2 = layer.maskPointsInRect(5.0, 10.0, 20.0, 110.0, False)
        check("re-mask succeeds", n2 == 6, n2)
        n_un = layer.maskPointsInRect(5.0, 7.0, 20.0, 55.0, True)
        check("unmask subset unmasked 3 points", n_un == 3, n_un)
        rem = [r for r in range(20) if col_y.isMasked(r)]
        check("remaining masked rows are 7..9", rem == [7, 8, 9], rem)
        n_all = layer.unmaskAllPoints()
        check("unmaskAllPoints restored remaining 3", n_all == 3, n_all)
        check("zero masked rows left", all(not col_y.isMasked(r) for r in range(20)))

        # Masking ALL points must keep curve alive and allow unmasking back
        n_everything = layer.maskPointsInRect(-10.0, 100.0, -10.0, 1000.0, False)
        check("mask all 20 points works without crash", n_everything == 20, n_everything)
        check("curve still present after masking all points", layer.numCurves() == 1, layer.numCurves())
        n_back = layer.unmaskAllPoints()
        check("unmaskAllPoints brings all 20 back", n_back == 20, n_back)

    @case
    def mask_many_points():
        """Two curves with the same X: a row counts once for each curve, and all of it is one step of Undo."""
        n = 4000
        t = M.newTable("MaskMany", 3, n)
        t.setCol(1, [float(i) for i in range(n)])
        t.setCol(2, [float(i % 100) for i in range(n)])
        t.setCol(3, [float(i % 100) + 1000.0 for i in range(n)])
        g = M.plot(t, ("2", "3"), 1)
        layer = g.activeLayer()
        wait(40)
        masked = lambda c: [r for r in range(n) if t.column(c).isMasked(r)]
        want = [r for r in range(1000, 3001) if r % 100 < 50]
        got = layer.maskPointsInRect(1000.0, 3000.0, -1.0, 49.5, False)
        check("the points of the first curve in the frame", got == len(want) and masked("2") == want, (got, len(want)))
        check("nothing of the second curve", masked("3") == [], len(masked("3")))
        activate(t)
        invoke_app("undo")
        check("one step of Undo", masked("2") == [], len(masked("2")))
        both = layer.maskPointsInRect(1000.0, 3000.0, -1.0, 2000.0, False)
        check("both curves", both == 2 * 2001 and len(masked("2")) == len(masked("3")) == 2001, both)
        back = layer.maskPointsInRect(1000.0, 1999.0, -1.0, 2000.0, True)
        check("a part of them back", back == 2 * 1000 and masked("2") == masked("3") == list(range(2000, 3001)), back)

    @case
    def mask_points_tool_ui_and_escape():
        t = M.newTable("MaskUiT", 2, 12)
        for i in range(12):
            t.setCell(1, i + 1, float(i + 1))
            t.setCell(2, i + 1, float(i + 1))
        g = M.plot(t, "2", 2)
        activate(g)

        act = find_action("Mask Points on Graph")
        check("Mask Points action exists", act is not None)
        if act is None:
            return
        act.trigger()
        wait(40)
        check("Mask Points action checked when active", act.isChecked())

        # Drag a rectangle across the middle of the plot canvas to mask points
        canvas = g.activeLayer().findChild(W.QWidget, "QwtPlotCanvas")
        if canvas is None:
            cands = [w for w in g.activeLayer().findChildren(W.QWidget) if w.width() > 100 and w.height() > 100]
            canvas = cands[-1] if cands else g.activeLayer()
        r = canvas.rect()
        p1 = QtCore.QPoint(int(r.width() * 0.25), int(r.height() * 0.25))
        p2 = QtCore.QPoint(int(r.width() * 0.75), int(r.height() * 0.75))
        QTest.mousePress(canvas, QtCore.Qt.MouseButton.LeftButton, QtCore.Qt.KeyboardModifier.NoModifier, p1)
        wait(20)
        QTest.mouseMove(canvas, p2)
        wait(20)
        QTest.mouseRelease(canvas, QtCore.Qt.MouseButton.LeftButton, QtCore.Qt.KeyboardModifier.NoModifier, p2)
        wait(40)

        col_y = t.column("2")
        n_masked = sum(1 for i in range(12) if col_y.isMasked(i))
        check("mouse drag masked points inside canvas rect", n_masked > 0, n_masked)

        # Shift+drag across whole canvas unmasks them
        p0 = QtCore.QPoint(5, 5)
        p3 = QtCore.QPoint(r.width() - 5, r.height() - 5)
        QTest.mousePress(canvas, QtCore.Qt.MouseButton.LeftButton, QtCore.Qt.KeyboardModifier.ShiftModifier, p0)
        wait(20)
        QTest.mouseMove(canvas, p3)
        wait(20)
        QTest.mouseRelease(canvas, QtCore.Qt.MouseButton.LeftButton, QtCore.Qt.KeyboardModifier.ShiftModifier, p3)
        wait(40)
        n_after_shift = sum(1 for i in range(12) if col_y.isMasked(i))
        check("Shift+drag unmasked points", n_after_shift == 0, n_after_shift)

        # Escape exits tool cleanly
        QTest.keyClick(canvas, QtCore.Qt.Key.Key_Escape)
        wait(50)
        check("Escape deactivates MaskPointsTool", not act.isChecked())

        # Re-activate and toggle off by clicking action again
        act.trigger()
        wait(40)
        check("re-activated MaskPointsTool", act.isChecked())
        act.trigger()
        wait(40)
        check("clicking active MaskPointsTool toggles it off", not act.isChecked())

    @case
    def batch_plot_clone_with_new_data():
        src = M.newTable("BatchSrc", 3, 10)
        src.setColName(1, "time")
        src.setColName(2, "signal")
        src.setColName(3, "err")
        for i in range(10):
            src.setCell(1, i + 1, float(i))
            src.setCell(2, i + 1, float(i * 2 + 1))
            src.setCell(3, i + 1, 0.5)

        dst_named = M.newTable("BatchDstNamed", 3, 15)
        dst_named.setColName(1, "time")
        dst_named.setColName(2, "signal")
        dst_named.setColName(3, "err")
        for i in range(15):
            dst_named.setCell(1, i + 1, float(i))
            dst_named.setCell(2, i + 1, float(i * 20 + 100))
            dst_named.setCell(3, i + 1, 2.0)

        dst_pos = M.newTable("BatchDstPos", 2, 8)
        dst_pos.setColName(1, "Xcol")
        dst_pos.setColName(2, "Ycol")
        for i in range(8):
            dst_pos.setCell(1, i + 1, float(i + 1))
            dst_pos.setCell(2, i + 1, float((i + 1) * 5))

        g = M.plot(src, "signal", 2)
        layer = g.activeLayer()
        layer.setTitle("Styled Template")
        layer.setCanvasBackground(QtGui.QColor("#eef5ff"))
        layer.setCurveDataLabels(0, 1, "", 0, -8, 0, True, True)
        layer.addReferenceLine(True, 10.0, QtGui.QColor("#cc0000"), 2, 2, "Threshold")
        wait(30)

        cloned_named = M.app.cloneGraphWithTable(g, dst_named, True, True)
        check("cloneGraphWithTable (by name) succeeded", cloned_named is not None)
        if cloned_named:
            cl = cloned_named.activeLayer()
            check("cloned graph preserves data labels", cl.curveDataLabelSource(0) == 1, cl.curveDataLabelSource(0))
            check("cloned graph preserves reference line", cl.referenceItemCount() == 1, cl.referenceItemCount())
            check("cloned curve title rebound to BatchDstNamed_signal",
                  "BatchDstNamed_signal" in cl.curveNames(), cl.curveNames())

        cloned_pos = M.app.cloneGraphWithTable(g, dst_pos, False, True)
        check("cloneGraphWithTable (by index) succeeded", cloned_pos is not None)
        if cloned_pos:
            cl2 = cloned_pos.activeLayer()
            check("cloned curve rebound by index to BatchDstPos_Ycol",
                  "BatchDstPos_Ycol" in cl2.curveNames(), cl2.curveNames())

        # Test BatchPlotDialog UI in combined multi-panel mode
        activate(g)
        act = find_action("Clone with New Data")
        check("Batch Plot menu action exists", act is not None)
        if act is not None:
            before_graphs = len(M.app.windows())
            def drive_batch():
                dlg = W.QApplication.activeModalWidget()
                if dlg is None:
                    return
                for cb in dlg.findChildren(W.QCheckBox):
                    if "combine" in cb.text().lower():
                        cb.setChecked(True)
                dlg.accept()
            QtCore.QTimer.singleShot(80, drive_batch)
            act.trigger()
            wait(120)
            after_graphs = len(M.app.windows())
            check("BatchPlotDialog combined mode created new window", after_graphs > before_graphs,
                  (before_graphs, after_graphs))
            if after_graphs > before_graphs:
                newest = M.app.windows()[-1]
                check("combined graph has multiple layers", newest.numLayers() >= 2, newest.numLayers())

            # tables that the filter hides are not plotted, though they are checked
            activate(g)
            before = {w.name() for w in M.app.windows()}
            seen = []

            def filtered():
                dlg = W.QApplication.activeModalWidget()
                if dlg is None:
                    return
                dlg.findChildren(W.QLineEdit)[0].setText("BatchDstPos")
                lst = dlg.findChildren(W.QListWidget)[0]
                seen.append([lst.item(i).text() for i in range(lst.count()) if not lst.item(i).isHidden()])
                dlg.accept()
            QtCore.QTimer.singleShot(80, filtered)
            act.trigger()
            wait(120)
            new = [w for w in M.app.windows() if w.name() not in before]
            check("the filter leaves one table", seen == [["BatchDstPos"]], seen)
            check("one graph, of the table that is shown", len(new) == 1 and "BatchDstPos_Ycol" in new[0].activeLayer().curveNames(),
                  [(w.name(), w.activeLayer().curveNames()) for w in new])

    @case
    def pgfplots_upgraded_single_and_multilayer():
        t = M.newTable("PgfT", 3, 12)
        for i in range(12):
            x = float(i + 1)
            t.setCell(1, i + 1, x)
            t.setCell(2, i + 1, x * x if i < 6 else x * x + 100.0)
            t.setCell(3, i + 1, x * 3.0)

        # 1. Single layer with Data Labels + Axis Break + Reference Line + Shaded Region
        g1 = M.plot(t, "2", 2)
        l1 = g1.activeLayer()
        l1.setTitle("Wave 3A PGF")
        l1.setXTitle("X [units]")
        l1.setYTitle("Y [units]")
        l1.setCurveDataLabels(0, 1, "", 2, -6, 15, False, True)
        l1.setAxisBreak(0, True, 50.0, 120.0, 45.0)
        l1.addReferenceLine(True, 20.0, QtGui.QColor("#cc0000"), 1, 2, "Ref20")
        l1.addShadedRegion(False, 3.0, 5.0, QtGui.QColor("#2266cc"), 20, "Win")
        wait(30)

        tex1 = tmpfile("w3a_single.tex")
        g1.exportPgfplots(tex1)
        check("single-layer tex written", os.path.exists(tex1))
        txt1 = open(tex1, encoding="utf-8").read()
        check("single-layer uses standalone axis", "\\begin{axis}[" in txt1)
        check("single-layer has data labels (nodes near coords)", "nodes near coords" in txt1)
        check("single-layer has axis break discontinuity", "axis y discontinuity=parallel" in txt1)
        check("single-layer has reference line label", "Ref20" in txt1)
        dat1 = tmpfile("w3a_single_1.dat")
        check("data file has lbl column", os.path.exists(dat1) and "lbl" in open(dat1, encoding="utf-8").readline())

        # 2. Violin + Jitter export
        g_vio = M.newGraph("PgfViolin")
        lv = g_vio.activeLayer()
        lv.plotViolinDiagram(t, ["2", "3"], True, True)
        wait(30)
        tex_v = tmpfile("w3a_violin.tex")
        g_vio.exportPgfplots(tex_v)
        check("violin tex written", os.path.exists(tex_v))
        txt_v = open(tex_v, encoding="utf-8").read()
        check("violin tex contains KDE coordinates & jitter", "fill opacity=0.42" in txt_v and "only marks" in txt_v)

        # 3. Spectrogram + ColorBar export
        mat = M.newMatrix("PgfMat", 8, 8)
        for r in range(8):
            for c in range(8):
                mat.setCell(r + 1, c + 1, float((r - 3.5) ** 2 + (c - 3.5) ** 2))
        g_sp = M.app.plotColorMap(mat)
        wait(30)
        tex_s = tmpfile("w3a_spec.tex")
        g_sp.exportPgfplots(tex_s)
        check("spectrogram tex written", os.path.exists(tex_s))
        txt_s = open(tex_s, encoding="utf-8").read()
        check("spectrogram tex contains matrix plot and colorbar",
              "matrix plot*" in txt_s and "colorbar" in txt_s and "colormap=" in txt_s)

        # A cell stands where the program draws it: its middle, also when the coordinates of the matrix go down
        small = M.newMatrix("PgfSmall", 2, 4)
        for r in range(2):
            for c in range(4):
                small.setCell(r + 1, c + 1, 10.0 * r + c)

        def cells(name, *coordinates):
            small.setCoordinates(*coordinates)
            g = M.app.plotColorMap(small)
            wait(30)
            g.exportPgfplots(tmpfile(name + ".tex"))
            page = tmpfile(name + ".html")
            g.activeLayer().exportHtml(page)
            g.confirmClose(False)
            g.close()
            rows = [l.split() for l in open(tmpfile(name + "_map1.dat"), encoding="utf-8").read().splitlines()[1:] if l]
            sp = extract_html_json(open(page, encoding="utf-8").read())["layers"][0]["spectrograms"][0]
            return {(float(x), float(y)): float(z) for x, y, z in rows}, sp["z"]
        got, z = cells("w3a_cells", 0, 8, 0, 2)
        want = {(1 + 2 * c, .5 + r): 10 * r + c for r in range(2) for c in range(4)}
        check("the middles of the cells", got == want, got)
        check("the same in the page", z == [0, 1, 2, 3, 10, 11, 12, 13], z)
        got, z = cells("w3a_mirrored", 8, 0, 2, 0)
        want = {(7 - 2 * c, 1.5 - r): 10 * r + c for r in range(2) for c in range(4)}
        check("coordinates that go down", got == want, got)
        check("the same in the page, coordinates that go down", z == [13, 12, 11, 10, 3, 2, 1, 0], z)

        # 4. Multi-panel MultiLayer -> groupplots
        g_ml = M.plot(t, "2", 2)
        g_ml.addLayer()
        l2 = g_ml.layer(2)
        l2.insertCurve(t, "3", 2)
        l2.insertCurve(t, "2", 0)
        l2.enableAxis(1)
        l2.setCurveAxes(1, 2, 1)
        g_ml.setCols(2)
        g_ml.setRows(1)
        g_ml.arrangeLayers(True)
        wait(30)
        tex_ml = tmpfile("w3a_multi.tex")
        g_ml.exportPgfplots(tex_ml)
        check("multi-panel tex written", os.path.exists(tex_ml))
        txt_ml = open(tex_ml, encoding="utf-8").read()
        check("multi-panel uses groupplots library", "\\usepgfplotslibrary{groupplots}" in txt_ml)
        check("multi-panel has group size=2 by 1", "group size=2 by 1" in txt_ml)
        check("multi-panel has 2 nextgroupplot blocks", txt_ml.count("\\nextgroupplot[") == 2,
              txt_ml.count("\\nextgroupplot["))

        check("the curve of the right axis has its own axis over the second panel",
              txt_ml.count("\\addplot") == 3 and "at={(group c2r1.south west)}" in txt_ml and "axis y line*=right" in txt_ml,
              txt_ml[-900:])

        # 5. pdflatex compile verification if TeXLive is installed
        pdflatex = r"D:\Programs\LaTeX\TeXLive\2026\bin\windows\pdflatex.exe"
        if os.path.exists(pdflatex):
            for label, tf in (("single", tex1), ("violin", tex_v), ("spec", tex_s), ("multi", tex_ml)):
                d = os.path.dirname(tf)
                res = subprocess.run(
                    [pdflatex, "-interaction=nonstopmode", "-halt-on-error", os.path.basename(tf)],
                    cwd=d,
                    capture_output=True,
                    text=True,
                    timeout=60,
                )
                pdf = os.path.splitext(tf)[0] + ".pdf"
                check("pdflatex compiles %s cleanly" % label,
                      res.returncode == 0 and os.path.exists(pdf) and os.path.getsize(pdf) > 500,
                      res.stdout[-400:] if res.returncode != 0 else "ok")

    @case
    def interactive_html_export():
        t = M.newTable("HtmlT", 3, 10)
        for i in range(10):
            t.setCell(1, i + 1, float(i + 1))
            t.setCell(2, i + 1, float((i + 1) * 1.5))
            t.setCell(3, i + 1, float(10 - i))

        # 1. Single layer with special XSS characters, data labels, axis break, reference line
        g = M.plot(t, "2", 2)
        l = g.activeLayer()
        l.setTitle("Test </script><img onerror=1> <!-- <script> Plot")
        l.setCurveDataLabels(0, 1, "", 0, -8, 0, True, True)
        l.setAxisBreak(0, True, 4.0, 8.0, 50.0)
        l.addReferenceLine(True, 6.0, QtGui.QColor("#00aa44"), 2, 2, "Limit")
        wait(30)

        h1 = tmpfile("w3a_single.html")
        g.exportHtml(h1)
        check("single HTML written", os.path.exists(h1) and os.path.getsize(h1) > 2000)
        txt = open(h1, encoding="utf-8").read()
        txt_no_svgns = txt.replace("http://www.w3.org/2000/svg", "")
        check("HTML is standalone (no external http/https CDN links)",
              "http://" not in txt_no_svgns and "https://" not in txt_no_svgns)
        check("HTML escapes </script> inside embedded JSON",
              txt.count("</script>") == 2, txt.count("</script>"))
        data = extract_html_json(txt)
        check("JSON has 1 layer", len(data["layers"]) == 1)
        lay = data["layers"][0]
        check("JSON preserves XSS title safely as text", "</script>" in lay["title"] and "<!-- <script>" in lay["title"], lay["title"])
        check("no comment is opened inside the script", "<!--" not in txt)
        check("JSON has curve data", len(lay["curves"]) == 1 and len(lay["curves"][0]["x"]) == 10)
        check("JSON has point labels", len(lay["curves"][0].get("labels", [])) == 10)
        check("JSON has y axis break", "break" in lay["y"])
        check("JSON has reference line", len(lay["refs"]) == 1 and lay["refs"][0]["label"] == "Limit")

        # 2. Layer-level exportHtml + Violin + Spectrogram
        g_vio = M.newGraph("HtmlViolin")
        g_vio.activeLayer().plotViolinDiagram(t, ["2", "3"], True, True)
        h_vio = tmpfile("w3a_violin.html")
        check("layer.exportHtml returns True", g_vio.activeLayer().exportHtml(h_vio))
        dv = extract_html_json(open(h_vio, encoding="utf-8").read())
        check("HTML JSON contains 2 violin boxes with KDE & jitter",
              len(dv["layers"][0]["boxes"]) == 2
              and len(dv["layers"][0]["boxes"][0].get("kdeY", [])) > 10
              and len(dv["layers"][0]["boxes"][0].get("jx", [])) == 10)

        mat = M.newMatrix("HtmlMat", 6, 6)
        for r in range(6):
            for c in range(6):
                mat.setCell(r + 1, c + 1, float(r + c))
        g_sp = M.app.plotColorMap(mat)
        h_sp = tmpfile("w3a_spec.html")
        g_sp.exportHtml(h_sp)
        ds = extract_html_json(open(h_sp, encoding="utf-8").read())
        sp0 = ds["layers"][0]["spectrograms"][0]
        png_bytes = base64.b64decode(sp0["png"])
        check("HTML spectrogram embeds valid PNG", png_bytes.startswith(b"\x89PNG"))
        check("HTML spectrogram embeds Z hover grid", len(sp0.get("z", [])) == 36)

        # 3. Multi-panel HTML
        g_ml = M.plot(t, "2", 2)
        g_ml.addLayer()
        g_ml.layer(2).insertCurve(t, "3", 2)
        g_ml.setCols(2)
        g_ml.setRows(1)
        h_ml = tmpfile("w3a_multi.html")
        g_ml.exportHtml(h_ml)
        dm = extract_html_json(open(h_ml, encoding="utf-8").read())
        check("multi-panel HTML has cols=2 and 2 layers",
              dm["cols"] == 2 and len(dm["layers"]) == 2)

    @case
    def monkey_fuzz_wave3a():
        # Edge-case fuzzing: inverted rects, empty tables, NaN values, mismatched columns
        t = M.newTable("FuzzT", 2, 10)
        for i in range(10):
            t.setCell(1, i + 1, float(i))
            if i != 4:
                t.setCell(2, i + 1, float(i * 2))
        g = M.plot(t, "2", 2)
        l = g.activeLayer()
        for x1, x2, y1, y2, un in [
            (8.0, 2.0, 20.0, 0.0, False),
            (100.0, 200.0, 100.0, 200.0, False),
            (8.0, 2.0, 20.0, 0.0, True),
            (0.0, 0.0, 0.0, 0.0, False),
        ]:
            l.maskPointsInRect(x1, x2, y1, y2, un)
        l.unmaskAllPoints()
        check("monkey mask/unmask survives edge cases cleanly", l.numCurves() == 1)

        # Clone onto 1-column empty table must not crash
        t_small = M.newTable("FuzzSmall", 1, 0)
        cloned = M.app.cloneGraphWithTable(g, t_small, True, True)
        check("clone onto mismatched tiny table does not crash", cloned is not None)

        # Export HTML on NaN-bearing curve produces valid JSON
        hf = tmpfile("w3a_fuzz.html")
        g.exportHtml(hf)
        df = extract_html_json(open(hf, encoding="utf-8").read())
        check("fuzz HTML JSON valid", len(df["layers"]) == 1)


start(tests)

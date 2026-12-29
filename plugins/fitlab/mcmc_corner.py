"""Pure-PyQt6 MCMC Corner Plot and Trace Plot widgets (no matplotlib dependency)."""
import math

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets

Qt = QtCore.Qt


def _density_levels(H, fractions=(0.6827, 0.9545)):
    """Return histogram density thresholds enclosing the given probability fractions."""
    flat = np.sort(H.ravel())[::-1]
    total = float(flat.sum())
    if total <= 0:
        return [0.0 for _ in fractions]
    cdf = np.cumsum(flat) / total
    levels = []
    for f in fractions:
        idx = int(np.searchsorted(cdf, f))
        levels.append(float(flat[min(idx, len(flat) - 1)]))
    return levels


def _marching_segments(H, x_centers, y_centers, level):
    """Extract iso-contour line segments for H == level using marching squares."""
    ny, nx = H.shape
    segs = []
    if level <= 0 or ny < 2 or nx < 2:
        return segs

    def interp(v1, v2, p1, p2):
        dv = v2 - v1
        t = 0.5 if abs(dv) < 1e-30 else (level - v1) / dv
        t = max(0.0, min(1.0, float(t)))
        return p1 + t * (p2 - p1)

    for j in range(ny - 1):
        y0, y1 = float(y_centers[j]), float(y_centers[j + 1])
        for i in range(nx - 1):
            x0, x1 = float(x_centers[i]), float(x_centers[i + 1])
            v00 = float(H[j, i])
            v10 = float(H[j, i + 1])
            v11 = float(H[j + 1, i + 1])
            v01 = float(H[j + 1, i])
            code = ((v00 >= level) << 0) | ((v10 >= level) << 1) | ((v11 >= level) << 2) | ((v01 >= level) << 3)
            if code == 0 or code == 15:
                continue
            pts = []
            if (v00 >= level) != (v10 >= level):
                pts.append((interp(v00, v10, x0, x1), y0))
            if (v10 >= level) != (v11 >= level):
                pts.append((x1, interp(v10, v11, y0, y1)))
            if (v11 >= level) != (v01 >= level):
                pts.append((interp(v01, v11, x0, x1), y1))
            if (v01 >= level) != (v00 >= level):
                pts.append((x0, interp(v00, v01, y0, y1)))
            if len(pts) == 2:
                segs.append((pts[0], pts[1]))
            elif len(pts) == 4:
                segs.append((pts[0], pts[1]))
                segs.append((pts[2], pts[3]))
    return segs


def _smooth_2d(H):
    """Lightweight 3x3 Gaussian-like box smoothing (zero external deps)."""
    k = np.array([[1, 2, 1], [2, 4, 2], [1, 2, 1]], float) / 16.0
    pad = np.pad(H, 1, mode="edge")
    out = np.zeros_like(H, float)
    for dy in range(3):
        for dx in range(3):
            out += k[dy, dx] * pad[dy:dy + H.shape[0], dx:dx + H.shape[1]]
    return out


class CornerPlotView(QtWidgets.QWidget):
    """Triangle corner plot: 1D marginalized posteriors on diagonal, 2D 68%/95% contours below."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("cornerPlotView")
        self.setMinimumSize(320, 260)
        self.mcmc = None
        self.empty_text = ""

    def set_mcmc(self, mcmc_result, text=""):
        self.mcmc = mcmc_result
        self.empty_text = text
        self.update()

    def paintEvent(self, ev):
        p = QtGui.QPainter(self)
        self.render_to(p, self.width(), self.height())
        p.end()

    def render_to(self, p, w, h):
        pal = self.palette()
        bg, fg = pal.base().color(), pal.text().color()
        p.fillRect(0, 0, w, h, bg)
        if self.mcmc is None or self.mcmc.samples.size == 0:
            p.setPen(fg)
            p.drawText(QtCore.QRectF(12, 12, w - 24, h - 24),
                       int(Qt.AlignmentFlag.AlignCenter) | int(Qt.TextFlag.TextWordWrap),
                       self.empty_text)
            return

        p.setRenderHint(QtGui.QPainter.RenderHint.Antialiasing)
        samples = self.mcmc.samples
        names = self.mcmc.names
        ndim = len(names)
        # Cap displayed dimensions to 6 for readability
        show = min(ndim, 6)
        samples = samples[:, :show]
        names = names[:show]

        fm = p.fontMetrics()
        margin_l = max(56, fm.horizontalAdvance("-0.00e+00") + 14)
        margin_b = max(36, fm.height() * 2 + 12)
        margin_t = max(24, fm.height() + 10)
        margin_r = 14
        gap = 8
        cw = max(24.0, (w - margin_l - margin_r - gap * (show - 1)) / show)
        ch = max(24.0, (h - margin_t - margin_b - gap * (show - 1)) / show)

        # Ranges per parameter (0.5..99.5% with 8% pad)
        bounds = []
        for d in range(show):
            col = samples[:, d]
            lo, hi = float(np.percentile(col, 0.5)), float(np.percentile(col, 99.5))
            if not (math.isfinite(lo) and math.isfinite(hi)) or hi <= lo:
                m = float(np.nanmedian(col)) if np.isfinite(col).any() else 0.0
                lo, hi = m - 1.0, m + 1.0
            pad = 0.08 * (hi - lo)
            bounds.append((lo - pad, hi + pad))

        accent = QtGui.QColor("#1f77b4")
        accent2 = QtGui.QColor("#d62728")
        frame_pen = QtGui.QPen(QtGui.QColor(fg.red(), fg.green(), fg.blue(), 120), 1.0)
        small_font = QtGui.QFont(p.font())
        small_font.setPointSizeF(max(7.5, small_font.pointSizeF() - 1.0))

        # Subsample scatter points once
        rng = np.random.default_rng(0)
        n_scat = min(len(samples), 1200)
        scat_idx = rng.choice(len(samples), size=n_scat, replace=False) if len(samples) > n_scat else np.arange(len(samples))

        for row in range(show):
            for col in range(row + 1):
                rx = margin_l + col * (cw + gap)
                ry = margin_t + row * (ch + gap)
                rect = QtCore.QRectF(rx, ry, cw, ch)
                x0, x1 = bounds[col]

                if row == col:
                    # 1D histogram on diagonal
                    vals = samples[:, col]
                    hist, edges = np.histogram(vals, bins=24, range=(x0, x1))
                    hmax = max(1, int(hist.max()))
                    p.save()
                    p.setClipRect(rect)
                    fill_c = QtGui.QColor(accent)
                    fill_c.setAlpha(65)
                    path = QtGui.QPainterPath()
                    path.moveTo(rect.left(), rect.bottom())
                    for b in range(len(hist)):
                        bx0 = rect.left() + (edges[b] - x0) / (x1 - x0) * rect.width()
                        bx1 = rect.left() + (edges[b + 1] - x0) / (x1 - x0) * rect.width()
                        by = rect.bottom() - (hist[b] / hmax) * (rect.height() * 0.88)
                        path.lineTo(bx0, by)
                        path.lineTo(bx1, by)
                    path.lineTo(rect.right(), rect.bottom())
                    path.closeSubpath()
                    p.fillPath(path, fill_c)
                    p.setPen(QtGui.QPen(accent, 1.4))
                    p.drawPath(path)

                    # Median and 16/84 percentiles
                    med = float(self.mcmc.medians[col])
                    q16 = float(self.mcmc.lo16[col])
                    q84 = float(self.mcmc.hi84[col])
                    for qv, style, col_pen in (
                        (q16, Qt.PenStyle.DashLine, accent2),
                        (med, Qt.PenStyle.SolidLine, accent2),
                        (q84, Qt.PenStyle.DashLine, accent2),
                    ):
                        qx = rect.left() + (qv - x0) / (x1 - x0) * rect.width()
                        p.setPen(QtGui.QPen(col_pen, 1.2, style))
                        p.drawLine(QtCore.QPointF(qx, rect.top()), QtCore.QPointF(qx, rect.bottom()))
                    p.restore()

                    # Title above diagonal
                    p.setFont(small_font)
                    p.setPen(fg)
                    title = "%s = %.4g (+%.2g/−%.2g)" % (names[col], med, q84 - med, med - q16)
                    p.drawText(QtCore.QRectF(rx - 10, ry - fm.height() - 2, cw + 20, fm.height() + 2),
                               int(Qt.AlignmentFlag.AlignCenter), title)
                else:
                    # 2D scatter + 68%/95% density contours
                    y0, y1 = bounds[row]
                    vx = samples[:, col]
                    vy = samples[:, row]
                    p.save()
                    p.setClipRect(rect)

                    # Faint posterior scatter
                    dot_c = QtGui.QColor(accent)
                    dot_c.setAlpha(45)
                    p.setPen(QtGui.QPen(dot_c, 1.8))
                    sx = rect.left() + (vx[scat_idx] - x0) / (x1 - x0) * rect.width()
                    sy = rect.bottom() - (vy[scat_idx] - y0) / (y1 - y0) * rect.height()
                    pts = [QtCore.QPointF(float(a), float(b)) for a, b in zip(sx, sy)]
                    p.drawPoints(QtGui.QPolygonF(pts))

                    # 2D density contours (68% solid, 95% dashed)
                    H, xe, ye = np.histogram2d(vx, vy, bins=24, range=[[x0, x1], [y0, y1]])
                    H = _smooth_2d(H.T)  # shape (ny, nx)
                    xc = 0.5 * (xe[:-1] + xe[1:])
                    yc = 0.5 * (ye[:-1] + ye[1:])
                    lvl68, lvl95 = _density_levels(H, (0.6827, 0.9545))
                    for lvl, pen in (
                        (lvl95, QtGui.QPen(accent2, 1.1, Qt.PenStyle.DashLine)),
                        (lvl68, QtGui.QPen(accent2, 1.6, Qt.PenStyle.SolidLine)),
                    ):
                        p.setPen(pen)
                        for (ax, ay), (bx, by) in _marching_segments(H, xc, yc, lvl):
                            px1 = rect.left() + (ax - x0) / (x1 - x0) * rect.width()
                            py1 = rect.bottom() - (ay - y0) / (y1 - y0) * rect.height()
                            px2 = rect.left() + (bx - x0) / (x1 - x0) * rect.width()
                            py2 = rect.bottom() - (by - y0) / (y1 - y0) * rect.height()
                            p.drawLine(QtCore.QPointF(px1, py1), QtCore.QPointF(px2, py2))
                    p.restore()

                # Frame
                p.setPen(frame_pen)
                p.setBrush(Qt.BrushStyle.NoBrush)
                p.drawRect(rect)

                # Axis labels on bottom row and left column
                p.setFont(small_font)
                p.setPen(fg)
                if row == show - 1:
                    p.drawText(QtCore.QRectF(rx, rect.bottom() + 2, cw, fm.height()),
                               int(Qt.AlignmentFlag.AlignLeft), "%.3g" % x0)
                    p.drawText(QtCore.QRectF(rx, rect.bottom() + 2, cw, fm.height()),
                               int(Qt.AlignmentFlag.AlignRight), "%.3g" % x1)
                    p.drawText(QtCore.QRectF(rx, rect.bottom() + fm.height() + 2, cw, fm.height()),
                               int(Qt.AlignmentFlag.AlignCenter), names[col])
                if col == 0 and row > 0:
                    y0, y1 = bounds[row]
                    p.drawText(QtCore.QRectF(4, ry, margin_l - 8, fm.height()),
                               int(Qt.AlignmentFlag.AlignRight), "%.3g" % y1)
                    p.drawText(QtCore.QRectF(4, rect.bottom() - fm.height(), margin_l - 8, fm.height()),
                               int(Qt.AlignmentFlag.AlignRight), "%.3g" % y0)
                    p.drawText(QtCore.QRectF(4, ry + ch / 2 - fm.height() / 2, margin_l - 8, fm.height()),
                               int(Qt.AlignmentFlag.AlignLeft), names[row])


class TracePlotView(QtWidgets.QWidget):
    """MCMC walker trace plots per free parameter with burn-in indicator."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("tracePlotView")
        self.setMinimumSize(320, 220)
        self.mcmc = None
        self.empty_text = ""

    def set_mcmc(self, mcmc_result, text=""):
        self.mcmc = mcmc_result
        self.empty_text = text
        self.update()

    def paintEvent(self, ev):
        p = QtGui.QPainter(self)
        pal = self.palette()
        bg, fg = pal.base().color(), pal.text().color()
        w, h = self.width(), self.height()
        p.fillRect(0, 0, w, h, bg)
        if self.mcmc is None or self.mcmc.chain.size == 0:
            p.setPen(fg)
            p.drawText(QtCore.QRectF(12, 12, w - 24, h - 24),
                       int(Qt.AlignmentFlag.AlignCenter) | int(Qt.TextFlag.TextWordWrap),
                       self.empty_text)
            p.end()
            return

        p.setRenderHint(QtGui.QPainter.RenderHint.Antialiasing)
        chain = self.mcmc.chain
        n_steps, n_walkers, ndim = chain.shape
        show = min(ndim, 6)
        fm = p.fontMetrics()
        ml, mr, mt, mb = 64, 14, 14, fm.height() + 10
        gap = 8
        ph = max(24.0, (h - mt - mb - gap * (show - 1)) / show)
        pw = max(30.0, w - ml - mr)
        stride = max(1, n_steps // 250)
        xs = np.arange(0, n_steps, stride)
        show_walkers = min(n_walkers, 16)

        for d in range(show):
            ry = mt + d * (ph + gap)
            rect = QtCore.QRectF(ml, ry, pw, ph)
            vals = chain[:, :, d]
            lo, hi = float(np.nanmin(vals)), float(np.nanmax(vals))
            if not (hi > lo):
                lo, hi = lo - 1.0, hi + 1.0
            pad = 0.06 * (hi - lo)
            lo, hi = lo - pad, hi + pad

            p.save()
            p.setClipRect(rect)
            # Burn-in shading
            bx = rect.left() + (self.mcmc.burn_in / max(1, n_steps - 1)) * rect.width()
            p.fillRect(QtCore.QRectF(rect.left(), rect.top(), bx - rect.left(), rect.height()),
                       QtGui.QColor(220, 80, 60, 28))
            p.setPen(QtGui.QPen(QtGui.QColor("#d62728"), 1.0, Qt.PenStyle.DashLine))
            p.drawLine(QtCore.QPointF(bx, rect.top()), QtCore.QPointF(bx, rect.bottom()))

            line_c = QtGui.QColor(31, 119, 180, 75)
            p.setPen(QtGui.QPen(line_c, 0.9))
            for wk in range(show_walkers):
                poly = QtGui.QPolygonF([
                    QtCore.QPointF(
                        rect.left() + (s / max(1, n_steps - 1)) * rect.width(),
                        rect.bottom() - (float(vals[s, wk]) - lo) / (hi - lo) * rect.height(),
                    )
                    for s in xs
                ])
                p.drawPolyline(poly)
            p.restore()

            p.setPen(QtGui.QPen(QtGui.QColor(fg.red(), fg.green(), fg.blue(), 120), 1.0))
            p.drawRect(rect)
            p.setPen(fg)
            rhat = self.mcmc.rhat[d]
            lbl = "%s\nR̂=%.2f" % (self.mcmc.names[d], rhat) if math.isfinite(rhat) else self.mcmc.names[d]
            p.drawText(QtCore.QRectF(4, ry, ml - 8, ph), int(Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight), lbl)

        p.end()

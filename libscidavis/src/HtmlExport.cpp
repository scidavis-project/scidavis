/***************************************************************************
    File                 : HtmlExport.cpp
    Project              : SciDAVis
    Description          : Export of a 2D Graph or MultiLayer to a standalone,
                           offline interactive HTML5 document (SVG + JS).
 ***************************************************************************/
#include "HtmlExport.h"
#include "CurveExport.h"
#include "Graph.h"
#include "Grid.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "ReferenceItem.h"

#include <qwt_scale_div.h>
#include <qwt_scale_engine.h>
#include <qwt_symbol.h>

#include <QBuffer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QStringConverter>
#include <QTextStream>
#include <cmath>

namespace {

QJsonValue finiteVal(double v)
{
    return std::isfinite(v) ? QJsonValue(v) : QJsonValue(QJsonValue::Null);
}

QString dashString(Qt::PenStyle s)
{
    switch (s) {
    case Qt::DashLine:
        return QStringLiteral("6,4");
    case Qt::DotLine:
        return QStringLiteral("2,3");
    case Qt::DashDotLine:
        return QStringLiteral("6,3,2,3");
    case Qt::DashDotDotLine:
        return QStringLiteral("6,3,2,3,2,3");
    default:
        return QString();
    }
}

QString symbolName(int style)
{
    switch (style) {
    case QwtSymbol::Ellipse:
        return QStringLiteral("circle");
    case QwtSymbol::Rect:
        return QStringLiteral("square");
    case QwtSymbol::Diamond:
        return QStringLiteral("diamond");
    case QwtSymbol::Triangle:
    case QwtSymbol::UTriangle:
        return QStringLiteral("utriangle");
    case QwtSymbol::DTriangle:
        return QStringLiteral("dtriangle");
    case QwtSymbol::Cross:
        return QStringLiteral("cross");
    case QwtSymbol::XCross:
        return QStringLiteral("xcross");
    default:
        return QStringLiteral("circle");
    }
}

QString kindName(ExportCurve::Kind k)
{
    switch (k) {
    case ExportCurve::StepsLate:
        return QStringLiteral("stepsLate");
    case ExportCurve::StepsEarly:
        return QStringLiteral("stepsEarly");
    case ExportCurve::Sticks:
        return QStringLiteral("sticks");
    case ExportCurve::Bars:
        return QStringLiteral("bars");
    case ExportCurve::HorizontalBars:
        return QStringLiteral("hbars");
    case ExportCurve::YErrors:
        return QStringLiteral("yerr");
    case ExportCurve::XErrors:
        return QStringLiteral("xerr");
    case ExportCurve::Band:
        return QStringLiteral("band");
    default:
        return QStringLiteral("line");
    }
}

QColor interpolateStops(const QVector<QPair<double, QColor>> &stops, double t)
{
    t = qBound(0.0, t, 1.0);
    if (stops.isEmpty())
        return QColor(Qt::gray);
    if (t <= stops.first().first)
        return stops.first().second;
    if (t >= stops.last().first)
        return stops.last().second;
    for (int i = 1; i < stops.size(); ++i) {
        if (t <= stops[i].first) {
            const double span = stops[i].first - stops[i - 1].first;
            const double f = span > 0.0 ? (t - stops[i - 1].first) / span : 0.0;
            const QColor &a = stops[i - 1].second;
            const QColor &b = stops[i].second;
            return QColor(qRound(a.red() + f * (b.red() - a.red())),
                          qRound(a.green() + f * (b.green() - a.green())),
                          qRound(a.blue() + f * (b.blue() - a.blue())));
        }
    }
    return stops.last().second;
}

QString spectrogramToBase64Png(const ExportSpectrogram &es)
{
    if (es.rows <= 0 || es.cols <= 0 || es.zValues.size() < es.rows * es.cols)
        return QString();
    QImage img(es.cols, es.rows, QImage::Format_ARGB32);
    const double span = (es.zMax > es.zMin) ? (es.zMax - es.zMin) : 1.0;
    for (int r = 0; r < es.rows; ++r) {
        // SVG image y=0 is top (= yMax), while r=0 is yMin -> flip vertically
        const int imgY = es.rows - 1 - r;
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(imgY));
        for (int c = 0; c < es.cols; ++c) {
            const double zv = es.zValues[r * es.cols + c];
            if (!std::isfinite(zv)) {
                line[c] = qRgba(0, 0, 0, 0);
            } else {
                const QColor col = interpolateStops(es.colorStops, (zv - es.zMin) / span);
                line[c] = col.rgba();
            }
        }
    }
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return QString::fromLatin1(bytes.toBase64());
}

QJsonObject serializeAxis(Graph *g, int axis)
{
    Plot *plot = g->plotWidget();
    const QwtScaleDiv d = plot->axisScaleDiv(axis);
    const double lo = d.lowerBound(), hi = d.upperBound();
    QJsonObject ax;
    ax["title"] = g->axisTitle(axis);
    ax["min"] = finiteVal(qMin(lo, hi));
    ax["max"] = finiteVal(qMax(lo, hi));
    ax["reverse"] = (lo > hi);
    ax["log"] = plot->axisScaleEngine(axis) && isLogEngine(plot->axisScaleEngine(axis));
    ax["enabled"] = plot->axisEnabled(axis);
    if (g->hasAxisBreak(axis)) {
        QJsonObject brk;
        brk["start"] = finiteVal(g->axisBreakStart(axis));
        brk["end"] = finiteVal(g->axisBreakEnd(axis));
        brk["pos"] = finiteVal(g->axisBreakPosition(axis) / 100.0);
        ax["break"] = brk;
    }
    const ExportTicks ticks = exportTicks(g, axis);
    if (!ticks.values.isEmpty()) {
        QJsonArray tv, tl;
        for (double v : ticks.values)
            tv.append(finiteVal(v));
        for (const QString &s : ticks.labels)
            tl.append(s);
        ax["tickValues"] = tv;
        ax["tickLabels"] = tl;
    }
    return ax;
}

QJsonObject serializeLayer(Graph *g, QStringList &skipped)
{
    Plot *plot = g->plotWidget();
    QJsonObject layer;
    layer["title"] = plot->title().text();
    layer["bg"] = plot->canvasBackground().color().isValid() ? plot->canvasBackground().color().name()
                                                             : QStringLiteral("#ffffff");
    layer["x"] = serializeAxis(g, QwtPlot::xBottom);
    layer["y"] = serializeAxis(g, QwtPlot::yLeft);
    layer["xTop"] = serializeAxis(g, QwtPlot::xTop);
    layer["yRight"] = serializeAxis(g, QwtPlot::yRight);

    QJsonObject grid;
    if (Grid *gr = plot->grid()) {
        grid["x"] = gr->xEnabled();
        grid["y"] = gr->yEnabled();
        grid["xMinor"] = gr->xMinEnabled();
        grid["yMinor"] = gr->yMinEnabled();
        grid["color"] = gr->majPenX().color().name();
    }
    layer["grid"] = grid;

    // Curves
    QJsonArray curvesArr;
    const QList<ExportCurve> curves = exportCurves(g, &skipped, true);
    for (const ExportCurve &c : curves) {
        QJsonObject co;
        co["kind"] = kindName(c.kind);
        co["title"] = c.title;
        co["hasLine"] = c.hasLine;
        co["hasSymbol"] = c.hasSymbol;
        co["top"] = c.top;
        co["right"] = c.right;
        const QColor lineCol = c.pen.color().isValid() ? c.pen.color() : QColor(Qt::black);
        const QColor symCol = c.symbol.pen().color().isValid() ? c.symbol.pen().color() : lineCol;
        const QColor symFill = c.symbol.brush().style() != Qt::NoBrush
                ? c.symbol.brush().color()
                : QColor(Qt::transparent);
        co["color"] = (c.hasLine || c.kind == ExportCurve::Band || c.kind == ExportCurve::YErrors
                       || c.kind == ExportCurve::XErrors)
                ? lineCol.name()
                : symCol.name();
        co["lineWidth"] = qMax(0.8, c.pen.widthF());
        co["dash"] = dashString(c.pen.style());
        co["fill"] = (c.brush.style() != Qt::NoBrush) ? c.brush.color().name() : QString();
        co["opacity"] = c.opacity;
        co["barWidth"] = c.barWidth;
        co["symbol"] = symbolName(c.symbol.style());
        co["symbolSize"] = qMax(3.0, double(c.symbol.size().width()) * 0.55);
        co["symbolStroke"] = symCol.name();
        co["symbolFill"] = (c.symbol.brush().style() != Qt::NoBrush) ? symFill.name() : QStringLiteral("none");

        QJsonArray xa, ya, lowa, higha;
        for (int i = 0; i < c.x.size(); ++i) {
            xa.append(finiteVal(c.x[i]));
            ya.append(finiteVal(c.y[i]));
        }
        co["x"] = xa;
        co["y"] = ya;
        if (!c.low.isEmpty() && !c.high.isEmpty()) {
            for (int i = 0; i < c.low.size(); ++i) {
                lowa.append(finiteVal(c.low[i]));
                higha.append(finiteVal(c.high[i]));
            }
            co["low"] = lowa;
            co["high"] = higha;
        }
        if (c.hasLabels && !c.pointLabels.isEmpty()) {
            QJsonArray la;
            for (const QString &lbl : c.pointLabels)
                la.append(lbl);
            co["labels"] = la;
            co["labelDx"] = c.labelOffsetX;
            co["labelDy"] = c.labelOffsetY;
            co["labelRot"] = c.labelRotation;
            co["labelColor"] = c.labelColor.name();
            co["labelHalo"] = c.labelHalo;
            co["labelPt"] = c.labelFontPt;
        }
        curvesArr.append(co);
    }
    layer["curves"] = curvesArr;

    // Box / Violin curves
    QJsonArray boxesArr;
    for (const ExportBox &eb : exportBoxes(g)) {
        QJsonObject bo;
        bo["title"] = eb.title;
        bo["x"] = finiteVal(eb.x);
        bo["hw"] = finiteVal(eb.halfWidth);
        bo["boxLow"] = finiteVal(eb.boxLow);
        bo["boxHigh"] = finiteVal(eb.boxHigh);
        bo["median"] = finiteVal(eb.median);
        bo["mean"] = finiteVal(eb.mean);
        bo["wLow"] = finiteVal(eb.whiskerLow);
        bo["wHigh"] = finiteVal(eb.whiskerHigh);
        bo["hasBox"] = eb.hasBox;
        bo["hasWhiskers"] = eb.hasWhiskers;
        bo["isViolin"] = eb.isViolin;
        bo["hasInnerBox"] = eb.hasInnerBox;
        bo["color"] = eb.pen.color().isValid() ? eb.pen.color().name() : QStringLiteral("#1f77b4");
        bo["fill"] = (eb.brush.style() != Qt::NoBrush && eb.brush.color().isValid())
                ? eb.brush.color().name()
                : bo["color"].toString();
        if (!eb.kdeY.isEmpty()) {
            QJsonArray ky, kw;
            for (int k = 0; k < eb.kdeY.size(); ++k) {
                ky.append(finiteVal(eb.kdeY[k]));
                kw.append(finiteVal(eb.kdeHalfW[k]));
            }
            bo["kdeY"] = ky;
            bo["kdeW"] = kw;
        }
        if (eb.showJitter && !eb.jitter.isEmpty()) {
            QJsonArray jx, jy;
            for (const QPointF &pt : eb.jitter) {
                jx.append(finiteVal(pt.x()));
                jy.append(finiteVal(pt.y()));
            }
            bo["jx"] = jx;
            bo["jy"] = jy;
        }
        boxesArr.append(bo);
    }
    layer["boxes"] = boxesArr;

    // Spectrograms
    QJsonArray specsArr;
    for (const ExportSpectrogram &es : exportSpectrograms(g)) {
        QJsonObject so;
        so["title"] = es.title;
        so["xMin"] = finiteVal(es.xMin);
        so["xMax"] = finiteVal(es.xMax);
        so["yMin"] = finiteVal(es.yMin);
        so["yMax"] = finiteVal(es.yMax);
        so["zMin"] = finiteVal(es.zMin);
        so["zMax"] = finiteVal(es.zMax);
        so["rows"] = es.rows;
        so["cols"] = es.cols;
        so["colorbar"] = es.hasColorBar;
        so["png"] = spectrogramToBase64Png(es);
        QJsonArray stops;
        for (const auto &st : es.colorStops) {
            QJsonObject s;
            s["t"] = st.first;
            s["c"] = st.second.name();
            stops.append(s);
        }
        so["stops"] = stops;
        // Include compact z grid for hover readout when matrix is reasonably sized
        if (es.rows * es.cols <= 16384) {
            QJsonArray zv;
            for (double v : es.zValues)
                zv.append(finiteVal(v));
            so["z"] = zv;
        }
        specsArr.append(so);
    }
    layer["spectrograms"] = specsArr;

    // Reference items
    QJsonArray refsArr;
    for (ReferenceItem *ri : g->referenceItems()) {
        if (!ri || !ri->isVisible())
            continue;
        QJsonObject ro;
        switch (ri->kind()) {
        case ReferenceItem::HorizontalLine:
            ro["kind"] = QStringLiteral("hline");
            break;
        case ReferenceItem::VerticalLine:
            ro["kind"] = QStringLiteral("vline");
            break;
        case ReferenceItem::HorizontalBand:
            ro["kind"] = QStringLiteral("hband");
            break;
        case ReferenceItem::VerticalBand:
            ro["kind"] = QStringLiteral("vband");
            break;
        }
        ro["pos"] = finiteVal(ri->pos());
        ro["pos2"] = finiteVal(ri->pos2());
        ro["color"] = ri->color().name();
        ro["width"] = qMax(1, ri->lineWidth());
        ro["dash"] = dashString(ri->penStyle());
        ro["opacity"] = ri->opacity() / 100.0;
        ro["label"] = ri->label();
        refsArr.append(ro);
    }
    layer["refs"] = refsArr;

    return layer;
}

const char *kHtmlHead = R"SDHTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>%TITLE%</title>
<style>
:root{--bg:#f4f6f9;--card:#ffffff;--fg:#1c2330;--muted:#5a6577;--border:#d8dee9;--accent:#2563eb;}
body.dark{--bg:#131720;--card:#1c2230;--fg:#e5e9f0;--muted:#9aa5b8;--border:#2e3748;--accent:#60a5fa;}
*{box-sizing:border-box;}
body{margin:0;padding:16px;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--fg);}
.bar{display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin-bottom:14px;padding:10px 14px;background:var(--card);border:1px solid var(--border);border-radius:10px;}
.bar h1{font-size:15px;font-weight:600;margin:0 auto 0 0;}
.btn{padding:5px 11px;font-size:12px;border:1px solid var(--border);background:var(--card);color:var(--fg);border-radius:6px;cursor:pointer;}
.btn:hover{border-color:var(--accent);color:var(--accent);}
.btn.on{background:var(--accent);color:#fff;border-color:var(--accent);}
.hint{font-size:11px;color:var(--muted);}
.grid{display:grid;gap:14px;}
.panel{position:relative;background:var(--card);border:1px solid var(--border);border-radius:10px;padding:8px;overflow:hidden;}
.panel svg{display:block;width:100%;height:auto;user-select:none;}
.legend{display:flex;flex-wrap:wrap;gap:6px 14px;padding:6px 10px 2px;font-size:12px;}
.leg-item{display:inline-flex;align-items:center;gap:6px;cursor:pointer;user-select:none;opacity:1;}
.leg-item.off{opacity:0.35;text-decoration:line-through;}
.leg-swatch{width:14px;height:3px;border-radius:2px;display:inline-block;}
.tip{position:fixed;pointer-events:none;z-index:99;padding:6px 10px;font-size:12px;line-height:1.4;background:rgba(20,25,36,0.92);color:#f8fafc;border-radius:6px;box-shadow:0 4px 14px rgba(0,0,0,0.28);display:none;max-width:280px;white-space:pre-line;}
</style>
</head>
<body>
<div class="bar">
  <h1>%TITLE%</h1>
  <span class="hint">Wheel: zoom &middot; Drag: pan &middot; Shift+drag: box zoom &middot; Double-click: reset</span>
  <button class="btn" id="btnReset">Reset Zoom</button>
  <button class="btn on" id="btnCross">Crosshair</button>
  <button class="btn" id="btnTheme">Dark</button>
  <button class="btn" id="btnSvg">Download SVG</button>
  <button class="btn" id="btnPng">Download PNG</button>
</div>
<div class="grid" id="grid"></div>
<div class="tip" id="tip"></div>
<script id="scidavis-data" type="application/json">
)SDHTML";

const char *kHtmlTail = R"SDHTML(
</script>
<script>
(function(){
"use strict";
const DATA = JSON.parse(document.getElementById("scidavis-data").textContent);
const NS = "http://www.w3.org/2000/svg";
const grid = document.getElementById("grid");
const tip = document.getElementById("tip");
grid.style.gridTemplateColumns = "repeat(" + Math.max(1, DATA.cols || 1) + ", minmax(320px, 1fr))";
let showCrosshair = true;
const panels = [];

function el(tag, attrs, parent){
  const n = document.createElementNS(NS, tag);
  if(attrs) for(const k in attrs) n.setAttribute(k, attrs[k]);
  if(parent) parent.appendChild(n);
  return n;
}
function fmt(v){
  if(v === null || !Number.isFinite(v)) return "";
  const a = Math.abs(v);
  if(a !== 0 && (a >= 1e5 || a < 1e-3)) return v.toExponential(3);
  return Number(v.toPrecision(6)).toString();
}
function makeScale(ax, p0, p1){
  const lo = ax.min, hi = ax.max, rev = !!ax.reverse, log = !!ax.log && lo > 0 && hi > 0;
  const brk = (!log && ax.break && ax.break.start > lo && ax.break.end < hi && ax.break.start < ax.break.end) ? ax.break : null;
  const span = p1 - p0;
  function frac(v){
    if(log){
      if(!(v > 0)) return NaN;
      return (Math.log10(v) - Math.log10(lo)) / (Math.log10(hi) - Math.log10(lo));
    }
    if(brk){
      const gap = 0.03, p = Math.min(0.85, Math.max(0.15, brk.pos || 0.5));
      const pL = p - gap/2, pR = p + gap/2;
      if(v <= brk.start) return pL * (v - lo) / (brk.start - lo);
      if(v >= brk.end) return pR + (1 - pR) * (v - brk.end) / (hi - brk.end);
      return p;
    }
    return hi === lo ? 0.5 : (v - lo) / (hi - lo);
  }
  function fwd(v){
    const f = frac(v);
    if(!Number.isFinite(f)) return NaN;
    return p0 + (rev ? (1 - f) : f) * span;
  }
  function inv(px){
    let f = span === 0 ? 0.5 : (px - p0) / span;
    if(rev) f = 1 - f;
    if(log) return Math.pow(10, Math.log10(lo) + f * (Math.log10(hi) - Math.log10(lo)));
    if(brk){
      const gap = 0.03, p = Math.min(0.85, Math.max(0.15, brk.pos || 0.5));
      const pL = p - gap/2, pR = p + gap/2;
      if(f <= pL) return lo + (f / pL) * (brk.start - lo);
      if(f >= pR) return brk.end + ((f - pR) / (1 - pR)) * (hi - brk.end);
      return 0.5 * (brk.start + brk.end);
    }
    return lo + f * (hi - lo);
  }
  return {fwd, inv, lo, hi, log, rev, brk, p0, p1};
}
function niceTicks(sc, count){
  if(sc.log){
    const e0 = Math.floor(Math.log10(sc.lo)), e1 = Math.ceil(Math.log10(sc.hi));
    const t = [];
    for(let e = e0; e <= e1; e++){ const v = Math.pow(10, e); if(v >= sc.lo * 0.999 && v <= sc.hi * 1.001) t.push(v); }
    return t.length ? t : [sc.lo, sc.hi];
  }
  function lin(a, b, n){
    const sp = b - a; if(!(sp > 0)) return [a];
    const raw = sp / Math.max(2, n);
    const pow = Math.pow(10, Math.floor(Math.log10(raw)));
    const m = raw / pow;
    const step = (m < 1.5 ? 1 : m < 3 ? 2 : m < 7 ? 5 : 10) * pow;
    const out = [];
    for(let v = Math.ceil(a / step - 1e-9) * step; v <= b + step * 1e-6; v += step)
      out.push(Math.abs(v) < step * 1e-9 ? 0 : v);
    return out;
  }
  if(sc.brk) return lin(sc.lo, sc.brk.start, Math.max(2, Math.round(count/2))).concat(lin(sc.brk.end, sc.hi, Math.max(2, Math.round(count/2))));
  return lin(sc.lo, sc.hi, count);
}
function drawSymbol(g, shape, x, y, r, stroke, fill){
  if(shape === "square") el("rect",{x:x-r,y:y-r,width:2*r,height:2*r,stroke,fill,"stroke-width":1.2},g);
  else if(shape === "diamond") el("polygon",{points:`${x},${y-r*1.2} ${x+r*1.2},${y} ${x},${y+r*1.2} ${x-r*1.2},${y}`,stroke,fill,"stroke-width":1.2},g);
  else if(shape === "utriangle") el("polygon",{points:`${x},${y-r*1.2} ${x+r*1.1},${y+r} ${x-r*1.1},${y+r}`,stroke,fill,"stroke-width":1.2},g);
  else if(shape === "dtriangle") el("polygon",{points:`${x},${y+r*1.2} ${x+r*1.1},${y-r} ${x-r*1.1},${y-r}`,stroke,fill,"stroke-width":1.2},g);
  else if(shape === "cross") el("path",{d:`M${x-r},${y}H${x+r}M${x},${y-r}V${y+r}`,stroke,"stroke-width":1.4,fill:"none"},g);
  else if(shape === "xcross") el("path",{d:`M${x-r*0.8},${y-r*0.8}L${x+r*0.8},${y+r*0.8}M${x-r*0.8},${y+r*0.8}L${x+r*0.8},${y-r*0.8}`,stroke,"stroke-width":1.4,fill:"none"},g);
  else el("circle",{cx:x,cy:y,r,stroke,fill,"stroke-width":1.2},g);
}

function buildPanel(layer, idx){
  const card = document.createElement("div");
  card.className = "panel";
  grid.appendChild(card);

  const W = 720, H = 480;
  const hasCB = layer.spectrograms && layer.spectrograms.some(s => s.colorbar);
  const hasRight = layer.curves && layer.curves.some(c => c.right);
  const hasTop = layer.curves && layer.curves.some(c => c.top);
  const M = {l: 70, r: (hasCB ? 78 : (hasRight ? 62 : 24)), t: (hasTop ? 52 : (layer.title ? 40 : 20)), b: 56};
  const PW = W - M.l - M.r, PH = H - M.t - M.b;

  const svg = el("svg", {viewBox:`0 0 ${W} ${H}`, xmlns:NS}, card);
  const legDiv = document.createElement("div");
  legDiv.className = "legend";
  card.appendChild(legDiv);

  const orig = {
    x: {min: layer.x.min, max: layer.x.max},
    y: {min: layer.y.min, max: layer.y.max},
    xTop: {min: layer.xTop.min, max: layer.xTop.max},
    yRight: {min: layer.yRight.min, max: layer.yRight.max}
  };
  const view = JSON.parse(JSON.stringify(orig));
  const hidden = new Set();

  // Build legend items
  const legItems = [];
  (layer.curves || []).forEach((c, ci) => {
    if(c.kind === "band" || c.kind === "yerr" || c.kind === "xerr") return;
    legItems.push({key: "c" + ci, title: c.title || ("Curve " + (ci+1)), color: c.color});
  });
  (layer.boxes || []).forEach((b, bi) => {
    legItems.push({key: "b" + bi, title: b.title || ("Box " + (bi+1)), color: b.color});
  });
  legItems.forEach(it => {
    const d = document.createElement("span");
    d.className = "leg-item";
    d.innerHTML = `<span class="leg-swatch" style="background:${it.color}"></span><span></span>`;
    d.lastChild.textContent = it.title;
    d.onclick = () => {
      if(hidden.has(it.key)) hidden.delete(it.key); else hidden.add(it.key);
      d.classList.toggle("off", hidden.has(it.key));
      render();
    };
    legDiv.appendChild(d);
  });

  let sx, sy, sxTop, syRight, crossG, boxRect;
  function render(){
    while(svg.firstChild) svg.removeChild(svg.firstChild);
    const dark = document.body.classList.contains("dark");
    const fg = dark ? "#e5e9f0" : "#1c2330";
    const canvasBg = dark ? "#181d28" : (layer.bg || "#ffffff");
    const gridCol = dark ? "#334155" : (layer.grid && layer.grid.color ? layer.grid.color : "#d8dee9");

    const axX = Object.assign({}, layer.x, view.x);
    const axY = Object.assign({}, layer.y, view.y);
    const axXT = Object.assign({}, layer.xTop, view.xTop);
    const axYR = Object.assign({}, layer.yRight, view.yRight);
    sx = makeScale(axX, M.l, M.l + PW);
    sy = makeScale(axY, M.t + PH, M.t);
    sxTop = makeScale(axXT, M.l, M.l + PW);
    syRight = makeScale(axYR, M.t + PH, M.t);

    const defs = el("defs", {}, svg);
    const cp = el("clipPath", {id: "clip_" + idx}, defs);
    el("rect", {x: M.l, y: M.t, width: PW, height: PH}, cp);

    el("rect", {x: 0, y: 0, width: W, height: H, fill: dark ? "#1c2230" : "#ffffff"}, svg);
    el("rect", {x: M.l, y: M.t, width: PW, height: PH, fill: canvasBg, stroke: fg, "stroke-width": 1}, svg);

    // Ticks & Grid
    const xTicks = (axX.tickValues && axX.tickValues.length) ? axX.tickValues : niceTicks(sx, 7);
    const yTicks = (axY.tickValues && axY.tickValues.length) ? axY.tickValues : niceTicks(sy, 6);
    const gridG = el("g", {stroke: gridCol, "stroke-width": 0.7, opacity: 0.75}, svg);
    const tickG = el("g", {fill: fg, "font-size": 11, "font-family": "sans-serif"}, svg);

    xTicks.forEach((v, ti) => {
      const px = sx.fwd(v);
      if(!Number.isFinite(px) || px < M.l - 1 || px > M.l + PW + 1) return;
      if(layer.grid && layer.grid.x) el("line", {x1:px, y1:M.t, x2:px, y2:M.t+PH}, gridG);
      el("line", {x1:px, y1:M.t+PH, x2:px, y2:M.t+PH+5, stroke:fg}, tickG);
      const lbl = (axX.tickLabels && axX.tickLabels[ti] !== undefined) ? axX.tickLabels[ti] : fmt(v);
      const t = el("text", {x:px, y:M.t+PH+18, "text-anchor":"middle"}, tickG);
      t.textContent = lbl;
    });
    yTicks.forEach((v, ti) => {
      const py = sy.fwd(v);
      if(!Number.isFinite(py) || py < M.t - 1 || py > M.t + PH + 1) return;
      if(layer.grid && layer.grid.y) el("line", {x1:M.l, y1:py, x2:M.l+PW, y2:py}, gridG);
      el("line", {x1:M.l-5, y1:py, x2:M.l, y2:py, stroke:fg}, tickG);
      const lbl = (axY.tickLabels && axY.tickLabels[ti] !== undefined) ? axY.tickLabels[ti] : fmt(v);
      const t = el("text", {x:M.l-9, y:py+4, "text-anchor":"end"}, tickG);
      t.textContent = lbl;
    });
    if(hasRight){
      niceTicks(syRight, 6).forEach(v => {
        const py = syRight.fwd(v);
        if(!Number.isFinite(py) || py < M.t - 1 || py > M.t + PH + 1) return;
        el("line", {x1:M.l+PW, y1:py, x2:M.l+PW+5, y2:py, stroke:fg}, tickG);
        const t = el("text", {x:M.l+PW+9, y:py+4, "text-anchor":"start"}, tickG);
        t.textContent = fmt(v);
      });
    }
    if(hasTop){
      niceTicks(sxTop, 6).forEach(v => {
        const px = sxTop.fwd(v);
        if(!Number.isFinite(px) || px < M.l - 1 || px > M.l + PW + 1) return;
        el("line", {x1:px, y1:M.t-5, x2:px, y2:M.t, stroke:fg}, tickG);
        const t = el("text", {x:px, y:M.t-9, "text-anchor":"middle"}, tickG);
        t.textContent = fmt(v);
      });
    }

    // Axis break slashes
    if(sx.brk){
      const bx = M.l + (sx.rev ? 1 - (sx.brk.pos||0.5) : (sx.brk.pos||0.5)) * PW;
      el("rect", {x:bx-5, y:M.t+PH-4, width:10, height:8, fill:canvasBg}, svg);
      el("path", {d:`M${bx-5},${M.t+PH+5}L${bx-1},${M.t+PH-5}M${bx+1},${M.t+PH+5}L${bx+5},${M.t+PH-5}`, stroke:fg, "stroke-width":1.5}, svg);
    }
    if(sy.brk){
      const by = M.t + PH - (sy.rev ? 1 - (sy.brk.pos||0.5) : (sy.brk.pos||0.5)) * PH;
      el("rect", {x:M.l-4, y:by-5, width:8, height:10, fill:canvasBg}, svg);
      el("path", {d:`M${M.l-5},${by+5}L${M.l+5},${by+1}M${M.l-5},${by-1}L${M.l+5},${by-5}`, stroke:fg, "stroke-width":1.5}, svg);
    }

    const plotG = el("g", {"clip-path": `url(#clip_${idx})`}, svg);

    // Spectrograms
    (layer.spectrograms || []).forEach((sp, si) => {
      if(!sp.png) return;
      const x1 = sx.fwd(sp.xMin), x2 = sx.fwd(sp.xMax), y1 = sy.fwd(sp.yMax), y2 = sy.fwd(sp.yMin);
      const rx = Math.min(x1, x2), ry = Math.min(y1, y2), rw = Math.abs(x2 - x1), rh = Math.abs(y2 - y1);
      el("image", {href: "data:image/png;base64," + sp.png, x: rx, y: ry, width: rw, height: rh, preserveAspectRatio: "none"}, plotG);
      if(sp.colorbar && si === 0){
        const gid = "cb_" + idx;
        const lg = el("linearGradient", {id: gid, x1:"0", y1:"1", x2:"0", y2:"0"}, defs);
        (sp.stops || []).forEach(st => el("stop", {offset: (st.t*100).toFixed(1)+"%", "stop-color": st.c}, lg));
        const cbx = M.l + PW + 14;
        el("rect", {x: cbx, y: M.t, width: 14, height: PH, fill: `url(#${gid})`, stroke: fg, "stroke-width": 0.8}, svg);
        for(let k = 0; k <= 4; k++){
          const f = k / 4, zv = sp.zMin + f * (sp.zMax - sp.zMin), cy = M.t + PH * (1 - f);
          const t = el("text", {x: cbx + 18, y: cy + 4, fill: fg, "font-size": 10}, svg);
          t.textContent = fmt(zv);
        }
      }
    });

    // Reference bands & lines
    (layer.refs || []).forEach(r => {
      if(r.kind === "hband"){
        const y1 = sy.fwd(r.pos), y2 = sy.fwd(r.pos2);
        el("rect", {x:M.l, y:Math.min(y1,y2), width:PW, height:Math.abs(y2-y1), fill:r.color, opacity:r.opacity}, plotG);
      } else if(r.kind === "vband"){
        const x1 = sx.fwd(r.pos), x2 = sx.fwd(r.pos2);
        el("rect", {x:Math.min(x1,x2), y:M.t, width:Math.abs(x2-x1), height:PH, fill:r.color, opacity:r.opacity}, plotG);
      } else if(r.kind === "hline"){
        const py = sy.fwd(r.pos);
        el("line", {x1:M.l, y1:py, x2:M.l+PW, y2:py, stroke:r.color, "stroke-width":r.width, "stroke-dasharray":r.dash||""}, plotG);
        if(r.label){ const t = el("text", {x:M.l+PW-6, y:py-4, fill:r.color, "font-size":10, "text-anchor":"end"}, plotG); t.textContent = r.label; }
      } else if(r.kind === "vline"){
        const px = sx.fwd(r.pos);
        el("line", {x1:px, y1:M.t, x2:px, y2:M.t+PH, stroke:r.color, "stroke-width":r.width, "stroke-dasharray":r.dash||""}, plotG);
        if(r.label){ const t = el("text", {x:px+4, y:M.t+12, fill:r.color, "font-size":10}, plotG); t.textContent = r.label; }
      }
    });

    // Curves
    (layer.curves || []).forEach((c, ci) => {
      if(hidden.has("c" + ci)) return;
      const cx = c.top ? sxTop : sx, cy = c.right ? syRight : sy;
      if(c.kind === "band"){
        let pts = [];
        for(let i = 0; i < c.x.length; i++){
          const px = cx.fwd(c.x[i]), py = cy.fwd(c.y[i]);
          if(Number.isFinite(px) && Number.isFinite(py)) pts.push(px.toFixed(2)+","+py.toFixed(2));
        }
        if(pts.length > 2) el("polygon", {points: pts.join(" "), fill: c.color, opacity: c.opacity, stroke: "none"}, plotG);
        return;
      }
      if(c.kind === "yerr" || c.kind === "xerr"){
        const g = el("g", {stroke: c.color, "stroke-width": c.lineWidth}, plotG);
        for(let i = 0; i < c.x.length; i++){
          const px = cx.fwd(c.x[i]), py = cy.fwd(c.y[i]);
          if(!Number.isFinite(px) || !Number.isFinite(py)) continue;
          if(c.kind === "yerr"){
            const y1 = cy.fwd(c.low[i]), y2 = cy.fwd(c.high[i]);
            if(Number.isFinite(y1) && Number.isFinite(y2)){
              el("line", {x1:px, y1, x2:px, y2}, g);
              el("line", {x1:px-3, y1, x2:px+3, y2:y1}, g);
              el("line", {x1:px-3, y1:y2, x2:px+3, y2}, g);
            }
          } else {
            const x1 = cx.fwd(c.low[i]), x2 = cx.fwd(c.high[i]);
            if(Number.isFinite(x1) && Number.isFinite(x2)){
              el("line", {x1, y1:py, x2, y2:py}, g);
              el("line", {x1, y1:py-3, x2:x1, y2:py+3}, g);
              el("line", {x1:x2, y1:py-3, x2, y2:py+3}, g);
            }
          }
        }
        return;
      }
      if(c.kind === "bars" || c.kind === "hbars"){
        const base = cy.fwd(0), baseX = cx.fwd(0);
        for(let i = 0; i < c.x.length; i++){
          if(c.kind === "bars"){
            const x1 = cx.fwd(c.x[i] - c.barWidth/2), x2 = cx.fwd(c.x[i] + c.barWidth/2), py = cy.fwd(c.y[i]);
            const by = Number.isFinite(base) ? Math.min(M.t+PH, Math.max(M.t, base)) : M.t+PH;
            el("rect", {x:Math.min(x1,x2), y:Math.min(py,by), width:Math.max(1,Math.abs(x2-x1)), height:Math.abs(by-py),
                        fill: c.fill || c.color, stroke: c.hasLine ? c.color : "none", "stroke-width": c.lineWidth}, plotG);
          } else {
            const y1 = cy.fwd(c.y[i] - c.barWidth/2), y2 = cy.fwd(c.y[i] + c.barWidth/2), px = cx.fwd(c.x[i]);
            const bx = Number.isFinite(baseX) ? Math.min(M.l+PW, Math.max(M.l, baseX)) : M.l;
            el("rect", {x:Math.min(px,bx), y:Math.min(y1,y2), width:Math.abs(px-bx), height:Math.max(1,Math.abs(y2-y1)),
                        fill: c.fill || c.color, stroke: c.hasLine ? c.color : "none", "stroke-width": c.lineWidth}, plotG);
          }
        }
        return;
      }
      if(c.hasLine){
        let d = "", prev = null;
        for(let i = 0; i < c.x.length; i++){
          const px = cx.fwd(c.x[i]), py = cy.fwd(c.y[i]);
          if(!Number.isFinite(px) || !Number.isFinite(py)){ prev = null; continue; }
          if(c.kind === "sticks"){
            const by = Number.isFinite(cy.fwd(0)) ? cy.fwd(0) : M.t+PH;
            d += `M${px.toFixed(2)},${by.toFixed(2)}L${px.toFixed(2)},${py.toFixed(2)}`;
          } else if(!prev){
            d += `M${px.toFixed(2)},${py.toFixed(2)}`;
          } else if(c.kind === "stepsLate"){
            d += `H${px.toFixed(2)}V${py.toFixed(2)}`;
          } else if(c.kind === "stepsEarly"){
            d += `V${py.toFixed(2)}H${px.toFixed(2)}`;
          } else {
            d += `L${px.toFixed(2)},${py.toFixed(2)}`;
          }
          prev = [px, py];
        }
        if(d) el("path", {d, fill:"none", stroke:c.color, "stroke-width":c.lineWidth, "stroke-dasharray":c.dash||""}, plotG);
      }
      if(c.hasSymbol){
        const sg = el("g", {}, plotG);
        for(let i = 0; i < c.x.length; i++){
          const px = cx.fwd(c.x[i]), py = cy.fwd(c.y[i]);
          if(Number.isFinite(px) && Number.isFinite(py))
            drawSymbol(sg, c.symbol, px, py, c.symbolSize || 3.5, c.symbolStroke || c.color, c.symbolFill || c.color);
        }
      }
      if(c.labels && c.labels.length){
        const lg = el("g", {"font-size": c.labelPt || 9, "font-family": "sans-serif"}, plotG);
        for(let i = 0; i < c.x.length; i++){
          const txt = c.labels[i]; if(!txt) continue;
          const px = cx.fwd(c.x[i]) + c.labelDx, py = cy.fwd(c.y[i]) + c.labelDy;
          if(!Number.isFinite(px) || !Number.isFinite(py)) continue;
          const attrs = {x:px, y:py, fill: dark ? fg : (c.labelColor || fg), "text-anchor":"middle", "dominant-baseline":"central"};
          if(c.labelRot) attrs.transform = `rotate(${c.labelRot} ${px} ${py})`;
          if(c.labelHalo){ attrs.stroke = canvasBg; attrs["stroke-width"] = 2.5; attrs["paint-order"] = "stroke"; }
          const t = el("text", attrs, lg);
          t.textContent = txt;
        }
      }
    });

    // Box / Violin plots
    (layer.boxes || []).forEach((b, bi) => {
      if(hidden.has("b" + bi)) return;
      const bg = el("g", {}, plotG);
      if(b.isViolin && b.kdeY && b.kdeY.length){
        let pts = [];
        for(let k = 0; k < b.kdeY.length; k++) pts.push(sx.fwd(b.x + b.kdeW[k]).toFixed(2)+","+sy.fwd(b.kdeY[k]).toFixed(2));
        for(let k = b.kdeY.length - 1; k >= 0; k--) pts.push(sx.fwd(b.x - b.kdeW[k]).toFixed(2)+","+sy.fwd(b.kdeY[k]).toFixed(2));
        el("polygon", {points: pts.join(" "), fill: b.fill, "fill-opacity": 0.42, stroke: b.color, "stroke-width": 1.3}, bg);
      }
      const hw = b.isViolin ? b.hw * 0.16 : b.hw;
      const xL = sx.fwd(b.x - hw), xR = sx.fwd(b.x + hw), xc = sx.fwd(b.x);
      if(b.hasWhiskers && (!b.isViolin || b.hasInnerBox)){
        const yWL = sy.fwd(b.wLow), yWH = sy.fwd(b.wHigh), yBL = sy.fwd(b.boxLow), yBH = sy.fwd(b.boxHigh);
        el("line", {x1:xc, y1:yWL, x2:xc, y2:yBL, stroke:b.color, "stroke-width":1.2}, bg);
        el("line", {x1:xc, y1:yBH, x2:xc, y2:yWH, stroke:b.color, "stroke-width":1.2}, bg);
        el("line", {x1:xc-5, y1:yWL, x2:xc+5, y2:yWL, stroke:b.color, "stroke-width":1.2}, bg);
        el("line", {x1:xc-5, y1:yWH, x2:xc+5, y2:yWH, stroke:b.color, "stroke-width":1.2}, bg);
      }
      if(b.hasBox && (!b.isViolin || b.hasInnerBox)){
        const yBL = sy.fwd(b.boxLow), yBH = sy.fwd(b.boxHigh), yM = sy.fwd(b.median);
        el("rect", {x:Math.min(xL,xR), y:Math.min(yBL,yBH), width:Math.abs(xR-xL), height:Math.abs(yBL-yBH),
                    fill: b.isViolin ? b.color : b.fill, "fill-opacity": b.isViolin ? 0.85 : 0.45, stroke:b.color, "stroke-width":1.2}, bg);
        if(b.isViolin) el("circle", {cx:xc, cy:yM, r:3, fill:"#fff", stroke:b.color, "stroke-width":1}, bg);
        else el("line", {x1:xL, y1:yM, x2:xR, y2:yM, stroke:b.color, "stroke-width":2}, bg);
      }
      if(b.jx && b.jx.length){
        for(let k = 0; k < b.jx.length; k++)
          el("circle", {cx:sx.fwd(b.jx[k]), cy:sy.fwd(b.jy[k]), r:2.2, fill:b.color, "fill-opacity":0.65}, bg);
      }
    });

    // Titles
    if(layer.title){
      const t = el("text", {x:M.l+PW/2, y:22, fill:fg, "font-size":14, "font-weight":600, "text-anchor":"middle"}, svg);
      t.textContent = layer.title;
    }
    if(layer.x.title){
      const t = el("text", {x:M.l+PW/2, y:H-12, fill:fg, "font-size":12, "text-anchor":"middle"}, svg);
      t.textContent = layer.x.title;
    }
    if(layer.y.title){
      const t = el("text", {x:18, y:M.t+PH/2, fill:fg, "font-size":12, "text-anchor":"middle", transform:`rotate(-90 18 ${M.t+PH/2})`}, svg);
      t.textContent = layer.y.title;
    }
    if(hasRight && layer.yRight.title){
      const t = el("text", {x:W-14, y:M.t+PH/2, fill:fg, "font-size":12, "text-anchor":"middle", transform:`rotate(90 ${W-14} ${M.t+PH/2})`}, svg);
      t.textContent = layer.yRight.title;
    }

    crossG = el("g", {style:"display:none", "pointer-events":"none"}, svg);
    el("line", {id:"cx_"+idx, x1:M.l, y1:M.t, x2:M.l, y2:M.t+PH, stroke:"#ef4444", "stroke-width":0.9, "stroke-dasharray":"4,3"}, crossG);
    el("line", {id:"cy_"+idx, x1:M.l, y1:M.t, x2:M.l+PW, y2:M.t, stroke:"#ef4444", "stroke-width":0.9, "stroke-dasharray":"4,3"}, crossG);
    el("circle", {id:"ch_"+idx, cx:0, cy:0, r:5, fill:"none", stroke:"#ef4444", "stroke-width":1.6}, crossG);
    boxRect = el("rect", {x:0, y:0, width:0, height:0, fill:"rgba(37,99,235,0.14)", stroke:"#2563eb", "stroke-dasharray":"4,2", style:"display:none"}, svg);
  }

  function svgPt(ev){
    const r = svg.getBoundingClientRect();
    return {x: (ev.clientX - r.left) * W / r.width, y: (ev.clientY - r.top) * H / r.height};
  }

  let drag = null;
  svg.addEventListener("mousedown", ev => {
    if(ev.button !== 0) return;
    const p = svgPt(ev);
    if(p.x < M.l || p.x > M.l+PW || p.y < M.t || p.y > M.t+PH) return;
    drag = {x0: p.x, y0: p.y, box: ev.shiftKey, view0: JSON.parse(JSON.stringify(view))};
  });
  window.addEventListener("mousemove", ev => {
    if(!drag) return;
    const p = svgPt(ev);
    if(drag.box){
      const x = Math.max(M.l, Math.min(M.l+PW, p.x)), y = Math.max(M.t, Math.min(M.t+PH, p.y));
      boxRect.style.display = "";
      boxRect.setAttribute("x", Math.min(drag.x0, x));
      boxRect.setAttribute("y", Math.min(drag.y0, y));
      boxRect.setAttribute("width", Math.abs(x - drag.x0));
      boxRect.setAttribute("height", Math.abs(y - drag.y0));
    } else {
      const dx = (p.x - drag.x0) / PW, dy = (p.y - drag.y0) / PH;
      function shift(ax, origV, frac, rev){
        const sign = rev ? 1 : -1;
        if(ax.log && origV.min > 0 && origV.max > 0){
          const l0 = Math.log10(origV.min), l1 = Math.log10(origV.max), d = sign * frac * (l1 - l0);
          return {min: Math.pow(10, l0 + d), max: Math.pow(10, l1 + d)};
        }
        const d = sign * frac * (origV.max - origV.min);
        return {min: origV.min + d, max: origV.max + d};
      }
      view.x = shift(layer.x, drag.view0.x, dx, layer.x.reverse);
      view.y = shift(layer.y, drag.view0.y, -dy, layer.y.reverse);
      render();
    }
  });
  window.addEventListener("mouseup", ev => {
    if(!drag) return;
    if(drag.box){
      boxRect.style.display = "none";
      const p = svgPt(ev);
      if(Math.abs(p.x - drag.x0) > 6 && Math.abs(p.y - drag.y0) > 6){
        const x1 = sx.inv(Math.min(drag.x0, p.x)), x2 = sx.inv(Math.max(drag.x0, p.x));
        const y1 = sy.inv(Math.max(drag.y0, p.y)), y2 = sy.inv(Math.min(drag.y0, p.y));
        if(Number.isFinite(x1) && Number.isFinite(x2) && x1 !== x2) view.x = {min: Math.min(x1,x2), max: Math.max(x1,x2)};
        if(Number.isFinite(y1) && Number.isFinite(y2) && y1 !== y2) view.y = {min: Math.min(y1,y2), max: Math.max(y1,y2)};
        render();
      }
    }
    drag = null;
  });
  svg.addEventListener("wheel", ev => {
    const p = svgPt(ev);
    if(p.x < M.l || p.x > M.l+PW || p.y < M.t || p.y > M.t+PH) return;
    ev.preventDefault();
    const f = ev.deltaY < 0 ? 0.85 : 1 / 0.85;
    function zoomAxis(ax, v, cur, scale){
      if(ax.log && v.min > 0 && v.max > 0 && cur > 0){
        const lc = Math.log10(cur), l0 = Math.log10(v.min), l1 = Math.log10(v.max);
        return {min: Math.pow(10, lc + (l0 - lc)*f), max: Math.pow(10, lc + (l1 - lc)*f)};
      }
      return {min: cur + (v.min - cur)*f, max: cur + (v.max - cur)*f};
    }
    view.x = zoomAxis(layer.x, view.x, sx.inv(p.x), sx);
    view.y = zoomAxis(layer.y, view.y, sy.inv(p.y), sy);
    render();
  }, {passive: false});
  svg.addEventListener("dblclick", () => { Object.assign(view, JSON.parse(JSON.stringify(orig))); render(); });

  svg.addEventListener("mousemove", ev => {
    if(drag) return;
    const p = svgPt(ev);
    if(p.x < M.l || p.x > M.l+PW || p.y < M.t || p.y > M.t+PH){
      crossG.style.display = "none"; tip.style.display = "none"; return;
    }
    let best = null, bestD = 22 * 22;
    (layer.curves || []).forEach((c, ci) => {
      if(hidden.has("c"+ci) || c.kind === "band" || c.kind === "yerr" || c.kind === "xerr") return;
      const cx = c.top ? sxTop : sx, cy = c.right ? syRight : sy;
      for(let i = 0; i < c.x.length; i++){
        const px = cx.fwd(c.x[i]), py = cy.fwd(c.y[i]);
        const d2 = (px - p.x)*(px - p.x) + (py - p.y)*(py - p.y);
        if(d2 < bestD){ bestD = d2; best = {c, i, px, py, x: c.x[i], y: c.y[i], lbl: c.labels ? c.labels[i] : ""}; }
      }
    });
    if(showCrosshair){
      crossG.style.display = "";
      const tx = best ? best.px : p.x, ty = best ? best.py : p.y;
      const lx = crossG.children[0], ly = crossG.children[1], ch = crossG.children[2];
      lx.setAttribute("x1", tx); lx.setAttribute("x2", tx);
      ly.setAttribute("y1", ty); ly.setAttribute("y2", ty);
      ch.style.display = best ? "" : "none";
      if(best){ ch.setAttribute("cx", tx); ch.setAttribute("cy", ty); }
    } else {
      crossG.style.display = "none";
    }
    let msg = "";
    if(best){
      msg = (best.c.title ? best.c.title + "\n" : "") + `x = ${fmt(best.x)}\ny = ${fmt(best.y)}` + (best.lbl ? `\nlabel: ${best.lbl}` : "");
    } else {
      const xv = sx.inv(p.x), yv = sy.inv(p.y);
      msg = `x = ${fmt(xv)}, y = ${fmt(yv)}`;
      (layer.spectrograms || []).forEach(sp => {
        if(sp.z && sp.z.length && xv >= sp.xMin && xv <= sp.xMax && yv >= sp.yMin && yv <= sp.yMax){
          const ci = Math.min(sp.cols-1, Math.max(0, Math.floor((xv - sp.xMin)/(sp.xMax - sp.xMin) * sp.cols)));
          const ri = Math.min(sp.rows-1, Math.max(0, Math.floor((yv - sp.yMin)/(sp.yMax - sp.yMin) * sp.rows)));
          const zv = sp.z[ri * sp.cols + ci];
          if(zv !== null && Number.isFinite(zv)) msg += `\nz = ${fmt(zv)}`;
        }
      });
    }
    tip.textContent = msg;
    tip.style.display = "block";
    tip.style.left = Math.min(window.innerWidth - 220, ev.clientX + 14) + "px";
    tip.style.top = Math.max(8, ev.clientY - 24) + "px";
  });
  svg.addEventListener("mouseleave", () => { crossG.style.display = "none"; tip.style.display = "none"; });

  render();
  panels.push({render, reset: () => { Object.assign(view, JSON.parse(JSON.stringify(orig))); render(); }, svg});
}

(DATA.layers || []).forEach(buildPanel);

document.getElementById("btnReset").onclick = () => panels.forEach(p => p.reset());
document.getElementById("btnCross").onclick = function(){
  showCrosshair = !showCrosshair; this.classList.toggle("on", showCrosshair);
};
document.getElementById("btnTheme").onclick = function(){
  document.body.classList.toggle("dark");
  this.textContent = document.body.classList.contains("dark") ? "Light" : "Dark";
  panels.forEach(p => p.render());
};
function downloadBlob(blob, name){
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob); a.download = name; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1500);
}
document.getElementById("btnSvg").onclick = () => {
  if(!panels.length) return;
  const s = new XMLSerializer().serializeToString(panels[0].svg);
  downloadBlob(new Blob([s], {type:"image/svg+xml;charset=utf-8"}), (DATA.title || "scidavis") + ".svg");
};
document.getElementById("btnPng").onclick = () => {
  if(!panels.length) return;
  const s = new XMLSerializer().serializeToString(panels[0].svg);
  const img = new Image();
  img.onload = () => {
    const c = document.createElement("canvas"); c.width = 1440; c.height = 960;
    const ctx = c.getContext("2d"); ctx.drawImage(img, 0, 0, c.width, c.height);
    c.toBlob(b => downloadBlob(b, (DATA.title || "scidavis") + ".png"));
  };
  img.src = "data:image/svg+xml;base64," + btoa(unescape(encodeURIComponent(s)));
};
})();
</script>
</body>
</html>
)SDHTML";

bool writeHtmlDoc(const QJsonObject &root, const QString &title, const QString &htmlPath,
                  QString *err)
{
    QFile f(htmlPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (err)
            *err = f.errorString();
        return false;
    }
    QString json = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
    // Prevent breaking out of <script> tag
    json.replace(QStringLiteral("</"), QStringLiteral("<\\/"));
    json.replace(QStringLiteral("<!--"), QStringLiteral("\\u003c!--"));

    QString head = QString::fromUtf8(kHtmlHead);
    head.replace(QStringLiteral("%TITLE%"), title.toHtmlEscaped());

    QTextStream o(&f);
    o.setEncoding(QStringConverter::Utf8);
    o << head << json << QString::fromUtf8(kHtmlTail);
    o.flush();
    if (f.error() != QFileDevice::NoError) {
        if (err)
            *err = f.errorString();
        return false;
    }
    return true;
}

} // namespace

namespace HtmlExport {

bool write(Graph *g, const QString &htmlPath, QString *err)
{
    if (!g) {
        if (err)
            *err = QObject::tr("No graph layer to export.");
        return false;
    }
    QStringList skipped;
    QJsonArray layers;
    layers.append(serializeLayer(g, skipped));

    QJsonObject root;
    const QString title = g->plotWidget()->title().text().isEmpty()
            ? QFileInfo(htmlPath).completeBaseName()
            : g->plotWidget()->title().text();
    root["title"] = title;
    root["cols"] = 1;
    root["rows"] = 1;
    root["layers"] = layers;

    if (!writeHtmlDoc(root, title, htmlPath, err))
        return false;
    if (err && !skipped.isEmpty())
        *err = QObject::tr("These curves cannot be exported and were left out: %1")
                       .arg(skipped.join(", "));
    return true;
}

bool writeMultiLayer(MultiLayer *ml, const QString &htmlPath, QString *err)
{
    if (!ml) {
        if (err)
            *err = QObject::tr("No graph to export.");
        return false;
    }
    const QWidgetList widgets = ml->graphPtrs();
    if (widgets.isEmpty()) {
        if (err)
            *err = QObject::tr("The graph has no layers to export.");
        return false;
    }
    QStringList skipped;
    QJsonArray layers;
    for (QWidget *w : widgets) {
        if (Graph *g = static_cast<Graph *>(w))
            layers.append(serializeLayer(g, skipped));
    }

    int cols = qMax(1, ml->getCols());
    int rows = qMax(1, ml->getRows());
    if (layers.size() == 1) {
        cols = 1;
        rows = 1;
    } else if (cols * rows < layers.size()) {
        cols = qMax(1, int(std::ceil(std::sqrt(double(layers.size())))));
        rows = (layers.size() + cols - 1) / cols;
    }

    QJsonObject root;
    const QString title = ml->name().isEmpty() ? QFileInfo(htmlPath).completeBaseName() : ml->name();
    root["title"] = title;
    root["cols"] = cols;
    root["rows"] = rows;
    root["layers"] = layers;

    if (!writeHtmlDoc(root, title, htmlPath, err))
        return false;
    if (err && !skipped.isEmpty())
        *err = QObject::tr("These curves cannot be exported and were left out: %1")
                       .arg(skipped.join(", "));
    return true;
}

void exportDialog(MultiLayer *ml, QWidget *parent)
{
    if (!ml)
        return;
    QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Export to Interactive HTML"),
                                                QString(), QObject::tr("Interactive HTML (*.html)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".html");
    QString err;
    if (!writeMultiLayer(ml, path, &err))
        QMessageBox::critical(parent, QObject::tr("Export Error"), err);
    else if (!err.isEmpty())
        QMessageBox::information(parent, QObject::tr("Export to Interactive HTML"), err);
}

} // namespace HtmlExport

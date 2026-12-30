/***************************************************************************
    File                 : CurveExport.cpp
    Description          : The curves of a layer as gnuplot and pgfplots need them
 ***************************************************************************/
#include "CurveExport.h"
#include "BoxCurve.h"
#include "Graph.h"
#include "Matrix.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "QwtBarCurve.h"
#include "QwtErrorPlotCurve.h"
#include "QwtHistogram.h"
#include "Spectrogram.h"

#include <gsl/gsl_statistics.h>
#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>
#include <qwt_scale_draw.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// the least distance of two neighbours, as the program draws the bars
static double leastStep(const QVector<double> &v, double span)
{
    double step = 0;
    for (int i = 1; i < v.size(); i++) {
        const double d = std::fabs(v[i] - v[i - 1]);
        if (i == 1 || d < step)
            step = d;
    }
    return v.size() < 2 ? span / 5 : step;
}

QList<ExportCurve> exportCurves(Graph *g, QStringList *skipped, bool includeSpecial)
{
    QList<ExportCurve> result;
    Plot *plot = g->plotWidget();
    for (int key : plot->curveKeys()) {
        QwtPlotItem *item = plot->plotItem(key);
        if (!item || !item->isVisible())
            continue;
        QwtPlotCurve *c = plot->curve(key);
        if (!c) {
            if (!includeSpecial && skipped)
                *skipped << item->title().text(); // a map
            continue;
        }
        if (c->dataSize() < 1)
            continue;
        auto *pc = dynamic_cast<PlotCurve *>(c);
        const int type = pc ? pc->type() : int(Graph::Line);
        if (type == Graph::Box) {
            if (!includeSpecial && skipped)
                *skipped << c->title().text();
            continue;
        }
        if (type == Graph::Pie || type == Graph::VectXYXY || type == Graph::VectXYAM) {
            if (skipped)
                *skipped << c->title().text();
            continue;
        }

        ExportCurve e;
        e.title = c->title().text();
        e.pen = c->pen();
        e.brush = c->brush();
        e.symbol = curveSymbol(c);
        e.hasSymbol = e.symbol.style() != QwtSymbol::NoSymbol;
        e.hasLine = c->style() != QwtPlotCurve::NoCurve && e.pen.style() != Qt::NoPen;
        e.top = c->xAxis() == QwtPlot::xTop;
        e.right = c->yAxis() == QwtPlot::yRight;
        for (int i = 0; i < int(c->dataSize()); i++) {
            e.x << curveX(c, i);
            e.y << curveY(c, i);
        }
        auto span = [&](int axis) {
            const QwtScaleDiv div = plot->axisScaleDiv(axis);
            return std::fabs(div.upperBound() - div.lowerBound());
        };

        auto *band = dynamic_cast<QwtErrorPlotCurve *>(c);
        if (band && band->isBand()) {
            e.kind = ExportCurve::Band;
            e.opacity = band->bandOpacity() / 100.0 * c->pen().color().alphaF();
            const QPolygonF outline = band->bandOutline();
            // on a logarithmic axis an end at zero or below goes under the edge
            auto least = [&](int axis) {
                const QwtScaleDiv d = g->plotWidget()->axisScaleDiv(axis);
                return isLogEngine(g->plotWidget()->axisScaleEngine(axis))
                        ? qMin(d.lowerBound(), d.upperBound()) * 1e-3 : -HUGE_VAL;
            };
            const double leastX = least(c->xAxis()), leastY = least(c->yAxis());
            e.x.clear();
            e.y.clear();
            for (const QPointF &p : outline) {
                e.x << (p.x() > 0 ? p.x() : qMax(p.x(), leastX));
                e.y << (p.y() > 0 ? p.y() : qMax(p.y(), leastY));
            }
        } else if (auto *err = dynamic_cast<QwtErrorPlotCurve *>(c)) {
            const bool horizontal = err->xErrors();
            e.kind = horizontal ? ExportCurve::XErrors : ExportCurve::YErrors;
            double dx = 0, dy = 0; // on bars that are moved aside
            if (DataCurve *master = err->masterCurve()) {
                if (master->type() == Graph::VerticalBars)
                    dx = static_cast<QwtBarCurve *>(master)->dataOffset();
                else if (master->type() == Graph::HorizontalBars)
                    dy = static_cast<QwtBarCurve *>(master)->dataOffset();
            }
            for (int i = 0; i < e.x.size(); i++) {
                e.x[i] += dx;
                e.y[i] += dy;
                const double v = horizontal ? e.x[i] : e.y[i], size = err->errorValue(i);
                e.low << (err->minusSide() ? v - size : v);
                e.high << (err->plusSide() ? v + size : v);
            }
        } else if (auto *histogram = dynamic_cast<QwtHistogram *>(c)) {
            e.kind = ExportCurve::Bars;
            const double bin = leastStep(e.x, span(c->xAxis()));
            e.barWidth = bin * (1 - histogram->gap() * 0.01);
            for (double &x : e.x)
                x += bin / 2 + histogram->offset() * 0.01 * e.barWidth;
        } else if (auto *bars = dynamic_cast<QwtBarCurve *>(c)) {
            const bool horizontal = bars->orientation() == QwtBarCurve::Horizontal;
            e.kind = horizontal ? ExportCurve::HorizontalBars : ExportCurve::Bars;
            QVector<double> &along = horizontal ? e.y : e.x;
            e.barWidth = leastStep(along, span(horizontal ? c->yAxis() : c->xAxis())) * (1 - bars->gap() * 0.01);
            for (double &v : along)
                v += bars->offset() * 0.01 * e.barWidth;
        } else if (c->style() == QwtPlotCurve::Steps)
            e.kind = c->testCurveAttribute(QwtPlotCurve::Inverted) ? ExportCurve::StepsLate : ExportCurve::StepsEarly;
        else if (c->style() == QwtPlotCurve::Sticks)
            e.kind = ExportCurve::Sticks;

        if (auto *dc = dynamic_cast<DataCurve *>(c); dc && dc->hasDataLabels()) {
            const QVector<QString> &lbls = dc->pointLabels();
            if (!lbls.isEmpty()) {
                e.hasLabels = true;
                e.pointLabels.reserve(e.x.size());
                for (int i = 0; i < e.x.size(); ++i)
                    e.pointLabels << (i < lbls.size() ? lbls[i] : QString());
                e.labelOffsetX = dc->dataLabelOffsetX();
                e.labelOffsetY = dc->dataLabelOffsetY();
                e.labelRotation = dc->dataLabelRotation();
                e.labelColor = dc->dataLabelColor();
                e.labelHalo = dc->dataLabelHalo();
                const double pt = dc->dataLabelFont().pointSizeF();
                e.labelFontPt = pt > 0.0 ? pt : 9.0;
            }
        }
        result << e;
    }
    // as on the graph: bands are under the curves
    std::stable_partition(result.begin(), result.end(), [](const ExportCurve &e) { return e.kind == ExportCurve::Band; });
    return result;
}

QList<ExportBox> exportBoxes(Graph *g)
{
    QList<ExportBox> out;
    if (!g || !g->plotWidget())
        return out;
    Plot *plot = g->plotWidget();
    for (int key : plot->curveKeys()) {
        QwtPlotItem *item = plot->plotItem(key);
        if (!item || !item->isVisible())
            continue;
        auto *bc = dynamic_cast<BoxCurve *>(plot->curve(key));
        if (!bc || bc->dataSize() < 1)
            continue;

        const int size = int(bc->dataSize());
        std::vector<double> dat(size);
        for (int i = 0; i < size; ++i)
            dat[i] = bc->y(i);
        std::sort(dat.begin(), dat.end());

        ExportBox eb;
        eb.title = bc->title().text();
        eb.x = bc->x(0);
        eb.halfWidth = 0.5 * qBound(10, bc->boxWidth(), 100) / 100.0;
        eb.pen = bc->pen();
        eb.brush = bc->brush();
        eb.minVal = dat.front();
        eb.maxVal = dat.back();
        eb.median = gsl_stats_median_from_sorted_data(dat.data(), 1, size);
        eb.mean = gsl_stats_mean(dat.data(), 1, size);
        const double sd = size > 1 ? gsl_stats_sd(dat.data(), 1, size) : 0.0;
        const double se = size > 1 ? sd / std::sqrt(double(size)) : 0.0;

        const int bRange = bc->boxRangeType();
        const double bCoeff = bc->boxRange();
        if (bRange == BoxCurve::SD) {
            eb.boxLow = eb.mean - sd * bCoeff;
            eb.boxHigh = eb.mean + sd * bCoeff;
        } else if (bRange == BoxCurve::SE) {
            eb.boxLow = eb.mean - se * bCoeff;
            eb.boxHigh = eb.mean + se * bCoeff;
        } else if (bRange == BoxCurve::None) {
            eb.hasBox = false;
            eb.boxLow = eb.boxHigh = eb.median;
        } else {
            eb.boxLow = gsl_stats_quantile_from_sorted_data(dat.data(), 1, size, 1.0 - 0.01 * bCoeff);
            eb.boxHigh = gsl_stats_quantile_from_sorted_data(dat.data(), 1, size, 0.01 * bCoeff);
        }

        const int wRange = bc->whiskersRangeType();
        const double wCoeff = bc->whiskersRange();
        if (wRange == BoxCurve::SD) {
            eb.whiskerLow = eb.mean - sd * wCoeff;
            eb.whiskerHigh = eb.mean + sd * wCoeff;
        } else if (wRange == BoxCurve::SE) {
            eb.whiskerLow = eb.mean - se * wCoeff;
            eb.whiskerHigh = eb.mean + se * wCoeff;
        } else if (wRange == BoxCurve::None) {
            eb.hasWhiskers = false;
            eb.whiskerLow = eb.boxLow;
            eb.whiskerHigh = eb.boxHigh;
        } else {
            eb.whiskerLow = gsl_stats_quantile_from_sorted_data(dat.data(), 1, size, 1.0 - 0.01 * wCoeff);
            eb.whiskerHigh = gsl_stats_quantile_from_sorted_data(dat.data(), 1, size, 0.01 * wCoeff);
        }

        const int st = bc->boxStyle();
        eb.isViolin = (st == BoxCurve::Violin || st == BoxCurve::ViolinBox);
        eb.hasInnerBox = (st == BoxCurve::ViolinBox);
        eb.hasBox = eb.hasBox && (st != BoxCurve::NoBox);
        eb.showJitter = bc->showJitterPoints();

        if (eb.isViolin && size >= 2) {
            const double q25 = gsl_stats_quantile_from_sorted_data(dat.data(), 1, size, 0.25);
            const double q75 = gsl_stats_quantile_from_sorted_data(dat.data(), 1, size, 0.75);
            const double iqr = q75 - q25;
            double sigma = sd;
            if (iqr > 0.0)
                sigma = qMin(sd, iqr / 1.34);
            double h = 0.9 * sigma * std::pow(double(size), -0.2);
            if (!(h > 0.0) || !std::isfinite(h)) // all values are the same
                h = eb.maxVal != 0.0 ? 0.05 * std::abs(eb.maxVal) : 1e-6;

            const int nGrid = 48;
            const double y0 = eb.minVal - 1.5 * h;
            const double y1 = eb.maxVal + 1.5 * h;
            eb.kdeY.resize(nGrid);
            eb.kdeHalfW.resize(nGrid);
            double maxD = 0.0;
            for (int k = 0; k < nGrid; ++k) {
                const double yv = y0 + (y1 - y0) * double(k) / double(nGrid - 1);
                double sum = 0.0;
                for (int i = 0; i < size; ++i) {
                    const double u = (yv - dat[i]) / h;
                    sum += std::exp(-0.5 * u * u);
                }
                eb.kdeY[k] = yv;
                eb.kdeHalfW[k] = sum;
                if (sum > maxD)
                    maxD = sum;
            }
            if (maxD > 0.0) {
                for (int k = 0; k < nGrid; ++k)
                    eb.kdeHalfW[k] = eb.halfWidth * (eb.kdeHalfW[k] / maxD);
            }
        }

        if (eb.showJitter) {
            constexpr double phi = 0.6180339887498949;
            const double span = eb.halfWidth * 0.65;
            eb.jitter.reserve(size);
            for (int i = 0; i < size; ++i) {
                const double frac = std::fmod((i + 1) * phi, 1.0) - 0.5;
                eb.jitter.append(QPointF(eb.x + frac * 2.0 * span, dat[i]));
            }
        }
        out << eb;
    }
    return out;
}

QList<ExportSpectrogram> exportSpectrograms(Graph *g)
{
    QList<ExportSpectrogram> out;
    if (!g || !g->plotWidget())
        return out;
    Plot *plot = g->plotWidget();
    for (int key : plot->curveKeys()) {
        QwtPlotItem *item = plot->plotItem(key);
        if (!item || !item->isVisible() || item->rtti() != QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        auto *sp = dynamic_cast<Spectrogram *>(item);
        if (!sp || !sp->matrix())
            continue;
        Matrix *m = sp->matrix();
        const int nr = m->numRows();
        const int nc = m->numCols();
        if (nr <= 0 || nc <= 0)
            continue;

        ExportSpectrogram es;
        es.title = sp->title().text();
        es.xMin = m->xStart();
        es.xMax = m->xEnd();
        es.yMin = m->yStart();
        es.yMax = m->yEnd();
        const bool mirrorX = es.xMin > es.xMax, mirrorY = es.yMin > es.yMax;
        if (mirrorX)
            std::swap(es.xMin, es.xMax);
        if (mirrorY)
            std::swap(es.yMin, es.yMax);

        es.rows = nr;
        es.cols = nc;
        es.zValues.resize(nr * nc);
        double zlo = std::numeric_limits<double>::infinity();
        double zhi = -std::numeric_limits<double>::infinity();
        for (int r = 0; r < nr; ++r) {
            for (int c = 0; c < nc; ++c) {
                // row 0 of the matrix begins at yStart (see MatrixData), row 0 here at the smaller y
                const double v = m->cell(r, c);
                es.zValues[(mirrorY ? nr - 1 - r : r) * nc + (mirrorX ? nc - 1 - c : c)] = v;
                if (std::isfinite(v)) {
                    zlo = qMin(zlo, v);
                    zhi = qMax(zhi, v);
                }
            }
        }
        if (!std::isfinite(zlo) || !std::isfinite(zhi)) {
            zlo = 0.0;
            zhi = 1.0;
        }
        es.zMin = zlo;
        es.zMax = (zhi > zlo) ? zhi : (zlo + 1.0);
        es.hasColorBar = sp->hasColorScale();
        es.showImage = sp->testDisplayMode(QwtPlotSpectrogram::ImageMode);
        es.showContour = sp->testDisplayMode(QwtPlotSpectrogram::ContourMode);

        const LinearColorMap &cmap = sp->linearColorMap();
        const QwtInterval iv(0.0, 1.0);
        const QVector<double> stops = cmap.colorStops();
        if (stops.size() >= 2) {
            for (double s : stops)
                es.colorStops.append({ qBound(0.0, s, 1.0), QColor::fromRgba(cmap.rgb(iv, s)) });
        } else {
            for (int k = 0; k <= 8; ++k) {
                const double s = double(k) / 8.0;
                es.colorStops.append({ s, QColor::fromRgba(cmap.rgb(iv, s)) });
            }
        }
        out << es;
    }
    return out;
}

ExportTicks exportTicks(Graph *g, int axis)
{
    ExportTicks ticks;
    if (g->axesType()[axis] == Graph::AxisType::Numeric)
        return ticks;
    const QwtScaleDraw *draw = g->plotWidget()->axisScaleDraw(axis);
    const QwtScaleDiv div = g->plotWidget()->axisScaleDiv(axis);
    for (double v : div.ticks(QwtScaleDiv::MajorTick))
        if (div.contains(v)) {
            ticks.values << v;
            ticks.labels << draw->label(v).text();
        }
    return ticks;
}

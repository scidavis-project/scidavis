/***************************************************************************
    File                 : BoxCurve.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Box curve

 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/
#include "BoxCurve.h"
#include "core/column/Column.h"
#include <QPainter>
#include <QLocale>
#include <cmath>
#include <algorithm>

#include <gsl/gsl_sort.h>
#include <gsl/gsl_statistics.h>

BoxCurve::BoxCurve(Table *t, QString name, int startRow, int endRow)
    : DataCurve(t, QString(), name, startRow, endRow)
{
    mean_style = QwtSymbol::Rect;
    max_style = QwtSymbol::XCross;
    min_style = QwtSymbol::XCross;
    p99_style = QwtSymbol::NoSymbol;
    p1_style = QwtSymbol::NoSymbol;

    b_style = Rect;
    b_coeff = 75.0;
    b_range = r25_75;
    w_range = r5_95;
    w_coeff = 95.0;
    b_width = 80;

    setType(Graph::Box);
}

void BoxCurve::copy(const BoxCurve *b)
{
    mean_style = b->mean_style;
    max_style = b->max_style;
    min_style = b->min_style;
    p99_style = b->p99_style;
    p1_style = b->p1_style;

    b_style = b->b_style;
    b_coeff = b->b_coeff;
    b_range = b->b_range;
    w_range = b->w_range;
    w_coeff = b->w_coeff;
    b_width = b->b_width;
    d_show_jitter = b->d_show_jitter;
}

QString BoxCurve::saveBoxExtraToString(int curveIndex) const
{
    return QString("<BoxExtra>\t%1\t%2\n").arg(curveIndex).arg(d_show_jitter ? 1 : 0);
}

void BoxCurve::drawSeries(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap, const QRectF &canvasRect, int from, int to) const
{
    if (to < 0)
        to = int(dataSize()) - 1;
    if (!painter || dataSize() <= 0)
        return;

    int size = int(dataSize());
    if (to < 0 || to >= size)
        to = size - 1;
    if (from < 0)
        from = 0;

    painter->save();
    painter->setPen(QwtPlotCurve::pen());

    std::vector<double> dat(size);
    for (int i = 0; i < size; i++)
        dat[i] = y(i);

    drawBox(painter, xMap, yMap, dat.data(), size);
    drawSymbols(painter, xMap, yMap, dat.data(), size);

    painter->restore();
}

void BoxCurve::drawBox(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                       double *dat, int size) const
{
    const int px = xMap.transform(x(0));
    const int px_min = xMap.transform(x(0) - 0.5);
    const int px_max = xMap.transform(x(0) + 0.5);
    const int box_width = 1 + (px_max - px_min) * b_width / 100;
    const int hbw = box_width / 2;

    if (b_style == Violin || b_style == ViolinBox) {
        drawViolin(painter, xMap, yMap, dat, size, b_style == ViolinBox);
        if (d_show_jitter)
            drawJitterPoints(painter, xMap, yMap, dat, size, hbw);
        return;
    }
    const int median = yMap.transform(gsl_stats_median_from_sorted_data(dat, 1, size));
    int b_lowerq, b_upperq;
    double sd = 0;
    double se = 0;
    double mean = 0;
    if (w_range == SD || w_range == SE || b_range == SD || b_range == SE) {
        sd = gsl_stats_sd(dat, 1, size);
        se = sd / sqrt((double)size);
        mean = gsl_stats_mean(dat, 1, size);
    }

    if (b_range == SD) {
        b_lowerq = yMap.transform(mean - sd * b_coeff);
        b_upperq = yMap.transform(mean + sd * b_coeff);
    } else if (b_range == SE) {
        b_lowerq = yMap.transform(mean - se * b_coeff);
        b_upperq = yMap.transform(mean + se * b_coeff);
    } else {
        b_lowerq = yMap.transform(
                gsl_stats_quantile_from_sorted_data(dat, 1, size, 1 - 0.01 * b_coeff));
        b_upperq =
                yMap.transform(gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.01 * b_coeff));
    }

    // draw box
    if (b_style == Rect) {
        const QRect r = QRect(px - hbw, b_upperq, box_width, b_lowerq - b_upperq + 1);
        painter->fillRect(r, QwtPlotCurve::brush());
        painter->drawRect(r);
    } else if (b_style == Diamond) {
        QPolygon pa(4);
        pa[0] = QPoint(px, b_upperq);
        pa[1] = QPoint(px + hbw, median);
        pa[2] = QPoint(px, b_lowerq);
        pa[3] = QPoint(px - hbw, median);

        painter->setBrush(QwtPlotCurve::brush());
        painter->drawPolygon(pa);
    } else if (b_style == WindBox) {
        const int lowerq = yMap.transform(gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.25));
        const int upperq = yMap.transform(gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.75));
        QPolygon pa(8);
        pa[0] = QPoint(px + hbw, b_upperq);
        pa[1] = QPoint(int(px + 0.4 * box_width), upperq);
        pa[2] = QPoint(int(px + 0.4 * box_width), lowerq);
        pa[3] = QPoint(px + hbw, b_lowerq);
        pa[4] = QPoint(px - hbw, b_lowerq);
        pa[5] = QPoint(int(px - 0.4 * box_width), lowerq);
        pa[6] = QPoint(int(px - 0.4 * box_width), upperq);
        pa[7] = QPoint(px - hbw, b_upperq);

        painter->setBrush(QwtPlotCurve::brush());
        painter->drawPolygon(pa);
    } else if (b_style == Notch) {
        int j = qBound(0, (int)ceil(0.5 * (size - 1.96 * sqrt((double)size))), size - 1);
        int k = qBound(0, (int)ceil(0.5 * (size + 1.96 * sqrt((double)size))), size - 1);
        const int lowerCI = yMap.transform(dat[j]);
        const int upperCI = yMap.transform(dat[k]);

        QPolygon pa(10);
        pa[0] = QPoint(px + hbw, b_upperq);
        pa[1] = QPoint(px + hbw, upperCI);
        pa[2] = QPoint(int(px + 0.25 * hbw), median);
        pa[3] = QPoint(px + hbw, lowerCI);
        pa[4] = QPoint(px + hbw, b_lowerq);
        pa[5] = QPoint(px - hbw, b_lowerq);
        pa[6] = QPoint(px - hbw, lowerCI);
        pa[7] = QPoint(int(px - 0.25 * hbw), median);
        pa[8] = QPoint(px - hbw, upperCI);
        pa[9] = QPoint(px - hbw, b_upperq);

        painter->setBrush(QwtPlotCurve::brush());
        painter->drawPolygon(pa);
    }

    if (w_range) { // draw whiskers
        const int l = int(0.1 * box_width);
        int w_upperq, w_lowerq;
        if (w_range == SD) {
            w_lowerq = yMap.transform(mean - sd * w_coeff);
            w_upperq = yMap.transform(mean + sd * w_coeff);
        } else if (w_range == SE) {
            w_lowerq = yMap.transform(mean - se * w_coeff);
            w_upperq = yMap.transform(mean + se * w_coeff);
        } else {
            w_lowerq = yMap.transform(
                    gsl_stats_quantile_from_sorted_data(dat, 1, size, 1 - 0.01 * w_coeff));
            w_upperq = yMap.transform(
                    gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.01 * w_coeff));
        }

        painter->drawLine(px - l, w_lowerq, px + l, w_lowerq);
        painter->drawLine(px - l, w_upperq, px + l, w_upperq);

        if (b_style) {
            if (w_upperq != b_upperq)
                painter->drawLine(px, w_upperq, px, b_upperq);
            if (w_lowerq != b_lowerq)
                painter->drawLine(px, w_lowerq, px, b_lowerq);
        } else
            painter->drawLine(px, w_upperq, px, w_lowerq);
    }

    // draw median line
    if (b_style != Notch && b_style != NoBox) {
        if (b_style == WindBox)
            painter->drawLine(int(px - 0.4 * box_width), median, int(px + 0.4 * box_width), median);
        else
            painter->drawLine(px - hbw, median, px + hbw, median);
    }

    if (d_show_jitter)
        drawJitterPoints(painter, xMap, yMap, dat, size, hbw);
}

void BoxCurve::drawViolin(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                          double *dat, int size, bool withInnerBox) const
{
    if (size <= 0)
        return;
    const double px = xMap.transform(x(0));
    const double px_min = xMap.transform(x(0) - 0.5);
    const double px_max = xMap.transform(x(0) + 0.5);
    const double hbw = qMax(4.0, 0.5 * (1.0 + (px_max - px_min) * b_width / 100.0));

    const double vmin = dat[0];
    const double vmax = dat[size - 1];
    const double q25 = gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.25);
    const double med = gsl_stats_median_from_sorted_data(dat, 1, size);
    const double q75 = gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.75);
    const double sd = (size > 1) ? gsl_stats_sd(dat, 1, size) : 0.0;
    const double iqr = q75 - q25;

    // Silverman's rule of thumb bandwidth with safe floor
    double spread = (iqr > 0.0 && sd > 0.0) ? qMin(sd, iqr / 1.34) : qMax(sd, iqr / 1.34);
    if (spread <= 0.0)
        spread = (vmax > vmin) ? (vmax - vmin) * 0.25 : 1.0;
    const double bw = 0.9 * spread * std::pow(double(size), -0.2); // spread is above zero

    const int nGrid = 64;
    const double span = (vmax > vmin) ? (vmax - vmin) : 1.0;
    QVector<double> ys(nGrid), dens(nGrid, 0.0);
    double maxD = 0.0;
    const int stride = qMax(1, size / 2000);
    for (int g = 0; g < nGrid; ++g) {
        const double yv = vmin + span * (double(g) / double(nGrid - 1));
        ys[g] = yv;
        double sum = 0.0;
        for (int i = 0; i < size; i += stride) {
            const double u = (yv - dat[i]) / bw;
            if (std::abs(u) < 4.5)
                sum += std::exp(-0.5 * u * u);
        }
        dens[g] = sum;
        if (sum > maxD)
            maxD = sum;
    }

    QPolygonF poly;
    poly.reserve(2 * nGrid);
    if (maxD > 0.0) {
        for (int g = 0; g < nGrid; ++g) {
            const double w = (dens[g] / maxD) * hbw;
            poly.append(QPointF(px - w, yMap.transform(ys[g])));
        }
        for (int g = nGrid - 1; g >= 0; --g) {
            const double w = (dens[g] / maxD) * hbw;
            poly.append(QPointF(px + w, yMap.transform(ys[g])));
        }
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QBrush fill = QwtPlotCurve::brush();
    if (fill.style() == Qt::NoBrush) {
        QColor c = QwtPlotCurve::pen().color();
        c.setAlpha(75);
        fill = QBrush(c, Qt::SolidPattern);
    }
    painter->setBrush(fill);
    painter->setPen(QwtPlotCurve::pen());
    if (poly.size() >= 3)
        painter->drawPolygon(poly);

    const double pyMed = yMap.transform(med);
    if (withInnerBox) {
        const double pyQ25 = yMap.transform(q25);
        const double pyQ75 = yMap.transform(q75);
        const double wLo = qMax(vmin, q25 - 1.5 * iqr);
        const double wHi = qMin(vmax, q75 + 1.5 * iqr);
        const double pyWLo = yMap.transform(wLo);
        const double pyWHi = yMap.transform(wHi);

        QPen innerPen = QwtPlotCurve::pen();
        innerPen.setWidthF(qMax(1.2, innerPen.widthF()));
        painter->setPen(innerPen);
        painter->drawLine(QPointF(px, pyWLo), QPointF(px, pyWHi));

        const double ibw = qBound(3.0, hbw * 0.16, 8.0);
        const QRectF boxRect(px - ibw, qMin(pyQ75, pyQ25), 2.0 * ibw, std::abs(pyQ25 - pyQ75));
        QColor boxFill = QwtPlotCurve::pen().color();
        boxFill.setAlpha(185);
        painter->setBrush(boxFill);
        painter->drawRect(boxRect);

        // High-contrast median dot
        painter->setBrush(Qt::white);
        painter->setPen(QPen(QwtPlotCurve::pen().color(), 1.0));
        painter->drawEllipse(QPointF(px, pyMed), qMax(2.5, ibw * 0.55), qMax(2.5, ibw * 0.55));
    } else {
        // Pure Violin: draw median bar spanning local KDE width
        double medFrac = 0.6;
        if (maxD > 0.0) {
            double sum = 0.0;
            for (int i = 0; i < size; i += stride) {
                const double u = (med - dat[i]) / bw;
                if (std::abs(u) < 4.5)
                    sum += std::exp(-0.5 * u * u);
            }
            medFrac = qBound(0.15, sum / maxD, 1.0);
        }
        QPen medPen = QwtPlotCurve::pen();
        medPen.setWidthF(qMax(2.0, medPen.widthF() + 0.8));
        painter->setPen(medPen);
        painter->drawLine(QPointF(px - medFrac * hbw, pyMed), QPointF(px + medFrac * hbw, pyMed));
    }
    painter->restore();
}

void BoxCurve::drawJitterPoints(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                                double *dat, int size, int hbw) const
{
    if (size <= 0)
        return;
    const double px = xMap.transform(x(0));
    const double spread = qMax(3.0, hbw * 0.45);
    const int stride = qMax(1, size / 500);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QColor ptCol = QwtPlotCurve::pen().color();
    ptCol.setAlpha(140);
    painter->setPen(Qt::NoPen);
    painter->setBrush(ptCol);
    for (int i = 0; i < size; i += stride) {
        // Deterministic low-discrepancy golden-ratio jitter in [-0.5, 0.5]
        const double frac = std::fmod(double(i + 1) * 0.6180339887498949, 1.0) - 0.5;
        const double jx = px + frac * 2.0 * spread;
        const double jy = yMap.transform(dat[i]);
        painter->drawEllipse(QPointF(jx, jy), 2.2, 2.2);
    }
    painter->restore();
}

void BoxCurve::drawSymbols(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                           double *dat, int size) const
{
    const int px = xMap.transform(x(0));

    Symbol s = this->symbol();
    if (min_style != QwtSymbol::NoSymbol) {
        const int py_min = yMap.transform(y(0));
        s.setStyle(min_style);
        s.drawSymbol(painter, QPointF(px, py_min));
    }
    if (max_style != QwtSymbol::NoSymbol) {
        const int py_max = yMap.transform(y(size - 1));
        s.setStyle(max_style);
        s.drawSymbol(painter, QPointF(px, py_max));
    }
    if (p1_style != QwtSymbol::NoSymbol) {
        const int p1 = yMap.transform(gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.01));
        s.setStyle(p1_style);
        s.drawSymbol(painter, QPointF(px, p1));
    }
    if (p99_style != QwtSymbol::NoSymbol) {
        const int p99 = yMap.transform(gsl_stats_quantile_from_sorted_data(dat, 1, size, 0.99));
        s.setStyle(p99_style);
        s.drawSymbol(painter, QPointF(px, p99));
    }
    if (mean_style != QwtSymbol::NoSymbol) {
        const int mean = yMap.transform(gsl_stats_mean(dat, 1, size));
        s.setStyle(mean_style);
        s.drawSymbol(painter, QPointF(px, mean));
    }
}

void BoxCurve::setBoxStyle(int style)
{
    if (b_style == style)
        return;
    b_style = style;
}

void BoxCurve::setBoxRange(int type, double coeff)
{
    if (b_style == WindBox) {
        b_range = r10_90;
        b_coeff = 90.0;
        return;
    }

    b_range = type;

    if (b_range == r25_75)
        b_coeff = 75.0;
    else if (b_range == r10_90)
        b_coeff = 90.0;
    else if (b_range == r5_95)
        b_coeff = 95.0;
    else if (b_range == r1_99)
        b_coeff = 99.0;
    else if (b_range == MinMax)
        b_coeff = 100.0;
    else
        b_coeff = coeff;
}

void BoxCurve::setWhiskersRange(int type, double coeff)
{
    w_range = type;

    if (w_range == r25_75)
        w_coeff = 75.0;
    else if (w_range == r10_90)
        w_coeff = 90.0;
    else if (w_range == r5_95)
        w_coeff = 95.0;
    else if (w_range == r1_99)
        w_coeff = 99.0;
    else if (w_range == MinMax)
        w_coeff = 100.0;
    else
        w_coeff = coeff;
}

QRectF BoxCurve::boundingRect() const
{
    QRectF rect = QwtPlotCurve::boundingRect();

    double dy = 0.2 * (rect.bottom() - rect.top());
    rect.setTop(rect.top() - dy);
    rect.setBottom(rect.bottom() + dy);

    rect.setLeft(rect.left() - 0.5);
    rect.setRight(rect.right() + 0.5);
    return rect;
}

bool BoxCurve::loadData()
{
    QVector<double> Y(abs(d_end_row - d_start_row) + 1);
    int ycol = d_table->colIndex(title().text());
    Column *y_col_ptr = d_table->column(ycol);
    auto yColType = d_table->columnType(ycol);
    int size = 0;
    for (int row = d_start_row; row <= d_end_row && row < y_col_ptr->rowCount(); row++) {
        if (!y_col_ptr->isSkipped(row)) {
            if (yColType == SciDAVis::ColumnMode::Text) {
                QString yval = y_col_ptr->textAt(row);
                bool valid_data = true;
                Y[size] = QLocale().toDouble(yval, &valid_data);
                if (!valid_data)
                    continue;
            } else
                Y[size] = y_col_ptr->valueAt(row);

            size++;
        }
    }

    if (size > 0) {
        Y.resize(size);
        gsl_sort(Y.data(), 1, size);
        setData(QwtSingleArrayData(this->x(0), Y, size));
    } else if (allExcluded({ y_col_ptr }, d_start_row, d_end_row))
        setData(QwtSingleArrayData(this->x(0), QVector<double>(), 0));
    else
        remove();

    return true;
}

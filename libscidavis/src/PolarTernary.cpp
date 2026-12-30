/***************************************************************************
    File                 : PolarTernary.cpp
    Project              : SciDAVis
    Description          : Polar (r, theta) and Ternary (A, B, C) plot curves
                           and coordinate grid overlays.
 ***************************************************************************/
#include "PolarTernary.h"
#include "Graph.h"
#include "Table.h"
#include "core/column/Column.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <cmath>
#include <qwt_scale_map.h>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrt3Over2 = 0.86602540378443864676;

double niceRadialStep(double rMax, int targetRings)
{
    if (!(rMax > 0.0) || !std::isfinite(rMax))
        return 0.25;
    const double raw = rMax / qMax(2, targetRings);
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    const double frac = raw / mag;
    double step = 1.0;
    if (frac <= 1.2)
        step = 1.0;
    else if (frac <= 2.5)
        step = 2.0;
    else if (frac <= 5.5)
        step = 5.0;
    else
        step = 10.0;
    return step * mag;
}

QPointF mapPt(const QwtScaleMap &xMap, const QwtScaleMap &yMap, double x, double y)
{
    return QPointF(xMap.transform(x), yMap.transform(y));
}

} // namespace

// ---- PolarGridItem ------------------------------------------------------------------------------

PolarGridItem::PolarGridItem(double rMax, bool degrees)
    : d_r_max(rMax > 0.0 ? rMax : 1.0), d_degrees(degrees)
{
    setZ(5.0);
}

void PolarGridItem::setRMax(double rMax)
{
    d_r_max = (rMax > 0.0 && std::isfinite(rMax)) ? rMax : 1.0;
}

void PolarGridItem::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                         const QRectF &) const
{
    if (!painter || !(d_r_max > 0.0))
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QPointF center = mapPt(xMap, yMap, 0.0, 0.0);
    const double rxOuter = std::fabs(xMap.transform(d_r_max) - center.x());
    const double ryOuter = std::fabs(yMap.transform(d_r_max) - center.y());
    if (!(rxOuter > 4.0) || !(ryOuter > 4.0)) {
        painter->restore();
        return;
    }

    // Concentric rings
    const double step = niceRadialStep(d_r_max, 4);
    QPen ringPen(d_grid_color, 0.9, Qt::DotLine);
    QPen borderPen(QColor(45, 52, 66), 1.4, Qt::SolidLine);
    QFont labelFont = painter->font();
    labelFont.setPointSizeF(qMax(8.0, labelFont.pointSizeF() * 0.9));
    painter->setFont(labelFont);
    QFontMetrics fm(labelFont);

    for (double r = step; r < d_r_max - step * 0.15; r += step) {
        const double rx = std::fabs(xMap.transform(r) - center.x());
        const double ry = std::fabs(yMap.transform(r) - center.y());
        painter->setPen(ringPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(center, rx, ry);

        // Radial tick label along 45 deg ray
        const QPointF lp = mapPt(xMap, yMap, r * 0.70710678, r * 0.70710678);
        painter->setPen(QColor(60, 68, 82));
        painter->drawText(lp + QPointF(3.0, -2.0), QString::number(r, 'g', 4));
    }

    // Outer boundary circle
    painter->setPen(borderPen);
    painter->setBrush(Qt::NoBrush);
    painter->drawEllipse(center, rxOuter, ryOuter);
    {
        const QPointF lp = mapPt(xMap, yMap, d_r_max * 0.70710678, d_r_max * 0.70710678);
        painter->setPen(QColor(40, 46, 58));
        painter->drawText(lp + QPointF(4.0, -3.0), QString::number(d_r_max, 'g', 4));
    }

    // Radial spokes every 30 degrees + angular labels
    static const char *kRadLabels[12] = {
        "0",      "\xCF\x80/6",  "\xCF\x80/3",  "\xCF\x80/2",  "2\xCF\x80/3",  "5\xCF\x80/6",
        "\xCF\x80", "7\xCF\x80/6", "4\xCF\x80/3", "3\xCF\x80/2", "5\xCF\x80/3", "11\xCF\x80/6"
    };
    for (int i = 0; i < 12; ++i) {
        const int deg = i * 30;
        const double rad = deg * kPi / 180.0;
        const double ca = std::cos(rad);
        const double sa = std::sin(rad);
        const QPointF outer = mapPt(xMap, yMap, d_r_max * ca, d_r_max * sa);
        const bool major = (deg % 90 == 0);
        painter->setPen(major ? QPen(d_grid_color.darker(120), 1.0, Qt::SolidLine) : ringPen);
        painter->drawLine(center, outer);

        const QString lbl = d_degrees ? QStringLiteral("%1\u00B0").arg(deg)
                                      : QString::fromUtf8(kRadLabels[i]);
        const QRect tb = fm.boundingRect(lbl);
        const double pad = 12.0;
        const double dirX = outer.x() - center.x();
        const double dirY = outer.y() - center.y();
        const double len = std::hypot(dirX, dirY);
        const QPointF anchor =
                (len > 1.0) ? (outer + QPointF(dirX / len * pad, dirY / len * pad)) : outer;
        const QRectF drawRect(anchor.x() - tb.width() * 0.5 - 2.0,
                              anchor.y() - tb.height() * 0.5 - 1.0, tb.width() + 4.0,
                              tb.height() + 2.0);
        painter->setPen(QColor(35, 42, 54));
        painter->drawText(drawRect, Qt::AlignCenter, lbl);
    }

    painter->restore();
}

// ---- TernaryGridItem ----------------------------------------------------------------------------

TernaryGridItem::TernaryGridItem(const QString &labelA, const QString &labelB,
                                 const QString &labelC)
    : d_label_a(labelA), d_label_b(labelB), d_label_c(labelC)
{
    setZ(5.0);
}

void TernaryGridItem::setVertexLabels(const QString &a, const QString &b, const QString &c)
{
    d_label_a = a;
    d_label_b = b;
    d_label_c = c;
}

void TernaryGridItem::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                           const QRectF &) const
{
    if (!painter)
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Barycentric (fa, fb, fc) -> (fc + 0.5*fa, fa*sqrt(3)/2)
    auto bary = [&](double fa, double fb, double fc) {
        Q_UNUSED(fb);
        return mapPt(xMap, yMap, fc + 0.5 * fa, fa * kSqrt3Over2);
    };

    const QPointF pA = bary(1.0, 0.0, 0.0); // Top
    const QPointF pB = bary(0.0, 1.0, 0.0); // Bottom-Left
    const QPointF pC = bary(0.0, 0.0, 1.0); // Bottom-Right

    QPen gridPen(d_grid_color, 0.85, Qt::DotLine);
    QPen borderPen(QColor(35, 42, 54), 1.5, Qt::SolidLine);

    QFont tickFont = painter->font();
    tickFont.setPointSizeF(qMax(8.0, tickFont.pointSizeF() * 0.85));
    painter->setFont(tickFont);
    QFontMetrics tfm(tickFont);

    for (int pct = 20; pct <= 80; pct += 20) {
        const double f = pct / 100.0;
        const double rem = 1.0 - f;
        painter->setPen(gridPen);
        // Constant A = f (horizontal)
        const QPointF aL = bary(f, rem, 0.0);
        const QPointF aR = bary(f, 0.0, rem);
        painter->drawLine(aL, aR);
        // Constant B = f (parallel to AC)
        const QPointF bT = bary(rem, f, 0.0);
        const QPointF bB = bary(0.0, f, rem);
        painter->drawLine(bT, bB);
        // Constant C = f (parallel to AB)
        const QPointF cT = bary(rem, 0.0, f);
        const QPointF cB = bary(0.0, rem, f);
        painter->drawLine(cT, cB);

        const QString lbl = QString::number(pct);
        painter->setPen(QColor(60, 68, 82));
        // Label A% along left edge AB
        painter->drawText(aL + QPointF(-tfm.horizontalAdvance(lbl) - 6.0, tfm.ascent() * 0.4), lbl);
        // Label C% along bottom edge BC
        painter->drawText(cB + QPointF(-tfm.horizontalAdvance(lbl) * 0.5, tfm.height() + 2.0), lbl);
        // Label B% along right edge AC (value increases from C to A -> 100 - pct = rem)
        const QString lblR = QString::number(100 - pct);
        painter->drawText(aR + QPointF(6.0, tfm.ascent() * 0.4), lblR);
    }

    // Outer equilateral triangle
    painter->setPen(borderPen);
    painter->setBrush(Qt::NoBrush);
    QPolygonF tri;
    tri << pA << pB << pC;
    painter->drawPolygon(tri);

    // Bold vertex titles
    QFont titleFont = painter->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(qMax(10.0, titleFont.pointSizeF() * 1.15));
    painter->setFont(titleFont);
    QFontMetrics vfm(titleFont);
    painter->setPen(QColor(24, 30, 42));

    auto drawCentered = [&](const QPointF &pt, const QString &text, Qt::Alignment align) {
        const QRect b = vfm.boundingRect(text);
        QRectF r(pt.x() - b.width() * 0.5 - 6.0, pt.y() - b.height() * 0.5 - 2.0,
                 b.width() + 12.0, b.height() + 4.0);
        if (align & Qt::AlignRight)
            r.moveRight(pt.x());
        else if (align & Qt::AlignLeft)
            r.moveLeft(pt.x());
        painter->drawText(r, Qt::AlignCenter, text);
    };

    drawCentered(pA + QPointF(0.0, -vfm.height() * 0.75 - 4.0), d_label_a, Qt::AlignHCenter);
    drawCentered(pB + QPointF(-8.0, vfm.height() * 0.85 + 4.0), d_label_b, Qt::AlignRight);
    drawCentered(pC + QPointF(8.0, vfm.height() * 0.85 + 4.0), d_label_c, Qt::AlignLeft);

    painter->restore();
}

// ---- PolarCurve ---------------------------------------------------------------------------------

PolarCurve::PolarCurve(Table *t, const QString &thetaCol, const QString &rCol, bool degrees,
                       int startRow, int endRow)
    : DataCurve(t, thetaCol, rCol, startRow, endRow), d_degrees(degrees)
{
    setType(Graph::Polar);
}

void PolarCurve::setDegrees(bool deg)
{
    if (d_degrees == deg)
        return;
    d_degrees = deg;
    loadData();
}

bool PolarCurve::loadData()
{
    if (!d_table)
        return false;
    Column *thCol = d_table->column(d_x_column);
    Column *rCol = d_table->column(title().text());
    if (!thCol || !rCol) {
        remove();
        return false;
    }

    int endRow = d_end_row;
    if (endRow < 0 || endRow >= d_table->numRows())
        endRow = d_table->numRows() - 1;
    endRow = qMin(endRow, qMin(thCol->rowCount(), rCol->rowCount()) - 1);

    QVector<double> xs, ys;
    QVector<int> rows;
    double rMax = 0.0;
    const double scale = d_degrees ? (kPi / 180.0) : 1.0;

    for (int row = qMax(0, d_start_row); row <= endRow; ++row) {
        if (thCol->isSkipped(row) || rCol->isSkipped(row))
            continue;
        const double th = thCol->valueAt(row);
        const double rv = rCol->valueAt(row);
        if (!std::isfinite(th) || !std::isfinite(rv))
            continue;
        const double rad = th * scale;
        xs.append(rv * std::cos(rad));
        ys.append(rv * std::sin(rad));
        rows.append(row);
        rMax = qMax(rMax, std::fabs(rv));
    }

    if (xs.isEmpty() && !allExcluded({ thCol, rCol }, d_start_row, d_end_row)) {
        remove();
        return false;
    }

    d_index_to_row = rows;
    d_max_radius = (rMax > 0.0) ? rMax : 1.0;
    setData(xs.data(), ys.data(), xs.size());
    loadPointMapping();
    rebuildDataLabels();
    return true;
}

bool PolarCurve::rowPosition(int row, double &x, double &y) const
{
    Column *thCol = d_table ? d_table->column(d_x_column) : nullptr;
    Column *rCol = d_table ? d_table->column(title().text()) : nullptr;
    if (!thCol || !rCol || row < 0 || thCol->isInvalid(row) || rCol->isInvalid(row))
        return false;
    const double angle = thCol->valueAt(row) * (d_degrees ? kPi / 180.0 : 1.0);
    x = rCol->valueAt(row) * std::cos(angle);
    y = rCol->valueAt(row) * std::sin(angle);
    return std::isfinite(x) && std::isfinite(y);
}

//! What a line of a project has after the range of rows: the look of the symbols, axes, visibility
static QString symbolToString(const Symbol &sym, const QwtPlotCurve *c)
{
    return QStringLiteral("\t%1\t%2\t%3\t%4\t%5\t%6\n")
            .arg(sym.pen().color().name(QColor::HexArgb))
            .arg(sym.pen().widthF())
            .arg(sym.brush().style() == Qt::NoBrush ? QStringLiteral("-1")
                                                    : sym.brush().color().name(QColor::HexArgb))
            .arg(c->xAxis())
            .arg(c->yAxis())
            .arg(c->isVisible() ? 1 : 0);
}

QString PolarCurve::savePolarToString() const
{
    if (!d_table)
        return QString();
    const Symbol sym = symbol();
    return QString("<PolarCurve>\t%1\t%2\t%3\t%4\t%5\t%6\t%7\t%8\t%9\t%10\t%11\t%12")
            .arg(d_table->name(), d_x_column, title().text())
            .arg(d_degrees ? 1 : 0)
            .arg(pen().color().name(QColor::HexArgb))
            .arg(pen().widthF(), 0, 'g', 4)
            .arg(int(pen().style()))
            .arg(int(style()))
            .arg(int(sym.style()))
            .arg(sym.size().width())
            .arg(d_start_row)
            .arg(d_end_row)
            + symbolToString(sym, this);
}

// ---- TernaryCurve -------------------------------------------------------------------------------

TernaryCurve::TernaryCurve(Table *t, const QString &aCol, const QString &bCol, const QString &cCol,
                           int startRow, int endRow)
    : DataCurve(t, bCol, aCol, startRow, endRow), d_c_column(cCol)
{
    setType(Graph::Ternary);
}

bool TernaryCurve::updateData(Table *t, const QString &colName)
{
    if (d_table != t
        || (colName != title().text() && colName != d_x_column && colName != d_c_column
            && colName != d_color_column && colName != d_size_column && colName != d_label_column))
        return false;
    loadData();
    return true;
}

void TernaryCurve::updateColumnNames(const QString &oldName, const QString &newName,
                                     bool updateTableName)
{
    DataCurve::updateColumnNames(oldName, newName, updateTableName);
    if (updateTableName) {
        if (d_table && d_table->name() != oldName && d_table->name() != newName)
            return;
        if (d_c_column.startsWith(oldName + "_"))
            d_c_column = newName + d_c_column.mid(oldName.length());
    } else {
        if (d_c_column == oldName)
            d_c_column = newName;
    }
}

QString TernaryCurve::plotAssociation()
{
    return title().text() + "(A)," + d_x_column + "(B)," + d_c_column + "(C)";
}

bool TernaryCurve::loadData()
{
    if (!d_table)
        return false;
    Column *aCol = d_table->column(title().text());
    Column *bCol = d_table->column(d_x_column);
    Column *cCol = d_table->column(d_c_column);
    if (!aCol || !bCol || !cCol) {
        remove();
        return false;
    }

    int endRow = d_end_row;
    if (endRow < 0 || endRow >= d_table->numRows())
        endRow = d_table->numRows() - 1;
    endRow = qMin(endRow, qMin(aCol->rowCount(), qMin(bCol->rowCount(), cCol->rowCount())) - 1);

    QVector<double> xs, ys;
    QVector<int> rows;
    for (int row = qMax(0, d_start_row); row <= endRow; ++row) {
        if (aCol->isSkipped(row) || bCol->isSkipped(row) || cCol->isSkipped(row))
            continue;
        const double av = aCol->valueAt(row);
        const double bv = bCol->valueAt(row);
        const double cv = cCol->valueAt(row);
        if (!std::isfinite(av) || !std::isfinite(bv) || !std::isfinite(cv))
            continue;
        const double sum = av + bv + cv;
        if (!(sum > 0.0))
            continue;
        const double fa = av / sum;
        const double fc = cv / sum;
        xs.append(fc + 0.5 * fa);
        ys.append(fa * kSqrt3Over2);
        rows.append(row);
    }

    if (xs.isEmpty() && !allExcluded({ aCol, bCol, cCol }, d_start_row, d_end_row)) {
        remove();
        return false;
    }

    d_index_to_row = rows;
    setData(xs.data(), ys.data(), xs.size());
    loadPointMapping();
    rebuildDataLabels();
    return true;
}

bool TernaryCurve::rowPosition(int row, double &x, double &y) const
{
    Column *a = d_table ? d_table->column(title().text()) : nullptr;
    Column *b = d_table ? d_table->column(d_x_column) : nullptr;
    Column *c = d_table ? d_table->column(d_c_column) : nullptr;
    if (!a || !b || !c || row < 0 || a->isInvalid(row) || b->isInvalid(row) || c->isInvalid(row))
        return false;
    const double sum = a->valueAt(row) + b->valueAt(row) + c->valueAt(row);
    if (!(sum > 0.0))
        return false;
    y = a->valueAt(row) / sum * kSqrt3Over2;
    x = c->valueAt(row) / sum + 0.5 * a->valueAt(row) / sum;
    return std::isfinite(x) && std::isfinite(y);
}

QString TernaryCurve::saveTernaryToString() const
{
    if (!d_table)
        return QString();
    const Symbol sym = symbol();
    return QString("<TernaryCurve>\t%1\t%2\t%3\t%4\t%5\t%6\t%7\t%8\t%9\t%10\t%11\t%12")
            .arg(d_table->name(), title().text(), d_x_column, d_c_column)
            .arg(pen().color().name(QColor::HexArgb))
            .arg(pen().widthF(), 0, 'g', 4)
            .arg(int(pen().style()))
            .arg(int(style()))
            .arg(int(sym.style()))
            .arg(sym.size().width())
            .arg(d_start_row)
            .arg(d_end_row)
            + symbolToString(sym, this);
}

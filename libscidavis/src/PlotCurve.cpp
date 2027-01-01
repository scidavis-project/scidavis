/***************************************************************************
    File                 : DataCurve.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : AbstractPlotCurve and DataCurve classes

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
#include "PlotCurve.h"
#include "ScaleDraw.h"
#include "core/column/Column.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include <QDateTime>
#include <QMessageBox>
#include <qwt_color_map.h>
#include <qwt_symbol.h>
#include <qwt_painter.h>
#include <qwt_plot.h>
#include <qwt_scale_map.h>
#include <qwt_scale_widget.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

DataCurve::DataCurve(Table *t, const QString &xColName, const QString &name, int startRow,
                     int endRow)
    : PlotCurve(name), d_table(t), d_x_column(xColName), d_start_row(startRow), d_end_row(endRow)
{
    if (t && d_end_row < 0)
        d_end_row = t->numRows() - 1;
}

void DataCurve::setRowRange(int startRow, int endRow)
{
    if (d_start_row == startRow && d_end_row == endRow)
        return;

    d_start_row = startRow;
    d_end_row = endRow;

    loadData();

    foreach (DataCurve *c, d_error_bars)
        c->loadData();
}

void DataCurve::setFullRange()
{
    d_start_row = 0;
    d_end_row = d_table->numRows() - 1;

    loadData();

    foreach (DataCurve *c, d_error_bars)
        c->loadData();
}

bool DataCurve::isFullRange()
{
    if (d_start_row != 0 || d_end_row != d_table->numRows() - 1)
        return false;
    else
        return true;
}

QString DataCurve::plotAssociation()
{
    if (!d_x_column.isEmpty())
        return d_x_column + "(X)," + title().text() + "(Y)";
    else
        return title().text();
}

QString DataCurve::shownAssociation()
{
    const QString table = d_table->name();
    const bool noX = d_type == Graph::Histogram || d_type == Graph::Pie || d_type == Graph::Box;
    QStringList cols = (noX ? title().text() : plotAssociation()).split(",", Qt::SkipEmptyParts);
    for (QString &s : cols) // only the prefix: a column may be named like its table
        if (s.startsWith(table + "_"))
            s.remove(0, table.length() + 1);
    return table + ": " + cols.join(",");
}

void DataCurve::updateColumnNames(const QString &oldName, const QString &newName,
                                  bool updateTableName)
{
    if (updateTableName) {
        // the prefix alone is not enough: with tables "a" and "a_b", "a_b_c" may belong to either
        if (d_table && d_table->name() != oldName && d_table->name() != newName)
            return;
        const QString s = title().text();
        if (s.startsWith(oldName + "_"))
            setTitle(newName + s.mid(oldName.length()));
        if (d_x_column.startsWith(oldName + "_"))
            d_x_column = newName + d_x_column.mid(oldName.length());
        if (d_color_column.startsWith(oldName + "_"))
            d_color_column = newName + d_color_column.mid(oldName.length());
        if (d_size_column.startsWith(oldName + "_"))
            d_size_column = newName + d_size_column.mid(oldName.length());
        if (d_label_column.startsWith(oldName + "_"))
            d_label_column = newName + d_label_column.mid(oldName.length());
    } else {
        if (title().text() == oldName)
            setTitle(newName);
        if (d_x_column == oldName)
            d_x_column = newName;
        if (d_color_column == oldName)
            d_color_column = newName;
        if (d_size_column == oldName)
            d_size_column = newName;
        if (d_label_column == oldName)
            d_label_column = newName;
    }
}

void DataCurve::copyCurveExtras(const DataCurve *other)
{
    if (!other)
        return;
    d_color_column = other->d_color_column;
    d_size_column = other->d_size_column;
    d_color_palette = other->d_color_palette;
    d_color_auto = other->d_color_auto;
    d_color_min = other->d_color_min;
    d_color_max = other->d_color_max;
    d_size_min = other->d_size_min;
    d_size_max = other->d_size_max;
    d_show_colorbar = other->d_show_colorbar;
    d_color_values = other->d_color_values;
    d_size_values = other->d_size_values;

    d_label_source = other->d_label_source;
    d_label_column = other->d_label_column;
    d_label_offset_x = other->d_label_offset_x;
    d_label_offset_y = other->d_label_offset_y;
    d_label_rotation = other->d_label_rotation;
    d_label_font = other->d_label_font;
    d_label_color = other->d_label_color;
    d_label_halo = other->d_label_halo;
    d_label_skip_overlap = other->d_label_skip_overlap;
    d_label_precision = other->d_label_precision;
    d_point_labels = other->d_point_labels;

    d_y_offset = other->d_y_offset;
    setBaseline(other->baseline());
    setZ(other->z());
}

bool DataCurve::updateData(Table *t, const QString &colName)
{
    if (d_table != t
        || (colName != title().text() && colName != d_x_column && colName != d_color_column
            && colName != d_size_column && colName != d_label_column))
        return false;

    loadData();
    return true;
}

void DataCurve::setNamesAtAxis(Graph *g, int axis, const Column *col, const QList<int> &rows) const
{
    const auto mode = col->columnMode();
    if (mode != SciDAVis::ColumnMode::Month && mode != SciDAVis::ColumnMode::Day) {
        d_named_axes.remove(axis);
        return;
    }
    if (d_type == Graph::ErrorBars || rows.isEmpty()
        || (d_named_axes.contains(axis) && d_named_axes.value(axis) == mode))
        return;
    d_named_axes.insert(axis, mode);

    const bool month = mode == SciDAVis::ColumnMode::Month;
    const auto type = month ? Graph::AxisType::Month : Graph::AxisType::Day;
    const auto old = g->axesType().value(axis);
    if (static_cast<DateTime2StringFilter *>(col->outputFilter())->format().size() < 3) { // the cells are numbers
        if (old != Graph::AxisType::Numeric)
            g->setLabelsNumericFormat(axis, Plot::Automatic, 6, QString());
        return;
    }
    if (old != type) { // the short names: twelve long ones do not fit
        if (month)
            g->setLabelsMonthFormat(axis, MonthScaleDraw::ShortName);
        else
            g->setLabelsDayFormat(axis, WeekDayScaleDraw::ShortName);
    }
    // a tick for each name and none between them
    double first = col->valueAt(rows.first()), last = first;
    for (int row : rows) {
        first = qMin(first, col->valueAt(row));
        last = qMax(last, col->valueAt(row));
    }
    const bool bars = d_type == Graph::VerticalBars || d_type == Graph::HorizontalBars;
    const int ticks = int(last - first) + (bars ? 2 : 1); // symbols and bars stand out at the ends
    g->plotWidget()->setAxisMaxMajor(axis, old == type ? qMax(ticks, g->plotWidget()->axisMaxMajor(axis)) : ticks);
}

QList<QVector<double>> DataCurve::convertData(const QList<Column *> &cols,
                                              const QList<int> &axes) const
{
    Graph *g = 0;
    if (plot())
        g = static_cast<Graph *>(plot()->parent());

    int end_row = d_end_row;
    // make sure end_row is a valid index for all columns
    foreach (Column *col, cols)
        if (end_row >= col->rowCount())
            end_row = col->rowCount() - 1;

    // determine rows for which all columns have valid content
    QList<int> valid_rows;
    for (int row = d_start_row; row <= end_row; row++) {
        bool all_valid = true;
        foreach (Column *col, cols)
            if (col->isSkipped(row)) {
                all_valid = false;
                break;
            }
        if (all_valid)
            valid_rows.push_back(row);
    }

    // initialize result list
    QList<QVector<double>> result;
    for (int i = 0; i < cols.size(); i++)
        result.push_back(QVector<double>(valid_rows.size()));

    // For date and time (but not DateTime) values, numbers are relative to the first valid row's
    // content. We can't change this easily without breaking backwards compatibility (think of
    // scale ranges, placement of labels and arrows etc).
    QList<QDate> reference_dates;
    QList<QTime> reference_times;
    for (int i = 0; i < cols.size(); i++) {
        Column *col = cols[i];
        if (g)
            setNamesAtAxis(g, axes[i], col, valid_rows);

        switch (col->columnMode()) {
        case SciDAVis::ColumnMode::DateTime: {
            QDateTime datetime;
            QString format;

            if (g && g->axesType()[axes[i]] == Graph::AxisType::DateTime) {
                QStringList lst = g->axisFormatInfo(axes[i]).split(";");
                datetime = QDateTime::fromString(lst[0], "yyyy-MM-ddThh:mm:ss");
                if (lst.size() >= 2)
                    format = lst[1];
            }

            if (!datetime.isValid()) {
                foreach (int row, valid_rows) {
                    datetime = col->dateTimeAt(row);
                    if (datetime.isValid())
                        break;
                }
            }

            if (format.isEmpty())
                format = static_cast<DateTime2StringFilter *>(col->outputFilter())->format();

            reference_dates.push_back(QDate());
            reference_times.push_back(QTime());
            if (g)
                g->setLabelsDateTimeFormat(axes[i], Graph::AxisType::DateTime,
                                           datetime.toString("yyyy-MM-ddThh:mm:ss") + ";" + format);
            break;
        }
        case SciDAVis::ColumnMode::Text:
            if (g)
                g->setLabelsTextFormat(axes[i], col, d_start_row, end_row);
            reference_dates.push_back(QDate());
            reference_times.push_back(QTime());
            break;
        default:
            reference_dates.push_back(QDate());
            reference_times.push_back(QTime());
            break;
        };
    }

    // convert data to numeric representation used for plotting
    for (int i = 0; i < valid_rows.size(); i++)
        for (int j = 0; j < cols.size(); j++)
            switch (cols[j]->columnMode()) {
            case SciDAVis::ColumnMode::Text:
                result[j][i] = static_cast<double>(valid_rows[i] + 1);
                break;
            case SciDAVis::ColumnMode::DateTime: {
                QDateTime dt = cols[j]->dateTimeAt(valid_rows[i]);
                result[j][i] = dt.toMSecsSinceEpoch() / 86400000. + 2440587.5;
                break;
            }
            default:
                result[j][i] = cols[j]->valueAt(valid_rows[i]);
                break;
            };

    d_index_to_row = QVector<int>::fromList(valid_rows);
    return result;
}

bool DataCurve::allExcluded(const QList<Column *> &columns, int from, int to)
{
    for (int row = from; row <= to; row++)
        if (std::all_of(columns.cbegin(), columns.cend(),
                        [row](const Column *c) { return row < c->rowCount() && !c->isInvalid(row); }))
            return true;
    return false;
}

bool DataCurve::loadData()
{
    Column *x_col_ptr = d_table->column(d_x_column);
    Column *y_col_ptr = d_table->column(title().text());
    if (!x_col_ptr || !y_col_ptr) {
        remove();
        return false;
    }

    QList<QVector<double>> points = convertData(
            d_type == Graph::HorizontalBars ? (QList<Column *>() << y_col_ptr << x_col_ptr)
                                            : (QList<Column *>() << x_col_ptr << y_col_ptr),
            QList<int>() << xAxis() << yAxis());

    if ((points.isEmpty() || points[0].size() == 0)
        && !allExcluded({ x_col_ptr, y_col_ptr }, d_start_row, d_end_row)) {
        remove();
        return false;
    }

    if (d_y_offset != 0.0) {
        for (int i = 0; i < points[1].size(); ++i)
            points[1][i] += d_y_offset;
    }

    setData(points[0].data(), points[1].data(), points[0].size());

    loadPointMapping();
    rebuildDataLabels();

    foreach (DataCurve *c, d_error_bars)
        c->loadData();

    return true;
}

void DataCurve::loadPointMapping()
{
    d_color_values.clear();
    if (!d_color_column.isEmpty() && d_table) {
        Column *c_col = d_table->column(d_color_column);
        if (!c_col)
            c_col = d_table->column(d_table->name() + "_" + d_color_column);
        if (c_col) {
            d_color_values.resize(d_index_to_row.size());
            double lo = std::numeric_limits<double>::infinity();
            double hi = -std::numeric_limits<double>::infinity();
            for (int i = 0; i < d_index_to_row.size(); ++i) {
                const int row = d_index_to_row[i];
                double v = std::numeric_limits<double>::quiet_NaN();
                if (row >= 0 && row < c_col->rowCount() && !c_col->isInvalid(row))
                    v = c_col->valueAt(row);
                d_color_values[i] = v;
                if (std::isfinite(v)) {
                    lo = qMin(lo, v);
                    hi = qMax(hi, v);
                }
            }
            if (d_color_auto && std::isfinite(lo) && std::isfinite(hi)) {
                d_color_min = lo;
                d_color_max = (hi > lo) ? hi : (lo + 1.0);
            }
        }
    }

    d_size_values.clear();
    if (!d_size_column.isEmpty() && d_table) {
        Column *s_col = d_table->column(d_size_column);
        if (!s_col)
            s_col = d_table->column(d_table->name() + "_" + d_size_column);
        if (s_col) {
            d_size_values.resize(d_index_to_row.size());
            for (int i = 0; i < d_index_to_row.size(); ++i) {
                const int row = d_index_to_row[i];
                double v = std::numeric_limits<double>::quiet_NaN();
                if (row >= 0 && row < s_col->rowCount() && !s_col->isInvalid(row))
                    v = s_col->valueAt(row);
                d_size_values[i] = v;
            }
        }
    }

    updateColorBar();
}

QString DataCurve::fullColumnName(const QString &name) const
{
    const QString given = name.trimmed();
    if (given.isEmpty() || !d_table)
        return given;
    const int col = d_table->colIndex(given);
    return col >= 0 ? d_table->colName(col) : given;
}

void DataCurve::setDataLabelSource(int src)
{
    d_label_source = qBound(int(NoLabels), src, int(ColumnLabels));
    rebuildDataLabels();
}

void DataCurve::setDataLabelColumn(const QString &colName)
{
    d_label_column = fullColumnName(colName);
    rebuildDataLabels();
}

void DataCurve::setDataLabelPrecision(int prec)
{
    d_label_precision = qBound(1, prec, 15);
    rebuildDataLabels();
}

void DataCurve::setYOffset(double dy)
{
    if (d_y_offset == dy)
        return;
    if (d_y_offset != 0.0 && baseline() == d_y_offset)
        setBaseline(dy); // the filled area of a waterfall goes with its curve
    d_y_offset = dy;
    loadData();
}

QString DataCurve::saveYOffsetToString(int curveIndex) const
{
    return QString("<CurveOffset>\t%1\t%2\n")
            .arg(curveIndex)
            .arg(QString::number(d_y_offset, 'g', 15));
}

QString DataCurve::saveDataLabelsToString(int curveIndex) const
{
    QString col = d_label_column;
    col.replace('\t', ' ').replace('\n', ' ');
    return QString("<DataLabels>\t%1\t%2\t%3\t%4\t%5\t%6\t%7\t%8\t%9\t%10\t%11\n")
            .arg(curveIndex)
            .arg(d_label_source)
            .arg(col)
            .arg(d_label_offset_x)
            .arg(d_label_offset_y)
            .arg(d_label_rotation)
            .arg(d_label_color.name(QColor::HexArgb))
            .arg(d_label_halo ? 1 : 0)
            .arg(d_label_skip_overlap ? 1 : 0)
            .arg(d_label_precision)
            .arg(d_label_font.toString().replace('\t', ' ').replace('\n', ' '));
}

void DataCurve::rebuildDataLabels()
{
    d_point_labels.clear();
    if (d_label_source == NoLabels)
        return;
    const int n = int(dataSize());
    if (n <= 0)
        return;
    d_point_labels.resize(n);
    Column *lblCol = nullptr;
    if (d_label_source == ColumnLabels && d_table && !d_label_column.isEmpty()) {
        lblCol = d_table->column(d_label_column);
        if (!lblCol)
            lblCol = d_table->column(d_table->name() + "_" + d_label_column);
    }
    const QLocale loc;
    for (int i = 0; i < n; ++i) {
        const double xv = x(i);
        const double yv = y(i) - d_y_offset;
        switch (d_label_source) {
        case YValues:
            d_point_labels[i] = loc.toString(yv, 'g', d_label_precision);
            break;
        case XValues:
            d_point_labels[i] = loc.toString(xv, 'g', d_label_precision);
            break;
        case XYValues:
            d_point_labels[i] = QStringLiteral("(%1, %2)")
                                        .arg(loc.toString(xv, 'g', d_label_precision),
                                             loc.toString(yv, 'g', d_label_precision));
            break;
        case RowNumber: {
            const int r = (i < d_index_to_row.size()) ? d_index_to_row[i] : i;
            d_point_labels[i] = QString::number(r + 1);
            break;
        }
        case ColumnLabels: {
            const int r = (i < d_index_to_row.size()) ? d_index_to_row[i] : i;
            if (lblCol && d_table && r >= 0 && r < lblCol->rowCount() && !lblCol->isInvalid(r)) {
                const int colIdx = d_table->colIndex(lblCol->name());
                d_point_labels[i] = (colIdx >= 0) ? d_table->text(r, colIdx)
                                                  : lblCol->asStringColumn()->textAt(r);
            }
            break;
        }
        default:
            break;
        }
    }
}

void DataCurve::drawSeries(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                           const QRectF &canvasRect, int from, int to) const
{
    PlotCurve::drawSeries(painter, xMap, yMap, canvasRect, from, to);
    if (d_label_source != NoLabels)
        drawDataLabels(painter, xMap, yMap, canvasRect, from, to);
}

void DataCurve::drawDataLabels(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                               const QRectF &canvasRect, int from, int to) const
{
    const int n = int(dataSize());
    if (!painter || n <= 0 || d_point_labels.size() != n)
        return;
    if (from < 0)
        from = 0;
    if (to < 0 || to >= n)
        to = n - 1;

    painter->save();
    painter->setClipRect(canvasRect);
    QFont f = d_label_font;
    if (f.pointSize() <= 0 && f.pixelSize() <= 0)
        f.setPointSize(8);
    painter->setFont(f);
    const QFontMetricsF fm(f);

    QColor haloCol(255, 255, 255, 210);
    if (plot()) {
        const QColor bg = plot()->canvasBackground().color();
        if (bg.isValid()) {
            haloCol = bg;
            haloCol.setAlpha(210);
        }
    }

    QVector<QRectF> placed;
    if (d_label_skip_overlap)
        placed.reserve(qMin(n, 256));

    for (int i = from; i <= to; ++i) {
        const QString &txt = d_point_labels[i];
        if (txt.isEmpty())
            continue;
        const QPointF v = sample(i);
        const double px = xMap.transform(v.x());
        const double py = yMap.transform(v.y());
        if (!std::isfinite(px) || !std::isfinite(py) || !canvasRect.contains(QPointF(px, py)))
            continue;

        const double tw = fm.horizontalAdvance(txt);
        const double th = fm.height();
        const double cx = px + d_label_offset_x;
        const double cy = py + d_label_offset_y;
        const QRectF box(cx - 0.5 * tw - 2.0, cy - 0.5 * th - 1.0, tw + 4.0, th + 2.0);

        if (d_label_skip_overlap) {
            bool collides = false;
            for (const QRectF &prev : placed) {
                if (prev.intersects(box)) {
                    collides = true;
                    break;
                }
            }
            if (collides)
                continue;
            placed.append(box);
        }

        painter->save();
        painter->translate(cx, cy);
        if (d_label_rotation != 0)
            painter->rotate(d_label_rotation);
        const QRectF localRect(-0.5 * tw, -0.5 * th, tw, th);
        if (d_label_halo) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(haloCol);
            painter->drawRoundedRect(localRect.adjusted(-2.0, -1.0, 2.0, 1.0), 2.0, 2.0);
        }
        painter->setPen(d_label_color);
        painter->drawText(localRect, Qt::AlignCenter, txt);
        painter->restore();
    }
    painter->restore();
}

QStringList DataCurve::colorPaletteNames()
{
    return { QStringLiteral("Viridis"), QStringLiteral("Plasma"), QStringLiteral("Inferno"),
             QStringLiteral("Turbo"),   QStringLiteral("Coolwarm"), QStringLiteral("Rainbow"),
             QStringLiteral("Grayscale") };
}

QwtLinearColorMap *DataCurve::createColorMap(const QString &paletteName)
{
    struct Stop
    {
        double pos;
        QColor color;
    };
    QVector<Stop> stops;
    if (paletteName.compare(QLatin1String("Plasma"), Qt::CaseInsensitive) == 0) {
        stops = { { 0.0, QColor(13, 8, 135) },    { 0.25, QColor(126, 3, 168) },
                  { 0.5, QColor(204, 71, 120) },  { 0.75, QColor(248, 149, 64) },
                  { 1.0, QColor(240, 249, 33) } };
    } else if (paletteName.compare(QLatin1String("Inferno"), Qt::CaseInsensitive) == 0) {
        stops = { { 0.0, QColor(0, 0, 4) },       { 0.25, QColor(87, 16, 110) },
                  { 0.5, QColor(188, 55, 84) },   { 0.75, QColor(249, 142, 9) },
                  { 1.0, QColor(252, 255, 164) } };
    } else if (paletteName.compare(QLatin1String("Turbo"), Qt::CaseInsensitive) == 0) {
        stops = { { 0.0, QColor(48, 18, 59) },    { 0.25, QColor(40, 188, 235) },
                  { 0.5, QColor(164, 252, 60) },  { 0.75, QColor(251, 126, 33) },
                  { 1.0, QColor(122, 4, 3) } };
    } else if (paletteName.compare(QLatin1String("Coolwarm"), Qt::CaseInsensitive) == 0) {
        stops = { { 0.0, QColor(59, 76, 192) },   { 0.25, QColor(141, 176, 254) },
                  { 0.5, QColor(221, 221, 221) }, { 0.75, QColor(244, 154, 123) },
                  { 1.0, QColor(180, 4, 38) } };
    } else if (paletteName.compare(QLatin1String("Rainbow"), Qt::CaseInsensitive) == 0) {
        stops = { { 0.0, QColor(0, 0, 255) },     { 0.25, QColor(0, 255, 255) },
                  { 0.5, QColor(0, 255, 0) },     { 0.75, QColor(255, 255, 0) },
                  { 1.0, QColor(255, 0, 0) } };
    } else if (paletteName.compare(QLatin1String("Grayscale"), Qt::CaseInsensitive) == 0) {
        stops = { { 0.0, QColor(20, 20, 20) }, { 1.0, QColor(235, 235, 235) } };
    } else { // Viridis default
        stops = { { 0.0, QColor(68, 1, 84) },     { 0.25, QColor(59, 82, 139) },
                  { 0.5, QColor(33, 145, 140) },  { 0.75, QColor(94, 201, 98) },
                  { 1.0, QColor(253, 231, 37) } };
    }
    auto *map = new QwtLinearColorMap(stops.first().color, stops.last().color);
    for (int i = 1; i + 1 < stops.size(); ++i)
        map->addColorStop(stops[i].pos, stops[i].color);
    return map;
}

void DataCurve::setColorColumnName(const QString &colName)
{
    d_color_column = fullColumnName(colName);
    loadData();
}

void DataCurve::setSizeColumnName(const QString &colName)
{
    d_size_column = fullColumnName(colName);
    loadData();
}

void DataCurve::setColorPalette(const QString &palette)
{
    d_color_palette = palette.isEmpty() ? QStringLiteral("Viridis") : palette;
    updateColorBar();
}

void DataCurve::setColorRange(double lo, double hi)
{
    if (std::isfinite(lo) && std::isfinite(hi) && hi > lo) {
        d_color_auto = false;
        d_color_min = lo;
        d_color_max = hi;
        updateColorBar();
    }
}

void DataCurve::setSymbolSizeRange(double lo, double hi)
{
    d_size_min = qBound(1.0, lo, 100.0);
    d_size_max = qBound(d_size_min, hi, 100.0);
}

void DataCurve::setShowColorBar(bool on)
{
    d_show_colorbar = on;
    updateColorBar();
}

void DataCurve::updateColorBar()
{
    if (!plot())
        return;
    QwtPlot *p = plot();
    QwtScaleWidget *rightAxis = p->axisWidget(QwtPlot::yRight);
    if (!rightAxis)
        return;

    if (!d_color_column.isEmpty() && d_show_colorbar && !d_color_values.isEmpty()) {
        double lo = d_color_min, hi = d_color_max;
        if (!std::isfinite(lo) || !std::isfinite(hi) || hi <= lo) {
            lo = 0.0;
            hi = 1.0;
        }
        p->enableAxis(QwtPlot::yRight, true);
        rightAxis->setColorBarEnabled(true);
        rightAxis->setColorBarWidth(14);
        rightAxis->setColorMap(QwtInterval(lo, hi), createColorMap(d_color_palette));
        p->setAxisScale(QwtPlot::yRight, lo, hi);
        if (d_table) {
            if (Column *c = d_table->column(d_color_column)) {
                QString titleText = c->name();
                if (!c->unit().isEmpty())
                    titleText += QStringLiteral(" (%1)").arg(c->unit());
                p->setAxisTitle(QwtPlot::yRight, titleText);
            }
        }
    } else {
        // Only turn off colorbar if no other item on this plot needs yRight colorbar
        bool otherUsesBar = false;
        for (QwtPlotItem *it : p->itemList()) {
            if (it == this)
                continue;
            if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                otherUsesBar = true;
                break;
            }
            if (auto *dc = dynamic_cast<DataCurve *>(it)) {
                if (!dc->d_color_column.isEmpty() && dc->d_show_colorbar
                    && !dc->d_color_values.isEmpty()) {
                    otherUsesBar = true;
                    break;
                }
            }
        }
        if (!otherUsesBar && rightAxis->isColorBarEnabled())
            rightAxis->setColorBarEnabled(false);
    }
}

QString DataCurve::saveColorBubbleToString(int curveIndex) const
{
    if (!hasPointMapping())
        return QString();
    return QStringLiteral("<ColorBubble>\t%1\t%2\t%3\t%4\t%5\t%6\t%7\t%8\t%9\t%10\n")
            .arg(curveIndex)
            .arg(d_color_column)
            .arg(d_size_column)
            .arg(d_color_palette)
            .arg(d_color_auto ? 1 : 0)
            .arg(d_color_min, 0, 'g', 15)
            .arg(d_color_max, 0, 'g', 15)
            .arg(d_size_min, 0, 'g', 6)
            .arg(d_size_max, 0, 'g', 6)
            .arg(d_show_colorbar ? 1 : 0);
}

void DataCurve::drawSymbols(QPainter *painter, const QwtSymbol &symbol, const QwtScaleMap &xMap,
                            const QwtScaleMap &yMap, const QRectF &canvasRect, int from,
                            int to) const
{
    const bool useColor = !d_color_column.isEmpty() && d_color_values.size() == int(dataSize());
    const bool useSize = !d_size_column.isEmpty() && d_size_values.size() == int(dataSize());
    if (!useColor && !useSize) {
        PlotCurve::drawSymbols(painter, symbol, xMap, yMap, canvasRect, from, to);
        return;
    }

    double cLo = d_color_min, cHi = d_color_max;
    if (!std::isfinite(cLo) || !std::isfinite(cHi) || cHi <= cLo) {
        cLo = 0.0;
        cHi = 1.0;
    }
    const QwtInterval cInterval(cLo, cHi);
    std::unique_ptr<QwtLinearColorMap> colorMap(useColor ? createColorMap(d_color_palette)
                                                         : nullptr);

    double sLo = std::numeric_limits<double>::infinity();
    double sHi = -std::numeric_limits<double>::infinity();
    if (useSize) {
        for (double v : d_size_values) {
            if (std::isfinite(v)) {
                sLo = qMin(sLo, v);
                sHi = qMax(sHi, v);
            }
        }
        if (!std::isfinite(sLo) || !std::isfinite(sHi)) {
            sLo = 0.0;
            sHi = 1.0;
        }
    }

    const double maxPad = 4.0 + qMax(double(qMax(symbol.size().width(), symbol.size().height())),
                                     useSize ? d_size_max : 0.0);
    const QRectF visible = canvasRect.adjusted(-maxPad, -maxPad, maxPad, maxPad);

    QwtSymbol ptSym(symbol.style(), symbol.brush(), symbol.pen(), symbol.size());
    if (ptSym.style() == QwtSymbol::NoSymbol)
        ptSym.setStyle(QwtSymbol::Ellipse);
    const bool hadBrush = symbol.brush().style() != Qt::NoBrush;
    const QPen basePen = symbol.pen();

    painter->save();
    painter->setClipRect(canvasRect);
    for (int i = from; i <= to; ++i) {
        const QPointF v = sample(i);
        const QPointF p(xMap.transform(v.x()), yMap.transform(v.y()));
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || !visible.contains(p))
            continue;
        if (useColor) {
            const double cv = d_color_values[i];
            const QColor col = std::isfinite(cv) ? colorMap->color(cInterval, cv)
                                                 : QColor(160, 160, 160);
            QPen pen = basePen;
            pen.setColor(col.darker(125));
            ptSym.setPen(pen);
            QColor fill = col;
            if (useSize)
                fill.setAlpha(200);
            ptSym.setBrush(hadBrush || useColor ? QBrush(fill) : QBrush(Qt::NoBrush));
        }
        if (useSize) {
            const double sv = d_size_values[i];
            double sz = d_size_min;
            if (std::isfinite(sv)) {
                const double t = (sHi > sLo) ? qBound(0.0, (sv - sLo) / (sHi - sLo), 1.0) : 0.5;
                sz = d_size_min + t * (d_size_max - d_size_min);
            }
            const int isz = qMax(2, qRound(sz));
            ptSym.setSize(isz, isz);
        }
        ptSym.drawSymbol(painter, p);
    }
    painter->restore();
}

void DataCurve::removeErrorBars(DataCurve *c)
{
    if (!c || d_error_bars.isEmpty())
        return;

    int index = d_error_bars.indexOf(c);
    if (index >= 0 && index < d_error_bars.size())
        d_error_bars.removeAt(index);
}

void DataCurve::clearErrorBars()
{
    if (d_error_bars.isEmpty())
        return;

    foreach (DataCurve *c, d_error_bars)
        c->remove();
}

void DataCurve::remove()
{
    if (!plot())
        return;
    Graph *g = (Graph *)plot()->parent();
    if (!g)
        return;

    g->removeCurve(title().text());
}

void DataCurve::setVisible(bool on)
{
    QwtPlotCurve::setVisible(on);
    foreach (DataCurve *c, d_error_bars)
        c->setVisible(on);
}

int DataCurve::tableRow(int point)
{
    return d_index_to_row.value(point, -1);
}

void PlotCurve::drawSymbols(QPainter *painter, const QwtSymbol &symbol, const QwtScaleMap &xMap,
                            const QwtScaleMap &yMap, const QRectF &canvasRect, int from,
                            int to) const
{
    if (QwtPainter::roundingAlignment(painter)) { // the screen and images: Qwt drops them itself
        QwtPlotCurve::drawSymbols(painter, symbol, xMap, yMap, canvasRect, from, to);
        return;
    }
    const QRect b = symbol.boundingRect();
    const double m = 2 + qMax(b.width(), b.height()); // a symbol may be cut by the edge
    const QRectF visible = canvasRect.adjusted(-m, -m, m, m);
    QPolygonF points;
    for (int i = from; i <= to; i++) {
        const QPointF v = sample(i);
        const QPointF p(xMap.transform(v.x()), yMap.transform(v.y()));
        if (visible.contains(p) && (points.isEmpty() || points.last() != p))
            points << p;
    }
    if (!points.isEmpty())
        symbol.drawSymbols(painter, points);
}

QRectF PlotCurve::boundingRect() const
{
    QRectF r = QwtPlotCurve::boundingRect();
    const QwtSymbol *sym = QwtPlotCurve::symbol();
    if (!r.isValid() || !plot() || !sym || sym->style() == QwtSymbol::NoSymbol)
        return r;

    const int marginX = 1 + sym->size().width();
    const int marginY = 1 + sym->size().height();

    const QwtScaleMap &xMap = plot()->canvasMap(xAxis());
    const QwtScaleMap &yMap = plot()->canvasMap(yAxis());

    const double pxL = xMap.transform(r.left());
    const double pxR = xMap.transform(r.right());
    const double dx1 = xMap.invTransform(qMin(pxL, pxR) - marginX);
    const double dx2 = xMap.invTransform(qMax(pxL, pxR) + marginX);

    const double pyT = yMap.transform(r.top());
    const double pyB = yMap.transform(r.bottom());
    const double dy1 = yMap.invTransform(qMin(pyT, pyB) - marginY);
    const double dy2 = yMap.invTransform(qMax(pyT, pyB) + marginY);

    return QRectF(QPointF(qMin(dx1, dx2), qMin(dy1, dy2)),
                  QPointF(qMax(dx1, dx2), qMax(dy1, dy2)));
}

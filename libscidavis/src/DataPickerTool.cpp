/***************************************************************************
    File                 : DataPickerTool.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006,2007 by Ion Vasilief,
                           Tilman Benkert, Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net,
                           knut.franke*gmx.de
    Description          : Plot tool for selecting points on curves.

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
#include <qwt_picker_machine.h>
#include "DataPickerTool.h"
#include "Graph.h"
#include "Plot.h"
#include "FunctionCurve.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"
#include "ApplicationWindow.h"
#include "core/column/Column.h"

#include <qwt_symbol.h>
#include <qwt_plot_picker.h>
#include <qwt_plot_curve.h>
#include <qwt_scale_draw.h>
#include <QApplication>
#include <QMessageBox>
#include <QPushButton>
#include <QLocale>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <cmath>

DataPickerTool::DataPickerTool(Graph *graph, ApplicationWindow *app, Mode mode,
                               const QObject *status_target, const char *status_slot)
    : QwtPlotPicker(graph->plotWidget()->canvas()),
      PlotToolInterface(graph),
      d_app(app),
      d_mode(mode),
      d_move_mode(Free)
{
    d_selected_curve = NULL;

    d_selection_marker.setSymbol(new QwtSymbol(QwtSymbol::Ellipse, QBrush(QColor(255, 255, 0, 128)),
                                           QPen(Qt::black, 2), QSize(20, 20)));
    d_selection_marker.setLineStyle(QwtPlotMarker::Cross);
    d_selection_marker.setLinePen(QPen(Qt::red, 1));

    setTrackerMode(QwtPicker::AlwaysOn);
    if (d_mode == Move) {
        setStateMachine(new QwtPickerDragPointMachine());
        d_graph->plotWidget()->canvas()->setCursor(Qt::PointingHandCursor);
    } else {
        setStateMachine(new QwtPickerClickPointMachine());
        d_graph->plotWidget()->canvas()->setCursor(QCursor(QPixmap(":/vizor.xpm"), -1, -1));
    }

    if (status_target)
        connect(this, SIGNAL(statusText(const QString &)), status_target, status_slot);
    switch (d_mode) {
    case Display:
        emit statusText(tr("Click on plot or move cursor to display coordinates!"));
        break;
    case Move:
        emit statusText(tr("Please, click on plot and move cursor!"));
        break;
    case Remove:
        emit statusText(tr("Select point and double click to remove it!"));
        break;
    }
}

DataPickerTool::~DataPickerTool()
{
    d_selection_marker.detach();
    if (d_graph && d_graph->plotWidget()) {
        d_graph->plotWidget()->canvas()->unsetCursor();
        d_graph->plotWidget()->replot();
    }
}

void DataPickerTool::append(const QPoint &pos)
{
    d_press_pos = pos;
    d_wants_to_move = false;
    int dist, point_index;
    const int curve = d_graph->plotWidget()->closestCurve(pos.x(), pos.y(), dist, point_index);
    if (curve <= 0 || dist >= 10) { // 10 pixels tolerance
        setSelection(NULL, 0);
        return;
    }
    setSelection((QwtPlotCurve *)d_graph->plotWidget()->curve(curve), point_index);
    if (!d_selected_curve)
        return;

    QwtPlotPicker::append(transform(QPointF(curveX(d_selected_curve, d_selected_point),
                                                   curveY(d_selected_curve, d_selected_point))));
}

void DataPickerTool::setSelection(QwtPlotCurve *curve, int point_index)
{
    if (curve == d_selected_curve && point_index == d_selected_point)
        return;

    d_selected_curve = curve;
    d_selected_point = point_index;

    if (!d_selected_curve) {
        d_selection_marker.detach();
        d_graph->plotWidget()->replot();
        return;
    }

    setAxes(d_selected_curve->xAxis(), d_selected_curve->yAxis());

    d_move_target_pos = QPoint(plot()->transform(xAxis(), curveX(d_selected_curve, d_selected_point)),
                               plot()->transform(yAxis(), curveY(d_selected_curve, d_selected_point)));

    if (((PlotCurve *)d_selected_curve)->type() == Graph::Function) {
        emit statusText(QString("%1[%2]: x=%3; y=%4")
                                .arg(d_selected_curve->title().text())
                                .arg(d_selected_point + 1)
                                .arg(QLocale().toString(curveX(d_selected_curve, d_selected_point), 'G',
                                                        d_app->d_decimal_digits))
                                .arg(QLocale().toString(curveY(d_selected_curve, d_selected_point), 'G',
                                                        d_app->d_decimal_digits)));
    } else {
        int row = ((DataCurve *)d_selected_curve)->tableRow(d_selected_point);

        Table *t = ((DataCurve *)d_selected_curve)->table();
        int xCol = t->colIndex(((DataCurve *)d_selected_curve)->xColumnName());
        int yCol = t->colIndex(d_selected_curve->title().text());

        emit statusText(QString("%1[%2]: x=%3; y=%4")
                                .arg(d_selected_curve->title().text())
                                .arg(row + 1)
                                .arg(t->text(row, xCol))
                                .arg(t->text(row, yCol)));
    }

    QPointF selected_point_value(curveX(d_selected_curve, d_selected_point),
                                        curveY(d_selected_curve, d_selected_point));
    d_selection_marker.setValue(selected_point_value);
    if (d_selection_marker.plot() == NULL)
        d_selection_marker.attach(d_graph->plotWidget());
    d_graph->plotWidget()->replot();
}

bool DataPickerTool::eventFilter(QObject *obj, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonDblClick:
        switch (d_mode) {
        case Remove:
            removePoint();
            return true;
        default:
            if (d_selected_curve)
                emit selected(d_selected_curve, d_selected_point);
            return true;
        }
    case QEvent::MouseMove:
        if (((QMouseEvent *)event)->modifiers() == Qt::ControlModifier)
            d_move_mode = Vertical;
        else if (((QMouseEvent *)event)->modifiers() == Qt::AltModifier)
            d_move_mode = Horizontal;
        else
            d_move_mode = Free;
        break;

    case QEvent::ShortcutOverride: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (((ke->key() == Qt::Key_Delete || ke->key() == Qt::Key_Backspace)
             && d_mode == Remove && d_selected_curve)
            || (ke->key() == Qt::Key_Escape && d_graph && d_graph->activeTool())) {
            event->accept();
            return true;
        }
        break;
    }

    case QEvent::KeyPress:
        if (keyEventFilter((QKeyEvent *)event))
            return true;
        break;
    default:
        break;
    }
    return QwtPlotPicker::eventFilter(obj, event);
}

bool DataPickerTool::keyEventFilter(QKeyEvent *ke)
{
    const int delta = 5;
    switch (ke->key()) {
    case Qt::Key_Escape:
        if (d_graph && d_graph->activeTool()) {
            QPointer<Graph> g(d_graph);
            QTimer::singleShot(0, d_graph, [g]() {
                if (g)
                    g->cancelActiveTool();
            });
            return true;
        }
        return false;

    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (d_mode == Remove && d_selected_curve) {
            removePoint();
            return true;
        }
        break;

    case Qt::Key_Enter:
    case Qt::Key_Return:
        if (d_selected_curve)
            emit selected(d_selected_curve, d_selected_point);
        return true;

    case Qt::Key_Up:
        if (d_mode == Move && d_selected_curve && (ke->modifiers() & Qt::ShiftModifier)) {
            moveBy(0, -((ke->modifiers() & Qt::ControlModifier) ? 1 : delta));
            return true;
        }
        if (d_graph && d_selected_curve) {
            int n_curves = d_graph->curves();
            int start = d_graph->curveIndex(d_selected_curve) + 1;
            QwtPlotCurve *c;
            for (int i = start; i < start + n_curves; ++i)
                if ((c = d_graph->curve(i % n_curves)) && c->dataSize() > 0) {
                    setSelection(c, qMin(int(c->dataSize()) - 1, d_selected_point));
                    break;
                }
            d_graph->plotWidget()->replot();
        }
        return true;

    case Qt::Key_Down:
        if (d_mode == Move && d_selected_curve && (ke->modifiers() & Qt::ShiftModifier)) {
            moveBy(0, (ke->modifiers() & Qt::ControlModifier) ? 1 : delta);
            return true;
        }
        if (d_graph && d_selected_curve) {
            int n_curves = d_graph->curves();
            int start = d_graph->curveIndex(d_selected_curve) + n_curves - 1;
            QwtPlotCurve *c;
            for (int i = start; i > start - n_curves; --i)
                if ((c = d_graph->curve(i % n_curves)) && c->dataSize() > 0) {
                    setSelection(c, qMin(int(c->dataSize()) - 1, d_selected_point));
                    break;
                }
            d_graph->plotWidget()->replot();
        }
        return true;

    case Qt::Key_Right:
    case Qt::Key_Plus:
        if (ke->key() == Qt::Key_Right && d_mode == Move && d_selected_curve
            && (ke->modifiers() & Qt::ShiftModifier)) {
            moveBy((ke->modifiers() & Qt::ControlModifier) ? 1 : delta, 0);
            return true;
        }
        if (d_graph) {
            if (d_selected_curve && d_selected_curve->dataSize() > 0) {
                int n_points = int(d_selected_curve->dataSize());
                setSelection(d_selected_curve, (d_selected_point + 1) % n_points);
                d_graph->plotWidget()->replot();
            } else if (QwtPlotCurve *c = d_graph->curve(0); c && c->dataSize() > 0)
                setSelection(c, 0);
        }
        return true;

    case Qt::Key_Left:
    case Qt::Key_Minus:
        if (ke->key() == Qt::Key_Left && d_mode == Move && d_selected_curve
            && (ke->modifiers() & Qt::ShiftModifier)) {
            moveBy(-((ke->modifiers() & Qt::ControlModifier) ? 1 : delta), 0);
            return true;
        }
        if (d_graph) {
            if (d_selected_curve && d_selected_curve->dataSize() > 0) {
                int n_points = int(d_selected_curve->dataSize());
                setSelection(d_selected_curve, (d_selected_point - 1 + n_points) % n_points);
                d_graph->plotWidget()->replot();
            } else if (d_graph->curves() > 0) {
                if (QwtPlotCurve *c = d_graph->curve(d_graph->curves() - 1); c && c->dataSize() > 0)
                    setSelection(c, 0);
            }
        }
        return true;

    // The following keys represent a direction, they are
    // organized on the keyboard.
    case Qt::Key_1:
        if (d_mode == Move) {
            moveBy(-delta, delta);
            return true;
        }
        break;
    case Qt::Key_2:
        if (d_mode == Move) {
            moveBy(0, delta);
            return true;
        }
        break;
    case Qt::Key_3:
        if (d_mode == Move) {
            moveBy(delta, delta);
            return true;
        }
        break;
    case Qt::Key_4:
        if (d_mode == Move) {
            moveBy(-delta, 0);
            return true;
        }
        break;
    case Qt::Key_6:
        if (d_mode == Move) {
            moveBy(delta, 0);
            return true;
        }
        break;
    case Qt::Key_7:
        if (d_mode == Move) {
            moveBy(-delta, -delta);
            return true;
        }
        break;
    case Qt::Key_8:
        if (d_mode == Move) {
            moveBy(0, -delta);
            return true;
        }
        break;
    case Qt::Key_9:
        if (d_mode == Move) {
            moveBy(delta, -delta);
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

void DataPickerTool::removePoint()
{
    if (!d_selected_curve)
        return;
    if (((PlotCurve *)d_selected_curve)->type() == Graph::Function) {
        QTimer::singleShot(0, this, &DataPickerTool::askForTable);
        return;
    }

    Table *t = ((DataCurve *)d_selected_curve)->table();
    if (!t)
        return;

    int col = t->colIndex(d_selected_curve->title().text());
    if (col < 0 || ((DataCurve *)d_selected_curve)->tableRow(d_selected_point) < 0) {
        QMessageBox::warning(const_cast<Graph *>(d_graph), tr("Warning"),
                             tr("The points of this kind of curve are calculated, they are not cells of the "
                                "table."));
        return;
    }
    if (t->columnType(col) == SciDAVis::ColumnMode::Numeric) {
        const int row = ((DataCurve *)d_selected_curve)->tableRow(d_selected_point);
        if (t->d_future_table)
            t->d_future_table->beginMacro(tr("%1: remove data point").arg(t->name()));
        t->column(col)->setValueAt(row, 0.0);
        t->column(col)->setInvalid(row, true);
        if (t->d_future_table)
            t->d_future_table->endMacro();
    } else {
        QMessageBox::warning(const_cast<Graph *>(d_graph), tr("Warning"),
                             tr("This operation cannot be performed on curves plotted from columns "
                                "having a non-numerical format."));
    }

    d_selection_marker.detach();
    d_graph->plotWidget()->replot();
    d_graph->setFocus();
    d_selected_curve = NULL;
}

void DataPickerTool::askForTable()
{
    if (!d_graph || !d_selected_curve
        || ((PlotCurve *)d_selected_curve)->type() != Graph::Function)
        return;
    QMessageBox box(QMessageBox::Question, tr("Points of a function"),
                    (d_mode == Remove
                             ? tr("The points of a function are calculated from its formula, they "
                                  "cannot be removed one by one.")
                             : tr("The points of a function are calculated from its formula, they "
                                  "cannot be moved one by one."))
                            + "\n\n"
                            + tr("Replace the function by a curve of a table? The curve keeps its "
                                 "place and look, and its points can be changed. Undo brings the "
                                 "function back."),
                    QMessageBox::NoButton, d_graph);
    QPushButton *replace = box.addButton(tr("Make a Table"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(replace);
    QPointer<DataPickerTool> self(this);
    box.exec();
    if (!self || !d_graph || !d_selected_curve || box.clickedButton() != replace)
        return;

    const int index = d_graph->curveIndex(d_selected_curve);
    int point = 0; // the cells that are not numbers are no points of the new curve
    for (int i = 0; i < d_selected_point; ++i)
        point += std::isfinite(curveX(d_selected_curve, i)) && std::isfinite(curveY(d_selected_curve, i));
    const bool done = d_app->functionToTable(d_graph, index);
    if (!self)
        return;
    d_selected_curve = NULL; // the function is deleted
    if (!done)
        return;
    setSelection(d_graph->curve(index), point);
    if (d_mode == Remove)
        removePoint();
}

void DataPickerTool::move(const QPoint &point)
{
    if (d_mode == Move && d_selected_curve
        && ((PlotCurve *)d_selected_curve)->type() == Graph::Function
        && (point - d_press_pos).manhattanLength() >= QApplication::startDragDistance())
        d_wants_to_move = true; // the question comes when the button is released
    if (d_mode == Move && d_selected_curve
        && ((PlotCurve *)d_selected_curve)->type() != Graph::Function) {
        switch (d_move_mode) {
        case Free:
            d_move_target_pos = point;
            break;
        case Vertical:
            d_move_target_pos.setY(point.y());
            break;
        case Horizontal:
            d_move_target_pos.setX(point.x());
            break;
        }
        double new_x_val = d_graph->plotWidget()->invTransform(d_selected_curve->xAxis(),
                                                               d_move_target_pos.x());
        double new_y_val = d_graph->plotWidget()->invTransform(d_selected_curve->yAxis(),
                                                               d_move_target_pos.y());
        d_selection_marker.setValue(new_x_val, new_y_val);
        if (d_selection_marker.plot() == NULL)
            d_selection_marker.attach(d_graph->plotWidget());
        d_graph->replot();

        int row = ((DataCurve *)d_selected_curve)->tableRow(d_selected_point);
        emit statusText(QString("%1[%2]: x=%3; y=%4")
                                .arg(d_selected_curve->title().text())
                                .arg(row + 1)
                                .arg(QLocale().toString(new_x_val, 'G', d_app->d_decimal_digits))
                                .arg(QLocale().toString(new_y_val, 'G', d_app->d_decimal_digits)));
    }

    QwtPlotPicker::move(d_move_target_pos);
}

bool DataPickerTool::end(bool ok)
{
    if (d_mode == Move && d_selected_curve) {
        if (((PlotCurve *)d_selected_curve)->type() == Graph::Function) {
            if (d_wants_to_move)
                QTimer::singleShot(0, this, &DataPickerTool::askForTable);
            d_wants_to_move = false;
            return QwtPlotPicker::end(ok);
        }
        Table *t = ((DataCurve *)d_selected_curve)->table();
        if (!t)
            return QwtPlotPicker::end(ok);
        double new_x_val = d_graph->plotWidget()->invTransform(d_selected_curve->xAxis(),
                                                               d_move_target_pos.x());
        double new_y_val = d_graph->plotWidget()->invTransform(d_selected_curve->yAxis(),
                                                               d_move_target_pos.y());
        int row = ((DataCurve *)d_selected_curve)->tableRow(d_selected_point);
        int xcol = t->colIndex(((DataCurve *)d_selected_curve)->xColumnName());
        int ycol = t->colIndex(d_selected_curve->title().text());
        if (xcol < 0 || ycol < 0 || row < 0) // histograms, pies and boxes
            QMessageBox::warning(d_graph, tr("Warning"),
                                 tr("The points of this kind of curve are calculated, they are not cells of the "
                                "table."));
        else if (t->columnType(xcol) == SciDAVis::ColumnMode::Numeric
            && t->columnType(ycol) == SciDAVis::ColumnMode::Numeric) {
            if (t->d_future_table)
                t->d_future_table->beginMacro(tr("%1: move data point").arg(t->name()));
            t->column(xcol)->setValueAt(row, new_x_val);
            t->column(ycol)->setValueAt(row, new_y_val);
            if (t->d_future_table)
                t->d_future_table->endMacro();
            d_app->updateCurves(t, d_selected_curve->title().text());
            d_app->modifiedProject();
        } else
            QMessageBox::warning(d_graph, tr("Warning"),
                                 tr("This operation cannot be performed on curves plotted from "
                                    "columns having a non-numerical format."));
    }
    return QwtPlotPicker::end(ok);
}

void DataPickerTool::moveBy(int dx, int dy)
{
    if (!d_selected_curve)
        return;
    const MoveMode saved = d_move_mode;
    d_move_mode = Free;
    move(d_move_target_pos + QPoint(dx, dy));
    d_wants_to_move = true;
    end(true);
    d_move_mode = saved;
}

QwtText DataPickerTool::trackerTextF(const QPointF &point) const
{
    return plot()->axisScaleDraw(xAxis())->label(point.x()).text() + ", "
            + plot()->axisScaleDraw(yAxis())->label(point.y()).text();
}

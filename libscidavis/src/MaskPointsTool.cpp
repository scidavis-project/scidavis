/***************************************************************************
    File                 : MaskPointsTool.cpp
    Project              : SciDAVis
    Description          : Interactive brush/rectangle tool for masking and
                           unmasking curve points directly on a Graph.
 ***************************************************************************/
#include "MaskPointsTool.h"
#include "ApplicationWindow.h"
#include "Graph.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "Table.h"
#include "core/column/Column.h"

#include <QApplication>
#include <QDateTime>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <cmath>
#include <qwt_picker_machine.h>
#include <qwt_scale_map.h>

namespace {

bool extractColumnDouble(Column *col, int row, double &out)
{
    if (!col || row < 0 || row >= col->rowCount() || col->isInvalid(row))
        return false;
    switch (col->columnMode()) {
    case SciDAVis::ColumnMode::Text:
        out = static_cast<double>(row + 1);
        return true;
    case SciDAVis::ColumnMode::DateTime: {
        const QDateTime dt = col->dateTimeAt(row);
        if (!dt.isValid())
            return false;
        out = dt.toMSecsSinceEpoch() / 86400000.0 + 2440587.5;
        return true;
    }
    default:
        out = col->valueAt(row);
        return std::isfinite(out);
    }
}

bool isMaskableCurve(const PlotCurve *pc)
{
    if (!pc)
        return false;
    const int t = pc->type();
    return t != Graph::Function && t != Graph::Pie && t != Graph::Box && t != Graph::Histogram
            && t != Graph::ErrorBars && t != Graph::VectXYXY && t != Graph::VectXYAM;
}

} // namespace

MaskedPointsOverlay::MaskedPointsOverlay(Graph *graph) : d_graph(graph)
{
    setZ(25);
}

void MaskedPointsOverlay::draw(QPainter *painter, const QwtScaleMap &, const QwtScaleMap &,
                               const QRectF &canvasRect) const
{
    if (!d_graph || !d_graph->plotWidget())
        return;
    Plot *plot = d_graph->plotWidget();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPen crossPen(QColor(210, 35, 35, 210), 1.6);
    QPen ringPen(QColor(210, 35, 35, 130), 1.0);
    QBrush ringBrush(QColor(255, 220, 220, 90));

    for (int i = 0; i < d_graph->curves(); ++i) {
        QwtPlotItem *item = d_graph->plotItem(i);
        if (!item || !item->isVisible() || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        auto *dc = dynamic_cast<DataCurve *>(item);
        if (!dc || !isMaskableCurve(dc) || !dc->table())
            continue;
        Table *tbl = dc->table();
        Column *xCol = tbl->column(dc->xColumnName());
        Column *yCol = tbl->column(dc->title().text());
        if (!xCol || !yCol)
            continue;
        if (dc->type() == Graph::HorizontalBars)
            std::swap(xCol, yCol);

        const int startRow = qMax(0, dc->startRow());
        int endRow = dc->endRow();
        if (endRow < 0 || endRow >= tbl->numRows())
            endRow = tbl->numRows() - 1;
        endRow = qMin(endRow, qMin(xCol->rowCount(), yCol->rowCount()) - 1);

        const QwtScaleMap xMap = plot->canvasMap(dc->xAxis());
        const QwtScaleMap yMap = plot->canvasMap(dc->yAxis());
        const double yOff = dc->yOffset();

        for (int r = startRow; r <= endRow; ++r) {
            if (!xCol->isMasked(r) && !yCol->isMasked(r))
                continue;
            double xv = 0.0, yv = 0.0;
            if (!extractColumnDouble(xCol, r, xv) || !extractColumnDouble(yCol, r, yv))
                continue;
            yv += yOff;
            const double px = xMap.transform(xv);
            const double py = yMap.transform(yv);
            if (!std::isfinite(px) || !std::isfinite(py) || !canvasRect.contains(px, py))
                continue;
            painter->setPen(ringPen);
            painter->setBrush(ringBrush);
            painter->drawEllipse(QPointF(px, py), 5.0, 5.0);
            painter->setPen(crossPen);
            painter->drawLine(QPointF(px - 3.5, py - 3.5), QPointF(px + 3.5, py + 3.5));
            painter->drawLine(QPointF(px - 3.5, py + 3.5), QPointF(px + 3.5, py - 3.5));
        }
    }
    painter->restore();
}

MaskPointsTool::MaskPointsTool(Graph *graph, ApplicationWindow *app, const QObject *status_target,
                               const char *status_slot)
    : QwtPlotPicker(QwtPlot::xBottom, QwtPlot::yLeft, QwtPicker::RectRubberBand,
                    QwtPicker::AlwaysOff, graph->plotWidget()->canvas()),
      PlotToolInterface(graph),
      d_app(app),
      d_overlay(new MaskedPointsOverlay(graph))
{
    setStateMachine(new QwtPickerDragRectMachine());
    updatePenForModifiers(QApplication::keyboardModifiers());
    d_overlay->attach(graph->plotWidget());
    graph->plotWidget()->canvas()->setCursor(Qt::CrossCursor);
    graph->plotWidget()->canvas()->setFocus();
    graph->plotWidget()->replot();

    if (status_target && status_slot && status_slot[0])
        connect(this, SIGNAL(statusText(const QString &)), status_target, status_slot);
    emit statusText(tr("Drag a rectangle to mask points (Shift+drag to unmask, Esc to finish)."));
}

MaskPointsTool::~MaskPointsTool()
{
    if (d_overlay) {
        d_overlay->detach();
        delete d_overlay;
        d_overlay = nullptr;
    }
    if (d_graph && d_graph->plotWidget()) {
        d_graph->plotWidget()->canvas()->unsetCursor();
        d_graph->plotWidget()->replot();
    }
}

void MaskPointsTool::updatePenForModifiers(Qt::KeyboardModifiers mods)
{
    if (mods & Qt::ShiftModifier)
        setRubberBandPen(QPen(QColor(30, 150, 60), 1.5, Qt::DashLine));
    else
        setRubberBandPen(QPen(QColor(210, 40, 40), 1.5, Qt::DashLine));
}

bool MaskPointsTool::eventFilter(QObject *obj, QEvent *event)
{
    switch (event->type()) {
    case QEvent::ShortcutOverride: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape && d_graph && d_graph->activeTool()) {
            event->accept();
            return true;
        }
        break;
    }
    case QEvent::KeyPress: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape && d_graph && d_graph->activeTool()) {
            QPointer<Graph> g(d_graph);
            QTimer::singleShot(0, d_graph, [g]() {
                if (g)
                    g->cancelActiveTool();
            });
            return true;
        }
        if (ke->key() == Qt::Key_Shift) {
            d_shift_held = true;
            updatePenForModifiers(ke->modifiers() | Qt::ShiftModifier);
        }
        break;
    }
    case QEvent::KeyRelease: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Shift) {
            d_shift_held = false;
            updatePenForModifiers(ke->modifiers() & ~Qt::ShiftModifier);
        }
        break;
    }
    case QEvent::MouseButtonPress: {
        auto *me = static_cast<QMouseEvent *>(event);
        d_shift_held = (me->modifiers() & Qt::ShiftModifier) != 0;
        updatePenForModifiers(me->modifiers());
        break;
    }
    case QEvent::MouseButtonRelease: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->modifiers() & Qt::ShiftModifier)
            d_shift_held = true;
        break;
    }
    default:
        break;
    }
    return QwtPlotPicker::eventFilter(obj, event);
}

bool MaskPointsTool::mouseMatch(const MousePattern &pattern, const QMouseEvent *event) const
{
    if (event && pattern.button == Qt::LeftButton && pattern.modifiers == Qt::NoModifier) {
        const Qt::KeyboardModifiers m = event->modifiers() & ~Qt::KeypadModifier;
        return event->button() == Qt::LeftButton
                && (m == Qt::NoModifier || m == Qt::ShiftModifier);
    }
    return QwtPlotPicker::mouseMatch(pattern, event);
}

bool MaskPointsTool::end(bool ok)
{
    const QPolygon pa = selection();
    const bool accepted = QwtPlotPicker::end(ok);
    if (!ok || pa.isEmpty() || !d_graph)
        return accepted;

    const bool unmask = d_shift_held || ((QApplication::keyboardModifiers() & Qt::ShiftModifier) != 0);
    QRect rect = (pa.size() >= 2) ? QRect(pa.first(), pa.last()).normalized()
                                  : QRect(pa.first(), pa.first());
    const bool singleClick = (rect.width() < 5 && rect.height() < 5);
    if (singleClick) {
        const QPoint c = pa.first();
        rect = QRect(c.x() - 8, c.y() - 8, 16, 16);
    }

    const int changed = d_graph->maskPointsInCanvasRect(rect, unmask, singleClick);
    if (changed > 0) {
        if (d_app)
            d_app->modifiedProject();
        if (unmask)
            emit statusText(
                    tr("Unmasked %1 point(s) (Shift+drag to unmask more, Ctrl+Z to undo).")
                            .arg(changed));
        else
            emit statusText(
                    tr("Masked %1 point(s) (Shift+drag to unmask, Ctrl+Z to undo).")
                            .arg(changed));
    } else {
        emit statusText(unmask
                                ? tr("No masked points in selection.")
                                : tr("No data points in selection (Shift+drag to unmask)."));
    }
    return accepted;
}

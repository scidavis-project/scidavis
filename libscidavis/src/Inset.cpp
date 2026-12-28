/***************************************************************************
    File                 : Inset.cpp
    Description          : A small layer that shows a part of another layer enlarged
 ***************************************************************************/
#include "Inset.h"
#include "Graph.h"
#include "Plot.h"

#include <QPainter>
#include <qwt_picker_machine.h>
#include <qwt_plot_canvas.h>
#include <qwt_scale_div.h>
#include <qwt_scale_map.h>
#include <qwt_scale_widget.h>

InsetFrame::InsetFrame(Graph *inset) : d_inset(inset)
{
    setZ(30); // above the curves
    for (int axis : { QwtPlot::xBottom, QwtPlot::yLeft })
        connect(inset->plotWidget()->axisWidget(axis), SIGNAL(scaleDivChanged()), this, SLOT(follow()));
}

void InsetFrame::follow()
{
    if (plot())
        plot()->replot();
}

void InsetFrame::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                      const QRectF &) const
{
    const QwtScaleDiv x = d_inset->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
    const QwtScaleDiv y = d_inset->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
    const QRectF frame = QRectF(QPointF(xMap.transform(x.lowerBound()), yMap.transform(y.lowerBound())),
                                QPointF(xMap.transform(x.upperBound()), yMap.transform(y.upperBound())))
                                 .normalized();
    if (!qIsFinite(frame.width()) || !qIsFinite(frame.height()))
        return;
    painter->setPen(QPen(QColor(0x50, 0x50, 0x50), 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(frame);
}

InsetTool::InsetTool(Graph *graph)
    : QwtPlotPicker(QwtPlot::xBottom, QwtPlot::yLeft, QwtPicker::RectRubberBand, QwtPicker::AlwaysOff,
                    graph->plotWidget()->canvas()),
      PlotToolInterface(graph)
{
    setStateMachine(new QwtPickerDragRectMachine());
    setRubberBandPen(QPen(Qt::red, 1));
    graph->plotWidget()->canvas()->setCursor(Qt::CrossCursor);
    connect(this, SIGNAL(selected(const QRectF &)), this, SIGNAL(framed(const QRectF &)));
}

InsetTool::~InsetTool()
{
    d_graph->plotWidget()->canvas()->unsetCursor();
}

bool InsetTool::accept(QPolygon &selection) const
{
    if (selection.count() < 2)
        return false;
    const QRect r = QRect(selection.first(), selection.last()).normalized();
    if (r.width() < 5 || r.height() < 5)
        return false;
    selection = QPolygon({ r.topLeft(), r.bottomRight() });
    return true;
}

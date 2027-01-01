/***************************************************************************
    File                 : Graph.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Graph widget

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

#include "SvgIcon.h"
#include <QVarLengthArray>

#include "SavedFont.h"
#include "Graph.h"
#include "TypedNumber.h"
#include "GraphUndo.h"
#include "HtmlExport.h"
#include "PolarTernary.h"
#include "ReferenceItem.h"
#include "ApplicationWindow.h"
#include "MyParser.h"
#include "Grid.h"
#include "CanvasPicker.h"
#include "Inset.h"
#include "QwtErrorPlotCurve.h"
#include "Legend.h"
#include "ArrowMarker.h"
#include "ScalePicker.h"
#include "TitlePicker.h"
#include "QwtPieCurve.h"
#include "ImageMarker.h"
#include "QwtBarCurve.h"
#include "BoxCurve.h"
#include "QwtHistogram.h"
#include "VectorCurve.h"
#include "ScaleDraw.h"
#include "ColorButton.h"
#include "PatternBox.h"
#include "SymbolBox.h"
#include "FunctionCurve.h"
#include "Spectrogram.h"
#include "SelectionMoveResizer.h"
#include "RangeSelectorTool.h"
#include "PlotCurve.h"
#include "ApplicationWindow.h"
#include "core/column/Column.h"
#include "MultiLayer.h"

#include <QApplication>
#include <QBitmap>
#include <QClipboard>
#include <QCursor>
#include <QImage>
#include <QMessageBox>
#include <QPixmap>
#include <QPainter>
#include <QMenu>
#include <QTextStream>
#include <QLocale>
#include "PrinterChoice.h"
#include <QImageWriter>
#include <QFileInfo>
#include <QRegularExpression>
#include "RegexUtil.h"

#include <QSvgGenerator>

#include <qwt_painter.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_plot_zoomer.h>
#include <qwt_scale_widget.h>
#include <qwt_scale_engine.h>
#include <qwt_text.h>
#include <qwt_text_label.h>
#include <qwt_color_map.h>

#include <stdexcept>

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>
using namespace std;

namespace {
//! Origin-style selection markers drawn over the currently highlighted curve.
class CurveHighlightItem : public QwtPlotItem
{
public:
    CurveHighlightItem(Plot *plot, long *key) : d_plot(plot), d_key(key)
    {
        setZ(1000.0);
        setItemAttribute(QwtPlotItem::Legend, false);
        setItemAttribute(QwtPlotItem::AutoScale, false);
        setVisible(false);
    }

    int rtti() const override { return QwtPlotItem::Rtti_PlotUserItem + 42; }

    void draw(QPainter *painter, const QwtScaleMap &, const QwtScaleMap &,
              const QRectF &canvasRect) const override
    {
        if (!d_plot || !d_key || *d_key < 0)
            return;
        QwtPlotCurve *c = d_plot->curve(*d_key);
        if (!c || !c->isVisible())
            return;
        const int n = static_cast<int>(c->dataSize());
        if (n <= 0)
            return;

        const QwtScaleMap xMap = d_plot->canvasMap(c->xAxis());
        const QwtScaleMap yMap = d_plot->canvasMap(c->yAxis());

        QVector<QPointF> visible;
        const int maxScan = 4096;
        const int scanStep = qMax(1, n / maxScan);
        visible.reserve(qMin(n, maxScan));
        for (int i = 0; i < n; i += scanStep) {
            const QPointF s = c->sample(i);
            if (!std::isfinite(s.x()) || !std::isfinite(s.y()))
                continue;
            const QPointF pt(xMap.transform(s.x()), yMap.transform(s.y()));
            if (canvasRect.contains(pt))
                visible.append(pt);
        }
        if (n > 1 && (n - 1) % scanStep != 0) {
            const QPointF s = c->sample(n - 1);
            if (std::isfinite(s.x()) && std::isfinite(s.y())) {
                const QPointF pt(xMap.transform(s.x()), yMap.transform(s.y()));
                if (canvasRect.contains(pt))
                    visible.append(pt);
            }
        }
        if (visible.isEmpty())
            return;

        const int showAllLimit = 64;
        QVector<QPointF> picks;
        if (visible.size() <= showAllLimit) {
            picks = visible;
        } else {
            const int stride = qMax(2, (visible.size() + 24) / 25);
            picks.reserve(visible.size() / stride + 1);
            for (int i = 0; i < visible.size(); i += stride)
                picks.append(visible.at(i));
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);
        const QColor accent(30, 136, 229);
        const QPen outerPen(accent, 1.5);
        const QPen innerPen(Qt::white, 1.0);
        const QBrush fillBrush(QColor(30, 136, 229, 70));
        for (const QPointF &pt : picks) {
            const QRectF r(qRound(pt.x()) - 4.0, qRound(pt.y()) - 4.0, 8.0, 8.0);
            painter->fillRect(r, fillBrush);
            painter->setPen(outerPen);
            painter->drawRect(r);
            painter->setPen(innerPen);
            painter->drawRect(r.adjusted(1.5, 1.5, -1.5, -1.5));
        }
        painter->restore();
    }

private:
    Plot *d_plot;
    long *d_key;
};
} // namespace

Graph::Graph(QWidget *parent, QString name, Qt::WindowFlags f) : QWidget(parent, f)
{
    if (name.isEmpty())
        setObjectName("graph");
    else
        setObjectName(name);

    n_curves = 0;
    d_active_tool = NULL;
    widthLine = 1;
    selectedMarker = -1;
    drawTextOn = false;
    drawLineOn = false;
    drawArrowOn = false;
    ignoreResize = true;
    drawAxesBackbone = true;
    m_autoscale = true;
    autoScaleFonts = false;
    hidden_size = QSize();
    d_antialiasing = true;
    d_scale_on_print = true;
    d_print_cropmarks = false;

    defaultArrowLineWidth = 1;
    defaultArrowColor = QColor(Qt::black);
    defaultArrowLineStyle = Qt::SolidLine;
    defaultArrowHeadLength = 4;
    defaultArrowHeadAngle = 45;
    defaultArrowHeadFill = true;

    defaultMarkerFont = QFont();
    defaultMarkerFrame = 1;
    defaultTextMarkerColor = QColor(Qt::black);
    defaultTextMarkerBackground = QColor(Qt::white);

    d_user_step = QVector<double>(QwtPlot::axisCnt);
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        axisType << AxisType::Numeric;
        axesFormatInfo << QString();
        axesFormulas << QString();
        d_user_step[i] = 0.0;
    }

    d_plot = new Plot(this);
    d_highlight_item = new CurveHighlightItem(d_plot, &d_highlighted_curve_key);
    d_highlight_item->attach(d_plot);
    cp = new CanvasPicker(this);

    titlePicker = new TitlePicker(d_plot);
    scalePicker = new ScalePicker(d_plot);

    d_zoomer[0] = new QwtPlotZoomer(QwtPlot::xBottom, QwtPlot::yLeft, d_plot->canvas());
    d_zoomer[0]->setTrackerMode(QwtPicker::AlwaysOff);
    d_zoomer[0]->setRubberBandPen(QPen(Qt::black));
    d_zoomer[1] = new QwtPlotZoomer(QwtPlot::xTop, QwtPlot::yRight, d_plot->canvas());
    d_zoomer[1]->setTrackerMode(QwtPicker::AlwaysOff);
    zoom(false);

    setGeometry(0, 0, 500, 400);
    setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(d_plot);
    setMouseTracking(true);

    legendMarkerID = -1; // no legend for an empty graph
    d_texts = QVector<int>();
    c_type = QVector<int>();
    c_keys = QVector<int>();

    connect(cp, SIGNAL(selectPlot()), this, SLOT(activateGraph()));
    connect(cp, SIGNAL(drawTextOff()), this, SIGNAL(drawTextOff()));
    connect(cp, SIGNAL(viewImageDialog()), this, SIGNAL(viewImageDialog()));
    connect(cp, SIGNAL(viewTextDialog()), this, SIGNAL(viewTextDialog()));
    connect(cp, SIGNAL(viewLineDialog()), this, SIGNAL(viewLineDialog()));
    connect(cp, SIGNAL(showPlotDialog(int)), this, SIGNAL(showPlotDialog(int)));
    connect(cp, SIGNAL(showMarkerPopupMenu()), this, SIGNAL(showMarkerPopupMenu()));
    connect(cp, SIGNAL(modified()), this, SIGNAL(modifiedGraph()));

    connect(titlePicker, SIGNAL(showTitleMenu()), this, SLOT(showTitleContextMenu()));
    connect(titlePicker, SIGNAL(doubleClicked()), this, SIGNAL(viewTitleDialog()));
    connect(titlePicker, SIGNAL(removeTitle()), this, SLOT(removeTitle()));
    connect(titlePicker, SIGNAL(clicked()), this, SLOT(selectTitle()));

    connect(scalePicker, SIGNAL(clicked()), this, SLOT(activateGraph()));
    connect(scalePicker, SIGNAL(clicked()), this, SLOT(deselectMarker()));
    connect(scalePicker, SIGNAL(axisDblClicked(int)), this, SIGNAL(axisDblClicked(int)));
    connect(scalePicker, SIGNAL(axisTitleRightClicked(int)), this, SLOT(showAxisTitleMenu(int)));
    connect(scalePicker, SIGNAL(axisRightClicked(int)), this, SLOT(showAxisContextMenu(int)));
    connect(scalePicker, SIGNAL(xAxisTitleDblClicked()), this, SIGNAL(xAxisTitleDblClicked()));
    connect(scalePicker, SIGNAL(yAxisTitleDblClicked()), this, SIGNAL(yAxisTitleDblClicked()));
    connect(scalePicker, SIGNAL(rightAxisTitleDblClicked()), this,
            SIGNAL(rightAxisTitleDblClicked()));
    connect(scalePicker, SIGNAL(topAxisTitleDblClicked()), this, SIGNAL(topAxisTitleDblClicked()));

    connect(d_zoomer[0], SIGNAL(zoomed(const QRectF &)), this,
            SLOT(zoomed(const QRectF &)));

    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        if (QwtScaleWidget *sw = d_plot->axisWidget(ax))
            connect(sw, SIGNAL(scaleDivChanged()), this, SLOT(handleScaleDivChanged()));
    }
}

void Graph::handleScaleDivChanged()
{
    QObject *s = sender();
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        if (d_plot->axisWidget(ax) == s) {
            emit axisScaleChanged(this, ax);
            break;
        }
    }
}

void Graph::notifyChanges()
{
    emit modifiedGraph();
}

void Graph::activateGraph()
{
    emit selectedGraph(this);
    setFocus();
}

void Graph::deselectMarker()
{
    selectedMarker = -1;
    if (d_markers_selector)
        delete d_markers_selector;
}

long Graph::selectedMarkerKey()
{
    return selectedMarker;
}

QwtPlotMarker *Graph::selectedMarkerPtr()
{
    return d_plot->marker(selectedMarker);
}

void Graph::setSelectedMarker(long mrk, bool add)
{
    selectedMarker = mrk;
    if (add) {
        if (d_markers_selector) {
            if (d_texts.contains(mrk))
                d_markers_selector->add((Legend *)d_plot->marker(mrk));
            else if (d_lines.contains(mrk))
                d_markers_selector->add((ArrowMarker *)d_plot->marker(mrk));
            else if (d_images.contains(mrk))
                d_markers_selector->add((ImageMarker *)d_plot->marker(mrk));
        } else {
            if (d_texts.contains(mrk))
                d_markers_selector = new SelectionMoveResizer((Legend *)d_plot->marker(mrk));
            else if (d_lines.contains(mrk))
                d_markers_selector = new SelectionMoveResizer((ArrowMarker *)d_plot->marker(mrk));
            else if (d_images.contains(mrk))
                d_markers_selector = new SelectionMoveResizer((ImageMarker *)d_plot->marker(mrk));
            else
                return;
            connect(d_markers_selector, SIGNAL(targetsChanged()), this, SIGNAL(modifiedGraph()));
        }
    } else {
        if (d_texts.contains(mrk)) {
            if (d_markers_selector) {
                if (d_markers_selector->contains((Legend *)d_plot->marker(mrk)))
                    return;
                delete d_markers_selector;
            }
            d_markers_selector = new SelectionMoveResizer((Legend *)d_plot->marker(mrk));
        } else if (d_lines.contains(mrk)) {
            if (d_markers_selector) {
                if (d_markers_selector->contains((ArrowMarker *)d_plot->marker(mrk)))
                    return;
                delete d_markers_selector;
            }
            d_markers_selector = new SelectionMoveResizer((ArrowMarker *)d_plot->marker(mrk));
        } else if (d_images.contains(mrk)) {
            if (d_markers_selector) {
                if (d_markers_selector->contains((ImageMarker *)d_plot->marker(mrk)))
                    return;
                delete d_markers_selector;
            }
            d_markers_selector = new SelectionMoveResizer((ImageMarker *)d_plot->marker(mrk));
        } else
            return;
        connect(d_markers_selector, SIGNAL(targetsChanged()), this, SIGNAL(modifiedGraph()));
    }
}

void Graph::initFonts(const QFont &scaleTitleFnt, const QFont &numbersFnt)
{
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        d_plot->setAxisFont(i, numbersFnt);
        QwtText t = d_plot->axisTitle(i);
        t.setFont(scaleTitleFnt);
        d_plot->setAxisTitle(i, t);
    }
}

void Graph::setAxisFont(int axis, const QFont &fnt)
{
    d_plot->setAxisFont(axis, fnt);
    d_plot->replot();
    emit modifiedGraph();
}

QFont Graph::axisFont(int axis)
{
    return d_plot->axisFont(axis);
}

void Graph::enableAxis(int axis, bool on)
{
    d_plot->enableAxis(axis, on);
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(axis);
    if (scale)
        scale->setMargin(0);

    scalePicker->refresh();
}

void Graph::enableAxes(const QStringList &list)
{
    int i;
    for (i = 0; i < QwtPlot::axisCnt; i++) {
        bool ok = list[i + 1].toInt();
        d_plot->enableAxis(i, ok);
    }

    for (i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale)
            scale->setMargin(0);
    }
    scalePicker->refresh();
}

void Graph::enableAxes(QVector<bool> axesOn)
{
    for (int i = 0; i < QwtPlot::axisCnt; i++)
        d_plot->enableAxis(i, axesOn[i]);

    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale)
            scale->setMargin(0);
    }
    scalePicker->refresh();
}

QVector<bool> Graph::enabledAxes()
{
    QVector<bool> axesOn(4);
    for (int i = 0; i < QwtPlot::axisCnt; i++)
        axesOn[i] = d_plot->axisEnabled(i);
    return axesOn;
}

QList<int> Graph::axesBaseline()
{
    QList<int> baselineDist;
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale)
            baselineDist << scale->margin();
        else
            baselineDist << 0;
    }
    return baselineDist;
}

void Graph::setAxesBaseline(const QList<int> &lst)
{
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale)
            scale->setMargin(lst[i]);
    }
}

void Graph::setAxesBaseline(QStringList &lst)
{
    lst.removeAll(lst.first());
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale)
            scale->setMargin((lst[i]).toInt());
    }
}

QList<Graph::AxisType> Graph::axesType()
{
    return axisType;
}

void Graph::setLabelsNumericFormat(int axis, int format, int prec, const QString &formula)
{
    axisType[axis] = AxisType::Numeric;
    axesFormulas[axis] = formula;

    ScaleDraw *sd_old = (ScaleDraw *)d_plot->axisScaleDraw(axis);
    const QwtScaleDiv div = sd_old->scaleDiv();

    if (format == Plot::Superscripts) {
        QwtSupersciptsScaleDraw *sd = new QwtSupersciptsScaleDraw(
                *static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                formula.toUtf8().constData());
        sd->setLabelFormat('s', prec);
        sd->setScaleDiv(div);
        d_plot->setAxisScaleDraw(axis, sd);
    } else {
        ScaleDraw *sd = new ScaleDraw(*static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                                      formula.toUtf8().constData());
        sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
        sd->setScaleDiv(div);

        if (format == Plot::Automatic)
            sd->setLabelFormat('g', prec);
        else if (format == Plot::Scientific)
            sd->setLabelFormat('e', prec);
        else if (format == Plot::Decimal)
            sd->setLabelFormat('f', prec);

        d_plot->setAxisScaleDraw(axis, sd);
    }
}

void Graph::setLabelsNumericFormat(int axis, const QStringList &l)
{
    QwtScaleDraw *sd = d_plot->axisScaleDraw(axis);
    if (!sd->hasComponent(QwtAbstractScaleDraw::Labels) || axisType[axis] != AxisType::Numeric)
        return;

    int format = l[2 * axis].toInt();
    int prec = l[2 * axis + 1].toInt();
    setLabelsNumericFormat(axis, format, prec, axesFormulas[axis]);
}

void Graph::setLabelsNumericFormat(const QStringList &l)
{
    for (int axis = 0; axis < 4; axis++)
        setLabelsNumericFormat(axis, l);
}

QString Graph::saveAxesLabelsType()
{
    QString s = "AxisType\t";
    for (int i = 0; i < 4; i++) {
        auto type = axisType[i];
        s += QString::number(static_cast<int>(type));
        if (type == AxisType::Time || type == AxisType::Date || type == AxisType::DateTime
            || type == AxisType::Txt || type == AxisType::ColHeader || type == AxisType::Day
            || type == AxisType::Month)
            s += ";" + axesFormatInfo[i];
        s += "\t";
    };

    return s + "\n";
}

QString Graph::saveTicksType()
{
    QList<int> ticksTypeList = d_plot->getMajorTicksType();
    QString s = "MajorTicks\t";
    int i;
    for (i = 0; i < 4; i++)
        s += QString::number(ticksTypeList[i]) + "\t";
    s += "\n";

    ticksTypeList = d_plot->getMinorTicksType();
    s += "MinorTicks\t";
    for (i = 0; i < 4; i++)
        s += QString::number(ticksTypeList[i]) + "\t";

    return s + "\n";
}

QStringList Graph::enabledTickLabels()
{
    QStringList lst;
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        const QwtScaleDraw *sd = d_plot->axisScaleDraw(axis);
        lst << QString::number(sd->hasComponent(QwtAbstractScaleDraw::Labels));
    }
    return lst;
}

QString Graph::saveEnabledTickLabels()
{
    QString s = "EnabledTickLabels\t";
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        const QwtScaleDraw *sd = d_plot->axisScaleDraw(axis);
        s += QString::number(sd->hasComponent(QwtAbstractScaleDraw::Labels)) + "\t";
    }
    return s + "\n";
}

QString Graph::saveLabelsFormat()
{
    QString s = "LabelsFormat\t";
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        s += QString::number(d_plot->axisLabelFormat(axis)) + "\t";
        s += QString::number(d_plot->axisLabelPrecision(axis)) + "\t";
    }
    return s + "\n";
}

QString Graph::saveAxesBaseline()
{
    QString s = "AxesBaseline\t";
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale)
            s += QString::number(scale->margin()) + "\t";
        else
            s += "0\t";
    }
    return s + "\n";
}

QString Graph::saveLabelsRotation()
{
    QString s = "LabelsRotation\t";
    s += QString::number(labelsRotation(QwtPlot::xBottom)) + "\t";
    s += QString::number(labelsRotation(QwtPlot::xTop)) + "\n";
    return s;
}

void Graph::setEnabledTickLabels(const QStringList &labelsOn)
{
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        QwtScaleWidget *sc = d_plot->axisWidget(axis);
        if (sc) {
            QwtScaleDraw *sd = d_plot->axisScaleDraw(axis);
            sd->enableComponent(QwtAbstractScaleDraw::Labels, labelsOn[axis] == "1");
        }
    }
}

void Graph::setMajorTicksType(const QList<int> &lst)
{
    if (d_plot->getMajorTicksType() == lst)
        return;

    for (int i = 0; i < (int)lst.count(); i++) {
        ScaleDraw *sd = (ScaleDraw *)d_plot->axisScaleDraw(i);
        if (lst[i] == ScaleDraw::None || lst[i] == ScaleDraw::In)
            sd->enableComponent(QwtAbstractScaleDraw::Ticks, false);
        else {
            sd->enableComponent(QwtAbstractScaleDraw::Ticks);
            sd->setTickLength(QwtScaleDiv::MinorTick, d_plot->minorTickLength());
            sd->setTickLength(QwtScaleDiv::MediumTick, d_plot->minorTickLength());
            sd->setTickLength(QwtScaleDiv::MajorTick, d_plot->majorTickLength());
        }
        sd->setMajorTicksStyle((ScaleDraw::TicksStyle)lst[i]);
    }
}

void Graph::setMajorTicksType(const QStringList &lst)
{
    for (int i = 0; i < (int)lst.count(); i++)
        d_plot->setMajorTicksType(i, lst[i].toInt());
}

void Graph::setMinorTicksType(const QList<int> &lst)
{
    if (d_plot->getMinorTicksType() == lst)
        return;

    for (int i = 0; i < (int)lst.count(); i++)
        d_plot->setMinorTicksType(i, lst[i]);
}

void Graph::setMinorTicksType(const QStringList &lst)
{
    for (int i = 0; i < (int)lst.count(); i++)
        d_plot->setMinorTicksType(i, lst[i].toInt());
}

int Graph::minorTickLength()
{
    return d_plot->minorTickLength();
}

int Graph::majorTickLength()
{
    return d_plot->majorTickLength();
}

void Graph::setAxisTicksLength(int axis, int majTicksType, int minTicksType, int minLength,
                               int majLength)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(axis);
    if (!scale)
        return;

    d_plot->setTickLength(minLength, majLength);

    ScaleDraw *sd = (ScaleDraw *)d_plot->axisScaleDraw(axis);
    sd->setMajorTicksStyle((ScaleDraw::TicksStyle)majTicksType);
    sd->setMinorTicksStyle((ScaleDraw::TicksStyle)minTicksType);

    if (majTicksType == ScaleDraw::None && minTicksType == ScaleDraw::None)
        sd->enableComponent(QwtAbstractScaleDraw::Ticks, false);
    else
        sd->enableComponent(QwtAbstractScaleDraw::Ticks);

    if (majTicksType == ScaleDraw::None || majTicksType == ScaleDraw::In)
        majLength = minLength;
    if (minTicksType == ScaleDraw::None || minTicksType == ScaleDraw::In)
        minLength = 0;

    sd->setTickLength(QwtScaleDiv::MinorTick, minLength);
    sd->setTickLength(QwtScaleDiv::MediumTick, minLength);
    sd->setTickLength(QwtScaleDiv::MajorTick, majLength);
}

void Graph::setTicksLength(int minLength, int majLength)
{
    QList<int> majTicksType = d_plot->getMajorTicksType();
    QList<int> minTicksType = d_plot->getMinorTicksType();

    for (int i = 0; i < 4; i++)
        setAxisTicksLength(i, majTicksType[i], minTicksType[i], minLength, majLength);
}

void Graph::changeTicksLength(int minLength, int majLength)
{
    if (d_plot->minorTickLength() == minLength && d_plot->majorTickLength() == majLength)
        return;

    setTicksLength(minLength, majLength);

    d_plot->hide();
    for (int i = 0; i < 4; i++) {
        if (d_plot->axisEnabled(i)) {
            d_plot->enableAxis(i, false);
            d_plot->enableAxis(i, true);
        }
    }
    d_plot->replot();
    d_plot->show();

    emit modifiedGraph();
}

void Graph::showAxis(int axis, AxisType type, const QString &formatInfo, Table *table, bool axisOn,
                     int majTicksType, int minTicksType, bool labelsOn, const QColor &c, int format,
                     int prec, int rotation, int baselineDist, const QString &formula,
                     const QColor &labelsColor)
{
    d_plot->enableAxis(axis, axisOn);
    if (!axisOn)
        return;

    QList<int> majTicksTypeList = d_plot->getMajorTicksType();
    QList<int> minTicksTypeList = d_plot->getMinorTicksType();

    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(axis);
    ScaleDraw *sclDraw = (ScaleDraw *)d_plot->axisScaleDraw(axis);

    if (d_plot->axisEnabled(axis) == axisOn && majTicksTypeList[axis] == majTicksType
        && minTicksTypeList[axis] == minTicksType && axesColors()[axis] == COLORNAME(c)
        && axesNumColors()[axis] == COLORNAME(labelsColor)
        && prec == d_plot->axisLabelPrecision(axis) && format == d_plot->axisLabelFormat(axis)
        && labelsRotation(axis) == rotation && axisType[axis] == type
        && axesFormatInfo[axis] == formatInfo && axesFormulas[axis] == formula
        && scale->margin() == baselineDist
        && sclDraw->hasComponent(QwtAbstractScaleDraw::Labels) == labelsOn)
        return;

    scale->setMargin(baselineDist);
    QPalette pal = scale->palette();
    if (pal.color(QPalette::Active, QPalette::WindowText) != c)
        pal.setColor(QPalette::WindowText, c);
    if (pal.color(QPalette::Active, QPalette::Text) != labelsColor)
        pal.setColor(QPalette::Text, labelsColor);
    scale->setPalette(pal);

    if (!labelsOn)
        sclDraw->enableComponent(QwtAbstractScaleDraw::Labels, false);
    else {
        switch (type) {
        case AxisType::Numeric:
            setLabelsNumericFormat(axis, format, prec, formula);
            break;
        case AxisType::Day:
            setLabelsDayFormat(axis, format);
            break;
        case AxisType::Month:
            setLabelsMonthFormat(axis, format);
            break;
        case AxisType::Time:
        case AxisType::Date:
        case AxisType::DateTime:
            setLabelsDateTimeFormat(axis, type, formatInfo);
            break;
        case AxisType::Txt:
            setLabelsTextFormat(axis, table, formatInfo);
            break;
        case AxisType::ColHeader:
            setLabelsColHeaderFormat(axis, table);
            break;
        }

        setAxisLabelRotation(axis, rotation);
    }

    sclDraw = (ScaleDraw *)d_plot->axisScaleDraw(axis);
    sclDraw->enableComponent(QwtAbstractScaleDraw::Backbone, drawAxesBackbone);

    setAxisTicksLength(axis, majTicksType, minTicksType, d_plot->minorTickLength(),
                       d_plot->majorTickLength());

    if (axisOn && (axis == QwtPlot::xTop || axis == QwtPlot::yRight))
        updateSecondaryAxis(axis); // synchronize scale divisions

    scalePicker->refresh();
    d_plot->updateLayout(); // This is necessary in order to enable/disable tick labels
    scale->repaint();
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setLabelsDayFormat(int axis, int format)
{
    axisType[axis] = AxisType::Day;
    axesFormatInfo[axis] = QString::number(format);

    ScaleDraw *sd_old = (ScaleDraw *)d_plot->axisScaleDraw(axis);
    const QwtScaleDiv div = sd_old->scaleDiv();

    WeekDayScaleDraw *sd =
            new WeekDayScaleDraw(*static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                                 (WeekDayScaleDraw::NameFormat)format);
    sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
    sd->setScaleDiv(div);
    d_plot->setAxisScaleDraw(axis, sd);
}

void Graph::setLabelsMonthFormat(int axis, int format)
{
    axisType[axis] = AxisType::Month;
    axesFormatInfo[axis] = QString::number(format);

    ScaleDraw *sd_old = (ScaleDraw *)d_plot->axisScaleDraw(axis);
    const QwtScaleDiv div = sd_old->scaleDiv();

    MonthScaleDraw *sd =
            new MonthScaleDraw(*static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                               (MonthScaleDraw::NameFormat)format);
    sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
    sd->setScaleDiv(div);
    d_plot->setAxisScaleDraw(axis, sd);
}

void Graph::setLabelsTextFormat(int axis, const Column *column, int startRow, int endRow)
{
    // TODO: The whole text labels functionality is very limited. Specifying
    // only one column for the labels will always mean that the labels
    // correspond to 1, 2, 3, 4, etc.. Other label mappings such as
    // a -> 1.5, b -> 4.5, c -> 16.5 (with step set to 0.5) or similar
    // require to have an additional column with numeric values.
    // This should be supported in our new plotting framework.
    if (!column)
        return;
    future::Table *table = qobject_cast<future::Table *>(column->parentAspect());
    if (!table)
        return;
    if (axis < 0 || axis > 3)
        return;

    axisType[axis] = AxisType::Txt;
    axesFormatInfo[axis] = table->name() + "_" + column->name();

    QMap<int, QString> list;
    for (int row = startRow; row <= endRow; row++)
        if (!column->isInvalid(row))
            list.insert(row + 1, column->textAt(row));
    QwtTextScaleDraw *sd = new QwtTextScaleDraw(
            *static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)), list);
    sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
    d_plot->setAxisScaleDraw(axis, sd);
}

void Graph::setLabelsTextFormat(int axis, Table *table, const QString &columnName)
{
    Column *col = 0;
    if (!table || !(col = table->column(columnName))) {
        QMessageBox::critical(
                this, tr("Internal Error"),
                tr("<html>Failed to set axis labels on Graph %1. Maybe you're trying to open a "
                   "corrupted"
                   " project file; or there's some problem within SciDAVis. Please report this"
                   " as a bug (together with detailed instructions how to reproduce this message or"
                   " the corrupted file).<p>"
                   "<a href=\"https://sourceforge.net/tracker/?group_id=199120&atid=968214>\">"
                   "bug tracker: "
                   "https://sourceforge.net/tracker/?group_id=199120&atid=968214</a></html>")
                        .arg(objectName()));
        return;
    }
    setLabelsTextFormat(axis, col, 0, col->rowCount() - 1);
}

QMap<int, QString> Graph::boxLabels(Table *table)
{
    QMap<int, QString> labels; // the boxes stand at 1, 2, ... and not at the numbers of their columns
    for (int i = 0; i < n_curves; ++i)
        if (auto *box = dynamic_cast<BoxCurve *>(plotItem(i)); box && box->table() == table)
            if (const int col = table->colIndex(box->title().text()); col >= 0)
                labels.insert(qRound(box->x(0)), table->colLabel(col));
    return labels;
}

void Graph::setLabelsColHeaderFormat(int axis, Table *table)
{
    if (!table)
        return;

    axisType[axis] = AxisType::ColHeader;
    axesFormatInfo[axis] = table->name();

    QMap<int, QString> list = boxLabels(table);
    if (list.isEmpty())
        for (int col = 0; col < table->columnCount(); col++)
            if (table->colPlotDesignation(col) == SciDAVis::Y)
                list.insert(col, table->colLabel(col));
    QwtTextScaleDraw *sd = new QwtTextScaleDraw(
            *static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)), list);
    sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
    d_plot->setAxisScaleDraw(axis, sd);
}

void Graph::setLabelsDateTimeFormat(int axis, AxisType type, const QString &formatInfo)
{
    QStringList list = formatInfo.split(";", Qt::KeepEmptyParts);
    if ((int)list.count() < 2 || list[1].isEmpty()) {
        QMessageBox::critical(this, tr("Error"),
                              tr("Couldn't change the axis type to the requested format!"));
        return;
    }

    switch (type) {
    case AxisType::Time : {
        TimeScaleDraw *sd = new TimeScaleDraw(
                *static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                list[0].isEmpty() ? QTime(12, 0, 0, 0) : QTime::fromString(list[0].right(8)),
                list[1]);
        sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
        sd->enableComponent(QwtAbstractScaleDraw::Backbone, drawAxesBackbone);
        d_plot->setAxisScaleDraw(axis, sd);
        break;
    }
    case AxisType::Date: {
        DateScaleDraw *sd =
                new DateScaleDraw(*static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                                  QDate::fromString(list[0].left(10), "yyyy-MM-dd"), list[1]);
        sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
        sd->enableComponent(QwtAbstractScaleDraw::Backbone, drawAxesBackbone);
        d_plot->setAxisScaleDraw(axis, sd);
        break;
    }
    case AxisType::DateTime: {
        DateTimeScaleDraw *sd = new DateTimeScaleDraw(
                *static_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axis)),
                QDateTime::fromString(list[0], "yyyy-MM-ddThh:mm:ss"), list[1]);
        sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
        sd->enableComponent(QwtAbstractScaleDraw::Backbone, drawAxesBackbone);
        d_plot->setAxisScaleDraw(axis, sd);
        break;
    }
    default:
        // safeguard - such an argument is invalid for this method
        return;
    }

    axisType[axis] = type;
    axesFormatInfo[axis] = formatInfo;
}

void Graph::setAxisLabelRotation(int axis, int rotation)
{
    if (axis == QwtPlot::xBottom) {
        if (rotation > 0)
            d_plot->setAxisLabelAlignment(axis, Qt::AlignRight | Qt::AlignVCenter);
        else if (rotation < 0)
            d_plot->setAxisLabelAlignment(axis, Qt::AlignLeft | Qt::AlignVCenter);
        else if (rotation == 0)
            d_plot->setAxisLabelAlignment(axis, Qt::AlignHCenter | Qt::AlignBottom);
    } else if (axis == QwtPlot::xTop) {
        if (rotation > 0)
            d_plot->setAxisLabelAlignment(axis, Qt::AlignLeft | Qt::AlignVCenter);
        else if (rotation < 0)
            d_plot->setAxisLabelAlignment(axis, Qt::AlignRight | Qt::AlignVCenter);
        else if (rotation == 0)
            d_plot->setAxisLabelAlignment(axis, Qt::AlignHCenter | Qt::AlignTop);
    }
    d_plot->setAxisLabelRotation(axis, (double)rotation);
}

int Graph::labelsRotation(int axis)
{
    ScaleDraw *sclDraw = (ScaleDraw *)d_plot->axisScaleDraw(axis);
    return (int)sclDraw->labelRotation();
}

void Graph::setYAxisTitleFont(const QFont &fnt)
{
    QwtText t = d_plot->axisTitle(QwtPlot::yLeft);
    t.setFont(fnt);
    d_plot->setAxisTitle(QwtPlot::yLeft, t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setXAxisTitleFont(const QFont &fnt)
{
    QwtText t = d_plot->axisTitle(QwtPlot::xBottom);
    t.setFont(fnt);
    d_plot->setAxisTitle(QwtPlot::xBottom, t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setRightAxisTitleFont(const QFont &fnt)
{
    QwtText t = d_plot->axisTitle(QwtPlot::yRight);
    t.setFont(fnt);
    d_plot->setAxisTitle(QwtPlot::yRight, t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setTopAxisTitleFont(const QFont &fnt)
{
    QwtText t = d_plot->axisTitle(QwtPlot::xTop);
    t.setFont(fnt);
    d_plot->setAxisTitle(QwtPlot::xTop, t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setAxisTitleFont(int axis, const QFont &fnt)
{
    QwtText t = d_plot->axisTitle(axis);
    t.setFont(fnt);
    d_plot->setAxisTitle(axis, t);
    d_plot->replot();
    emit modifiedGraph();
}

QFont Graph::axisTitleFont(int axis)
{
    return d_plot->axisTitle(axis).font();
}

QColor Graph::axisTitleColor(int axis)
{
    QColor c;
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(axis);
    if (scale)
        c = scale->title().color();
    return c;
}

void Graph::setAxesNumColors(const QStringList &colors)
{
    for (int i = 0; i < 4; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            QPalette pal = scale->palette();
            pal.setColor(QPalette::Text, QColor(COLORVALUE(colors[i])));
            scale->setPalette(pal);
        }
    }
}

void Graph::setAxesColors(const QStringList &colors)
{
    for (int i = 0; i < 4; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            QPalette pal = scale->palette();
            pal.setColor(QPalette::WindowText, QColor(COLORVALUE(colors[i])));
            scale->setPalette(pal);
        }
    }
}

QString Graph::saveAxesColors()
{
    QString s = "AxesColors\t";
    QStringList colors, numColors;
    QPalette pal;
    int i;
    for (i = 0; i < 4; i++) {
        colors << COLORNAME(QColor(Qt::black));
        numColors << COLORNAME(QColor(Qt::black));
    }

    for (i = 0; i < 4; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            pal = scale->palette();
            colors[i] = COLORNAME(pal.color(QPalette::Active, QPalette::WindowText));
            numColors[i] = COLORNAME(pal.color(QPalette::Active, QPalette::Text));
        }
    }
    s += colors.join("\t") + "\n";
    s += "AxesNumberColors\t" + numColors.join("\t") + "\n";
    return s;
}

QStringList Graph::axesColors()
{
    QStringList colors;
    QPalette pal;
    int i;
    for (i = 0; i < 4; i++)
        colors << COLORNAME(QColor(Qt::black));

    for (i = 0; i < 4; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            pal = scale->palette();
            colors[i] = COLORNAME(pal.color(QPalette::Active, QPalette::WindowText));
        }
    }
    return colors;
}

QColor Graph::axisColor(int axis)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(axis);
    if (scale)
        return scale->palette().color(QPalette::Active, QPalette::WindowText);
    else
        return QColor(Qt::black);
}

QColor Graph::axisNumbersColor(int axis)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(axis);
    if (scale)
        return scale->palette().color(QPalette::Active, QPalette::Text);
    else
        return QColor(Qt::black);
}

QStringList Graph::axesNumColors()
{
    QStringList colors;
    QPalette pal;
    int i;
    for (i = 0; i < 4; i++)
        colors << COLORNAME(QColor(Qt::black));

    for (i = 0; i < 4; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            pal = scale->palette();
            colors[i] = COLORNAME(pal.color(QPalette::Active, QPalette::Text));
        }
    }
    return colors;
}

void Graph::setTitleColor(const QColor &c)
{
    QwtText t = d_plot->title();
    t.setColor(c);
    d_plot->setTitle(t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setTitleAlignment(int align)
{
    QwtText t = d_plot->title();
    t.setRenderFlags(align);
    d_plot->setTitle(t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setTitleFont(const QFont &fnt)
{
    QwtText t = d_plot->title();
    t.setFont(fnt);
    d_plot->setTitle(t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setYAxisTitle(const QString &text)
{
    d_plot->setAxisTitle(QwtPlot::yLeft, text);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setXAxisTitle(const QString &text)
{
    d_plot->setAxisTitle(QwtPlot::xBottom, text);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setRightAxisTitle(const QString &text)
{
    d_plot->setAxisTitle(QwtPlot::yRight, text);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setTopAxisTitle(const QString &text)
{
    d_plot->setAxisTitle(QwtPlot::xTop, text);
    d_plot->replot();
    emit modifiedGraph();
}

int Graph::axisTitleAlignment(int axis)
{
    return d_plot->axisTitle(axis).renderFlags();
}

void Graph::setAxesTitlesAlignment(const QStringList &align)
{
    for (int i = 0; i < 4; i++) {
        QwtText t = d_plot->axisTitle(i);
        t.setRenderFlags(align[i + 1].toInt());
        d_plot->setAxisTitle(i, t);
    }
}

void Graph::setXAxisTitleAlignment(int align)
{
    QwtText t = d_plot->axisTitle(QwtPlot::xBottom);
    t.setRenderFlags(align);
    d_plot->setAxisTitle(QwtPlot::xBottom, t);

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setYAxisTitleAlignment(int align)
{
    QwtText t = d_plot->axisTitle(QwtPlot::yLeft);
    t.setRenderFlags(align);
    d_plot->setAxisTitle(QwtPlot::yLeft, t);

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setTopAxisTitleAlignment(int align)
{
    QwtText t = d_plot->axisTitle(QwtPlot::xTop);
    t.setRenderFlags(align);
    d_plot->setAxisTitle(QwtPlot::xTop, t);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setRightAxisTitleAlignment(int align)
{
    QwtText t = d_plot->axisTitle(QwtPlot::yRight);
    t.setRenderFlags(align);
    d_plot->setAxisTitle(QwtPlot::yRight, t);

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setAxisTitle(int axis, const QString &text)
{
    d_plot->setAxisTitle(axis, text);
    d_plot->replot();
    emit modifiedGraph();
}

QStringList Graph::scalesTitles()
{
    QStringList scaleTitles;
    int axis;
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        switch (i) {
        case 0:
            axis = 2;
            scaleTitles << d_plot->axisTitle(axis).text();
            break;

        case 1:
            axis = 0;
            scaleTitles << d_plot->axisTitle(axis).text();
            break;

        case 2:
            axis = 3;
            scaleTitles << d_plot->axisTitle(axis).text();
            break;

        case 3:
            axis = 1;
            scaleTitles << d_plot->axisTitle(axis).text();
            break;
        }
    }
    return scaleTitles;
}

void Graph::updateSecondaryAxis(int axis)
{
    for (int i = 0; i < n_curves; i++) {
        QwtPlotItem *it = plotItem(i);
        if (!it)
            continue;

        if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
            Spectrogram *sp = (Spectrogram *)it;
            if (sp->colorScaleAxis() == axis)
                return;
        } else if (axis == QwtPlot::yRight) { // the axis shows the colours of the points
            if (auto *dc = dynamic_cast<DataCurve *>(it); dc && dc->ownsColorBar())
                return;
        }

        if ((axis == QwtPlot::yRight && it->yAxis() == QwtPlot::yRight)
            || (axis == QwtPlot::xTop && it->xAxis() == QwtPlot::xTop))
            return;
    }

    int a = QwtPlot::xBottom;
    if (axis == QwtPlot::yRight)
        a = QwtPlot::yLeft;

    if (!d_plot->axisEnabled(a))
        return;

    QwtScaleEngine *se = d_plot->axisScaleEngine(a);
    const QwtScaleDiv *sd = &d_plot->axisScaleDiv(a);

    // the ticks are those of the main axis: with its break they are at the same places
    QwtScaleEngine *sc_engine = newScaleEngine(axis, qMin(sd->lowerBound(), sd->upperBound()),
                                               qMax(sd->lowerBound(), sd->upperBound()),
                                               isLogEngine(se), a);

    if (se->testAttribute(QwtScaleEngine::Inverted))
        sc_engine->setAttribute(QwtScaleEngine::Inverted);

    d_plot->setAxisScaleEngine(axis, sc_engine);
    d_plot->setAxisScaleDiv(axis, *sd);

    d_user_step[axis] = d_user_step[a];

    QwtScaleWidget *scale = d_plot->axisWidget(a);
    int start = scale->startBorderDist();
    int end = scale->endBorderDist();

    scale = d_plot->axisWidget(axis);
    scale->setMinBorderDist(start, end);
}

QwtScaleEngine *Graph::newScaleEngine(int axis, double lo, double hi, bool log, int breakOf)
{
    const AxisBreak &brk = d_axis_breaks[breakOf < 0 ? axis : breakOf];
    const bool useBreak = !log && brk.enabled && lo < brk.start && brk.start < brk.end
            && brk.end < hi;
    if (auto *sd = dynamic_cast<ScaleDraw *>(d_plot->axisScaleDraw(axis)))
        sd->setAxisBreak(useBreak, brk.start, brk.end);
    if (log)
        return new QwtLogScaleEngine(10);
    if (useBreak)
        return new AxisBreakScaleEngine(lo, hi, brk.start, brk.end, brk.pos);
    return new QwtLinearScaleEngine();
}

void Graph::fitPolarScale()
{
    double rMax = 0.0;
    for (int i = 0; i < n_curves; ++i)
        if (auto *pc = dynamic_cast<PolarCurve *>(plotItem(i)))
            rMax = qMax(rMax, pc->maxRadius());
    if (!d_polar_grid || !(rMax > 0.0))
        return;
    d_polar_grid->setRMax(rMax);
    const double lim = rMax * 1.18;
    d_plot->setAxisScale(QwtPlot::xBottom, -lim, lim);
    d_plot->setAxisScale(QwtPlot::yLeft, -lim, lim);
}

void Graph::autoScaleAxes()
{
    if (d_polar_grid) {
        fitPolarScale();
        return;
    }
    if (d_ternary_grid) {
        d_plot->setAxisScale(QwtPlot::xBottom, -0.18, 1.18);
        d_plot->setAxisScale(QwtPlot::yLeft, -0.16, 1.04);
        return;
    }
    bool colorBar = false;
    for (int i = 0; i < n_curves; ++i)
        if (auto *dc = dynamic_cast<DataCurve *>(plotItem(i)))
            colorBar = colorBar || dc->ownsColorBar();
    for (int i = 0; i < QwtPlot::axisCnt; i++)
        if (!colorBar || i != QwtPlot::yRight)
            d_plot->setAxisAutoScale(i);
}

void Graph::setAutoScale()
{
    autoScaleAxes();

    d_plot->replot();
    d_zoomer[0]->setZoomBase();
    d_zoomer[1]->setZoomBase();
    updateScale();

    emit modifiedGraph();
}

void Graph::setScale(int axis, double start, double end, double step, int majorTicks,
                     int minorTicks, int type, bool inverted)
{
    QwtScaleEngine *sc_engine = newScaleEngine(axis, qMin(start, end), qMax(start, end), type);

    int max_min_intervals = minorTicks;
    if (minorTicks == 1)
        max_min_intervals = 3;
    if (minorTicks > 1)
        max_min_intervals = minorTicks + 1;

    QwtScaleDiv div = sc_engine->divideScale(qMin(start, end), qMax(start, end), majorTicks,
                                             max_min_intervals, step);
    d_plot->setAxisMaxMajor(axis, majorTicks);
    d_plot->setAxisMaxMinor(axis, minorTicks);

    if (inverted) {
        sc_engine->setAttribute(QwtScaleEngine::Inverted);
        div.invert();
    }

    d_plot->setAxisScaleEngine(axis, sc_engine);
    d_plot->setAxisScaleDiv(axis, div);

    d_zoomer[0]->setZoomBase();
    d_zoomer[1]->setZoomBase();

    d_user_step[axis] = step;

    if (axis == QwtPlot::xBottom || axis == QwtPlot::yLeft) {
        updateSecondaryAxis(QwtPlot::xTop);
        updateSecondaryAxis(QwtPlot::yRight);
    }

    d_plot->replot();
    // keep markers on canvas area
    updateMarkersBoundingRect();
    d_plot->replot();
    emit axisScaleChanged(this, axis);
}

QStringList Graph::analysableCurvesList()
{
    QStringList cList;
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotCurve *c = d_plot->curve(keys[i]);
        if (c && c_type[i] != ErrorBars)
            cList << c->title().text();
    }
    return cList;
}

QStringList Graph::curvesList()
{
    QStringList cList;
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotCurve *c = d_plot->curve(keys[i]);
        if (c)
            cList << c->title().text();
    }
    return cList;
}

QStringList Graph::plotItemsList() const
{
    QStringList cList;
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotItem *it = d_plot->plotItem(keys[i]);
        if (it)
            cList << it->title().text();
    }
    return cList;
}

void Graph::copyImage()
{
    QImage image(d_plot->size(), QImage::Format_ARGB32);
    exportPainter(image);
    QApplication::clipboard()->setImage(image);
}

void Graph::exportToFile(const QString &fileName)
{
    if (fileName.isEmpty()) {
        QMessageBox::critical(this, tr("Error"), tr("Please provide a valid file name!"));
        return;
    }

    const QString end = QFileInfo(fileName).suffix().toLower(); // not what is in the middle: a.pdf.png
    if (end == "eps" || end == "pdf" || end == "ps") {
        exportVector(fileName);
        return;
    } else if (end == "svg") {
        exportSVG(fileName);
        return;
    } else {
        if (QImageWriter::supportedImageFormats().contains(end.toLatin1())) {
            exportImage(fileName);
            return;
        }
        QMessageBox::critical(this, tr("Error"), tr("File format not handled, operation aborted!"));
    }
}

void Graph::exportImage(const QString &fileName, int quality)
{
    QImage image(size(), QImage::Format_ARGB32);
    exportPainter(image);
    image.save(fileName, 0, quality);
}

void Graph::exportVector(const QString &fileName, int, bool color, bool keepAspect,
                         QPageSize pageSize, QPageLayout::Orientation orientation)
{
    if (fileName.isEmpty()) {
        QMessageBox::critical(this, tr("Error"), tr("Please provide a valid file name!"));
        return;
    }

    QPrinter printer;
    printer.setCreator("SciDAVis");
    printer.setFullPage(true);

    printer.setOutputFileName(fileName);
    if (fileName.endsWith(".eps", Qt::CaseInsensitive)
        || fileName.endsWith(".ps", Qt::CaseInsensitive)) {
        QMessageBox::warning(this, tr("Warning"),
                             tr("Output in postscript format is not available for Qt5, using PDF"));
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(fileName + ".pdf");
    }

    if (color)
        printer.setColorMode(QPrinter::Color);
    else
        printer.setColorMode(QPrinter::GrayScale);

    if (pageSize == QPageSize(QPageSize::Custom))
        printer.setPageSize(QPageSize(size(), QPageSize::Point));
    else {
        printer.setPageOrientation(orientation);
        printer.setPageSize(pageSize);
    }

    exportPainter(printer, keepAspect);
}

void Graph::print()
{
    QPrinter printer;
    printer.setColorMode(QPrinter::Color);
    printer.setFullPage(true);

    // printing should preserve plot aspect ratio, if possible
    double aspect = double(d_plot->width()) / double(d_plot->height());
    if (aspect < 1)
        printer.setPageOrientation(QPageLayout::Portrait);
    else
        printer.setPageOrientation(QPageLayout::Landscape);

    if (choosePrinter(printer, this)) {
        QRect plotRect = d_plot->rect();
        QRect paperRect = printer.pageLayout().fullRectPixels(printer.resolution());
        if (d_scale_on_print) {
            int dpiy = printer.logicalDpiY();
            int margin = (int)((2 / 2.54) * dpiy); // 2 cm margins

            int width = qRound(aspect * printer.height()) - 2 * margin;
            int x = qRound(abs(printer.width() - width) * 0.5);

            plotRect = QRect(x, margin, width, printer.height() - 2 * margin);
            if (x < margin) {
                plotRect.setLeft(margin);
                plotRect.setWidth(printer.width() - 2 * margin);
            }
        } else {
            int x_margin = (paperRect.width() - plotRect.width()) / 2;
            int y_margin = (paperRect.height() - plotRect.height()) / 2;
            plotRect.moveTo(x_margin, y_margin);
        }

        QPainter paint(&printer);
        if (d_print_cropmarks) {
            QRect cr = plotRect; // cropmarks rectangle
            cr.adjust(-1, -1, 2, 2);
            paint.save();
            paint.setPen(QPen(QColor(Qt::black), 0.5, Qt::DashLine));
            paint.drawLine(paperRect.left(), cr.top(), paperRect.right(), cr.top());
            paint.drawLine(paperRect.left(), cr.bottom(), paperRect.right(), cr.bottom());
            paint.drawLine(cr.left(), paperRect.top(), cr.left(), paperRect.bottom());
            paint.drawLine(cr.right(), paperRect.top(), cr.right(), paperRect.bottom());
            paint.restore();
        }

        print(&paint, plotRect);
    }
}

void Graph::exportSVG(const QString &fname)
{
    QSvgGenerator svg;
    svg.setFileName(fname);
    svg.setSize(d_plot->size());
    svg.setViewBox(d_plot->rect());
    svg.setResolution(96); // FIXME hardcored
    svg.setTitle(this->objectName());
    exportPainter(svg);
}

void Graph::exportPainter(QPaintDevice &paintDevice, bool keepAspect, QRect rect)
{
    QPainter p(&paintDevice);
    exportPainter(p, keepAspect, rect, QSize(paintDevice.width(), paintDevice.height()));
}

void Graph::exportPainter(QPainter &painter, bool keepAspect, QRect rect, QSize size)
{
    if (size == QSize())
        size = d_plot->size();
    if (rect == QRect())
        rect = QRect(QPoint(0, 0), d_plot->size());
    if (keepAspect && rect.width() > 0 && rect.height() > 0) {
        QSize scaled = rect.size();
        scaled.scale(size, Qt::KeepAspectRatio);
        size = scaled;
    }

    painter.save();
    if (rect.width() > 0 && rect.height() > 0)
        painter.scale((double)size.width() / (double)rect.width(),
                      (double)size.height() / (double)rect.height());

    print(&painter, rect);
    painter.restore();
}

int Graph::selectedCurveID()
{
    if (d_range_selector)
        return curveKey(curveIndex(d_range_selector->selectedCurve()));
    else
        return -1;
}

QString Graph::selectedCurveTitle()
{
    if (d_range_selector)
        return d_range_selector->selectedCurve()->title().text();
    else
        return {};
}

bool Graph::markerSelected()
{
    return (selectedMarker >= 0);
}

void Graph::removeMarker()
{
    if (selectedMarker >= 0) {
        if (d_markers_selector) {
            if (d_texts.contains(selectedMarker))
                d_markers_selector->removeAll((Legend *)d_plot->marker(selectedMarker));
            else if (d_lines.contains(selectedMarker))
                d_markers_selector->removeAll((ArrowMarker *)d_plot->marker(selectedMarker));
            else if (d_images.contains(selectedMarker))
                d_markers_selector->removeAll((ImageMarker *)d_plot->marker(selectedMarker));
        }
        d_plot->removeMarker(selectedMarker);
        d_plot->replot();
        emit modifiedGraph();

        if (selectedMarker == legendMarkerID)
            legendMarkerID = -1;

        if (d_lines.contains(selectedMarker)) {
            int index = d_lines.indexOf(selectedMarker);
            int last_line_marker = (int)d_lines.size() - 1;
            for (int i = index; i < last_line_marker; i++)
                d_lines[i] = d_lines[i + 1];
            d_lines.resize(last_line_marker);
        } else if (d_texts.contains(selectedMarker)) {
            int index = d_texts.indexOf(selectedMarker);
            int last_text_marker = d_texts.size() - 1;
            for (int i = index; i < last_text_marker; i++)
                d_texts[i] = d_texts[i + 1];
            d_texts.resize(last_text_marker);
        } else if (d_images.contains(selectedMarker)) {
            int index = d_images.indexOf(selectedMarker);
            int last_image_marker = d_images.size() - 1;
            for (int i = index; i < last_image_marker; i++)
                d_images[i] = d_images[i + 1];
            d_images.resize(last_image_marker);
        }
        selectedMarker = -1;
    }
}

void Graph::cutMarker()
{
    copyMarker();
    removeMarker();
}

bool Graph::arrowMarkerSelected()
{
    return (d_lines.contains(selectedMarker));
}

bool Graph::imageMarkerSelected()
{
    return (d_images.contains(selectedMarker));
}

void Graph::copyMarker()
{
    if (selectedMarker < 0) {
        selectedMarkerType = None;
        return;
    }

    if (d_lines.contains(selectedMarker)) {
        ArrowMarker *mrkL = (ArrowMarker *)d_plot->marker(selectedMarker);
        auxMrkStart = mrkL->startPoint();
        auxMrkEnd = mrkL->endPoint();
        selectedMarkerType = Arrow;
    } else if (d_images.contains(selectedMarker)) {
        ImageMarker *mrkI = (ImageMarker *)d_plot->marker(selectedMarker);
        auxMrkStart = mrkI->origin();
        QRect rect = mrkI->rect();
        auxMrkEnd = rect.bottomRight();
        auxMrkFileName = mrkI->fileName();
        selectedMarkerType = Image;
    } else
        selectedMarkerType = Text;
}

void Graph::pasteMarker()
{
    if (selectedMarkerType == Arrow) {
        ArrowMarker *mrkL = new ArrowMarker();
        int linesOnPlot = (int)d_lines.size();
        d_lines.resize(++linesOnPlot);
        d_lines[linesOnPlot - 1] = d_plot->insertMarker(mrkL);

        mrkL->setColor(auxMrkColor);
        mrkL->setWidth(auxMrkWidth);
        mrkL->setStyle(auxMrkStyle);
        mrkL->setStartPoint(QPoint(auxMrkStart.x() + 10, auxMrkStart.y() + 10));
        mrkL->setEndPoint(QPoint(auxMrkEnd.x() + 10, auxMrkEnd.y() + 10));
        mrkL->drawStartArrow(startArrowOn);
        mrkL->drawEndArrow(endArrowOn);
        mrkL->setHeadLength(auxArrowHeadLength);
        mrkL->setHeadAngle(auxArrowHeadAngle);
        mrkL->fillArrowHead(auxFilledArrowHead);
    } else if (selectedMarkerType == Image) {
        ImageMarker *mrk = new ImageMarker(auxMrkFileName);
        int imagesOnPlot = d_images.size();
        d_images.resize(++imagesOnPlot);
        d_images[imagesOnPlot - 1] = d_plot->insertMarker(mrk);

        QPoint o = d_plot->canvas()->mapFromGlobal(QCursor::pos());
        if (!d_plot->canvas()->contentsRect().contains(o))
            o = QPoint(auxMrkStart.x() + 20, auxMrkStart.y() + 20);
        mrk->setOrigin(o);
        mrk->setSize(QRect(auxMrkStart, auxMrkEnd).size());
    } else if (selectedMarkerType == Text) {
        Legend *mrk = new Legend(d_plot);
        int texts = d_texts.size();
        d_texts.resize(++texts);
        d_texts[texts - 1] = d_plot->insertMarker(mrk);

        QPoint o = d_plot->canvas()->mapFromGlobal(QCursor::pos());
        if (!d_plot->canvas()->contentsRect().contains(o))
            o = QPoint(auxMrkStart.x() + 20, auxMrkStart.y() + 20);
        mrk->setOrigin(o);
        mrk->setAngle(auxMrkAngle);
        mrk->setFrameStyle(auxMrkBkg);
        mrk->setFont(auxMrkFont);
        mrk->setText(auxMrkText);
        mrk->setTextColor(auxMrkColor);
        mrk->setBackgroundColor(auxMrkBkgColor);
    }

    d_plot->replot();
    deselectMarker();
}

void Graph::setCopiedMarkerEnds(const QPoint &start, const QPoint &end)
{
    auxMrkStart = start;
    auxMrkEnd = end;
}

void Graph::setCopiedTextOptions(int bkg, const QString &text, const QFont &font,
                                 const QColor &color, const QColor &bkgColor, int angle)
{
    auxMrkAngle = angle;
    auxMrkBkg = bkg;
    auxMrkText = text;
    auxMrkFont = font;
    auxMrkColor = color;
    auxMrkBkgColor = bkgColor;
}

void Graph::setCopiedArrowOptions(int width, Qt::PenStyle style, const QColor &color, bool start,
                                  bool end, int headLength, int headAngle, bool filledHead)
{
    auxMrkWidth = width;
    auxMrkStyle = style;
    auxMrkColor = color;
    startArrowOn = start;
    endArrowOn = end;
    auxArrowHeadLength = headLength;
    auxArrowHeadAngle = headAngle;
    auxFilledArrowHead = filledHead;
}

bool Graph::titleSelected()
{
    return d_plot->titleLabel()->hasFocus();
}

void Graph::selectTitle()
{
    if (!d_plot->hasFocus()) {
        emit selectedGraph(this);
        QwtTextLabel *title = d_plot->titleLabel();
        title->setFocus();
    }

    deselectMarker();
}

void Graph::setTitle(const QString &t)
{
    d_plot->setTitle(t);
    emit modifiedGraph();
}

void Graph::removeTitle()
{
    if (d_plot->titleLabel()->hasFocus()) {
        d_plot->setTitle(" ");
        emit modifiedGraph();
    }
}

void Graph::initTitle(bool on, const QFont &fnt)
{
    QwtText t = d_plot->title();
    t.setFont(fnt); // for a title that is added later, too
    if (on)
        t.setText(tr("Title"));
    d_plot->setTitle(t);
}

void Graph::removeLegend()
{
    if (legendMarkerID >= 0) {
        int index = d_texts.indexOf(legendMarkerID);
        int texts = d_texts.size();
        for (int i = index; i < texts - 1; i++)
            d_texts[i] = d_texts[i + 1];
        d_texts.resize(--texts);

        d_plot->removeMarker(legendMarkerID);
        legendMarkerID = -1;
    }
}

void Graph::updateImageMarker(int x, int y, int w, int h)
{
    ImageMarker *mrk = (ImageMarker *)d_plot->marker(selectedMarker);
    mrk->setRect(x, y, w, h);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::updateTextMarker(const QString &text, int angle, int bkg, const QFont &fnt,
                             const QColor &textColor, const QColor &backgroundColor)
{
    Legend *mrkL = (Legend *)d_plot->marker(selectedMarker);
    mrkL->setText(text);
    mrkL->setAngle(angle);
    mrkL->setTextColor(textColor);
    mrkL->setBackgroundColor(backgroundColor);
    mrkL->setFont(fnt);
    mrkL->setFrameStyle(bkg);

    d_plot->replot();
    emit modifiedGraph();
}

Legend *Graph::legend()
{
    if (legendMarkerID >= 0)
        return (Legend *)d_plot->marker(legendMarkerID);
    else
        return 0;
}

QString Graph::legendText()
{
    QString text = "";
    for (int i = 0; i < n_curves; i++) {
        const QwtPlotCurve *c = curve(i);
        if (c && c->rtti() != QwtPlotItem::Rtti_PlotSpectrogram && c_type[i] != ErrorBars) {
            text += "\\c{";
            text += QString::number(i + 1);
            text += "}";
            const FunctionCurve *fc = dynamic_cast<const FunctionCurve *>(c);
            if (fc)
                text += fc->legend();
            else
                text += c->title().text();
            text += "\n";
        }
    }
    return text;
}

QString Graph::pieLegendText()
{
    QString text = "";
    QList<int> keys = d_plot->curveKeys();
    const QwtPlotCurve *curve = (QwtPlotCurve *)d_plot->curve(keys[0]);
    if (curve) {
        for (int i = 0; i < int(curve->dataSize()); i++) {
            text += "\\p{";
            text += QString::number(i + 1);
            text += "} ";
            text += QString::number(i + 1);
            text += "\n";
        }
    }
    return text;
}

void Graph::updateCurvesData(Table *w, const QString &colName)
{
    QList<int> keys = d_plot->curveKeys();
    int updated_curves = 0;
    QList<PlotCurve *> to_remove; // curves which changed too much to be kept
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotItem *it = d_plot->plotItem(keys[i]);
        if (!it)
            continue;
        if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        if (static_cast<PlotCurve *>(it)->type() == Function)
            continue;
        DataCurve *c = static_cast<DataCurve *>(it);
        if (c->table() == w && (c->xColumnName() == colName || c->yColumnName() == colName)) {
            auto colType = w->column(colName)->columnMode();
            AxisType atype;
            if (c->xColumnName() == colName) {
                if (c->type() == HorizontalBars)
                    atype = (AxisType)axisType[QwtPlot::yLeft];
                else
                    atype = (AxisType)axisType[QwtPlot::xBottom];
            } else {
                if (c->type() == HorizontalBars)
                    atype = (AxisType)axisType[QwtPlot::xBottom];
                else
                    atype = (AxisType)axisType[QwtPlot::yLeft];
            }
            // compare setLabels*Format() calls in insertCurve()
            if ((colType == SciDAVis::ColumnMode::Text && atype != AxisType::Txt)
                || (colType == SciDAVis::ColumnMode::DateTime
                    && ((atype != AxisType::Time) && (atype != AxisType::Date)
                        && (atype != AxisType::DateTime))))
                to_remove << c;
            else if (c->updateData(w, colName))
                updated_curves++;
        } else if (((DataCurve *)it)->updateData(w, colName))
            updated_curves++;
    }
    foreach (PlotCurve *c, to_remove) {
        removeCurve(curveIndex(c));
        updated_curves++;
    }
    if (updated_curves) {
        if (d_range_selector && !d_range_selector->curvesChanged())
            delete d_range_selector;
        if (isPiePlot())
            updatePlot();
        else {
            if (m_autoscale)
                autoScaleAxes();
            d_plot->replot();
        }
    }
}

QString Graph::saveEnabledAxes()
{
    QString list = "EnabledAxes\t";
    for (int i = 0; i < QwtPlot::axisCnt; i++)
        list += QString::number(d_plot->axisEnabled(i)) + "\t";

    list += "\n";
    return list;
}

bool Graph::framed()
{
    return d_plot->lineWidth() > 0;
}

QColor Graph::canvasFrameColor()
{
    return d_plot->frameColor(); // of the frame that drawCanvasFrame() draws, not of the canvas inside
}

int Graph::canvasFrameWidth()
{
    return d_plot->lineWidth();
}

void Graph::drawCanvasFrame(const QStringList &frame)
{
    // the line "CanvasFrame" of a project is the frame of the canvas, see saveCanvas(); "Border" is the other one
    auto *canvas = static_cast<QwtPlotCanvas *>(d_plot->canvas());
    canvas->setLineWidth(frame.value(1).toInt());
    QPalette pal = canvas->palette();
    pal.setColor(QPalette::WindowText, QColor(COLORVALUE(frame.value(2))));
    canvas->setPalette(pal);
}

void Graph::drawCanvasFrame(bool frameOn, int width, const QColor &color)
{
    QPalette pal = d_plot->palette();

    if (frameOn && d_plot->lineWidth() == width
        && pal.color(QPalette::Active, QPalette::WindowText) == color)
        return;
    if (!frameOn && d_plot->lineWidth() == 0)
        return;

    if (frameOn) {
        d_plot->setLineWidth(width);
        pal.setColor(QPalette::WindowText, color);
        d_plot->setPalette(pal);
    } else {
        d_plot->setLineWidth(0);
        pal.setColor(QPalette::WindowText, QColor(Qt::black));
        d_plot->setPalette(pal);
    }
    emit modifiedGraph();
}

void Graph::drawCanvasFrame(bool frameOn, int width)
{
    if (frameOn) {
        d_plot->setLineWidth(width);
    }
}

void Graph::drawAxesBackbones(bool yes)
{
    if (drawAxesBackbone == yes)
        return;

    drawAxesBackbone = yes;

    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            ScaleDraw *sclDraw = (ScaleDraw *)d_plot->axisScaleDraw(i);
            sclDraw->enableComponent(QwtAbstractScaleDraw::Backbone, yes);
            scale->repaint();
        }
    }

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::loadAxesOptions(const QString &s)
{
    if (s == "1")
        return;

    drawAxesBackbone = false;

    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            ScaleDraw *sclDraw = (ScaleDraw *)d_plot->axisScaleDraw(i);
            sclDraw->enableComponent(QwtAbstractScaleDraw::Backbone, false);
            scale->repaint();
        }
    }
}

void Graph::setAxesLinewidth(int width)
{
    if (d_plot->axesLinewidth() == width)
        return;

    d_plot->setAxesLinewidth(width);

    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            scale->scaleDraw()->setPenWidthF(width);
            scale->repaint();
        }
    }

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::loadAxesLinewidth(int width)
{
    d_plot->setAxesLinewidth(width);
}

QString Graph::saveCanvas()
{
    QString s = "";
    int w = d_plot->plotCanvas()->lineWidth();
    if (w > 0) {
        s += "CanvasFrame\t" + QString::number(w) + "\t";
        s += COLORNAME(canvasFrameColor()) + "\n";
    }
    s += "CanvasBackground\t" + COLORNAME(d_plot->canvasBackground().color()) + "\t";
    s += QString::number(d_plot->canvasBackground().color().alpha()) + "\n";
    return s;
}

QString Graph::saveFonts()
{
    int i;
    QString s;
    QStringList list, axesList;
    QFont f;
    list << "TitleFont";
    f = d_plot->title().font();
    list << f.family();
    list << QString::number(f.pointSize());
    list << QString::number(f.weight());
    list << QString::number(f.italic());
    list << QString::number(f.underline());
    list << QString::number(f.strikeOut());
    s = list.join("\t") + "\n";

    for (i = 0; i < d_plot->axisCnt; i++) {
        f = d_plot->axisTitle(i).font();
        list[0] = "ScaleFont" + QString::number(i);
        list[1] = f.family();
        list[2] = QString::number(f.pointSize());
        list[3] = QString::number(f.weight());
        list[4] = QString::number(f.italic());
        list[5] = QString::number(f.underline());
        list[6] = QString::number(f.strikeOut());
        s += list.join("\t") + "\n";
    }

    for (i = 0; i < d_plot->axisCnt; i++) {
        f = d_plot->axisFont(i);
        list[0] = "AxisFont" + QString::number(i);
        list[1] = f.family();
        list[2] = QString::number(f.pointSize());
        list[3] = QString::number(f.weight());
        list[4] = QString::number(f.italic());
        list[5] = QString::number(f.underline());
        list[6] = QString::number(f.strikeOut());
        s += list.join("\t") + "\n";
    }
    return s;
}

QString Graph::saveAxesFormulas()
{
    QString s;
    for (int i = 0; i < 4; i++)
        if (!axesFormulas[i].isEmpty()) {
            s += "<AxisFormula pos=\"" + QString::number(i) + "\">\n";
            s += axesFormulas[i];
            s += "\n</AxisFormula>\n";
        }
    return s;
}

QString Graph::saveScale()
{
    QString s;
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        s += "scale\t" + QString::number(i) + "\t";

        const QwtScaleDiv *scDiv = &d_plot->axisScaleDiv(i);
        QList<double> lst = scDiv->ticks(QwtScaleDiv::MajorTick);

#if QWT_VERSION >= 0x050200
        s += QString::number(qMin(scDiv->lowerBound(), scDiv->upperBound()), 'g', 15) + "\t";
        s += QString::number(qMax(scDiv->lowerBound(), scDiv->upperBound()), 'g', 15) + "\t";
#else
        s += QString::number(qMin(scDiv->lBound(), scDiv->hBound()), 'g', 15) + "\t";
        s += QString::number(qMax(scDiv->lBound(), scDiv->hBound()), 'g', 15) + "\t";
#endif
        s += QString::number(d_user_step[i], 'g', 15) + "\t";
        s += QString::number(d_plot->axisMaxMajor(i)) + "\t";
        s += QString::number(d_plot->axisMaxMinor(i)) + "\t";

        const QwtScaleEngine *sc_eng = d_plot->axisScaleEngine(i);
        s += QString::number(isLogEngine(sc_eng) ? 1 : 0) + "\t";
        s += QString::number(sc_eng->testAttribute(QwtScaleEngine::Inverted)) + "\n";
    }
    return s;
}

void Graph::setXAxisTitleColor(const QColor &c)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(QwtPlot::xBottom);
    if (scale) {
        QwtText t = scale->title();
        t.setColor(c);
        scale->setTitle(t);
        emit modifiedGraph();
    }
}

void Graph::setYAxisTitleColor(const QColor &c)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(QwtPlot::yLeft);
    if (scale) {
        QwtText t = scale->title();
        t.setColor(c);
        scale->setTitle(t);
        emit modifiedGraph();
    }
}

void Graph::setRightAxisTitleColor(const QColor &c)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(QwtPlot::yRight);
    if (scale) {
        QwtText t = scale->title();
        t.setColor(c);
        scale->setTitle(t);
        emit modifiedGraph();
    }
}

void Graph::setTopAxisTitleColor(const QColor &c)
{
    QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(QwtPlot::xTop);
    if (scale) {
        QwtText t = scale->title();
        t.setColor(c);
        scale->setTitle(t);
        emit modifiedGraph();
    }
}

void Graph::setAxesTitleColor(QStringList l)
{
    for (int i = 0; i < int(l.count() - 1); i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        if (scale) {
            QwtText title = scale->title();
            title.setColor(QColor(COLORVALUE(l[i + 1])));
            scale->setTitle(title);
        }
    }
}

QString Graph::saveAxesTitleColors()
{
    QString s = "AxesTitleColors\t";
    for (int i = 0; i < 4; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)d_plot->axisWidget(i);
        QColor c;
        if (scale)
            c = scale->title().color();
        else
            c = QColor(Qt::black);

        s += COLORNAME(c) + "\t";
    }
    return s + "\n";
}

QString Graph::saveTitle()
{
    QString s = "PlotTitle\t";
    s += d_plot->title().text().replace("\n", "<br>") + "\t";
    s += COLORNAME(d_plot->title().color()) + "\t";
    s += QString::number(d_plot->title().renderFlags()) + "\n";
    return s;
}

QString Graph::saveScaleTitles()
{
    int a{};
    QString s = "";
    for (int i = 0; i < 4; i++) {
        switch (i) {
        case 0:
            a = 2;
            break;
        case 1:
            a = 0;
            break;
        case 2:
            a = 3;
            break;
        case 3:
            a = 1;
            break;
        }
        QString title = d_plot->axisTitle(a).text();
        if (!title.isEmpty())
            s += title.replace("\n", "<br>") + "\t";
        else
            s += "\t";
    }
    return s + "\n";
}

QString Graph::saveAxesTitleAlignement()
{
    QString s = "AxesTitleAlignment\t";
    QStringList axes;
    int i;
    for (i = 0; i < 4; i++)
        axes << QString::number(Qt::AlignHCenter);

    for (i = 0; i < 4; i++) {

        if (d_plot->axisEnabled(i))
            axes[i] = QString::number(d_plot->axisTitle(i).renderFlags());
    }

    s += axes.join("\t") + "\n";
    return s;
}

QString Graph::savePieCurveLayout()
{
    QString s = "PieCurve\t";

    QwtPieCurve *pieCurve = (QwtPieCurve *)curve(0);
    s += pieCurve->title().text() + "\t";
    QPen pen = pieCurve->pen();

    s += QString::number(pen.width()) + "\t";
    s += COLORNAME(pen.color()) + "\t";
    s += penStyleName(pen.style()) + "\t";

    Qt::BrushStyle pattern = pieCurve->pattern();
    int index;
    if (pattern == Qt::SolidPattern)
        index = 0;
    else if (pattern == Qt::HorPattern)
        index = 1;
    else if (pattern == Qt::VerPattern)
        index = 2;
    else if (pattern == Qt::CrossPattern)
        index = 3;
    else if (pattern == Qt::BDiagPattern)
        index = 4;
    else if (pattern == Qt::FDiagPattern)
        index = 5;
    else if (pattern == Qt::DiagCrossPattern)
        index = 6;
    else if (pattern == Qt::Dense1Pattern)
        index = 7;
    else if (pattern == Qt::Dense2Pattern)
        index = 8;
    else if (pattern == Qt::Dense3Pattern)
        index = 9;
    else if (pattern == Qt::Dense4Pattern)
        index = 10;
    else if (pattern == Qt::Dense5Pattern)
        index = 11;
    else if (pattern == Qt::Dense6Pattern)
        index = 12;
    else if (pattern == Qt::Dense7Pattern)
        index = 13;
    else
        throw std::runtime_error("pattern out of range");

    s += QString::number(index) + "\t";
    s += QString::number(pieCurve->ray()) + "\t";
    s += QString::number(pieCurve->firstColor()) + "\t";
    s += QString::number(pieCurve->startRow()) + "\t" + QString::number(pieCurve->endRow()) + "\t";
    s += QString::number(pieCurve->isVisible()) + "\n";
    return s;
}

QString Graph::saveCurveLayout(int index)
{
    QString s;
    int style = c_type[index];
    QwtPlotCurve *c = (QwtPlotCurve *)curve(index);
    if (c) {
        s += QString::number(style) + "\t";
        if (style == Spline)
            s += "5\t";
        else if (style == VerticalSteps)
            s += "6\t";
        else
            s += QString::number(curveStyleToInt(c->style())) + "\t";
        s += COLORNAME(c->pen().color()) + "\t";
        s += QString::number(c->pen().style() - 1) + "\t";
        s += QString::number(c->pen().width()) + "\t";

        const Symbol symbol = curveSymbol(c);
        s += QString::number(symbol.size().width()) + "\t";
        s += QString::number(SymbolBox::symbolIndex(symbol.style())) + "\t";
        s += COLORNAME(symbol.pen().color()) + "\t";
        if (symbol.brush().style() != Qt::NoBrush)
            s += COLORNAME(symbol.brush().color()) + "\t";
        else
            s += QString::number(-1) + "\t";

        bool filled = c->brush().style() == Qt::NoBrush ? false : true;
        s += QString::number(filled) + "\t";

        s += COLORNAME(c->brush().color()) + "\t";
        s += QString::number(PatternBox::patternIndex(c->brush().style())) + "\t";
        if (style <= LineSymbols || style == Box)
            s += QString::number(symbol.pen().width()) + "\t";
        // extension for custom dash pattern
        s += QString::number(static_cast<int>(c->pen().capStyle())) + "\t";
        s += QString::number(static_cast<int>(c->pen().joinStyle())) + "\t";
        QStringList customDash;
        for (auto v : c->pen().dashPattern())
            customDash << QString::number(v);
        s += customDash.join(" ") + "\t";
    }

    if (style == VerticalBars || style == HorizontalBars || style == Histogram) {
        QwtBarCurve *b = (QwtBarCurve *)c;
        s += QString::number(b->gap()) + "\t";
        s += QString::number(b->offset()) + "\t";
    }

    if (style == Histogram) {
        QwtHistogram *h = (QwtHistogram *)c;
        s += QString::number(h->autoBinning()) + "\t";
        s += QString::number(h->binSize()) + "\t";
        s += QString::number(h->begin()) + "\t";
        s += QString::number(h->end()) + "\t";
    } else if (style == VectXYXY || style == VectXYAM) {
        VectorCurve *v = (VectorCurve *)c;
        s += COLORNAME(v->color()) + "\t";
        s += QString::number(v->width()) + "\t";
        s += QString::number(v->headLength()) + "\t";
        s += QString::number(v->headAngle()) + "\t";
        s += QString::number(v->filledArrowHead()) + "\t";

        QStringList colsList = v->plotAssociation().split(",", Qt::SkipEmptyParts);
        s += colsList[2].remove("(X)").remove("(A)") + "\t";
        s += colsList[3].remove("(Y)").remove("(M)");
        if (style == VectXYAM)
            s += "\t" + QString::number(v->position());
        s += "\t";
    } else if (style == Box) {
        BoxCurve *b = (BoxCurve *)c;
        s += QString::number(SymbolBox::symbolIndex(b->maxStyle())) + "\t";
        s += QString::number(SymbolBox::symbolIndex(b->p99Style())) + "\t";
        s += QString::number(SymbolBox::symbolIndex(b->meanStyle())) + "\t";
        s += QString::number(SymbolBox::symbolIndex(b->p1Style())) + "\t";
        s += QString::number(SymbolBox::symbolIndex(b->minStyle())) + "\t";
        s += QString::number(b->boxStyle()) + "\t";
        s += QString::number(b->boxWidth()) + "\t";
        s += QString::number(b->boxRangeType()) + "\t";
        s += QString::number(b->boxRange()) + "\t";
        s += QString::number(b->whiskersRangeType()) + "\t";
        s += QString::number(b->whiskersRange()) + "\t";
    }

    return s;
}

QString Graph::saveCurves()
{
    QString s;
    if (isPiePlot())
        s += savePieCurveLayout();
    else {
        for (int i = 0; i < n_curves; i++) {
            QwtPlotItem *it = plotItem(i);
            if (!it)
                continue;

            if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                s += ((Spectrogram *)it)->saveToString();
                continue;
            }

            PlotCurve *c = static_cast<PlotCurve *>(it);
            if (c->type() == Polar) {
                s += static_cast<PolarCurve *>(c)->savePolarToString();
                continue;
            }
            if (c->type() == Ternary) {
                s += static_cast<TernaryCurve *>(c)->saveTernaryToString();
                continue;
            }
            if (c->type() != ErrorBars) {
                if (c->type() == Function) {
                    s += "FunctionCurve\t";
                    s += QString::number(static_cast<FunctionCurve *>(c)->functionType()) + ",";
                    s += c->title().text() + ",";
                    s += static_cast<FunctionCurve *>(c)->variable() + ",";
                    s += QString::number(static_cast<FunctionCurve *>(c)->startRange(), 'g', 15)
                            + ",";
                    s += QString::number(static_cast<FunctionCurve *>(c)->endRange(), 'g', 15)
                            + "\t";
                    s += QString::number(static_cast<FunctionCurve *>(c)->dataSize()) + "\t\t\t";
                    // the 2 last tabs are legacy code, kept for compatibility with old project
                    // files
                } else if (c->type() == Box)
                    s += "curve\t" + QString::number(c->x(0)) + "\t" + c->title().text() + "\t";
                else
                    s += "curve\t" + static_cast<DataCurve *>(c)->xColumnName() + "\t"
                            + c->title().text() + "\t";

                s += saveCurveLayout(i);
                s += QString::number(c->xAxis()) + "\t" + QString::number(c->yAxis()) + "\t";
                if (c->type() == Function)
                    s += "0\t-1\t";
                else
                    s += QString::number(static_cast<DataCurve *>(c)->startRow()) + "\t"
                            + QString::number(static_cast<DataCurve *>(c)->endRow()) + "\t";
                s += QString::number(c->isVisible()) + "\n";
                if (c->type() == Function) {
                    s += "<formula>\n"
                            + static_cast<FunctionCurve *>(c)->formulas().join(
                                      "\n</formula>\n<formula>\n")
                            + "\n</formula>\n";
                }
            } else if (c->type() == ErrorBars) {
                QwtErrorPlotCurve *er = (QwtErrorPlotCurve *)it;
                s += "ErrorBars\t";
                s += QString::number(er->direction()) + "\t";
                s += er->masterCurve()->xColumnName() + "\t";
                s += er->masterCurve()->title().text() + "\t";
                s += er->title().text() + "\t";
                s += QString::number(er->width()) + "\t";
                s += QString::number(er->capLength()) + "\t";
                s += COLORNAME(er->color()) + "\t";
                s += QString::number(er->throughSymbol()) + "\t";
                s += QString::number(er->plusSide()) + "\t";
                s += QString::number(er->minusSide());
                if (er->isBand()) // older versions do not read it and draw bars
                    s += "\tband\t" + QString::number(er->bandOpacity());
                s += "\n";
            }
        }
    }
    return s;
}

Legend *Graph::newLegend()
{
    Legend *mrk = new Legend(d_plot);
    mrk->setOrigin(QPoint(10, 10));

    if (isPiePlot())
        mrk->setText(pieLegendText());
    else
        mrk->setText(legendText());

    mrk->setFrameStyle(defaultMarkerFrame);
    mrk->setFont(defaultMarkerFont);
    mrk->setTextColor(defaultTextMarkerColor);
    mrk->setBackgroundColor(defaultTextMarkerBackground);

    legendMarkerID = d_plot->insertMarker(mrk);
    int texts = d_texts.size();
    d_texts.resize(++texts);
    d_texts[texts - 1] = legendMarkerID;

    emit modifiedGraph();
    d_plot->replot();
    return mrk;
}

void Graph::addTimeStamp()
{
    Legend *mrk = newLegend(ApplicationWindow::localizedDateTime(QDateTime::currentDateTime()));
    mrk->setOrigin(QPoint(d_plot->canvas()->width() / 2, 10));
    emit modifiedGraph();
    d_plot->replot();
}

Legend *Graph::newLegend(const QString &text)
{
    Legend *mrk = new Legend(d_plot);
    selectedMarker = d_plot->insertMarker(mrk);
    if (d_markers_selector)
        delete d_markers_selector;

    int texts = d_texts.size();
    d_texts.resize(++texts);
    d_texts[texts - 1] = selectedMarker;

    mrk->setOrigin(QPoint(5, 5));
    mrk->setText(text);
    mrk->setFrameStyle(defaultMarkerFrame);
    mrk->setFont(defaultMarkerFont);
    mrk->setTextColor(defaultTextMarkerColor);
    mrk->setBackgroundColor(defaultTextMarkerBackground);
    return mrk;
}

void Graph::insertLegend(const QStringList &lst, int fileVersion)
{
    legendMarkerID = insertTextMarker(lst, fileVersion);
}

long Graph::insertTextMarker(const QStringList &list, int fileVersion)
{
    QStringList fList = list;
    Legend *mrk = new Legend(d_plot);
    long key = d_plot->insertMarker(mrk);

    int texts = d_texts.size();
    d_texts.resize(++texts);
    d_texts[texts - 1] = key;

    if (fileVersion < 86)
        mrk->setOrigin(QPoint(fList[1].toInt(), fList[2].toInt()));
    else
        mrk->setOriginCoord(fList[1].toDouble(), fList[2].toDouble());

    QFont fnt = savedFont(fList[3], fList[4], fList[5], fList[6]);
    fnt.setUnderline(fList[7].toInt());
    fnt.setStrikeOut(fList[8].toInt());
    mrk->setFont(fnt);

    mrk->setAngle(fList[11].toInt());

    QString text = QString();
    if (fileVersion < 71) {
        int bkg = fList[10].toInt();
        if (bkg <= 2)
            mrk->setFrameStyle(bkg);
        else if (bkg == 3) {
            mrk->setFrameStyle(0);
            mrk->setBackgroundColor(QColor(255, 255, 255));
        } else if (bkg == 4) {
            mrk->setFrameStyle(0);
            mrk->setBackgroundColor(QColor(Qt::black));
        }

        int n = (int)fList.count();
        for (int i = 0; i < n - 12; i++)
            text += fList[12 + i] + "\n";
    } else if (fileVersion < 90) {
        mrk->setTextColor(QColor(COLORVALUE(fList[9])));
        mrk->setFrameStyle(fList[10].toInt());
        mrk->setBackgroundColor(QColor(COLORVALUE(fList[12])));

        int n = (int)fList.count();
        for (int i = 0; i < n - 13; i++)
            text += fList[13 + i] + "\n";
    } else {
        mrk->setTextColor(QColor(COLORVALUE(fList[9])));
        mrk->setFrameStyle(fList[10].toInt());
        QColor c = QColor(COLORVALUE(fList[12]));
        c.setAlpha(fList[13].toInt());
        mrk->setBackgroundColor(c);

        int n = (int)fList.count();
        for (int i = 0; i < n - 14; i++)
            text += fList[14 + i] + "\n";
    }
    mrk->setText(text.trimmed());
    return key;
}

void Graph::addArrow(QStringList list, int fileVersion)
{
    ArrowMarker *mrk = new ArrowMarker();
    long mrkID = d_plot->insertMarker(mrk);
    int linesOnPlot = (int)d_lines.size();
    d_lines.resize(++linesOnPlot);
    d_lines[linesOnPlot - 1] = mrkID;

    if (fileVersion < 86) {
        mrk->setStartPoint(QPoint(list[1].toInt(), list[2].toInt()));
        mrk->setEndPoint(QPoint(list[3].toInt(), list[4].toInt()));
    } else
        mrk->setBoundingRect(list[1].toDouble(), list[2].toDouble(), list[3].toDouble(),
                             list[4].toDouble());

    mrk->setWidth(list[5].toInt());
    mrk->setColor(QColor(COLORVALUE(list[6])));
    mrk->setStyle(getPenStyle(list[7]));
    mrk->drawEndArrow(list[8] == "1");
    mrk->drawStartArrow(list[9] == "1");
    if (list.count() > 10) {
        mrk->setHeadLength(list[10].toInt());
        mrk->setHeadAngle(list[11].toInt());
        mrk->fillArrowHead(list[12] == "1");
    }
    if (list.count() > 13) {
        mrk->setCapStyle(static_cast<Qt::PenCapStyle>(list[13].toInt()));
        mrk->setJoinStyle(static_cast<Qt::PenJoinStyle>(list[14].toInt()));
        QVector<qreal> customDash;
        for (auto v : list[15].split(" "))
            customDash << v.toDouble();
        QPen pen = mrk->linePen();
        if (mrk->style() == Qt::CustomDashLine)
            pen.setDashPattern(customDash);
        mrk->setLinePen(pen);
    }
}

void Graph::addArrow(ArrowMarker *mrk)
{
    ArrowMarker *aux = new ArrowMarker();
    int linesOnPlot = (int)d_lines.size();
    d_lines.resize(++linesOnPlot);
    d_lines[linesOnPlot - 1] = d_plot->insertMarker(aux);

    aux->setBoundingRect(mrk->startPointCoord().x(), mrk->startPointCoord().y(),
                         mrk->endPointCoord().x(), mrk->endPointCoord().y());
    aux->setWidth(mrk->width());
    aux->setColor(mrk->color());
    aux->setStyle(mrk->style());
    aux->drawEndArrow(mrk->hasEndArrow());
    aux->drawStartArrow(mrk->hasStartArrow());
    aux->setHeadLength(mrk->headLength());
    aux->setHeadAngle(mrk->headAngle());
    aux->fillArrowHead(mrk->filledArrowHead());
}

ArrowMarker *Graph::arrow(long id)
{
    return (ArrowMarker *)d_plot->marker(id);
}

ImageMarker *Graph::imageMarker(long id)
{
    return (ImageMarker *)d_plot->marker(id);
}

Legend *Graph::textMarker(long id)
{
    return (Legend *)d_plot->marker(id);
}

long Graph::insertTextMarker(Legend *mrk)
{
    Legend *aux = new Legend(d_plot);
    selectedMarker = d_plot->insertMarker(aux);
    if (d_markers_selector)
        delete d_markers_selector;

    int texts = d_texts.size();
    d_texts.resize(++texts);
    d_texts[texts - 1] = selectedMarker;

    aux->setTextColor(mrk->textColor());
    aux->setBackgroundColor(mrk->backgroundColor());
    aux->setOriginCoord(mrk->xValue(), mrk->yValue());
    aux->setFont(mrk->font());
    aux->setFrameStyle(mrk->frameStyle());
    aux->setAngle(mrk->angle());
    aux->setText(mrk->text());
    return selectedMarker;
}

QString Graph::saveMarkers()
{
    QString s;
    int t = d_texts.size(), l = d_lines.size(), im = d_images.size();
    for (int i = 0; i < im; i++) {
        ImageMarker *mrkI = (ImageMarker *)d_plot->marker(d_images[i]);
        s += "<image>\t";
        s += mrkI->fileName() + "\t";
        s += QString::number(mrkI->xValue(), 'g', 15) + "\t";
        s += QString::number(mrkI->yValue(), 'g', 15) + "\t";
        s += QString::number(mrkI->right(), 'g', 15) + "\t";
        s += QString::number(mrkI->bottom(), 'g', 15) + "</image>\n";
    }

    for (int i = 0; i < l; i++) {
        ArrowMarker *mrkL = (ArrowMarker *)d_plot->marker(d_lines[i]);
        s += "<line>\t";

        QPointF sp = mrkL->startPointCoord();
        s += (QString::number(sp.x(), 'g', 15)) + "\t";
        s += (QString::number(sp.y(), 'g', 15)) + "\t";

        QPointF ep = mrkL->endPointCoord();
        s += (QString::number(ep.x(), 'g', 15)) + "\t";
        s += (QString::number(ep.y(), 'g', 15)) + "\t";

        s += QString::number(mrkL->width()) + "\t";
        s += COLORNAME(mrkL->color()) + "\t";
        s += penStyleName(mrkL->style()) + "\t";
        s += QString::number(mrkL->hasEndArrow()) + "\t";
        s += QString::number(mrkL->hasStartArrow()) + "\t";
        s += QString::number(mrkL->headLength()) + "\t";
        s += QString::number(mrkL->headAngle()) + "\t";
        s += QString::number(mrkL->filledArrowHead()) + "\t";
        s += QString::number(static_cast<int>(mrkL->capStyle())) + "\t";
        s += QString::number(static_cast<int>(mrkL->joinStyle())) + "\t";
        QStringList customDash;
        for (auto v : mrkL->linePen().dashPattern())
            customDash << QString::number(v);
        s += customDash.join(" ");
        s += "</line>\n";
    }

    for (int i = 0; i < t; i++) {
        Legend *mrk = (Legend *)d_plot->marker(d_texts[i]);
        if (d_texts[i] != legendMarkerID)
            s += "<text>\t";
        else
            s += "<legend>\t";

        s += QString::number(mrk->xValue(), 'g', 15) + "\t";
        s += QString::number(mrk->yValue(), 'g', 15) + "\t";

        QFont f = mrk->font();
        s += f.family() + "\t";
        s += QString::number(f.pointSize()) + "\t";
        s += QString::number(f.weight()) + "\t";
        s += QString::number(f.italic()) + "\t";
        s += QString::number(f.underline()) + "\t";
        s += QString::number(f.strikeOut()) + "\t";
        s += COLORNAME(mrk->textColor()) + "\t";
        s += QString::number(mrk->frameStyle()) + "\t";
        s += QString::number(mrk->angle()) + "\t";
        s += COLORNAME(mrk->backgroundColor()) + "\t";
        s += QString::number(mrk->backgroundColor().alpha()) + "\t";
        QStringList textList = mrk->text().split("\n", Qt::KeepEmptyParts);
        s += textList.join("\t");
        if (d_texts[i] != legendMarkerID)
            s += "</text>\n";
        else
            s += "</legend>\n";
    }
    return s;
}

double Graph::selectedXStartValue()
{
    if (d_range_selector)
        return d_range_selector->minXValue();
    else
        return 0;
}

double Graph::selectedXEndValue()
{
    if (d_range_selector)
        return d_range_selector->maxXValue();
    else
        return 0;
}

QwtPlotItem *Graph::plotItem(int index)
{
    if (!n_curves || index >= n_curves || index < 0)
        return 0;

    return d_plot->plotItem(c_keys[index]);
}

int Graph::plotItemIndex(QwtPlotItem *it) const
{
    for (int i = 0; i < n_curves; i++) {
        if (d_plot->plotItem(c_keys[i]) == it)
            return i;
    }
    return -1;
}

QwtPlotCurve *Graph::curve(int index) const
{
    if (!n_curves || index >= n_curves || index < 0)
        return 0;

    return d_plot->curve(c_keys[index]);
}

int Graph::curveIndex(QwtPlotCurve *c) const
{
    return plotItemIndex(c);
}

int Graph::range(const int index, double& start, double& end) const
{
    if (d_range_selector && d_range_selector->selectedCurve() == curve(index)) {
        start = d_range_selector->minXValue();
        end = d_range_selector->maxXValue();
        return d_range_selector->dataSize();
    } else {
    QwtPlotCurve *c = curve(index);
        if (!c) return 0;
        // the range of the data: PlotCurve::boundingRect() adds a margin for the symbols
        const QRectF r = c->QwtPlotCurve::boundingRect();
        start = r.left();
        end = r.right();
        return c->dataSize();
    }
}

CurveLayout Graph::initCurveLayout()
{
    CurveLayout cl;
    cl.connectType = 1;
    cl.lStyle = 0;
    cl.lWidth = 1;
    cl.sSize = 7;
    cl.sType = 0;
    cl.filledArea = 0;
    cl.aCol = 0;
    cl.aStyle = 0;
    cl.lCol = 0;
    cl.penWidth = 1;
    cl.symCol = 0;
    cl.fillCol = 0;
    return cl;
}

CurveLayout Graph::initCurveLayout(int style, int curves)
{
    int i = n_curves - 1;

    CurveLayout cl = initCurveLayout();
    int color;
    guessUniqueCurveLayout(color, cl.sType);

    cl.lCol = color;
    cl.symCol = color;
    cl.fillCol = color;

    if (style == Graph::Line)
        cl.sType = 0;
    else if (style == Graph::VerticalDropLines)
        cl.connectType = 2;
    else if (style == Graph::HorizontalSteps || style == Graph::VerticalSteps) {
        cl.connectType = 3;
        cl.sType = 0;
    } else if (style == Graph::Spline)
        cl.connectType = 5;
    else if (curves && (style == Graph::VerticalBars || style == Graph::HorizontalBars)) {
        cl.filledArea = 1;
        cl.lCol = 0; // black color pen
        cl.aCol = i + 1;
        cl.sType = 0;
        if (style == Graph::VerticalBars || style == Graph::HorizontalBars) {
            // the last curve may be another one, for example error bars, when the kind of a curve is changed
            if (auto *b = dynamic_cast<QwtBarCurve *>(curve(i))) {
                b->setGap(qRound(100 * (1 - 1.0 / (double)curves)));
                b->setOffset(-50 * (curves - 1) + i % curves * 100);
            }
        }
    } else if (style == Graph::Histogram) {
        cl.filledArea = 1;
        cl.lCol = i + 1; // start with red color pen
        cl.aCol = i + 1; // start with red fill color
        cl.aStyle = 4;
        cl.sType = 0;
    } else if (style == Graph::Area) {
        cl.filledArea = 1;
        cl.aCol = color;
        cl.sType = 0;
    }
    return cl;
}

bool Graph::canConvertTo(QwtPlotCurve *c, CurveType type)
{
    if (!c)
        return false;
    // conversion between VectXYXY and VectXYAM is possible, but not implemented
    if (dynamic_cast<VectorCurve *>(c))
        return false;
    // conversion between Pie, Histogram and Box should be possible (all of them take one input
    // column), but lots of special-casing in ApplicationWindow and Graph makes this very difficult
    if (dynamic_cast<QwtPieCurve *>(c) || dynamic_cast<QwtHistogram *>(c)
        || dynamic_cast<BoxCurve *>(c))
        return false;
    // converting error bars doesn't make sense
    if (dynamic_cast<QwtErrorPlotCurve *>(c))
        return false;
    // line/symbol, area and bar curves can be converted to each other
    if (dynamic_cast<DataCurve *>(c))
        return type == Line || type == Scatter || type == LineSymbols || type == VerticalBars
                || type == HorizontalBars || type == HorizontalSteps || type == VerticalSteps
                || type == Area || type == VerticalDropLines || type == Spline;
    return false;
}

void Graph::setCurveType(int curve_index, CurveType type, bool update)
{
    if (curve_index >= c_type.size())
        return;
    CurveType old_type = static_cast<CurveType>(c_type[curve_index]);
    // nothing changed
    if (type == old_type)
        return;
    if ((type == VectXYXY || type == VectXYAM) && (old_type == VectXYXY || old_type == VectXYAM)) {
        // the same columns, read as the end point or as the angle and the length
        auto *v = static_cast<VectorCurve *>(curve(curve_index));
        if (!v)
            return;
        v->setType(type);
        c_type[curve_index] = type;
        v->loadData();
        if (update)
            updatePlot();
        return;
    }
    // not all types can be modified cleanly
    if (type != Line && type != Scatter && type != LineSymbols && type != VerticalBars
        && type != Area && type != VerticalDropLines && type != Spline && type != HorizontalSteps
        && type != HorizontalBars && type != VerticalSteps)
        return;
    if (old_type != Line && old_type != Scatter && old_type != LineSymbols
        && old_type != VerticalBars && old_type != Area && old_type != VerticalDropLines
        && old_type != Spline && old_type != HorizontalSteps && old_type != HorizontalBars
        && old_type != VerticalSteps)
        return;

    if (type == VerticalBars || type == HorizontalBars || old_type == VerticalBars
        || old_type == HorizontalBars) {
        // bar curves are represented by a different class than the other curve types, which makes
        // changing from/to horizontal or vertical bars more difficult
        auto *old_curve = dynamic_cast<DataCurve *>(curve(curve_index));
        if (!old_curve || !old_curve->table()) // a function has no columns to make bars of
            return;
        DataCurve *new_curve = 0;
        switch (type) {
        case Histogram:
        case Box:
        case Pie:
            return;
        case VerticalBars:
            new_curve = new QwtBarCurve(QwtBarCurve::Vertical, old_curve->table(),
                                        old_curve->xColumnName(), old_curve->yColumnName(),
                                        old_curve->startRow(), old_curve->endRow());
            new_curve->setStyle(QwtPlotCurve::UserCurve);
            break;
        case HorizontalBars:
            new_curve = new QwtBarCurve(QwtBarCurve::Horizontal, old_curve->table(),
                                        old_curve->xColumnName(), old_curve->yColumnName(),
                                        old_curve->startRow(), old_curve->endRow());
            new_curve->setStyle(QwtPlotCurve::UserCurve);
            break;
        default:
            new_curve = new DataCurve(old_curve->table(), old_curve->xColumnName(),
                                      old_curve->yColumnName(), old_curve->startRow(),
                                      old_curve->endRow());
            break;
        }

        new_curve->setAxes(old_curve->xAxis(), old_curve->yAxis());
        const bool visible = old_curve->isVisible();
        const QList<DataCurve *> errors = old_curve->errorBarsList();
        if (int i = d_fit_curves.indexOf(old_curve); i >= 0)
            d_fit_curves.replace(i, new_curve);

        d_plot->replaceCurve(c_keys[curve_index], new_curve);
        new_curve->loadData();
        for (DataCurve *e : errors) // they stay, with the new curve
            if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(e))
                er->setMasterCurve(new_curve);
        new_curve->setVisible(visible);

        if (d_range_selector && old_curve == d_range_selector->selectedCurve())
            d_range_selector->setSelectedCurve(new_curve);
    }

    c_type[curve_index] = type;
    if (!update)
        return;

    CurveLayout cl = initCurveLayout(type, 1);
    updateCurveLayout(curve_index, &cl);
    updatePlot();
}

void Graph::updateCurveLayout(int index, const CurveLayout *cL)
{
    DataCurve *c = (DataCurve *)this->curve(index);
    if (!c)
        return;
    if (c_type.isEmpty() || index < 0 || index >= (int)c_type.size())
        return;

    QPen pen = QPen(ColorButton::color(cL->symCol), cL->penWidth, Qt::SolidLine);
    if (cL->symbolFill)
        c->setSymbol(Symbol(SymbolBox::style(cL->sType), QBrush(ColorButton::color(cL->fillCol)),
                               pen, QSize(cL->sSize, cL->sSize)));
    else
        c->setSymbol(
                QwtSymbol(SymbolBox::style(cL->sType), QBrush(), pen, QSize(cL->sSize, cL->sSize)));

    // custom dash pattern
    pen = QPen(ColorButton::color(cL->lCol), cL->lWidth, getPenStyle(cL->lStyle));
    pen.setCapStyle(static_cast<Qt::PenCapStyle>(cL->lCapStyle));
    pen.setJoinStyle(static_cast<Qt::PenJoinStyle>(cL->lJoinStyle));
    QVector<qreal> customDash;
    for (auto v : (cL->lCustomDash).split(" ", Qt::SkipEmptyParts))
        customDash << v.toDouble();
    if (pen.style() == Qt::CustomDashLine)
        pen.setDashPattern(customDash);
    c->setPen(pen);

    int style = c_type[index];
    if (style == Scatter)
        c->setStyle(QwtPlotCurve::NoCurve);
    else if (style == Spline) {
        c->setStyle(QwtPlotCurve::Lines);
        c->setCurveAttribute(QwtPlotCurve::Fitted, true);
    } else if (style == VerticalSteps) {
        c->setStyle(QwtPlotCurve::Steps);
        c->setCurveAttribute(QwtPlotCurve::Inverted, true);
    } else
        c->setStyle(curveStyleFromInt(cL->connectType));

    QBrush brush = QBrush(ColorButton::color(cL->aCol));
    if (cL->filledArea)
        brush.setStyle(getBrushStyle(cL->aStyle));
    else
        brush.setStyle(Qt::NoBrush);
    c->setBrush(brush);
}

void Graph::updateErrorBars(QwtErrorPlotCurve *er, bool xErr, int width, int cap, const QColor &c,
                            bool plus, bool minus, bool through, bool band, int opacity)
{
    if (!er)
        return;

    if (er->width() == width && er->capLength() == cap && er->color() == c && er->plusSide() == plus
        && er->minusSide() == minus && er->throughSymbol() == through && er->xErrors() == xErr
        && er->isBand() == band && er->bandOpacity() == opacity)
        return;

    er->setWidth(width);
    er->setCapLength(cap);
    er->setColor(c);
    er->setXErrors(xErr);
    er->drawThroughSymbol(through);
    er->drawPlusSide(plus);
    er->drawMinusSide(minus);
    er->setBand(band, opacity);

    d_plot->replot();
    emit modifiedGraph();
}

bool Graph::addErrorBars(const QString &yColName, Table *errTable, const QString &errColName,
                         int type, int width, int cap, const QColor &color, bool through,
                         bool minus, bool plus, bool band, int opacity)
{
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < n_curves; i++) {
        DataCurve *c = (DataCurve *)d_plot->curve(keys[i]);
        if (c && c->title().text() == yColName && c_type[i] != ErrorBars) {
            return addErrorBars(c->xColumnName(), yColName, errTable, errColName, type, width, cap,
                                color, through, minus, plus, band, opacity);
        }
    }
    return false;
}

bool Graph::addErrorBars(const QString &xColName, const QString &yColName, Table *errTable,
                         const QString &errColName, int type, int width, int cap,
                         const QColor &color, bool through, bool minus, bool plus, bool band, int opacity)
{
    DataCurve *master_curve = masterCurve(xColName, yColName);
    if (!master_curve)
        return false;

    // the full name ("Table1_err"): a project file has nothing else to find the table by
    const int errCol = errTable ? errTable->colIndex(errColName) : -1;
    if (errCol < 0)
        return false;

    QwtErrorPlotCurve *er =
            new QwtErrorPlotCurve(type, errTable, errTable->colName(errCol));
    er->setMasterCurve(master_curve);
    er->setCapLength(cap);
    er->setColor(color);
    er->setWidth(width);
    er->drawPlusSide(plus);
    er->drawMinusSide(minus);
    er->drawThroughSymbol(through);
    er->setBand(band, opacity);

    c_type.resize(++n_curves);
    c_type[n_curves - 1] = ErrorBars;

    c_keys.resize(n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(er);

    updatePlot();
    return true;
}

//! "Table1_2" of "2": a project file has nothing else to find the table by
static QString fullColumnName(Table *w, const QString &name)
{
    const int col = w->colIndex(name);
    return col >= 0 ? w->colName(col) : name;
}

void Graph::plotPie(Table *w, const QString &name, const QPen &pen, int brush, int size,
                    int firstColor, int startRow, int endRow, bool visible)
{
    if (endRow < 0)
        endRow = w->numRows() - 1;

    QwtPieCurve *pieCurve = new QwtPieCurve(w, name, startRow, endRow);
    pieCurve->loadData();
    pieCurve->setPen(pen);
    pieCurve->setRay(size);
    pieCurve->setFirstColor(firstColor);
    pieCurve->setBrushStyle(getBrushStyle(brush));
    pieCurve->setVisible(visible);

    c_keys.resize(++n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(pieCurve);

    c_type.resize(n_curves);
    c_type[n_curves - 1] = Pie;
}

void Graph::plotPie(Table *w, const QString &name, int startRow, int endRow)
{
    int ycol = w->colIndex(name);
    int size = 0;
    double sum = 0.0;

    Column *y_col_ptr = w->column(ycol);
    auto yColType = w->columnType(ycol);

    if (endRow < 0)
        endRow = w->numRows() - 1;

    for (int i = 0; i < QwtPlot::axisCnt; i++)
        d_plot->enableAxis(i, false);
    scalePicker->refresh();

    d_plot->setTitle(QString());

    static_cast<QwtPlotCanvas *>(d_plot->canvas())->setLineWidth(1);

    QVarLengthArray<double> Y(abs(endRow - startRow) + 1);
    for (int row = startRow; row <= endRow && row < y_col_ptr->rowCount(); row++) {
        if (!y_col_ptr->isSkipped(row)) {
            if (yColType == SciDAVis::ColumnMode::Text) {
                QString yval = y_col_ptr->textAt(row);
                bool valid_data = true;
                Y[size] = QLocale().toDouble(yval, &valid_data);
                if (!valid_data)
                    continue;
            } else
                Y[size] = y_col_ptr->valueAt(row);

            sum += Y[size];
            size++;
        }
    }
    if (!size)
        return;
    Y.resize(size);

    QwtPieCurve *pieCurve = new QwtPieCurve(w, fullColumnName(w, name), startRow, endRow);
    pieCurve->setData(Y.data(), Y.data(), size);

    c_keys.resize(++n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(pieCurve);

    c_type.resize(n_curves);
    c_type[n_curves - 1] = Pie;

    // This has to be synced with QwtPieCurve::drawPie() for now... until we have a clean solution.
    QRect canvas_rect = d_plot->plotLayout()->canvasRect().toRect();
    float radius = 0.45 * qMin(canvas_rect.width(), canvas_rect.height());

    double PI = 4 * atan(1.0);
    double angle = 90;

    for (int i = 0; i < size; i++) {
        const double value = Y[i] / sum * 360;
        double alabel = (angle - value * 0.5) * PI / 180.0;

        Legend *aux = new Legend(d_plot);
        aux->setFrameStyle(0);
        aux->setText(QString::number(Y[i] / sum * 100, 'g', 2) + "%");

        int texts = d_texts.size();
        d_texts.resize(++texts);
        d_texts[texts - 1] = d_plot->insertMarker(aux);

        aux->setOrigin(canvas_rect.center()
                       + QPoint(int(radius * cos(alabel) - 0.5 * aux->rect().width()),
                                int(-radius * sin(alabel) - 0.5 * aux->rect().height())));

        angle -= value;
    }

    if (legendMarkerID >= 0) {
        Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
        if (mrk) {
            QString text = "";
            for (int i = 0; i < size; i++) {
                text += "\\p{";
                text += QString::number(i + 1);
                text += "} ";
                text += QString::number(i + 1);
                text += "\n";
            }
            mrk->setText(text);
        }
    }

    d_plot->replot();
    updateScale();
}

bool Graph::plotHistogram(Table *w, QStringList names, int startRow, int endRow)
{
    if (!w)
        return false;
    if (endRow < 0 || endRow >= w->numRows())
        endRow = w->numRows() - 1;

    bool success = false;
    foreach (QString col, names) {
        Column *col_ptr = w->column(col);
        if (!col_ptr || col_ptr->columnMode() != SciDAVis::ColumnMode::Numeric)
            continue;

        QwtHistogram *c = new QwtHistogram(w, fullColumnName(w, col), startRow, endRow);
        c->loadData();
        c->setStyle(QwtPlotCurve::UserCurve);

        c_type.resize(++n_curves);
        c_type[n_curves - 1] = Histogram;
        c_keys.resize(n_curves);
        c_keys[n_curves - 1] = d_plot->insertCurve(c);

        CurveLayout cl = initCurveLayout(Histogram, names.size());
        updateCurveLayout(n_curves - 1, &cl);

        addLegendItem(col);

        success = true;
    }

    return success;
}

void Graph::insertPlotItem(QwtPlotItem *i, int type)
{
    c_type.resize(++n_curves);
    c_type[n_curves - 1] = type;

    c_keys.resize(n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(i);

    if (i->rtti() != QwtPlotItem::Rtti_PlotSpectrogram)
        addLegendItem(i->title().text());
}

bool Graph::insertCurvesList(Table *w, const QStringList &names, int style, int lWidth, int sSize,
                             int startRow, int endRow)
{
    if (style == Graph::Pie)
        plotPie(w, names[0], startRow, endRow);
    else if (style == Box)
        plotBoxDiagram(w, names, startRow, endRow);
    else if (style == Histogram)
        plotHistogram(w, names, startRow, endRow);
    else if (style == Graph::VectXYXY || style == Graph::VectXYAM)
        plotVectorCurve(w, names, style, startRow, endRow);
    else {
        QStringList errorCurves, otherCurves;
        foreach (QString col, names) {
            int colIndex = w->colIndex(col);
            if (colIndex < 0)
                continue;
            switch (w->colPlotDesignation(colIndex)) {
            case SciDAVis::xErr:
            case SciDAVis::yErr:
                errorCurves << col;
                break;
            default:
                otherCurves << col;
                break;
            }
        }
        QStringList lst = otherCurves + errorCurves;

        for (int i = 0; i < lst.size(); i++) {
            CurveType type_of_i;
            int j = w->colIndex(lst[i]);
            if (j < 0)
                continue;
            bool ok = false;
            if (i >= otherCurves.size()) {
                type_of_i = ErrorBars;
                int ycol = -1;
                for (int k = j - 1; k >= 0; k--) {
                    if (w->colPlotDesignation(k) == SciDAVis::Y) {
                        ycol = k;
                        break;
                    }
                }
                if (ycol < 0)
                    ycol = w->colY(w->colIndex(lst[i]));
                if (ycol < 0)
                    return false;

                if (w->colPlotDesignation(j) == SciDAVis::xErr)
                    ok = addErrorBars(w->colName(ycol), w, lst[i],
                                      (int)QwtErrorPlotCurve::Horizontal);
                else
                    ok = addErrorBars(w->colName(ycol), w, lst[i]);
            } else {
                type_of_i = (CurveType)style;
                ok = insertCurve(w, lst[i], style, startRow, endRow);
            }

            if (ok) {
                CurveLayout cl = initCurveLayout(type_of_i, otherCurves.size());
                cl.sSize = sSize;
                cl.lWidth = lWidth;
                updateCurveLayout(n_curves - 1, &cl);
            } else
                return false;
        }
    }
    updatePlot();
    return true;
}

bool Graph::insertCurve(Table *w, const QString &name, int style, int startRow, int endRow)
{ // provided for convenience
    int ycol = w->colIndex(name);
    int xcol = w->colX(ycol);

    bool succes = insertCurve(w, w->colName(xcol), w->colName(ycol), style, startRow, endRow);
    if (succes)
        emit modifiedGraph();
    return succes;
}

bool Graph::insertCurve(Table *w, int xcol, const QString &name, int style)
{
    return insertCurve(w, w->colName(xcol), w->colName(w->colIndex(name)), style);
}

bool Graph::insertCurve(Table *w, const QString &xColName, const QString &yColName, int style,
                        int startRow, int endRow)
{
    if (!w)
        return false;
    const QString xName = fullColumnName(w, xColName), yName = fullColumnName(w, yColName);
    DataCurve *c = 0;

    switch (style) {
    case Histogram:
    case Box:
    case Pie:
    case ErrorBars: // these need more than two columns or a matrix
    case VectXYXY:
    case VectXYAM:
    case ColorMap:
    case GrayMap:
    case ContourMap:
    case Function:
        return false;
    case VerticalBars:
        c = new QwtBarCurve(QwtBarCurve::Vertical, w, xName, yName, startRow, endRow);
        c->setStyle(QwtPlotCurve::UserCurve);
        break;
    case HorizontalBars:
        c = new QwtBarCurve(QwtBarCurve::Horizontal, w, xName, yName, startRow, endRow);
        c->setStyle(QwtPlotCurve::UserCurve);
        break;
    default:
        c = new DataCurve(w, xName, yName, startRow, endRow);
        break;
    };

    c_type.resize(++n_curves);
    c_type[n_curves - 1] = style;
    c_keys.resize(n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(c);

    c->setPen(QPen(Qt::black, widthLine));

    if (!c->loadData())
        return false;

    addLegendItem(yName);
    updatePlot();

    return true;
}

void Graph::plotVectorCurve(Table *w, const QStringList &colList, int style, int startRow,
                            int endRow)
{
    if (colList.count() != 4)
        return;

    if (endRow < 0)
        endRow = w->numRows() - 1;

    QStringList names;
    for (const QString &name : colList)
        names << fullColumnName(w, name);
    VectorCurve *v = 0;
    if (style == VectXYAM)
        v = new VectorCurve(VectorCurve::XYAM, w, names[0], names[1], names[2], names[3],
                            startRow, endRow);
    else
        v = new VectorCurve(VectorCurve::XYXY, w, names[0], names[1], names[2], names[3],
                            startRow, endRow);

    if (!v)
        return;

    v->loadData();
    v->setStyle(QwtPlotCurve::NoCurve);

    c_type.resize(++n_curves);
    c_type[n_curves - 1] = style;

    c_keys.resize(n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(v);

    addLegendItem(names[1]);
    updatePlot();
}

void Graph::updateVectorsLayout(int curve, const QColor &color, int width, int arrowLength,
                                int arrowAngle, bool filled, int position,
                                const QString &xEndColName, const QString &yEndColName)
{
    VectorCurve *vect = (VectorCurve *)this->curve(curve);
    if (!vect)
        return;

    vect->setColor(color);
    vect->setWidth(width);
    vect->setHeadLength(arrowLength);
    vect->setHeadAngle(arrowAngle);
    vect->fillArrowHead(filled);
    vect->setPosition(position);

    if (!xEndColName.isEmpty() && !yEndColName.isEmpty())
        vect->setVectorEnd(xEndColName, yEndColName);

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::updatePlot()
{
    if (m_autoscale && !zoomOn() && d_active_tool == NULL)
        autoScaleAxes();

    d_plot->replot();
    updateMarkersBoundingRect();
    updateSecondaryAxis(QwtPlot::xTop);
    updateSecondaryAxis(QwtPlot::yRight);

    if (isPiePlot()) {
        QwtPieCurve *c = (QwtPieCurve *)curve(0);
        c->updateBoundingRect();
    }

    d_plot->replot();
    d_zoomer[0]->setZoomBase();
    d_zoomer[1]->setZoomBase();
}

void Graph::updateScale()
{
    const QwtScaleDiv *scDiv = &d_plot->axisScaleDiv(QwtPlot::xBottom);
    QList<double> lst = scDiv->ticks(QwtScaleDiv::MajorTick);
    if (lst.size() < 2)
        return;

    double step = fabs(lst[1] - lst[0]);

    if (!m_autoscale)
#if QWT_VERSION >= 0x050200
        d_plot->setAxisScale(QwtPlot::xBottom, scDiv->lowerBound(), scDiv->upperBound(), step);
#else
        d_plot->setAxisScale(QwtPlot::xBottom, scDiv->lBound(), scDiv->hBound(), step);
#endif

    scDiv = &d_plot->axisScaleDiv(QwtPlot::yLeft);
    lst = scDiv->ticks(QwtScaleDiv::MajorTick);
    if (lst.size() < 2)
        return;

    step = fabs(lst[1] - lst[0]);

    if (!m_autoscale)
#if QWT_VERSION >= 0x050200
        d_plot->setAxisScale(QwtPlot::yLeft, scDiv->lowerBound(), scDiv->upperBound(), step);
#else
        d_plot->setAxisScale(QwtPlot::yLeft, scDiv->lBound(), scDiv->hBound(), step);
#endif

    d_plot->replot();
    updateMarkersBoundingRect();
    updateSecondaryAxis(QwtPlot::xTop);
    updateSecondaryAxis(QwtPlot::yRight);

    d_plot->replot(); // TODO: avoid 2nd replot!
}

void Graph::setBarsGap(int curve, int gapPercent, int offset)
{
    auto *bars = dynamic_cast<QwtBarCurve *>(this->curve(curve));
    if (!bars)
        return;

    if (bars->gap() == gapPercent && bars->offset() == offset)
        return;

    bars->setGap(gapPercent);
    bars->setOffset(offset);
}

void Graph::removePie()
{
    if (legendMarkerID >= 0) {
        Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
        if (mrk)
            mrk->setText({});
    }

    d_plot->removeCurve(c_keys[0]);
    d_plot->replot();

    c_keys.resize(0);
    c_type.resize(0);
    n_curves = 0;
    emit modifiedGraph();
}

void Graph::removeCurves(const QString &s)
{
    // a whole name of the list "T_1(X),T_2(Y)", not a part of one: "T_2" is not "T_2-a"
    const QRegularExpression re("(^|,)" + QRegularExpression::escape(s) + "(\\(|,|$)");
    for (int i = n_curves - 1; i >= 0; --i) {
        QwtPlotItem *it = plotItem(i);
        if (!it)
            continue;

        if (it->title().text() == s) {
            removeCurve(i);
            continue;
        }

        if (it->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        if (((PlotCurve *)it)->type() == Function)
            continue;

        if (((DataCurve *)it)->plotAssociation().contains(re))
            removeCurve(i);
    }
    d_plot->replot();
}

void Graph::removeCurve(const QString &s)
{
    removeCurve(plotItemsList().indexOf(s));
}

void Graph::removeCurve(int index)
{
    if (index < 0 || index >= n_curves)
        return;

    QwtPlotItem *it = plotItem(index);
    if (!it)
        return;

    removeLegendItem(index);

    if (it->rtti() != QwtPlotItem::Rtti_PlotSpectrogram) {
        if (((PlotCurve *)it)->type() == ErrorBars)
            ((QwtErrorPlotCurve *)it)->detachFromMasterCurve();
        else if (((PlotCurve *)it)->type() != Function)
            ((DataCurve *)it)->clearErrorBars();

        if (d_fit_curves.contains((QwtPlotCurve *)it)) {
            int i = d_fit_curves.indexOf((QwtPlotCurve *)it);
            if (i >= 0 && i < d_fit_curves.size())
                d_fit_curves.removeAt(i);
        }
    }

    if (d_range_selector && curve(index) == d_range_selector->selectedCurve()) {
        if (n_curves > 1 && (index - 1) >= 0)
            d_range_selector->setSelectedCurve(curve(index - 1));
        else if (n_curves > 1 && index + 1 < n_curves)
            d_range_selector->setSelectedCurve(curve(index + 1));
        else
            delete d_range_selector;
    }

    if (d_highlighted_curve_key == c_keys[index]) {
        d_highlighted_curve_key = -1;
        if (d_highlight_item)
            d_highlight_item->setVisible(false);
    }

    d_plot->removeCurve(c_keys[index]);
    n_curves--;

    for (int i = index; i < n_curves; i++) {
        c_type[i] = c_type[i + 1];
        c_keys[i] = c_keys[i + 1];
    }
    c_type.resize(n_curves);
    c_keys.resize(n_curves);
    emit curveRemoved();
    emit modifiedGraph();
}

void Graph::removeLegendItem(int index)
{
    if (legendMarkerID < 0 || c_type[index] == ErrorBars)
        return;

    Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
    if (!mrk)
        return;

    if (isPiePlot()) {
        mrk->setText({});
        return;
    }

    QString text = mrk->text();
    QStringList items = text.split("\n", Qt::SkipEmptyParts);

    if (index >= (int)items.count())
        return;

    QStringList l = items.filter("\\c{" + QString::number(index + 1) + "}");
    if (!l.isEmpty())
        items.removeAll(l[0]); // remove the corresponding legend string
    text = items.join("\n") + "\n";

    QRegularExpression itemCmd("\\\\c\\{(\\d+)\\}");
    QRegularExpressionMatch itemMatch;
    int pos = 0;
    while ((pos = reIndexIn(itemCmd, text, itemMatch, pos)) != -1) {
        int nr = itemMatch.captured(1).toInt();
        if (nr > index) {
            QString subst = QString("\\c{") + QString::number(nr - 1) + "}";
            text.replace(pos, itemMatch.capturedLength(), subst);
            pos += subst.length();
        } else
            pos += itemMatch.capturedLength();
    }

    mrk->setText(text);
}

void Graph::addLegendItem(const QString &colName)
{
    if (legendMarkerID >= 0) {
        Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
        if (mrk) {
            QString text = mrk->text();
            if (text.endsWith("\n", Qt::CaseSensitive))
                text.append("\\c{" + QString::number(curves()) + "}" + colName + "\n");
            else
                text.append("\n\\c{" + QString::number(curves()) + "}" + colName + "\n");

            mrk->setText(text);
        }
    }
}

void Graph::contextMenuEvent(QContextMenuEvent *e)
{
    if (selectedMarker >= 0) {
        emit showMarkerPopupMenu();
        return;
    }

    QPoint pos = d_plot->canvas()->mapFrom(d_plot, e->pos());
    int dist, point = -1;
    const long curve = d_plot->closestCurve(pos.x(), pos.y(), dist, point, true);
    const QwtPlotCurve *c = (QwtPlotCurve *)d_plot->curve(curve);

    if (c && dist < 10) // 10 pixels tolerance
        emit showCurveContextMenu(curve, point);
    else
        emit showContextMenu();

    e->accept();
}

void Graph::closeEvent(QCloseEvent *e)
{
    emit closedGraph();
    e->accept();
}

bool Graph::zoomOn()
{
    return (d_zoomer[0]->isEnabled() || d_zoomer[1]->isEnabled());
}

void Graph::zoomed(const QRectF &)
{
    emit modifiedGraph();
}

void Graph::zoom(bool on)
{
    d_zoomer[0]->setEnabled(on);
    d_zoomer[1]->setEnabled(on);
    for (int i = 0; i < n_curves; i++) {
        QwtPlotItem *it = this->plotItem(i);
        if (it && it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
            Spectrogram *sp = static_cast<Spectrogram *>(it);
            if (sp->colorScaleAxis() == QwtPlot::xBottom || sp->colorScaleAxis() == QwtPlot::yLeft)
                d_zoomer[0]->setEnabled(false);
            else
                d_zoomer[1]->setEnabled(false);
        }
    }

    QCursor cursor = QCursor(QPixmap(":/lens.xpm"), -1, -1);
    if (on)
        d_plot->canvas()->setCursor(cursor);
    else
        d_plot->canvas()->setCursor(Qt::ArrowCursor);
}

void Graph::zoomOut()
{
    d_zoomer[0]->zoom(-1);
    d_zoomer[1]->zoom(-1);

    updateSecondaryAxis(QwtPlot::xTop);
    updateSecondaryAxis(QwtPlot::yRight);
}

static bool isSpectrogramColorAxis(const Graph *g, int axis)
{
    for (int i = 0; i < g->curves(); ++i) {
        if (QwtPlotItem *it = const_cast<Graph *>(g)->plotItem(i)) {
            if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                if (static_cast<Spectrogram *>(it)->colorScaleAxis() == axis)
                    return true;
            } else if (axis == QwtPlot::yRight) {
                if (auto *dc = dynamic_cast<DataCurve *>(it)) {
                    if (!dc->colorColumnName().isEmpty() && dc->showColorBar())
                        return true;
                }
            }
        }
    }
    return false;
}

static bool hasIndependentSecondaryAxis(const Graph *g, int axis)
{
    if (isSpectrogramColorAxis(g, axis))
        return false;
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotItem *it = const_cast<Graph *>(g)->plotItem(i);
        if (!it)
            continue;
        if ((axis == QwtPlot::xTop && it->xAxis() == QwtPlot::xTop)
            || (axis == QwtPlot::yRight && it->yAxis() == QwtPlot::yRight))
            return true;
    }
    return false;
}

static bool applyZoomToAxis(Plot *plot, int axis, double factor, double anchorValue)
{
    if (!plot || factor <= 0.0 || !std::isfinite(factor) || !std::isfinite(anchorValue))
        return false;
    QwtScaleEngine *eng = plot->axisScaleEngine(axis);
    if (!eng)
        return false;
    const QwtScaleDiv div = plot->axisScaleDiv(axis);
    const double lo = div.lowerBound();
    const double hi = div.upperBound();
    const bool inverted = lo > hi;
    const bool isLog = isLogEngine(eng);

    double newLo = lo;
    double newHi = hi;
    if (isLog) {
        if (lo <= 0.0 || hi <= 0.0 || anchorValue <= 0.0)
            return false;
        const double logA = std::log10(anchorValue);
        newLo = std::pow(10.0, logA + (std::log10(lo) - logA) * factor);
        newHi = std::pow(10.0, logA + (std::log10(hi) - logA) * factor);
        if (!std::isfinite(newLo) || !std::isfinite(newHi) || newLo <= 0.0 || newHi <= 0.0
            || newLo == newHi)
            return false;
    } else {
        newLo = anchorValue + (lo - anchorValue) * factor;
        newHi = anchorValue + (hi - anchorValue) * factor;
        const double span = std::abs(newHi - newLo);
        if (!std::isfinite(newLo) || !std::isfinite(newHi) || span < 1e-300 || span > 1e290)
            return false;
    }

    QwtScaleDiv newDiv = eng->divideScale(qMin(newLo, newHi), qMax(newLo, newHi),
                                          plot->axisMaxMajor(axis), plot->axisMaxMinor(axis), 0.0);
    if (inverted)
        newDiv.invert();
    plot->setAxisScaleDiv(axis, newDiv);
    return true;
}

void Graph::zoomAxisAt(int axis, double factor, double anchorValue)
{
    if (isPiePlot() || isSpectrogramColorAxis(this, axis))
        return;
    const GraphAxesSnapshot before = captureAxesSnapshot();
    if (!applyZoomToAxis(d_plot, axis, factor, anchorValue))
        return;

    d_user_step[axis] = 0.0;
    if (axis == QwtPlot::xBottom)
        updateSecondaryAxis(QwtPlot::xTop);
    else if (axis == QwtPlot::yLeft)
        updateSecondaryAxis(QwtPlot::yRight);

    d_plot->replot();
    if (!d_texts.isEmpty() || !d_lines.isEmpty() || !d_images.isEmpty()) {
        updateMarkersBoundingRect();
        d_plot->replot();
    }
    pushAxesUndo(before, tr("Zoom axis"), GraphAxesCommand::ZoomMergeId);
    emit axisScaleChanged(this, axis);
    emit modifiedGraph();
}

void Graph::zoomAt(const QPoint &canvasPos, double factor)
{
    if (isPiePlot() || factor <= 0.0 || !std::isfinite(factor))
        return;

    const GraphAxesSnapshot before = captureAxesSnapshot();
    bool changed = false;
    auto zoomOne = [&](int axis, int px) {
        if (isSpectrogramColorAxis(this, axis))
            return;
        const double anchor = d_plot->invTransform(axis, px);
        if (applyZoomToAxis(d_plot, axis, factor, anchor)) {
            d_user_step[axis] = 0.0;
            changed = true;
        }
    };

    zoomOne(QwtPlot::xBottom, canvasPos.x());
    zoomOne(QwtPlot::yLeft, canvasPos.y());
    if (hasIndependentSecondaryAxis(this, QwtPlot::xTop))
        zoomOne(QwtPlot::xTop, canvasPos.x());
    if (hasIndependentSecondaryAxis(this, QwtPlot::yRight))
        zoomOne(QwtPlot::yRight, canvasPos.y());

    if (!changed)
        return;

    updateSecondaryAxis(QwtPlot::xTop);
    updateSecondaryAxis(QwtPlot::yRight);
    d_plot->replot();
    if (!d_texts.isEmpty() || !d_lines.isEmpty() || !d_images.isEmpty()) {
        updateMarkersBoundingRect();
        d_plot->replot();
    }
    pushAxesUndo(before, tr("Zoom graph"), GraphAxesCommand::ZoomMergeId);
    emit axisScaleChanged(this, QwtPlot::xBottom);
    emit axisScaleChanged(this, QwtPlot::yLeft);
    emit modifiedGraph();
}

void Graph::panBy(const QPoint &deltaPx)
{
    if (isPiePlot() || deltaPx.isNull())
        return;

    bool changed = false;
    auto panOne = [&](int axis, int dpx) {
        if (dpx == 0 || isSpectrogramColorAxis(this, axis))
            return;
        QwtScaleEngine *eng = d_plot->axisScaleEngine(axis);
        if (!eng)
            return;
        const QwtScaleDiv div = d_plot->axisScaleDiv(axis);
        const QwtScaleMap map = d_plot->canvasMap(axis);
        const double newLo = map.invTransform(map.transform(div.lowerBound()) - dpx);
        const double newHi = map.invTransform(map.transform(div.upperBound()) - dpx);
        if (!std::isfinite(newLo) || !std::isfinite(newHi) || newLo == newHi)
            return;
        if (isLogEngine(eng) && (newLo <= 0.0 || newHi <= 0.0))
            return;
        QwtScaleDiv newDiv = eng->divideScale(qMin(newLo, newHi), qMax(newLo, newHi),
                                              d_plot->axisMaxMajor(axis),
                                              d_plot->axisMaxMinor(axis), 0.0);
        if (div.lowerBound() > div.upperBound())
            newDiv.invert();
        d_plot->setAxisScaleDiv(axis, newDiv);
        d_user_step[axis] = 0.0;
        changed = true;
    };

    panOne(QwtPlot::xBottom, deltaPx.x());
    panOne(QwtPlot::yLeft, deltaPx.y());
    if (hasIndependentSecondaryAxis(this, QwtPlot::xTop))
        panOne(QwtPlot::xTop, deltaPx.x());
    if (hasIndependentSecondaryAxis(this, QwtPlot::yRight))
        panOne(QwtPlot::yRight, deltaPx.y());

    if (!changed)
        return;

    updateSecondaryAxis(QwtPlot::xTop);
    updateSecondaryAxis(QwtPlot::yRight);
    d_plot->replot();
    if (!d_texts.isEmpty() || !d_lines.isEmpty() || !d_images.isEmpty()) {
        updateMarkersBoundingRect();
        d_plot->replot();
    }
    emit modifiedGraph();
}

void Graph::drawText(bool on)
{
    QCursor c = QCursor(Qt::IBeamCursor);
    if (on)
        d_plot->canvas()->setCursor(c);
    else
        d_plot->canvas()->setCursor(Qt::ArrowCursor);

    drawTextOn = on;
}

ImageMarker *Graph::addImage(ImageMarker *mrk)
{
    if (!mrk)
        return 0;

    ImageMarker *mrk2 = new ImageMarker(mrk->fileName());

    int imagesOnPlot = d_images.size();
    d_images.resize(++imagesOnPlot);
    d_images[imagesOnPlot - 1] = d_plot->insertMarker(mrk2);

    mrk2->setBoundingRect(mrk->xValue(), mrk->yValue(), mrk->right(), mrk->bottom());
    return mrk2;
}

ImageMarker *Graph::addImage(const QString &fileName)
{
    if (fileName.isEmpty() || !QFile::exists(fileName)) {
        QMessageBox::warning(
                0, tr("File open error"),
                tr("Image file: <p><b> %1 </b><p>does not exist anymore!").arg(fileName));
        return 0;
    }

    ImageMarker *mrk = new ImageMarker(fileName);
    int imagesOnPlot = d_images.size();
    d_images.resize(++imagesOnPlot);
    d_images[imagesOnPlot - 1] = d_plot->insertMarker(mrk);

    QSize picSize = mrk->pixmap().size();
    int w = d_plot->canvas()->width();
    if (picSize.width() > w)
        picSize.setWidth(w);

    int h = d_plot->canvas()->height();
    if (picSize.height() > h)
        picSize.setHeight(h);

    mrk->setSize(picSize);
    d_plot->replot();

    emit modifiedGraph();
    return mrk;
}

void Graph::insertImageMarker(const QStringList &lst, int fileVersion)
{
    QString fn = lst[1];
    if (!QFile::exists(fn)) {
        QMessageBox::warning(0, tr("File open error"),
                             tr("Image file: <p><b> %1 </b><p>does not exist anymore!").arg(fn));
    } else {
        ImageMarker *mrk = new ImageMarker(fn);
        if (!mrk)
            return;

        int imagesOnPlot = d_images.size();
        d_images.resize(++imagesOnPlot);
        d_images[imagesOnPlot - 1] = d_plot->insertMarker(mrk);

        if (fileVersion < 86) {
            mrk->setOrigin(QPoint(lst[2].toInt(), lst[3].toInt()));
            mrk->setSize(QSize(lst[4].toInt(), lst[5].toInt()));
        } else if (fileVersion < 90) {
            double left = lst[2].toDouble();
            double right = left + lst[4].toDouble();
            double top = lst[3].toDouble();
            double bottom = top - lst[5].toDouble();
            mrk->setBoundingRect(left, top, right, bottom);
        } else
            mrk->setBoundingRect(lst[2].toDouble(), lst[3].toDouble(), lst[4].toDouble(),
                                 lst[5].toDouble());
    }
}

void Graph::drawLine(bool on, bool arrow)
{
    drawLineOn = on;
    drawArrowOn = arrow;
    if (!on)
        emit drawLineEnded(true);
}

bool Graph::modifyFunctionCurve(ApplicationWindow *parent, int curve, int type,
                                const QStringList &formulas, const QString &var,
                                QList<double> &ranges, int points)
{
    auto *c = dynamic_cast<FunctionCurve *>(this->curve(curve));
    if (!c)
        return false;

    if (c->functionType() == type && c->variable() == var && c->formulas() == formulas
        && c->startRange() == ranges[0] && c->endRange() == ranges[1] && c->dataSize() == points)
        return true;

    FunctionCurve backup(parent);
    backup.copy(c);
    const int oldPoints = c->dataSize();

    c->setFunctionType((FunctionCurve::FunctionType)type);
    c->setRange(ranges[0], ranges[1]);
    c->setFormulas(formulas);
    c->setVariable(var);
    if (!c->loadData(points)) {
        c->copy(&backup);
        c->loadData(oldPoints);
        return false;
    }

    if (legendMarkerID >= 0) { // update the legend marker
        Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
        if (mrk) {
            QString text = (mrk->text()).replace(backup.legend(), c->legend());
            mrk->setText(text);
        }
    }
    updatePlot();
    emit modifiedGraph();
    return true;
}

QString Graph::generateFunctionName(const QString &name)
{
    int index = 1;
    QString newName = name + QString::number(index);

    QStringList lst;
    for (int i = 0; i < n_curves; i++) {
        PlotCurve *c = (PlotCurve *)this->curve(i);
        if (!c)
            continue;

        if (c->type() == Function)
            lst << c->title().text();
    }

    while (lst.contains(newName)) {
        newName = name + QString::number(++index);
    }
    return newName;
}

bool Graph::addFunctionCurve(ApplicationWindow *parent, int type, const QStringList &formulas,
                             const QString &var, QList<double> &ranges, int points,
                             const QString &title)
{
    QString name;
    if (!title.isEmpty())
        name = title;
    else
        name = generateFunctionName();

    FunctionCurve *c = new FunctionCurve(parent, (FunctionCurve::FunctionType)type, name);
    c->setPen(QPen(QColor(Qt::black), widthLine));
    c->setRange(ranges[0], ranges[1]);
    c->setFormulas(formulas);
    c->setVariable(var);
    if (!c->loadData(points)) {
        delete c;
        return false;
    }

    c_type.resize(++n_curves);
    c_type[n_curves - 1] = Line;

    c_keys.resize(n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(c);

    addLegendItem(c->legend());
    auto ml = qobject_cast<MultiLayer *>(parent->d_workspace.activeSubWindow());
    if (ml &&  ml->status() != MyWidget::Minimized) {
        updatePlot();

        emit modifiedGraph();
    }
    return true;
}

bool Graph::insertFunctionCurve(ApplicationWindow *parent, const QStringList &func_spec, int points,
                                int fileVersion)
{
    int type = FunctionCurve::Normal;
    QStringList formulas;
    QString var, name;
    QList<double> ranges;

    QStringList curve = func_spec[0].split(",");
    if (fileVersion >= 0x000105) {
        // SciDAVis 0.1.4 and 0.2.0 crash when trying to save a function curve;
        // thus, it's safe to assume every version from 0.1.5 on uses the new format,
        // even though 0.2.0 doesn't actually contain the revised code yet
        type = curve[0].toInt();
        const int n = curve.size();
        if (n < 5) // a damaged line
            return false;
        name = curve.mid(1, n - 4).join(","); // a name may have commas
        var = curve[n - 3];
        ranges += curve[n - 2].toDouble();
        ranges += curve[n - 1].toDouble();

        formulas << func_spec.value(1);
        if (type != FunctionCurve::Normal)
            formulas << func_spec.value(2);

    } else if (fileVersion < 87) {
        if (curve[0].startsWith('f')) {
            type = FunctionCurve::Normal;
            formulas += curve[0].section('=', 1, 1);
            var = curve.value(1);
            ranges += curve.value(2).toDouble();
            ranges += curve.value(3).toDouble();
        } else if (curve[0].startsWith('X')) {
            type = FunctionCurve::Parametric;
            formulas += curve[0].section('=', 1, 1);
            formulas += curve.value(1).section('=', 1, 1);
            var = curve.value(2);
            ranges += curve.value(3).toDouble();
            ranges += curve.value(4).toDouble();
        } else if (curve[0].startsWith('R')) {
            type = FunctionCurve::Polar;
            formulas += curve[0].section('=', 1, 1);
            formulas += curve.value(1).section('=', 1, 1);
            var = curve.value(2);
            ranges += curve.value(3).toDouble();
            ranges += curve.value(4).toDouble();
        }
    } else {
        type = curve[0].toInt();
        name = curve.value(1);

        if (type == FunctionCurve::Normal) {
            formulas << curve.value(2);
            var = curve.value(3);
            ranges += curve.value(4).toDouble();
            ranges += curve.value(5).toDouble();
        } else if (type == FunctionCurve::Polar || type == FunctionCurve::Parametric) {
            formulas << curve.value(2);
            formulas << curve.value(3);
            var = curve.value(4);
            ranges += curve.value(5).toDouble();
            ranges += curve.value(6).toDouble();
        }
    }
    if (ranges.size() < 2) // a damaged line
        return false;
    for (QString &formula : formulas)
        formula = savedFormula(formula, true);
    return addFunctionCurve(parent, type, formulas, var, ranges, points, name);
}

void Graph::createTable(const QString &curveName)
{
    if (curveName.isEmpty())
        return;

    const QwtPlotCurve *cv = curve(curveName);
    if (!cv)
        return;

    createTable(cv);
}

void Graph::createTable(const QwtPlotCurve *curve)
{
    if (!curve)
        return;

    QString legend = tr("Data set generated from curve") + ": " + curve->title().text();
    emit createTable(tr("Curve data %1").arg(1), legend, pointsAsColumns(curve));
}

QList<Column *> Graph::pointsAsColumns(const QwtPlotCurve *curve)
{
    const int size = int(curve->dataSize());

    Column *xCol = new Column(tr("1", "curve data table x column name"), SciDAVis::ColumnMode::Numeric);
    Column *yCol = new Column(tr("2", "curve data table y column name"), SciDAVis::ColumnMode::Numeric);
    xCol->setPlotDesignation(SciDAVis::X);
    yCol->setPlotDesignation(SciDAVis::Y);
    for (int i = 0; i < size; i++) {
        const double x = curveX(curve, i), y = curveY(curve, i);
        xCol->setValueAt(i, x);
        yCol->setValueAt(i, y);
        if (!std::isfinite(x))
            xCol->setInvalid(i, true);
        if (!std::isfinite(y))
            yCol->setInvalid(i, true);
    }
    return { xCol, yCol };
}

bool Graph::replaceFunction(int index, Table *t)
{
    auto *f = dynamic_cast<FunctionCurve *>(curve(index));
    if (!f || !t || t->numCols() < 2)
        return false;

    auto *c = new DataCurve(t, t->colName(0), t->colName(1));
    const Symbol symbol = f->symbol();
    const bool fitted = f->testCurveAttribute(QwtPlotCurve::Fitted);
    const bool inverted = f->testCurveAttribute(QwtPlotCurve::Inverted);
    c->setAxes(f->xAxis(), f->yAxis());
    c->setPen(f->pen());
    c->setBrush(f->brush());
    c->setSymbol(symbol);
    c->setStyle(f->style());
    c->setCurveAttribute(QwtPlotCurve::Fitted, fitted);
    c->setCurveAttribute(QwtPlotCurve::Inverted, inverted);
    c->setZ(f->z());

    int type = symbol.style() == QwtSymbol::NoSymbol ? Line : LineSymbols;
    if (f->style() == QwtPlotCurve::NoCurve)
        type = Scatter;
    else if (f->style() == QwtPlotCurve::Sticks)
        type = VerticalDropLines;
    else if (f->style() == QwtPlotCurve::Steps)
        type = inverted ? VerticalSteps : HorizontalSteps;
    else if (fitted)
        type = Spline;

    const bool visible = f->isVisible();
    const bool ranged = d_range_selector && d_range_selector->selectedCurve() == f;
    if (int i = d_fit_curves.indexOf(f); i >= 0)
        d_fit_curves.replace(i, c);

    d_plot->replaceCurve(c_keys[index], c); // f is deleted
    c_type[index] = type;
    if (!c->loadData()) // it has removed itself
        return false;
    c->setVisible(visible);
    for (int i = index + 1; i < n_curves; ++i) // they are drawn over it, as before
        if (QwtPlotItem *over = plotItem(i)) {
            over->detach();
            over->attach(d_plot);
        }
    if (ranged)
        d_range_selector->setSelectedCurve(c);

    d_plot->replot();
    emit modifiedGraph();
    return true;
}

QString Graph::saveToString(bool saveAsTemplate)
{
    QString s = "<graph>\n";
    s += "ggeometry\t";
    s += QString::number(this->pos().x()) + "\t";
    s += QString::number(this->pos().y()) + "\t";
    s += QString::number(this->frameGeometry().width()) + "\t";
    s += QString::number(this->frameGeometry().height()) + "\n";
    s += saveTitle();
    s += "<Antialiasing>" + QString::number(d_antialiasing) + "</Antialiasing>\n";
    s += "Background\t" + COLORNAME(d_plot->paletteBackgroundColor()) + "\t";
    s += QString::number(d_plot->paletteBackgroundColor().alpha()) + "\n";
    s += "Margin\t" + QString::number(d_plot->margin()) + "\n";
    s += "Border\t" + QString::number(d_plot->lineWidth()) + "\t" + COLORNAME(d_plot->frameColor())
            + "\n";
    s += grid()->saveToString();
    s += saveEnabledAxes();
    s += "AxesTitles\t" + saveScaleTitles();
    s += saveAxesTitleColors();
    s += saveAxesTitleAlignement();
    s += saveFonts();
    s += saveEnabledTickLabels();
    s += saveAxesColors();
    s += saveAxesBaseline();
    s += saveCanvas();

    if (!saveAsTemplate)
        s += saveCurves();

    s += saveScale();
    s += saveAxesFormulas();
    s += saveLabelsFormat();
    s += saveAxesLabelsType();
    s += saveTicksType();
    s += "TicksLength\t" + QString::number(minorTickLength()) + "\t"
            + QString::number(majorTickLength()) + "\n";
    s += "DrawAxesBackbone\t" + QString::number(drawAxesBackbone) + "\n";
    s += "AxesLineWidth\t" + QString::number(d_plot->axesLinewidth()) + "\n";
    s += saveLabelsRotation();
    s += saveMarkers();
    s += saveFontSizes(); // after the texts
    for (ReferenceItem *ri : std::as_const(d_reference_items))
        if (ri)
            s += ri->saveToString();
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        if (d_axis_breaks[ax].enabled && d_axis_breaks[ax].end > d_axis_breaks[ax].start) {
            s += QString("<AxisBreak>\t%1\t1\t%2\t%3\t%4\n")
                         .arg(ax)
                         .arg(QString::number(d_axis_breaks[ax].start, 'g', 15),
                              QString::number(d_axis_breaks[ax].end, 'g', 15),
                              QString::number(d_axis_breaks[ax].pos * 100.0, 'g', 6));
        }
    }
    if (!saveAsTemplate && !isPiePlot()) {
        for (int i = 0; i < n_curves; ++i) {
            if (auto *dc = dynamic_cast<DataCurve *>(plotItem(i))) {
                if (dc->hasPointMapping())
                    s += dc->saveColorBubbleToString(i);
                if (dc->hasDataLabels())
                    s += dc->saveDataLabelsToString(i);
                if (dc->yOffset() != 0.0)
                    s += dc->saveYOffsetToString(i);
                if (dc->type() != ErrorBars && (dc->baseline() != 0.0 || dc->z() != 20.0))
                    s += QStringLiteral("<CurveStack>\t%1\t%2\t%3\n")
                                 .arg(QString::number(i), QString::number(dc->baseline(), 'g', 15),
                                      QString::number(dc->z(), 'g', 6));
            }
            // The line of the curve has whole numbers, as older versions expect, and the edge of the
            // symbols only for lines and points: for a spline it is read as wide as the line.
            if (auto *pc = dynamic_cast<PlotCurve *>(plotItem(i))) {
                const double line = pc->pen().widthF(), edge = pc->symbol().pen().widthF();
                const bool edgeLost = c_type[i] > LineSymbols && c_type[i] != Box && edge != line
                        && pc->symbol().style() != QwtSymbol::NoSymbol;
                if (pc->type() != ErrorBars && pc->type() != Polar && pc->type() != Ternary
                    && (line != std::floor(line) || edge != std::floor(edge) || edgeLost))
                    s += QStringLiteral("<CurveWidths>\t%1\t%2\t%3\n").arg(i).arg(line).arg(edge);
            }
            if (auto *bc = dynamic_cast<BoxCurve *>(plotItem(i))) {
                if (bc->showJitterPoints())
                    s += bc->saveBoxExtraToString(i);
            }
        }
    }
    if (Grid *g = grid()) {
        const double w[4] = { g->majPenX().widthF(), g->minPenX().widthF(), g->majPenY().widthF(),
                              g->minPenY().widthF() };
        if (std::any_of(w, w + 4, [](double v) { return v != std::floor(v); }))
            s += QStringLiteral("<GridWidths>\t%1\t%2\t%3\t%4\n")
                         .arg(w[0]).arg(w[1]).arg(w[2]).arg(w[3]);
    }
    if (d_polar_grid) {
        s += QString("<PolarPlot>\t%1\t%2\n")
                     .arg(d_polar_grid->degrees() ? 1 : 0)
                     .arg(QString::number(d_polar_grid->rMax(), 'g', 15));
    }
    if (d_ternary_grid) {
        s += QString("<TernaryPlot>\t%1\t%2\t%3\n")
                     .arg(d_ternary_grid->labelA(), d_ternary_grid->labelB(),
                          d_ternary_grid->labelC());
    }
    s += "</graph>\n";
    return s;
}

void Graph::showIntensityTable()
{
    ImageMarker *mrk = (ImageMarker *)d_plot->marker(selectedMarker);
    if (!mrk)
        return;

    emit createIntensityTable(mrk->fileName());
}

void Graph::updateMarkersBoundingRect()
{
    for (int i = 0; i < (int)d_lines.size(); i++) {
        ArrowMarker *mrkL = (ArrowMarker *)d_plot->marker(d_lines[i]);
        if (mrkL)
            mrkL->updateBoundingRect();
    }
    for (int i = 0; i < (int)d_texts.size(); i++) {
        Legend *mrkT = (Legend *)d_plot->marker(d_texts[i]);
        if (mrkT)
            mrkT->updateOrigin();
    }

    for (int i = 0; i < (int)d_images.size(); i++) {
        ImageMarker *mrk = (ImageMarker *)d_plot->marker(d_images[i]);
        if (mrk)
            mrk->updateBoundingRect();
    }
    d_plot->replot();
}
void Graph::hideEvent(QHideEvent *e)
{
    Q_UNUSED(e);
    hidden_size = size();
}

void Graph::resizeEvent(QResizeEvent *e)
{
    if (ignoreResize)
        return;
    QSize oldSize = e->oldSize();
    if (!this->isVisible() || !oldSize.isValid())
        oldSize = hidden_size;
    if (!oldSize.isValid())
        return;

    if (autoScaleFonts) {
        QSize size = e->size();

        double ratio = (double)size.height() / (double)oldSize.height();
        scaleFonts(ratio);
    }

    d_plot->resize(e->size());
}

void Graph::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() != QEvent::LanguageChange || !d_plot)
        return;
    // the names of months and days: on the axes, and beside points that are labelled from a column
    bool changed = false;
    for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
        const AxisType type = axisType.value(axis);
        if (type != AxisType::Day && type != AxisType::Month && type != AxisType::Date && type != AxisType::DateTime)
            continue;
        static_cast<ScaleDraw *>(d_plot->axisScaleDraw(axis))->forgetLabels();
        d_plot->axisWidget(axis)->update();
        changed = true;
    }
    for (int i = 0; i < n_curves; ++i)
        if (auto *c = dynamic_cast<DataCurve *>(plotItem(i)); c && c->dataLabelSource() == DataCurve::ColumnLabels) {
            c->setDataLabelSource(DataCurve::ColumnLabels);
            changed = true;
        }
    if (changed) {
        d_plot->updateLayout(); // longer names take more room
        d_plot->replot();
    }
}

static QRect inPixels(const QRectF &r)
{
    return QRect(qRound(r.x()), qRound(r.y()), qRound(r.width()), qRound(r.height()));
}

QRectF Graph::exactPlace() const
{
    return inPixels(d_place) == geometry() ? d_place : QRectF(geometry());
}

void Graph::place(const QRectF &exact, bool fonts)
{
    const QRect r = inPixels(exact);
    d_place = exact;
    const double ratio = height() > 0 ? double(r.height()) / height() : 1.0;
    const bool autoScale = autoScaleFonts;
    autoScaleFonts = false;
    setGeometry(r);
    d_plot->resize(r.size());
    hidden_size = r.size();
    autoScaleFonts = autoScale;
    if (fonts && ratio > 0 && ratio != 1.0)
        scaleFonts(ratio);
}

QList<double> Graph::fontSizes() const
{
    QList<double> sizes { d_plot->title().font().pointSizeF() };
    for (int i = 0; i < QwtPlot::axisCnt; i++)
        sizes << d_plot->axisFont(i).pointSizeF() << d_plot->axisTitle(i).font().pointSizeF();
    for (int key : d_texts)
        sizes << static_cast<Legend *>(d_plot->marker(key))->font().pointSizeF();
    return sizes;
}

void Graph::setFontSizes(const QList<double> &sizes)
{
    int n = 0;
    const auto resized = [&](QFont font) {
        const double size = sizes.value(n++);
        if (size > 0)
            font.setPointSizeF(size);
        return font;
    };
    QwtText title = d_plot->title();
    title.setFont(resized(title.font()));
    d_plot->setTitle(title);

    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        d_plot->setAxisFont(i, resized(d_plot->axisFont(i)));
        title = d_plot->axisTitle(i);
        title.setFont(resized(title.font()));
        d_plot->setAxisTitle(i, title);
    }
    for (int key : d_texts) {
        auto *mrk = static_cast<Legend *>(d_plot->marker(key));
        mrk->setFont(resized(mrk->font()));
    }
}

void Graph::scaleFonts(double factor)
{
    QList<double> sizes = fontSizes();
    for (double &size : sizes)
        size *= factor;
    setFontSizes(sizes);
    d_plot->replot();
}

QString Graph::saveFontSizes() const
{
    QString s = "FontSizes";
    bool whole = true;
    for (double size : fontSizes()) {
        whole = whole && qAbs(size - qRound(size)) < 1e-6;
        s += "\t" + QString::number(size, 'g', 10);
    }
    return whole ? QString() : s + "\n";
}

void Graph::restoreFontSizes(const QString &line)
{
    const QStringList saved = line.split('\t').mid(1);
    const QList<double> whole = fontSizes(); // what the lines of the fonts gave
    if (saved.size() != whole.size())
        return;
    QList<double> sizes;
    for (int i = 0; i < saved.size(); i++) {
        const double size = saved[i].toDouble();
        sizes << (qRound(size) == qRound(whole[i]) ? size : whole[i]);
    }
    setFontSizes(sizes);
}

void Graph::setMargin(int d)
{
    if (d_plot->margin() == d)
        return;

    d_plot->setMargin(d);
    emit modifiedGraph();
}

void Graph::setFrame(int width, const QColor &color)
{
    if (d_plot->frameColor() == color && width == d_plot->lineWidth())
        return;

    QPalette pal = d_plot->palette();
    pal.setColor(QPalette::WindowText, color);
    d_plot->setPalette(pal);

    d_plot->setLineWidth(width);
}

void Graph::setBackgroundColor(const QColor &color)
{
    QPalette p = d_plot->palette();
    p.setColor(QPalette::Window, color);
    d_plot->setPalette(p);

    d_plot->setAutoFillBackground(true);
    emit modifiedGraph();
}

void Graph::setCanvasBackground(const QColor &color)
{
    d_plot->setCanvasBackground(color);
    d_plot->plotCanvas()->setPaintAttribute(QwtPlotCanvas::Opaque, color.alpha() == 255);
    d_plot->plotCanvas()->invalidateBackingStore();
    emit modifiedGraph();
}

Qt::BrushStyle Graph::getBrushStyle(int style)
{
    Qt::BrushStyle brushStyle;
    switch (style) {
    case 0:
        brushStyle = Qt::SolidPattern;
        break;
    case 1:
        brushStyle = Qt::HorPattern;
        break;
    case 2:
        brushStyle = Qt::VerPattern;
        break;
    case 3:
        brushStyle = Qt::CrossPattern;
        break;
    case 4:
        brushStyle = Qt::BDiagPattern;
        break;
    case 5:
        brushStyle = Qt::FDiagPattern;
        break;
    case 6:
        brushStyle = Qt::DiagCrossPattern;
        break;
    case 7:
        brushStyle = Qt::Dense1Pattern;
        break;
    case 8:
        brushStyle = Qt::Dense2Pattern;
        break;
    case 9:
        brushStyle = Qt::Dense3Pattern;
        break;
    case 10:
        brushStyle = Qt::Dense4Pattern;
        break;
    case 11:
        brushStyle = Qt::Dense5Pattern;
        break;
    case 12:
        brushStyle = Qt::Dense6Pattern;
        break;
    case 13:
        brushStyle = Qt::Dense7Pattern;
        break;
    default:
        brushStyle = Qt::SolidPattern;
    }
    return brushStyle;
}

QString Graph::penStyleName(Qt::PenStyle style)
{
    if (style == Qt::SolidLine)
        return "SolidLine";
    else if (style == Qt::DashLine)
        return "DashLine";
    else if (style == Qt::DotLine)
        return "DotLine";
    else if (style == Qt::DashDotLine)
        return "DashDotLine";
    else if (style == Qt::DashDotDotLine)
        return "DashDotDotLine";
    else if (style == Qt::CustomDashLine)
        return "CustomDashLine";
    else
        return "SolidLine";
}

Qt::PenStyle Graph::getPenStyle(int style)
{
    Qt::PenStyle linePen;
    switch (style) {
    case -1: // a script can take the line away; it is saved so
        linePen = Qt::NoPen;
        break;
    case 0:
        linePen = Qt::SolidLine;
        break;
    case 1:
        linePen = Qt::DashLine;
        break;
    case 2:
        linePen = Qt::DotLine;
        break;
    case 3:
        linePen = Qt::DashDotLine;
        break;
    case 4:
        linePen = Qt::DashDotDotLine;
        break;
    case 5:
        linePen = Qt::CustomDashLine;
        break;
    default: // a damaged file or one of a newer version: not a reason to lose the project
        linePen = Qt::SolidLine;
    }
    return linePen;
}

Qt::PenStyle Graph::getPenStyle(const QString &s)
{
    Qt::PenStyle style = Qt::SolidLine;
    if (s == "SolidLine")
        style = Qt::SolidLine;
    else if (s == "DashLine")
        style = Qt::DashLine;
    else if (s == "DotLine")
        style = Qt::DotLine;
    else if (s == "DashDotLine")
        style = Qt::DashDotLine;
    else if (s == "DashDotDotLine")
        style = Qt::DashDotDotLine;
    else if (s == "CustomDashLine")
        style = Qt::CustomDashLine;
    return style;
}

int Graph::obsoleteSymbolStyle(int type)
{
    if (type <= 4)
        return type + 1;
    else
        return type + 2;
}

int Graph::curveType(int curveIndex)
{
    if (curveIndex < (int)c_type.size() && curveIndex >= 0)
        return c_type[curveIndex];
    else
        return -1;
}

void Graph::showPlotErrorMessage(QWidget *parent, const QStringList &emptyColumns)
{
    QApplication::restoreOverrideCursor();

    int n = (int)emptyColumns.count();
    if (n > 1) {
        QString columns;
        for (int i = 0; i < n; i++)
            columns += "<p><b>" + emptyColumns[i] + "</b></p>";

        QMessageBox::warning(parent, tr("Warning"),
                             tr("The columns") + ": " + columns
                                     + tr("are empty and will not be added to the plot!"));
    } else if (n == 1)
        QMessageBox::warning(parent, tr("Warning"),
                             tr("The column") + " <b>" + emptyColumns[0] + "</b> "
                                     + tr("is empty and will not be added to the plot!"));
}

void Graph::showTitleContextMenu()
{
    QMenu titleMenu(this);
    titleMenu.addAction(themeIcon("cut", ":/cut.xpm"), tr("&Cut"), this, SLOT(cutTitle()));
    titleMenu.addAction(themeIcon("copy", ":/copy.xpm"), tr("&Copy"), this, SLOT(copyTitle()));
    titleMenu.addAction(tr("&Delete"), this, SLOT(removeTitle()));
    titleMenu.addSeparator();
    titleMenu.addAction(tr("&Properties..."), this, SIGNAL(viewTitleDialog()));
    titleMenu.exec(QCursor::pos());
}

void Graph::cutTitle()
{
    QApplication::clipboard()->setText(d_plot->title().text(), QClipboard::Clipboard);
    removeTitle();
}

void Graph::copyTitle()
{
    QApplication::clipboard()->setText(d_plot->title().text(), QClipboard::Clipboard);
}

void Graph::removeAxisTitle()
{
    int axis = (selectedAxis + 2) % 4; // inconsistent notation in Qwt enumerations between
    // QwtScaleDraw::alignment and QwtPlot::Axis
    d_plot->setAxisTitle(axis, QString());
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::cutAxisTitle()
{
    copyAxisTitle();
    removeAxisTitle();
}

void Graph::copyAxisTitle()
{
    int axis = (selectedAxis + 2) % 4; // unconsistent notation in Qwt enumerations between
    // QwtScaleDraw::alignment and QwtPlot::Axis
    QApplication::clipboard()->setText(d_plot->axisTitle(axis).text(), QClipboard::Clipboard);
}

void Graph::showAxisTitleMenu(int axis)
{
    selectedAxis = axis;

    QMenu titleMenu(this);
    titleMenu.addAction(themeIcon("cut", ":/cut.xpm"), tr("&Cut"), this, SLOT(cutAxisTitle()));
    titleMenu.addAction(themeIcon("copy", ":/copy.xpm"), tr("&Copy"), this, SLOT(copyAxisTitle()));
    titleMenu.addAction(tr("&Delete"), this, SLOT(removeAxisTitle()));
    titleMenu.addSeparator();
    switch (axis) {
    case QwtScaleDraw::BottomScale:
        titleMenu.addAction(tr("&Properties..."), this, SIGNAL(xAxisTitleDblClicked()));
        break;

    case QwtScaleDraw::LeftScale:
        titleMenu.addAction(tr("&Properties..."), this, SIGNAL(yAxisTitleDblClicked()));
        break;

    case QwtScaleDraw::TopScale:
        titleMenu.addAction(tr("&Properties..."), this, SIGNAL(topAxisTitleDblClicked()));
        break;

    case QwtScaleDraw::RightScale:
        titleMenu.addAction(tr("&Properties..."), this, SIGNAL(rightAxisTitleDblClicked()));
        break;
    }

    titleMenu.exec(QCursor::pos());
}

void Graph::showAxisContextMenu(int axis)
{
    selectedAxis = axis;

    QMenu menu(this);
    menu.addAction(themeIcon("unzoom", ":/unzoom.xpm"), tr("&Rescale to show all"), this, SLOT(setAutoScale()),
                   tr("Ctrl+Shift+R"));
    menu.addSeparator();
    menu.addAction(tr("&Hide axis"), this, SLOT(hideSelectedAxis()));

    QAction *gridsID = menu.addAction(tr("&Show grids"), this, SLOT(showGrids()));
    gridsID->setCheckable(true);
    if (axis == QwtScaleDraw::LeftScale || axis == QwtScaleDraw::RightScale) {
        if (d_plot->grid()->yEnabled())
            gridsID->setChecked(true);
    } else {
        if (d_plot->grid()->xEnabled())
            gridsID->setChecked(true);
    }

    menu.addSeparator();
    menu.addAction(tr("&Scale..."), this, SLOT(showScaleDialog()));
    menu.addAction(tr("&Properties..."), this, SLOT(showAxisDialog()));
    menu.exec(QCursor::pos());
}

void Graph::showAxisDialog()
{
    emit showAxisDialog(selectedAxis);
}

void Graph::showScaleDialog()
{
    emit axisDblClicked(selectedAxis);
}

void Graph::hideSelectedAxis()
{
    int axis = -1;
    if (selectedAxis == QwtScaleDraw::LeftScale || selectedAxis == QwtScaleDraw::RightScale)
        axis = selectedAxis - 2;
    else
        axis = selectedAxis + 2;

    d_plot->enableAxis(axis, false);
    scalePicker->refresh();
    emit modifiedGraph();
}

void Graph::showGrids()
{
    showGrid(selectedAxis);
}

void Graph::showGrid()
{
    showGrid(QwtScaleDraw::LeftScale);
    showGrid(QwtScaleDraw::BottomScale);
}

void Graph::showGrid(int axis)
{
    Grid *grid = d_plot->grid();
    if (!grid)
        return;

    if (axis == QwtScaleDraw::LeftScale || axis == QwtScaleDraw::RightScale) {
        grid->enableY(!grid->yEnabled());
        grid->enableYMin(!grid->yMinEnabled());
    } else if (axis == QwtScaleDraw::BottomScale || axis == QwtScaleDraw::TopScale) {
        grid->enableX(!grid->xEnabled());
        grid->enableXMin(!grid->xMinEnabled());
    } else
        return;

    d_plot->replot();
    emit modifiedGraph();
}

void Graph::setInsetOf(Graph *source)
{
    if (d_inset_frame) {
        QMetaObject::invokeMethod(d_inset_frame->plot(), "replot", Qt::QueuedConnection);
        delete d_inset_frame;
    }
    d_inset_of = source;
    if (!source)
        return;
    enableAutoscaling(false);
    d_inset_frame = new InsetFrame(this);
    d_inset_frame->attach(source->plotWidget());
    source->plotWidget()->replot();
}

void Graph::copy(ApplicationWindow *parent, Graph *g, bool markers)
{
    int i;
    Plot *plot = g->plotWidget();
    d_plot->setMargin(plot->margin());

    setAntialiasing(g->antialiasing());
    autoScaleFonts = g->autoscaleFonts();

    setBackgroundColor(plot->paletteBackgroundColor());
    setFrame(plot->lineWidth(), plot->frameColor());
    setCanvasBackground(plot->canvasBackground().color());

    enableAxes(g->enabledAxes());
    setAxesColors(g->axesColors());
    setAxesNumColors(g->axesNumColors());
    setAxesBaseline(g->axesBaseline());

    grid()->copy(g->grid());

    d_plot->setTitle(g->plotWidget()->title());

    drawCanvasFrame(g->framed(), g->canvasFrameWidth(), g->canvasFrameColor());
    static_cast<QwtPlotCanvas *>(d_plot->canvas()) // plotPie() draws a frame here
            ->setLineWidth(static_cast<QwtPlotCanvas *>(plot->canvas())->lineWidth());

    for (i = 0; i < 4; i++) {
        setAxisTitle(i, g->axisTitle(i));
        setAxisFont(i, g->axisFont(i));
    }

    setXAxisTitleColor(g->axisTitleColor(2));
    setXAxisTitleFont(g->axisTitleFont(2));
    setXAxisTitleAlignment(g->axisTitleAlignment(2));

    setYAxisTitleColor(g->axisTitleColor(0));
    setYAxisTitleFont(g->axisTitleFont(0));
    setYAxisTitleAlignment(g->axisTitleAlignment(0));

    setTopAxisTitleColor(g->axisTitleColor(3));
    setTopAxisTitleFont(g->axisTitleFont(3));
    setTopAxisTitleAlignment(g->axisTitleAlignment(3));

    setRightAxisTitleColor(g->axisTitleColor(1));
    setRightAxisTitleFont(g->axisTitleFont(1));
    setRightAxisTitleAlignment(g->axisTitleAlignment(1));

    setAxesLinewidth(plot->axesLinewidth());
    removeLegend();

    for (i = 0; i < g->curves(); i++) {
        QwtPlotItem *it = (QwtPlotItem *)g->plotItem(i);
        if (it->rtti() == QwtPlotItem::Rtti_PlotCurve) {
            DataCurve *cv = (DataCurve *)it;
            int n = cv->dataSize();
            int style = ((PlotCurve *)it)->type();
            QVector<double> x(n);
            QVector<double> y(n);
            for (int j = 0; j < n; j++) {
                x[j] = cv->x(j);
                y[j] = cv->y(j);
            }

            PlotCurve *c = 0;
            if (style == Pie) {
                c = new QwtPieCurve(cv->table(), cv->title().text(), cv->startRow(), cv->endRow());
                ((QwtPieCurve *)c)->setRay(((QwtPieCurve *)cv)->ray());
                ((QwtPieCurve *)c)->setFirstColor(((QwtPieCurve *)cv)->firstColor());
            } else if (style == Function) {
                c = new FunctionCurve(parent, cv->title().text());
                static_cast<FunctionCurve *>(c)->copy(static_cast<FunctionCurve *>(it));
            } else if (style == VerticalBars || style == HorizontalBars) {
                c = new QwtBarCurve(((QwtBarCurve *)cv)->orientation(), cv->table(),
                                    cv->xColumnName(), cv->title().text(), cv->startRow(),
                                    cv->endRow());
                ((QwtBarCurve *)c)->copy((const QwtBarCurve *)cv);
            } else if (style == ErrorBars) {
                QwtErrorPlotCurve *er = (QwtErrorPlotCurve *)cv;
                DataCurve *master_curve = masterCurve(er);
                if (master_curve) {
                    c = new QwtErrorPlotCurve(cv->table(), cv->title().text());
                    ((QwtErrorPlotCurve *)c)->copy(er);
                    ((QwtErrorPlotCurve *)c)->setMasterCurve(master_curve);
                }
            } else if (style == Histogram) {
                c = new QwtHistogram(cv->table(), cv->title().text(), cv->startRow(), cv->endRow());
                ((QwtHistogram *)c)->copy((const QwtHistogram *)cv);
            } else if (style == VectXYXY || style == VectXYAM) {
                VectorCurve::VectorStyle vs = VectorCurve::XYXY;
                if (style == VectXYAM)
                    vs = VectorCurve::XYAM;
                c = new VectorCurve(vs, cv->table(), cv->xColumnName(), cv->title().text(),
                                    ((VectorCurve *)cv)->vectorEndXAColName(),
                                    ((VectorCurve *)cv)->vectorEndYMColName(), cv->startRow(),
                                    cv->endRow());
                ((VectorCurve *)c)->copy((const VectorCurve *)cv);
            } else if (style == Box) {
                c = new BoxCurve(cv->table(), cv->title().text(), cv->startRow(), cv->endRow());
                ((BoxCurve *)c)->copy((const BoxCurve *)cv);
                QwtSingleArrayData dat(n > 0 ? x[0] : 0.0, y, n);
                c->setData(dat);
            } else if (style == Polar) {
                auto *pcv = static_cast<PolarCurve *>(cv);
                c = new PolarCurve(pcv->table(), pcv->xColumnName(), pcv->title().text(),
                                   pcv->degrees(), pcv->startRow(), pcv->endRow());
            } else if (style == Ternary) {
                auto *tcv = static_cast<TernaryCurve *>(cv);
                c = new TernaryCurve(tcv->table(), tcv->title().text(), tcv->xColumnName(),
                                     tcv->cColumnName(), tcv->startRow(), tcv->endRow());
            } else
                c = new DataCurve(cv->table(), cv->xColumnName(), cv->title().text(),
                                  cv->startRow(), cv->endRow());

            if (!c)
                continue;
            c_keys.resize(++n_curves);
            c_keys[n_curves - 1] = d_plot->insertCurve(c);

            c_type.resize(n_curves);
            c_type[n_curves - 1] = g->curveType(i);

            if (c_type[n_curves - 1] != Box && c_type[n_curves - 1] != ErrorBars)
                c->setData(x.data(), y.data(), n);

            c->setPen(cv->pen());
            c->setBrush(cv->brush());
            c->setStyle(cv->style());
            c->setSymbol(curveSymbol(cv));

            if (cv->testCurveAttribute(QwtPlotCurve::Fitted))
                c->setCurveAttribute(QwtPlotCurve::Fitted, true);
            else if (cv->testCurveAttribute(QwtPlotCurve::Inverted))
                c->setCurveAttribute(QwtPlotCurve::Inverted, true);

            c->setAxes(cv->xAxis(), cv->yAxis());
            c->setVisible(cv->isVisible());
            if (style != Function) {
                if (auto *dc = dynamic_cast<DataCurve *>(c))
                    dc->copyCurveExtras(cv);
            }

            QList<QwtPlotCurve *> lst = g->fitCurvesList();
            if (lst.contains((QwtPlotCurve *)it))
                d_fit_curves << c;
        } else if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
            Spectrogram *sp = ((Spectrogram *)it)->copy();
            c_keys.resize(++n_curves);
            c_keys[n_curves - 1] = d_plot->insertCurve(sp);

            sp->showColorScale(((Spectrogram *)it)->colorScaleAxis(),
                               ((Spectrogram *)it)->hasColorScale());
            sp->setColorBarWidth(((Spectrogram *)it)->colorBarWidth());
            sp->setVisible(it->isVisible());

            c_type.resize(n_curves);
            c_type[n_curves - 1] = g->curveType(i);
        }
    }

    axesFormulas = g->axesFormulas;
    axisType = g->axisType;
    axesFormatInfo = g->axesFormatInfo;
    axisType = g->axisType;

    for (i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *sc = g->plotWidget()->axisWidget(i);
        if (!sc)
            continue;

        QwtScaleDraw *sd = g->plotWidget()->axisScaleDraw(i);
        if (sd->hasComponent(QwtAbstractScaleDraw::Labels)) {
            if (axisType[i] == AxisType::Numeric)
                setLabelsNumericFormat(i, plot->axisLabelFormat(i), plot->axisLabelPrecision(i),
                                       axesFormulas[i]);
            else if (axisType[i] == AxisType::Day)
                setLabelsDayFormat(i, axesFormatInfo[i].toInt());
            else if (axisType[i] == AxisType::Month)
                setLabelsMonthFormat(i, axesFormatInfo[i].toInt());
            else if (axisType[i] == AxisType::Time || axisType[i] == AxisType::Date
                     || axisType[i] == AxisType::DateTime)
                setLabelsDateTimeFormat(i, axisType[i], axesFormatInfo[i]);
            else {
                QwtTextScaleDraw *sd = (QwtTextScaleDraw *)plot->axisScaleDraw(i);
                d_plot->setAxisScaleDraw(i, new QwtTextScaleDraw(sd->labelsMap()));
            }
        } else {
            sd = d_plot->axisScaleDraw(i);
            sd->enableComponent(QwtAbstractScaleDraw::Labels, false);
        }
    }
    for (i = 0; i < QwtPlot::axisCnt; i++) { // set same scales
        const QwtScaleEngine *se = plot->axisScaleEngine(i);
        if (!se)
            continue;

        d_axis_breaks[i] = g->d_axis_breaks[i];
        const QwtScaleDiv from = plot->axisScaleDiv(i);
        QwtScaleEngine *sc_engine = newScaleEngine(i, qMin(from.lowerBound(), from.upperBound()),
                                                   qMax(from.lowerBound(), from.upperBound()),
                                                   isLogEngine(se));

        int majorTicks = plot->axisMaxMajor(i);
        int minorTicks = plot->axisMaxMinor(i);
        d_plot->setAxisMaxMajor(i, majorTicks);
        d_plot->setAxisMaxMinor(i, minorTicks);

        const QwtScaleDiv *sd = &plot->axisScaleDiv(i);
        QList<double> lst = sd->ticks(QwtScaleDiv::MajorTick);

        d_user_step[i] = g->axisStep(i);

#if QWT_VERSION >= 0x050200
        QwtScaleDiv div = sc_engine->divideScale(qMin(sd->lowerBound(), sd->upperBound()),
                                                 qMax(sd->lowerBound(), sd->upperBound()),
                                                 majorTicks, minorTicks, d_user_step[i]);
#else
        QwtScaleDiv div = sc_engine->divideScale(qMin(sd->lBound(), sd->hBound()),
                                                 qMax(sd->lBound(), sd->hBound()), majorTicks,
                                                 minorTicks, d_user_step[i]);
#endif

        if (se->testAttribute(QwtScaleEngine::Inverted)) {
            sc_engine->setAttribute(QwtScaleEngine::Inverted);
            div.invert();
        }

        d_plot->setAxisScaleEngine(i, sc_engine);
        d_plot->setAxisScaleDiv(i, div);
    }
    if (d_axis_breaks[QwtPlot::xBottom].enabled)
        updateSecondaryAxis(QwtPlot::xTop);
    if (d_axis_breaks[QwtPlot::yLeft].enabled)
        updateSecondaryAxis(QwtPlot::yRight);

    for (ReferenceItem *ri : g->d_reference_items) {
        if (!ri)
            continue;
        auto *copyRi = new ReferenceItem(ri->kind(), ri->pos(), ri->pos2(), ri->color(),
                                         ri->lineWidth(), ri->penStyle(), ri->opacity(),
                                         ri->label(), ri->referenceAxis());
        copyRi->setVisible(ri->isVisible());
        addReferenceItem(copyRi);
    }
    if (g->d_polar_grid)
        restorePolarGrid(g->d_polar_grid->degrees(), g->d_polar_grid->rMax());
    if (g->d_ternary_grid)
        restoreTernaryGrid(g->d_ternary_grid->labelA(), g->d_ternary_grid->labelB(),
                           g->d_ternary_grid->labelC());

    drawAxesBackbones(g->drawAxesBackbone);
    setMajorTicksType(g->plotWidget()->getMajorTicksType());
    setMinorTicksType(g->plotWidget()->getMinorTicksType());
    setTicksLength(g->minorTickLength(), g->majorTickLength());

    setAxisLabelRotation(QwtPlot::xBottom, g->labelsRotation(QwtPlot::xBottom));
    setAxisLabelRotation(QwtPlot::xTop, g->labelsRotation(QwtPlot::xTop));

    const QVector<int> imag = markers ? g->imageMarkerKeys() : QVector<int>();
    for (i = 0; i < (int)imag.size(); i++)
        addImage((ImageMarker *)g->imageMarker(imag[i]));

    const QVector<int> txtMrkKeys = markers ? g->textMarkerKeys() : QVector<int>();
    for (i = 0; i < (int)txtMrkKeys.size(); i++) {
        Legend *mrk = (Legend *)g->textMarker(txtMrkKeys[i]);
        if (!mrk)
            continue;

        if (txtMrkKeys[i] == g->legendMarkerID)
            legendMarkerID = insertTextMarker(mrk);
        else
            insertTextMarker(mrk);
    }

    selectedMarker = -1; // insertTextMarker() selects, but nothing was selected by the user in the copy

    const QVector<int> l = markers ? g->lineMarkerKeys() : QVector<int>();
    for (i = 0; i < (int)l.size(); i++) {
        ArrowMarker *lmrk = (ArrowMarker *)g->arrow(l[i]);
        if (lmrk)
            addArrow(lmrk);
    }
    d_plot->replot();

    if (isPiePlot()) {
        QwtPieCurve *c = (QwtPieCurve *)curve(0);
        c->updateBoundingRect();
    }
}

void Graph::plotBoxDiagram(Table *w, const QStringList &names, int startRow, int endRow)
{
    if (endRow < 0)
        endRow = w->numRows() - 1;

    for (int j = 0; j < (int)names.count(); j++) {
        // a script may give the short name of the column, a project needs the name of the table
        const int col = w->colIndex(names[j]);
        BoxCurve *c = new BoxCurve(w, col >= 0 ? w->colName(col) : names[j], startRow, endRow);
        c->setData(QwtSingleArrayData(double(j + 1), QVector<double>(), 0));
        c->loadData();

        c_keys.resize(++n_curves);
        c_keys[n_curves - 1] = d_plot->insertCurve(c);
        c_type.resize(n_curves);
        c_type[n_curves - 1] = Box;

        c->setPen(QPen(ColorButton::color(j), 1));
        c->setSymbol(Symbol(QwtSymbol::NoSymbol, QBrush(), QPen(ColorButton::color(j), 1),
                               QSize(7, 7)));
    }

    Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
    if (mrk)
        mrk->setText(legendText());

    const QMap<int, QString> labels = boxLabels(w);
    axisType[QwtPlot::xBottom] = AxisType::ColHeader;
    d_plot->setAxisScaleDraw(QwtPlot::xBottom, new QwtTextScaleDraw(labels));
    d_plot->setAxisMaxMajor(QwtPlot::xBottom, names.count() + 1);
    d_plot->setAxisMaxMinor(QwtPlot::xBottom, 0);

    axisType[QwtPlot::xTop] = AxisType::ColHeader;
    d_plot->setAxisScaleDraw(QwtPlot::xTop, new QwtTextScaleDraw(labels));
    d_plot->setAxisMaxMajor(QwtPlot::xTop, names.count() + 1);
    d_plot->setAxisMaxMinor(QwtPlot::xTop, 0);

    axesFormatInfo[QwtPlot::xBottom] = w->name();
    axesFormatInfo[QwtPlot::xTop] = w->name();
}

void Graph::setCurveStyle(int index, int s)
{
    QwtPlotCurve *c = curve(index);
    if (!c)
        return;

    if (s == 5) // ancient spline style in Qwt 4.2.0
    {
        s = 1;
        c->setCurveAttribute(QwtPlotCurve::Fitted, true);
        c_type[index] = Spline;
    } else if (s == 1) // lines
        c->setCurveAttribute(QwtPlotCurve::Fitted, false);
    else if (s == 6) // Vertical Steps
    {
        s = 3;
        c->setCurveAttribute(QwtPlotCurve::Inverted, true);
        c_type[index] = VerticalSteps;
    } else if (s == 3) // Horizontal Steps
    {
        c->setCurveAttribute(QwtPlotCurve::Inverted, false);
        c_type[index] = HorizontalSteps;
    }
    c->setStyle(curveStyleFromInt(s));
}

void Graph::setCurveSymbol(int index, const QwtSymbol &s)
{
    QwtPlotCurve *c = curve(index);
    if (!c)
        return;

    c->setSymbol(Symbol(s).clone());
}

void Graph::setCurvePen(int index, const QPen &p)
{
    QwtPlotCurve *c = curve(index);
    if (!c)
        return;

    c->setPen(p);
}

void Graph::setCurveBrush(int index, const QBrush &b)
{
    QwtPlotCurve *c = curve(index);
    if (!c)
        return;

    c->setBrush(b);
}

void Graph::openBoxDiagram(Table *w, const QStringList &l, int fileVersion)
{
    if (!w)
        return;

    int s_offset = 0;
    int startRow = 0;
    int endRow = w->numRows() - 1;
    if (fileVersion >= 90) {
        startRow = l[l.count() - 3].toInt();
        endRow = l[l.count() - 2].toInt();
    }

    BoxCurve *c = new BoxCurve(w, l[2], startRow, endRow);
    c->setData(QwtSingleArrayData(l[1].toDouble(), QVector<double>(), 0));
    c->setData(QwtSingleArrayData(l[1].toDouble(), QVector<double>(), 0));
    c->loadData();

    c_keys.resize(++n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(c);
    c_type.resize(n_curves);
    c_type[n_curves - 1] = Box;

    if (fileVersion >= 0x011800) // 1.24.0
    {
        s_offset = 3;
    }
    c->setMaxStyle(SymbolBox::style(l[16 + s_offset].toInt()));
    c->setP99Style(SymbolBox::style(l[17 + s_offset].toInt()));
    c->setMeanStyle(SymbolBox::style(l[18 + s_offset].toInt()));
    c->setP1Style(SymbolBox::style(l[19 + s_offset].toInt()));
    c->setMinStyle(SymbolBox::style(l[20 + s_offset].toInt()));

    c->setBoxStyle(l[21 + s_offset].toInt());
    c->setBoxWidth(l[22 + s_offset].toInt());
    c->setBoxRange(l[23 + s_offset].toInt(), l[24 + s_offset].toDouble());
    c->setWhiskersRange(l[25 + s_offset].toInt(), l[26 + s_offset].toDouble());
}

void Graph::setActiveTool(PlotToolInterface *tool)
{
    if (d_active_tool)
        delete d_active_tool;
    d_active_tool = tool;
    if (tool)
        setHighlightedCurve(-1);
    if (d_range_selector) {
        if (tool)
            // we want to use tool now, so disable range selection
            d_range_selector->setEnabled(false);
        else
            // re-enable range selection
            d_range_selector->setEnabled(true);
    }
}

void Graph::disableTools()
{
    if (zoomOn())
        zoom(false);
    if (drawLineActive())
        drawLine(false);
    if (drawTextActive())
        drawText(false);
    setActiveTool(NULL);
    if (d_range_selector)
        delete d_range_selector;
}

void Graph::cancelActiveTool()
{
    const bool hadText = drawTextActive();
    disableTools();
    if (hadText)
        emit drawTextOff();
    emit cursorInfo(QString());
    emit drawLineEnded(true);
}

bool Graph::enableRangeSelectors(const QObject *status_target, const char *status_slot)
{
    // disable other tools, otherwise it's undefined what tool should handle mouse clicks
    disableTools();
    d_range_selector = new RangeSelectorTool(this, status_target, status_slot);
    connect(d_range_selector, SIGNAL(changed()), this, SIGNAL(dataRangeChanged()));
    return true;
}

void Graph::setTextMarkerDefaults(int f, const QFont &font, const QColor &textCol,
                                  const QColor &backgroundCol)
{
    defaultMarkerFont = font;
    defaultMarkerFrame = f;
    defaultTextMarkerColor = textCol;
    defaultTextMarkerBackground = backgroundCol;
}

void Graph::setArrowDefaults(int lineWidth, const QColor &c, Qt::PenStyle style, int headLength,
                             int headAngle, bool fillHead)
{
    defaultArrowLineWidth = lineWidth;
    defaultArrowColor = c;
    defaultArrowLineStyle = style;
    defaultArrowHeadLength = headLength;
    defaultArrowHeadAngle = headAngle;
    defaultArrowHeadFill = fillHead;
}

QString Graph::parentPlotName()
{
    QWidget *w = (QWidget *)parent()->parent()->parent();
    return QString(w->objectName());
}

const QList<QColor> &Graph::autoColors()
{
    // Colour-blind friendly sequence (Okabe-Ito); the first curve stays black. Colours outside
    // the old fixed palette are stored as rgba, which project files already support.
    static const QList<QColor> colors { QColor("#000000"), QColor("#D55E00"), QColor("#0072B2"),
                                        QColor("#009E73"), QColor("#CC79A7"), QColor("#E69F00"),
                                        QColor("#56B4E9"), QColor("#7F7F7F") };
    return colors;
}

void Graph::guessUniqueCurveLayout(int &colorIndex, int &symbolIndex)
{
    colorIndex = 0;
    symbolIndex = 0;

    int curve_index = n_curves - 1;
    if (curve_index >= 0
        && c_type[curve_index] == ErrorBars) { // find out the pen color of the master curve
        QwtErrorPlotCurve *er = (QwtErrorPlotCurve *)d_plot->curve(c_keys[curve_index]);
        DataCurve *master_curve = er->masterCurve();
        if (master_curve) {
            colorIndex = ColorButton::colorIndex(master_curve->pen().color());
            return;
        }
    }

    int plainCurves = 0;
    for (int i = 0; i < n_curves; i++) {
        const QwtPlotCurve *c = curve(i);
        if (c && c->rtti() == QwtPlotItem::Rtti_PlotCurve) {
            ++plainCurves;

            Symbol symb = curveSymbol(c);
            int index = SymbolBox::symbolIndex(symb.style());
            if (index > symbolIndex)
                symbolIndex = index;
        }
    }
    const int k = plainCurves > 0 ? plainCurves - 1 : 0; // the new curve is already counted
    colorIndex = int(ColorButton::colorIndex(autoColors()[k % autoColors().size()]));

    symbolIndex = (symbolIndex + 1) % 15;
    if (!symbolIndex)
        symbolIndex = 1;
}

void Graph::addFitCurve(QwtPlotCurve *c)
{
    if (c)
        d_fit_curves << c;
}

void Graph::deleteFitCurves()
{
    QList<int> keys = d_plot->curveKeys();
    foreach (QwtPlotCurve *c, d_fit_curves)
        removeCurve(curveIndex(c));

    d_plot->replot();
}

void Graph::plotSpectrogram(Matrix *m, CurveType type)
{
    if (type != GrayMap && type != ColorMap && type != ContourMap)
        return;

    Spectrogram *d_spectrogram = new Spectrogram(m);
    if (type == GrayMap)
        d_spectrogram->setGrayScale();
    else if (type == ContourMap) {
        d_spectrogram->setDisplayMode(QwtPlotSpectrogram::ImageMode, false);
        d_spectrogram->setDisplayMode(QwtPlotSpectrogram::ContourMode, true);
    } else if (type == ColorMap) {
        d_spectrogram->setDefaultColorMap();
        d_spectrogram->setDisplayMode(QwtPlotSpectrogram::ContourMode, true);
    }

    c_keys.resize(++n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(d_spectrogram);

    c_type.resize(n_curves);
    c_type[n_curves - 1] = type;

    QwtScaleWidget *rightAxis = d_plot->axisWidget(QwtPlot::yRight);
    rightAxis->setColorBarEnabled(type != ContourMap);
    rightAxis->setColorMap(d_spectrogram->data()->interval(Qt::ZAxis), d_spectrogram->linearColorMap().clone());

    d_plot->setAxisScale(QwtPlot::xBottom, m->xStart(), m->xEnd());
    d_plot->setAxisScale(QwtPlot::yLeft, m->yStart(), m->yEnd());

    d_plot->setAxisScale(QwtPlot::yRight, d_spectrogram->data()->interval(Qt::ZAxis).minValue(),
                         d_spectrogram->data()->interval(Qt::ZAxis).maxValue());
    d_plot->enableAxis(QwtPlot::yRight, type != ContourMap);

    d_plot->replot();
}

void Graph::restoreSpectrogram(ApplicationWindow *app, const QStringList &lst)
{
    QStringList::const_iterator line = lst.begin();
    QString s = (*line).trimmed();
    QString matrixName = s.remove("<matrix>").remove("</matrix>");
    Matrix *m = app->matrix(matrixName);
    if (!m)
        return;

    Spectrogram *sp = new Spectrogram(m);

    c_type.resize(++n_curves);
    c_type[n_curves - 1] = Graph::ColorMap;
    c_keys.resize(n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(sp);

    for (line++; line != lst.end(); line++) {
        QString s = *line;
        if (s.contains("<ColorPolicy>")) {
            int color_policy = s.remove("<ColorPolicy>").remove("</ColorPolicy>").trimmed().toInt();
            if (color_policy == Spectrogram::GrayScale)
                sp->setGrayScale();
            else if (color_policy == Spectrogram::Default)
                sp->setDefaultColorMap();
        } else if (s.contains("<ColorMap>")) {
            s = *(++line);
            int mode = s.remove("<Mode>").remove("</Mode>").trimmed().toInt();
            s = *(++line);
            QColor color1 =
                    QColor(COLORVALUE(s.remove("<MinColor>").remove("</MinColor>").trimmed()));
            s = *(++line);
            QColor color2 =
                    QColor(COLORVALUE(s.remove("<MaxColor>").remove("</MaxColor>").trimmed()));

            LinearColorMap colorMap = LinearColorMap(color1, color2);
            colorMap.setMode((QwtLinearColorMap::Mode)mode);

            s = *(++line);
            int stops = s.remove("<ColorStops>").remove("</ColorStops>").trimmed().toInt();
            for (int i = 0; i < stops; i++) {
                s = (*(++line)).trimmed();
                QStringList l = s.remove("<Stop>").remove("</Stop>").split("\t");
                colorMap.addColorStop(l[0].toDouble(), QColor(COLORVALUE(l[1])));
            }
            sp->setCustomColorMap(colorMap);
            line++;
        } else if (s.contains("<Image>")) {
            int mode = s.remove("<Image>").remove("</Image>").trimmed().toInt();
            sp->setDisplayMode(QwtPlotSpectrogram::ImageMode, mode);
        } else if (s.contains("<ContourLines>")) {
            int contours = s.remove("<ContourLines>").remove("</ContourLines>").trimmed().toInt();
            sp->setDisplayMode(QwtPlotSpectrogram::ContourMode, contours);
            if (contours) {
                s = (*(++line)).trimmed();
                int levels = s.remove("<Levels>").remove("</Levels>").toInt();
                sp->setLevelsNumber(levels);

                s = (*(++line)).trimmed();
                int defaultPen = s.remove("<DefaultPen>").remove("</DefaultPen>").toInt();
                if (!defaultPen)
                    sp->setDefaultContourPen(QPen(Qt::NoPen));
                else {
                    s = (*(++line)).trimmed();
                    QColor c = QColor(COLORVALUE(s.remove("<PenColor>").remove("</PenColor>")));
                    s = (*(++line)).trimmed();
                    int width = s.remove("<PenWidth>").remove("</PenWidth>").toInt();
                    s = (*(++line)).trimmed();
                    int style = s.remove("<PenStyle>").remove("</PenStyle>").toInt();
                    sp->setDefaultContourPen(QPen(c, width, Graph::getPenStyle(style)));
                }
            }
        } else if (s.contains("<ColorBar>")) {
            s = *(++line);
            int color_axis = s.remove("<axis>").remove("</axis>").trimmed().toInt();
            s = *(++line);
            int width = s.remove("<width>").remove("</width>").trimmed().toInt();

            QwtScaleWidget *colorAxis = d_plot->axisWidget(color_axis);
            if (colorAxis) {
                colorAxis->setColorBarWidth(width);
                colorAxis->setColorBarEnabled(true);
            }
            line++;
        } else if (s.contains("<Visible>")) {
            int on = s.remove("<Visible>").remove("</Visible>").trimmed().toInt();
            sp->setVisible(on);
        }
    }
}

bool Graph::validCurvesDataSize() const
{
    if (!n_curves) {
        QMessageBox::warning(const_cast<Graph *>(this), tr("Warning"),
                             tr("There are no curves available on this plot!"));
        return false;
    } else {
        for (int i = 0; i < n_curves; i++) {
            QwtPlotItem *item = curve(i);
            if (item && item->rtti() != QwtPlotItem::Rtti_PlotSpectrogram) {
                QwtPlotCurve *c = (QwtPlotCurve *)item;
                if (c->dataSize() >= 2)
                    return true;
            }
        }
        QMessageBox::warning(const_cast<Graph *>(this), tr("Error"),
                             tr("There are no curves with more than two points on this plot. "
                                "Operation aborted!"));
        return false;
    }
}

Graph::~Graph()
{
    setActiveTool(NULL);
    if (d_range_selector)
        delete d_range_selector;
    clearReferenceItems();
    if (d_polar_grid) {
        d_polar_grid->detach();
        delete d_polar_grid;
        d_polar_grid = nullptr;
    }
    if (d_ternary_grid) {
        d_ternary_grid->detach();
        delete d_ternary_grid;
        d_ternary_grid = nullptr;
    }
    delete titlePicker;
    delete scalePicker;
    delete cp;
    setInsetOf(nullptr);
    delete d_plot;
}

GraphAxesSnapshot Graph::captureAxesSnapshot() const
{
    GraphAxesSnapshot snap;
    for (int i = 0; i < QwtPlot::axisCnt; ++i) {
        auto &st = snap.axes[i];
        const QwtScaleDiv div = d_plot->axisScaleDiv(i);
        st.lower = div.lowerBound();
        st.upper = div.upperBound();
        st.userStep = d_user_step.value(i, 0.0);
        const QwtScaleEngine *eng = d_plot->axisScaleEngine(i);
        st.logScale = isLogEngine(eng);
        st.inverted = (div.lowerBound() > div.upperBound())
                || (eng && eng->testAttribute(QwtScaleEngine::Inverted));
        st.autoScale = d_plot->axisAutoScale(i);
    }
    return snap;
}

void Graph::applyAxesSnapshot(const GraphAxesSnapshot &snap)
{
    const bool prev = d_restoring_undo;
    d_restoring_undo = true;
    for (int i = 0; i < QwtPlot::axisCnt; ++i) {
        const auto &st = snap.axes[i];
        QwtScaleEngine *eng = newScaleEngine(i, qMin(st.lower, st.upper),
                                             qMax(st.lower, st.upper), st.logScale);
        if (st.inverted)
            eng->setAttribute(QwtScaleEngine::Inverted, true);
        d_plot->setAxisScaleEngine(i, eng);
        d_user_step[i] = st.userStep;
        if (st.autoScale) {
            d_plot->setAxisAutoScale(i, true);
        } else {
            const double lo = qMin(st.lower, st.upper);
            const double hi = qMax(st.lower, st.upper);
            if (!st.logScale || (lo > 0.0 && hi > 0.0)) {
                QwtScaleDiv div = eng->divideScale(lo, hi, d_plot->axisMaxMajor(i),
                                                   d_plot->axisMaxMinor(i), st.userStep);
                if (st.inverted)
                    div.invert();
                d_plot->setAxisScaleDiv(i, div);
            }
        }
    }
    if (d_axis_breaks[QwtPlot::xBottom].enabled)
        updateSecondaryAxis(QwtPlot::xTop);
    if (d_axis_breaks[QwtPlot::yLeft].enabled)
        updateSecondaryAxis(QwtPlot::yRight);
    d_plot->replot();
    if (!d_texts.isEmpty() || !d_lines.isEmpty() || !d_images.isEmpty()) {
        updateMarkersBoundingRect();
        d_plot->replot();
    }
    d_restoring_undo = prev;
    notifyScales();
    emit modifiedGraph();
}

void Graph::notifyScales()
{
    for (int i = 0; i < QwtPlot::axisCnt; ++i)
        emit axisScaleChanged(this, i);
}

QVector<Graph::AxisLink> Graph::axisLinks() const
{
    return QVector<AxisLink>(d_axis_links, d_axis_links + QwtPlot::axisCnt);
}

void Graph::setAxisLinks(const QVector<AxisLink> &links)
{
    for (int i = 0; i < QwtPlot::axisCnt && i < links.size(); ++i)
        d_axis_links[i] = links[i];
}

void Graph::pushAxesUndo(const GraphAxesSnapshot &before, const QString &text, int mergeId)
{
    if (d_restoring_undo)
        return;
    const GraphAxesSnapshot after = captureAxesSnapshot();
    if (after == before)
        return;
    ApplicationWindow *app = nullptr;
    for (QWidget *p = this; p; p = p->parentWidget()) {
        if ((app = qobject_cast<ApplicationWindow *>(p)))
            break;
    }
    if (app && app->undoStack())
        app->undoStack()->push(new GraphAxesCommand(this, before, after, text, mergeId));
}

void Graph::clearForRestore()
{
    setActiveTool(nullptr);
    if (d_range_selector) {
        delete d_range_selector;
        d_range_selector = nullptr;
    }
    if (d_markers_selector) {
        delete d_markers_selector;
        d_markers_selector = nullptr;
    }
    setHighlightedCurve(-1);

    while (n_curves > 0)
        removeCurve(0);

    for (int id : std::as_const(d_texts))
        d_plot->removeMarker(id);
    d_texts.clear();
    for (int id : std::as_const(d_lines))
        d_plot->removeMarker(id);
    d_lines.clear();
    for (int id : std::as_const(d_images))
        d_plot->removeMarker(id);
    d_images.clear();
    legendMarkerID = -1;
    selectedMarker = -1;
    selectedMarkerType = None;

    clearReferenceItems();
    if (d_polar_grid) {
        d_polar_grid->detach();
        delete d_polar_grid;
        d_polar_grid = nullptr;
    }
    if (d_ternary_grid) {
        d_ternary_grid->detach();
        delete d_ternary_grid;
        d_ternary_grid = nullptr;
    }

    d_plot->setTitle(QString());
    if (Grid *g = grid()) {
        g->enableX(false);
        g->enableY(false);
        g->enableXMin(false);
        g->enableYMin(false);
    }
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        if (QwtScaleWidget *sw = d_plot->axisWidget(ax))
            sw->setColorBarEnabled(false);
        if (auto *sd = dynamic_cast<ScaleDraw *>(d_plot->axisScaleDraw(ax)))
            sd->setAxisBreak(false, 0.0, 0.0);
        d_axis_breaks[ax] = AxisBreak();
        d_user_step[ax] = 0.0;
        axisType[ax] = AxisType::Numeric;
        axesFormulas[ax] = QString();
        axesFormatInfo[ax] = QString();
    }
}

ReferenceItem *Graph::addReferenceLine(bool horizontal, double value, const QColor &color,
                                       int width, Qt::PenStyle style, const QString &label,
                                       int axis)
{
    auto *item = new ReferenceItem(horizontal ? ReferenceItem::HorizontalLine
                                              : ReferenceItem::VerticalLine,
                                   value, value, color, width, style, 100, label, axis);
    addReferenceItem(item);
    return item;
}

ReferenceItem *Graph::addShadedRegion(bool horizontal, double v1, double v2, const QColor &color,
                                      int opacity, const QString &label, int axis, int width,
                                      Qt::PenStyle style)
{
    auto *item = new ReferenceItem(horizontal ? ReferenceItem::HorizontalBand
                                              : ReferenceItem::VerticalBand,
                                   v1, v2, color, width, style, opacity, label, axis);
    addReferenceItem(item);
    return item;
}

void Graph::addReferenceItem(ReferenceItem *item)
{
    if (!item)
        return;
    d_reference_items.append(item);
    item->attach(d_plot);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::removeReferenceItem(int index)
{
    if (index < 0 || index >= d_reference_items.size())
        return;
    ReferenceItem *item = d_reference_items.takeAt(index);
    if (item) {
        item->detach();
        delete item;
    }
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::clearReferenceItems()
{
    for (ReferenceItem *item : std::as_const(d_reference_items)) {
        if (item) {
            item->detach();
            delete item;
        }
    }
    d_reference_items.clear();
}

void Graph::linkAxis(int targetAxis, Graph *source, int sourceAxis, const QString &formula)
{
    if (targetAxis < 0 || targetAxis >= QwtPlot::axisCnt)
        return;
    if (!source || source == this) {
        unlinkAxis(targetAxis);
        return;
    }
    if (sourceAxis < 0 || sourceAxis >= QwtPlot::axisCnt)
        sourceAxis = targetAxis;
    d_axis_links[targetAxis].source = source;
    d_axis_links[targetAxis].sourceAxis = sourceAxis;
    d_axis_links[targetAxis].formula = formula.trimmed();
    syncAxisFromSource(targetAxis);
}

void Graph::unlinkAxis(int targetAxis)
{
    if (targetAxis < 0 || targetAxis >= QwtPlot::axisCnt)
        return;
    d_axis_links[targetAxis] = AxisLink();
}

Graph *Graph::linkedSourceLayer(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return nullptr;
    return d_axis_links[axis].source;
}

int Graph::linkedSourceAxis(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return axis;
    return d_axis_links[axis].sourceAxis;
}

QString Graph::linkedFormula(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return QString();
    return d_axis_links[axis].formula;
}

bool Graph::syncAxisFromSource(int targetAxis)
{
    if (targetAxis < 0 || targetAxis >= QwtPlot::axisCnt)
        return false;
    const AxisLink &link = d_axis_links[targetAxis];
    if (!link.source || link.source == this)
        return false;

    const int sAxis = link.sourceAxis;
    const QwtScaleDiv sDiv = link.source->plotWidget()->axisScaleDiv(sAxis);
    double lo = sDiv.lowerBound();
    double hi = sDiv.upperBound();
    const QwtScaleEngine *sEng = link.source->plotWidget()->axisScaleEngine(sAxis);
    bool targetLog = isLogEngine(sEng);
    bool targetInverted = (lo > hi) || (sEng && sEng->testAttribute(QwtScaleEngine::Inverted));

    const QString f = link.formula.trimmed();
    if (!f.isEmpty() && f != QLatin1String("x")) {
        try {
            MyParser parser;
            double xVal = lo;
            parser.DefineVar("x", &xVal);
            parser.SetExpr(f.toUtf8().constData());
            const double newLo = parser.Eval();
            xVal = hi;
            const double newHi = parser.Eval();
            if (!std::isfinite(newLo) || !std::isfinite(newHi) || newLo == newHi)
                return false;
            lo = newLo;
            hi = newHi;
            targetLog = isLogEngine(d_plot->axisScaleEngine(targetAxis));
            targetInverted = (lo > hi);
        } catch (...) {
            return false;
        }
    }

    if (targetLog && (lo <= 0.0 || hi <= 0.0))
        targetLog = false;

    const QwtScaleDiv curDiv = d_plot->axisScaleDiv(targetAxis);
    const bool curLog = isLogEngine(d_plot->axisScaleEngine(targetAxis));
    const bool curInv = curDiv.lowerBound() > curDiv.upperBound();
    if (curLog == targetLog && curInv == targetInverted
        && GraphAxesSnapshot::samePlace(curDiv.lowerBound(), lo, hi - lo)
        && GraphAxesSnapshot::samePlace(curDiv.upperBound(), hi, hi - lo))
        return false;

    QwtScaleEngine *eng = newScaleEngine(targetAxis, qMin(lo, hi), qMax(lo, hi), targetLog);
    if (targetInverted)
        eng->setAttribute(QwtScaleEngine::Inverted, true);
    QwtScaleDiv newDiv = eng->divideScale(qMin(lo, hi), qMax(lo, hi),
                                          d_plot->axisMaxMajor(targetAxis),
                                          d_plot->axisMaxMinor(targetAxis), 0.0);
    if (targetInverted)
        newDiv.invert();
    d_plot->setAxisScaleEngine(targetAxis, eng);
    d_plot->setAxisScaleDiv(targetAxis, newDiv);
    d_user_step[targetAxis] = 0.0;
    if (targetAxis == QwtPlot::xBottom)
        updateSecondaryAxis(QwtPlot::xTop);
    else if (targetAxis == QwtPlot::yLeft)
        updateSecondaryAxis(QwtPlot::yRight);
    d_plot->replot();
    if (!d_texts.isEmpty() || !d_lines.isEmpty() || !d_images.isEmpty()) {
        updateMarkersBoundingRect();
        d_plot->replot();
    }
    return true;
}

bool Graph::setCurveColorMap(int curveIndex, const QString &colName, const QString &palette,
                             bool showColorBar)
{
    auto *dc = dynamic_cast<DataCurve *>(plotItem(curveIndex));
    if (!dc)
        return false;
    dc->setColorPalette(palette);
    dc->setShowColorBar(showColorBar);
    dc->setColorColumnName(colName);
    if (!colName.isEmpty() && dc->symbol().style() == QwtSymbol::NoSymbol) {
        Symbol s = dc->symbol();
        s.setStyle(QwtSymbol::Ellipse);
        s.setSize(QSize(7, 7));
        dc->setSymbol(s);
    }
    d_plot->replot();
    emit modifiedGraph();
    return true;
}

bool Graph::setCurveSymbolSizeColumn(int curveIndex, const QString &colName, double minSize,
                                     double maxSize)
{
    auto *dc = dynamic_cast<DataCurve *>(plotItem(curveIndex));
    if (!dc)
        return false;
    dc->setSymbolSizeRange(minSize, maxSize);
    dc->setSizeColumnName(colName);
    if (!colName.isEmpty() && dc->symbol().style() == QwtSymbol::NoSymbol) {
        Symbol s = dc->symbol();
        s.setStyle(QwtSymbol::Ellipse);
        s.setSize(QSize(7, 7));
        dc->setSymbol(s);
    }
    d_plot->replot();
    emit modifiedGraph();
    return true;
}

QString Graph::curveColorColumn(int curveIndex) const
{
    auto *dc = dynamic_cast<DataCurve *>(const_cast<Graph *>(this)->plotItem(curveIndex));
    return dc ? dc->colorColumnName() : QString();
}

QString Graph::curveSizeColumn(int curveIndex) const
{
    auto *dc = dynamic_cast<DataCurve *>(const_cast<Graph *>(this)->plotItem(curveIndex));
    return dc ? dc->sizeColumnName() : QString();
}

void Graph::setAntialiasing(bool on, bool update)
{
    if (d_antialiasing == on)
        return;

    d_antialiasing = on;

    if (update) {
        QList<int> curve_keys = d_plot->curveKeys();
        for (int i = 0; i < (int)curve_keys.count(); i++) {
            QwtPlotItem *c = d_plot->plotItem(curve_keys[i]);
            if (c)
                c->setRenderHint(QwtPlotItem::RenderAntialiased, d_antialiasing);
        }
        QList<int> marker_keys = d_plot->markerKeys();
        for (int i = 0; i < (int)marker_keys.count(); i++) {
            QwtPlotMarker *m = d_plot->marker(marker_keys[i]);
            if (m)
                m->setRenderHint(QwtPlotItem::RenderAntialiased, d_antialiasing);
        }
        d_plot->replot();
    }
}

bool Graph::focusNextPrevChild(bool)
{
    QList<int> mrkKeys = d_plot->markerKeys();
    int n = mrkKeys.size();
    if (n < 2)
        return false;

    int min_key = mrkKeys[0], max_key = mrkKeys[0];
    for (int i = 0; i < n; i++) {
        if (mrkKeys[i] >= max_key)
            max_key = mrkKeys[i];
        if (mrkKeys[i] <= min_key)
            min_key = mrkKeys[i];
    }

    int key = selectedMarker;
    if (key >= 0) {
        key++;
        if (key > max_key)
            key = min_key;
    } else
        key = min_key;

    cp->disableEditing();

    setSelectedMarker(key);
    return true;
}

QString Graph::axisFormatInfo(int axis)
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return QString();
    else
        return axesFormatInfo[axis];
}

void Graph::updateCurveNames(const QString &oldName, const QString &newName, bool updateTableName)
{
    // update plotted curves list
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotItem *it = d_plot->plotItem(keys[i]);
        if (!it)
            continue;
        if (it->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;

        DataCurve *c = dynamic_cast<DataCurve *>(it);
        if (c && c->plotAssociation().contains(oldName))
            c->updateColumnNames(oldName, newName, updateTableName);
    }

    if (legendMarkerID >= 0) { // update legend
        Legend *mrk = (Legend *)d_plot->marker(legendMarkerID);
        if (mrk) {
            // names of columns, not other words that contain the old name
            const QRegularExpression re("(?<![\\w-])" + QRegularExpression::escape(oldName)
                                                + (updateTableName ? "(?=_)" : "(?![\\w-])"),
                                        QRegularExpression::UseUnicodePropertiesOption);
            QString name = newName;
            const QString before = mrk->text();
            const QString text = QString(before).replace(re, name.replace("\\", "\\\\"));
            if (text != before) {
                mrk->setText(text);
                d_plot->replot();
            }
        }
    }
}

void Graph::setCurveFullRange(int curveIndex)
{
    DataCurve *c = (DataCurve *)curve(curveIndex);
    if (c) {
        c->setFullRange();
        updatePlot();
        emit modifiedGraph();
    }
}

DataCurve *Graph::masterCurve(QwtErrorPlotCurve *er)
{
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotItem *it = d_plot->plotItem(keys[i]);
        if (!it)
            continue;
        if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        if (((PlotCurve *)it)->type() == Function)
            continue;

        if (((DataCurve *)it)->plotAssociation() == er->masterCurve()->plotAssociation())
            return (DataCurve *)it;
    }
    return 0;
}

DataCurve *Graph::masterCurve(const QString &xColName, const QString &yColName)
{
    QString master_curve = xColName + "(X)," + yColName + "(Y)";
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotItem *it = d_plot->plotItem(keys[i]);
        if (!it)
            continue;
        if (it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        if (((PlotCurve *)it)->type() == Function)
            continue;

        if (((DataCurve *)it)->plotAssociation() == master_curve)
            return (DataCurve *)it;
    }
    return 0;
}

void Graph::showCurve(int index, bool visible)
{
    QwtPlotItem *it = plotItem(index);
    if (it)
        it->setVisible(visible);

    emit modifiedGraph();
}

int Graph::visibleCurves()
{
    int c = 0;
    QList<int> keys = d_plot->curveKeys();
    for (int i = 0; i < (int)keys.count(); i++) {
        QwtPlotItem *it = d_plot->plotItem(keys[i]);
        if (it && it->isVisible())
            c++;
    }
    return c;
}

QPageSize::PageSizeId Graph::minPageSize(const QPrinter &printer, const QRect &r)
{
    const double margin_mm = 2.0; // 2 mm margins
    double w_mm = 2 * margin_mm + (double)(r.width()) / (double)printer.logicalDpiX() * 25.4;
    double h_mm = 2 * margin_mm + (double)(r.height()) / (double)printer.logicalDpiY() * 25.4;

    int w, h;
    if (w_mm / h_mm > 1) {
        w = (int)ceil(w_mm);
        h = (int)ceil(h_mm);
    } else {
        h = (int)ceil(w_mm);
        w = (int)ceil(h_mm);
    }

    QPageSize::PageSizeId size = QPageSize::A5;
    if (w < 45 && h < 32)
        size = QPageSize::B10;
    else if (w < 52 && h < 37)
        size = QPageSize::A9;
    else if (w < 64 && h < 45)
        size = QPageSize::B9;
    else if (w < 74 && h < 52)
        size = QPageSize::A8;
    else if (w < 91 && h < 64)
        size = QPageSize::B8;
    else if (w < 105 && h < 74)
        size = QPageSize::A7;
    else if (w < 128 && h < 91)
        size = QPageSize::B7;
    else if (w < 148 && h < 105)
        size = QPageSize::A6;
    else if (w < 182 && h < 128)
        size = QPageSize::B6;
    else if (w < 210 && h < 148)
        size = QPageSize::A5;
    else if (w < 220 && h < 110)
        size = QPageSize::DLE;
    else if (w < 229 && h < 163)
        size = QPageSize::C5E;
    else if (w < 241 && h < 105)
        size = QPageSize::Comm10E;
    else if (w < 257 && h < 182)
        size = QPageSize::B5;
    else if (w < 279 && h < 216)
        size = QPageSize::Letter;
    else if (w < 297 && h < 210)
        size = QPageSize::A4;
    else if (w < 330 && h < 210)
        size = QPageSize::Folio;
    else if (w < 356 && h < 216)
        size = QPageSize::Legal;
    else if (w < 364 && h < 257)
        size = QPageSize::B4;
    else if (w < 420 && h < 297)
        size = QPageSize::A3;
    else if (w < 515 && h < 364)
        size = QPageSize::B3;
    else if (w < 594 && h < 420)
        size = QPageSize::A2;
    else if (w < 728 && h < 515)
        size = QPageSize::B2;
    else if (w < 841 && h < 594)
        size = QPageSize::A1;
    else if (w < 1030 && h < 728)
        size = QPageSize::B1;
    else if (w < 1189 && h < 841)
        size = QPageSize::A0;
    else if (w < 1456 && h < 1030)
        size = QPageSize::B0;

    return size;
}

int Graph::mapToQwtAxis(int axis)
{
    int a = -1;
    switch (axis) {
    case 0:
        a = QwtPlot::xBottom;
        break;
    case 1:
        a = QwtPlot::yLeft;
        break;
    case 2:
        a = QwtPlot::xTop;
        break;
    case 3:
        a = QwtPlot::yRight;
        break;
    }
    return a;
}

void Graph::print(QPainter *painter, const QRect &plotRect)
{
    const bool was_highlighted = d_highlight_item && d_highlight_item->isVisible();
    if (was_highlighted)
        d_highlight_item->setVisible(false);
    d_plot->print(painter, plotRect);
    if (was_highlighted)
        d_highlight_item->setVisible(true);
}

void Graph::setHighlightedCurve(long curveKey)
{
    if (curveKey >= 0 && (!d_plot || !d_plot->curve(curveKey)))
        curveKey = -1;
    if (d_highlighted_curve_key == curveKey)
        return;
    d_highlighted_curve_key = curveKey;
    if (d_highlight_item)
        d_highlight_item->setVisible(curveKey >= 0);
    if (d_plot)
        d_plot->replot();
}

void Graph::selectCurveByKey(long curveKey)
{
    setHighlightedCurve(curveKey);
    if (d_highlighted_curve_key >= 0) {
        const int idx = curveIndex(d_highlighted_curve_key);
        if (idx >= 0)
            emit curveSelected(idx);
    }
}

void Graph::deselect()
{
    deselectMarker();
    scalePicker->deselect();
    titlePicker->setSelected(false);
    setHighlightedCurve(-1);
}

namespace {
struct CopiedCurveFormat
{
    int curveType = Graph::Line;
    QwtPlotCurve::CurveStyle curveStyle = QwtPlotCurve::Lines;
    QPen pen;
    QBrush brush;
    Symbol symbol;
    QString colorPalette;
    bool showColorBar = true;
    double sizeMin = 4.0;
    double sizeMax = 20.0;
};

struct CopiedGraphFormat
{
    bool valid = false;
    GraphAxesSnapshot axesSnap;
    QVector<bool> enabledAxes;
    QList<int> majTicks;
    QList<int> minTicks;
    int majTickLen = 9;
    int minTickLen = 5;
    int axesLineWidth = 1;
    bool axesBackbones = true;
    QList<int> baselines;
    int labelRotations[QwtPlot::axisCnt] = { 0, 0, 0, 0 };
    char labelFmt[QwtPlot::axisCnt] = { 'g', 'g', 'g', 'g' };
    int labelPrec[QwtPlot::axisCnt] = { 4, 4, 4, 4 };

    bool gridX = false, gridY = false, gridXMin = false, gridYMin = false;
    bool gridZeroX = false, gridZeroY = false;
    QPen gridMajX, gridMinX, gridMajY, gridMinY;
    int gridXAxis = QwtPlot::xBottom;
    int gridYAxis = QwtPlot::yLeft;

    QColor bgColor;
    QColor canvasColor;
    bool framed = false;
    int frameWidth = 1;
    QColor frameColor;
    int margin = 5;
    bool antialiasing = true;

    QFont titleFont;
    QColor titleColor;
    QFont axisTitleFonts[QwtPlot::axisCnt];
    QFont axisNumberFonts[QwtPlot::axisCnt];
    QColor axisColors[QwtPlot::axisCnt];
    QColor axisNumColors[QwtPlot::axisCnt];
    QColor axisTitleColors[QwtPlot::axisCnt];

    bool hasLegendStyle = false;
    QFont legendFont;
    QColor legendTextColor;
    QColor legendBgColor;
    int legendFrame = 0;

    Graph::AxisBreak axisBreaks[QwtPlot::axisCnt];
    QVector<CopiedCurveFormat> curves;
};

CopiedGraphFormat &graphFormatClipboard()
{
    static CopiedGraphFormat clip;
    return clip;
}
} // namespace

bool Graph::hasCopiedFormat()
{
    return graphFormatClipboard().valid;
}

void Graph::clearCopiedFormat()
{
    graphFormatClipboard() = CopiedGraphFormat();
}

void Graph::copyFormat(int curveIndex)
{
    CopiedGraphFormat clip;
    clip.valid = true;
    clip.axesSnap = captureAxesSnapshot();
    clip.enabledAxes = enabledAxes();
    clip.majTicks = d_plot->getMajorTicksType();
    clip.minTicks = d_plot->getMinorTicksType();
    clip.majTickLen = majorTickLength();
    clip.minTickLen = minorTickLength();
    clip.axesLineWidth = d_plot->axesLinewidth();
    clip.axesBackbones = axesBackbones();
    clip.baselines = axesBaseline();
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        clip.labelRotations[ax] = labelsRotation(ax);
        if (auto *sd = dynamic_cast<ScaleDraw *>(d_plot->axisScaleDraw(ax)))
            sd->labelFormat(clip.labelFmt[ax], clip.labelPrec[ax]);
        clip.axisTitleFonts[ax] = axisTitleFont(ax);
        clip.axisNumberFonts[ax] = axisFont(ax);
        clip.axisColors[ax] = axisColor(ax);
        clip.axisNumColors[ax] = axisNumbersColor(ax);
        clip.axisTitleColors[ax] = axisTitleColor(ax);
        clip.axisBreaks[ax] = d_axis_breaks[ax];
    }

    if (Grid *g = grid()) {
        clip.gridX = g->xEnabled();
        clip.gridY = g->yEnabled();
        clip.gridXMin = g->xMinEnabled();
        clip.gridYMin = g->yMinEnabled();
        clip.gridZeroX = g->xZeroLineEnabled();
        clip.gridZeroY = g->yZeroLineEnabled();
        clip.gridMajX = g->majPenX();
        clip.gridMinX = g->minPenX();
        clip.gridMajY = g->majPenY();
        clip.gridMinY = g->minPenY();
        clip.gridXAxis = g->xAxis();
        clip.gridYAxis = g->yAxis();
    }

    clip.bgColor = d_plot->paletteBackgroundColor();
    clip.canvasColor = d_plot->canvasBackground().color();
    clip.framed = framed();
    clip.frameWidth = canvasFrameWidth();
    clip.frameColor = canvasFrameColor();
    clip.margin = d_plot->margin();
    clip.antialiasing = antialiasing();

    clip.titleFont = d_plot->title().font();
    clip.titleColor = d_plot->title().color();

    if (Legend *leg = legend()) {
        clip.hasLegendStyle = true;
        clip.legendFont = leg->font();
        clip.legendTextColor = leg->textColor();
        clip.legendBgColor = leg->backgroundColor();
        clip.legendFrame = leg->frameStyle();
    }

    auto captureCurve = [&](int idx) {
        if (idx < 0 || idx >= n_curves)
            return;
        PlotCurve *pc = dynamic_cast<PlotCurve *>(curve(idx));
        if (!pc)
            return;
        CopiedCurveFormat cf;
        cf.curveType = c_type.value(idx, pc->type());
        cf.curveStyle = pc->style();
        cf.pen = pc->pen();
        cf.brush = pc->brush();
        cf.symbol = pc->symbol();
        if (auto *dc = dynamic_cast<DataCurve *>(pc)) {
            cf.colorPalette = dc->colorPalette();
            cf.showColorBar = dc->showColorBar();
            cf.sizeMin = dc->symbolSizeMin();
            cf.sizeMax = dc->symbolSizeMax();
        }
        clip.curves.append(cf);
    };

    if (curveIndex >= 0) {
        captureCurve(curveIndex);
    } else {
        for (int i = 0; i < n_curves; ++i)
            captureCurve(i);
    }

    graphFormatClipboard() = clip;
}

bool Graph::pasteFormat(int scope, int targetCurveIndex)
{
    const CopiedGraphFormat &clip = graphFormatClipboard();
    if (!clip.valid || scope == 0)
        return false;

    GraphUndoScope undoScope(this, tr("Paste Format"));

    if (scope & FormatAxes) {
        enableAxes(clip.enabledAxes);
        applyAxesSnapshot(clip.axesSnap);
        for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
            const auto &b = clip.axisBreaks[ax];
            if (b.enabled && b.end > b.start)
                setAxisBreak(ax, true, b.start, b.end, b.pos * 100.0);
            else if (d_axis_breaks[ax].enabled)
                clearAxisBreak(ax);
        }
        setMajorTicksType(clip.majTicks);
        setMinorTicksType(clip.minTicks);
        setTicksLength(clip.minTickLen, clip.majTickLen);
        setAxesLinewidth(clip.axesLineWidth);
        drawAxesBackbones(clip.axesBackbones);
        setAxesBaseline(clip.baselines);
        for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
            setAxisLabelRotation(ax, clip.labelRotations[ax]);
            if (auto *sd = dynamic_cast<ScaleDraw *>(d_plot->axisScaleDraw(ax)))
                sd->setLabelFormat(clip.labelFmt[ax], clip.labelPrec[ax]);
        }
        if (Grid *g = grid()) {
            g->enableX(clip.gridX);
            g->enableY(clip.gridY);
            g->enableXMin(clip.gridXMin);
            g->enableYMin(clip.gridYMin);
            g->enableZeroLineX(clip.gridZeroX);
            g->enableZeroLineY(clip.gridZeroY);
            g->setAxes(clip.gridXAxis, clip.gridYAxis);
            if (!(scope & FormatColors)) {
                QPen mx = clip.gridMajX;
                mx.setColor(g->majPenX().color());
                g->setMajPenX(mx);
                QPen mnx = clip.gridMinX;
                mnx.setColor(g->minPenX().color());
                g->setMinPenX(mnx);
                QPen my = clip.gridMajY;
                my.setColor(g->majPenY().color());
                g->setMajPenY(my);
                QPen mny = clip.gridMinY;
                mny.setColor(g->minPenY().color());
                g->setMinPenY(mny);
            }
        }
    }

    if (scope & FormatColors) {
        setBackgroundColor(clip.bgColor);
        setCanvasBackground(clip.canvasColor);
        drawCanvasFrame(clip.framed, clip.frameWidth, clip.frameColor);
        setMargin(clip.margin);
        setAntialiasing(clip.antialiasing, false);
        setTitleColor(clip.titleColor);

        QStringList axCols, numCols, titleCols;
        for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
            axCols << clip.axisColors[ax].name();
            numCols << clip.axisNumColors[ax].name();
            titleCols << clip.axisTitleColors[ax].name();
        }
        setAxesColors(axCols);
        setAxesNumColors(numCols);
        setAxesTitleColor(titleCols);

        if (Grid *g = grid()) {
            if (scope & FormatAxes) {
                g->setMajPenX(clip.gridMajX);
                g->setMinPenX(clip.gridMinX);
                g->setMajPenY(clip.gridMajY);
                g->setMinPenY(clip.gridMinY);
            } else {
                QPen p = g->majPenX();
                p.setColor(clip.gridMajX.color());
                g->setMajPenX(p);
                p = g->minPenX();
                p.setColor(clip.gridMinX.color());
                g->setMinPenX(p);
                p = g->majPenY();
                p.setColor(clip.gridMajY.color());
                g->setMajPenY(p);
                p = g->minPenY();
                p.setColor(clip.gridMinY.color());
                g->setMinPenY(p);
            }
        }
        if (clip.hasLegendStyle) {
            if (Legend *leg = legend()) {
                leg->setTextColor(clip.legendTextColor);
                leg->setBackgroundColor(clip.legendBgColor);
                leg->setFrameStyle(clip.legendFrame);
            }
        }
    }

    if (scope & FormatFonts) {
        setTitleFont(clip.titleFont);
        for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
            setAxisTitleFont(ax, clip.axisTitleFonts[ax]);
            setAxisFont(ax, clip.axisNumberFonts[ax]);
        }
        if (clip.hasLegendStyle) {
            if (Legend *leg = legend())
                leg->setFont(clip.legendFont);
        }
    }

    if ((scope & FormatCurves) && !clip.curves.isEmpty()) {
        auto isCompatibleXY = [](int t) {
            return t == Line || t == Scatter || t == LineSymbols || t == Area
                    || t == VerticalDropLines || t == Spline || t == HorizontalSteps
                    || t == VerticalSteps;
        };
        auto applyToCurve = [&](int idx, const CopiedCurveFormat &cf) {
            if (idx < 0 || idx >= n_curves)
                return;
            PlotCurve *pc = dynamic_cast<PlotCurve *>(curve(idx));
            if (!pc)
                return;
            if (isCompatibleXY(c_type[idx]) && isCompatibleXY(cf.curveType)) {
                c_type[idx] = cf.curveType;
                pc->setType(cf.curveType);
                pc->setStyle(cf.curveStyle);
            }
            pc->setPen(cf.pen);
            pc->setBrush(cf.brush);
            pc->setSymbol(cf.symbol);
            if (auto *dc = dynamic_cast<DataCurve *>(pc)) {
                if (!cf.colorPalette.isEmpty())
                    dc->setColorPalette(cf.colorPalette);
                dc->setSymbolSizeRange(cf.sizeMin, cf.sizeMax);
                if (!dc->colorColumnName().isEmpty())
                    dc->setShowColorBar(cf.showColorBar);
            }
        };

        if (targetCurveIndex >= 0) {
            applyToCurve(targetCurveIndex, clip.curves.first());
        } else {
            for (int i = 0; i < n_curves; ++i)
                applyToCurve(i, clip.curves[i % clip.curves.size()]);
        }
        if (Legend *leg = legend())
            leg->setText(legendText());
    }

    d_plot->replot();
    emit modifiedGraph();
    return true;
}

void Graph::setAxisBreak(int axis, bool enabled, double breakStart, double breakEnd,
                         double posPercent)
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return;
    AxisBreak &brk = d_axis_breaks[axis];
    if (!enabled || !std::isfinite(breakStart) || !std::isfinite(breakEnd)
        || breakEnd <= breakStart) {
        brk = AxisBreak();
    } else {
        brk.enabled = true;
        brk.start = breakStart;
        brk.end = breakEnd;
        brk.pos = qBound(0.15, posPercent / 100.0, 0.85);
    }

    const QwtScaleDiv div = d_plot->axisScaleDiv(axis);
    const double lo = qMin(div.lowerBound(), div.upperBound());
    const double hi = qMax(div.lowerBound(), div.upperBound());
    const bool inv = (div.lowerBound() > div.upperBound())
            || (d_plot->axisScaleEngine(axis)
                && d_plot->axisScaleEngine(axis)->testAttribute(QwtScaleEngine::Inverted));
    const int scaleType = isLogEngine(d_plot->axisScaleEngine(axis)) ? 1 : 0;
    setScale(axis, lo, hi, d_user_step.value(axis, 0.0), d_plot->axisMaxMajor(axis),
             d_plot->axisMaxMinor(axis), scaleType, inv);
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::clearAxisBreak(int axis)
{
    setAxisBreak(axis, false, 0.0, 0.0, 50.0);
}

bool Graph::hasAxisBreak(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return false;
    return d_axis_breaks[axis].enabled;
}

double Graph::axisBreakStart(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return 0.0;
    return d_axis_breaks[axis].start;
}

double Graph::axisBreakEnd(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return 0.0;
    return d_axis_breaks[axis].end;
}

double Graph::axisBreakPosition(int axis) const
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return 50.0;
    return d_axis_breaks[axis].pos * 100.0;
}

bool Graph::setCurveDataLabels(int curveIndex, int source, const QString &labelCol, int offsetX,
                               int offsetY, int rotation, bool skipOverlap, bool halo)
{
    auto *dc = dynamic_cast<DataCurve *>(plotItem(curveIndex));
    if (!dc)
        return false;
    dc->setDataLabelColumn(labelCol);
    dc->setDataLabelOffset(offsetX, offsetY);
    dc->setDataLabelRotation(rotation);
    dc->setDataLabelSkipOverlap(skipOverlap);
    dc->setDataLabelHalo(halo);
    dc->setDataLabelSource(source);
    d_plot->replot();
    emit modifiedGraph();
    return true;
}

int Graph::curveDataLabelSource(int curveIndex) const
{
    auto *dc = dynamic_cast<DataCurve *>(const_cast<Graph *>(this)->plotItem(curveIndex));
    return dc ? dc->dataLabelSource() : int(DataCurve::NoLabels);
}

bool Graph::setCurveYOffset(int curveIndex, double dy)
{
    auto *dc = dynamic_cast<DataCurve *>(plotItem(curveIndex));
    if (!dc)
        return false;
    dc->setYOffset(dy);
    d_plot->replot();
    updateSecondaryAxis(QwtPlot::yRight); // the automatic scale of the left axis has changed
    d_plot->replot();
    emit modifiedGraph();
    return true;
}

double Graph::curveYOffset(int curveIndex) const
{
    auto *dc = dynamic_cast<DataCurve *>(const_cast<Graph *>(this)->plotItem(curveIndex));
    return dc ? dc->yOffset() : 0.0;
}

void Graph::plotViolinDiagram(Table *w, const QStringList &names, bool withBox, bool showJitter,
                              int startRow, int endRow)
{
    plotBoxDiagram(w, names, startRow, endRow);
    const int firstIdx = qMax(0, n_curves - int(names.size()));
    for (int j = firstIdx; j < n_curves; ++j) {
        if (auto *bc = dynamic_cast<BoxCurve *>(plotItem(j))) {
            bc->setBoxStyle(withBox ? BoxCurve::ViolinBox : BoxCurve::Violin);
            bc->setShowJitterPoints(showJitter);
            QColor fill = bc->pen().color();
            fill.setAlpha(85);
            bc->setBrush(QBrush(fill, Qt::SolidPattern));
        }
    }
    updatePlot();
}

void Graph::plotWaterfall(Table *w, const QStringList &names, double yOffset, bool autoOffset,
                          bool opaqueFill, int startRow, int endRow)
{
    if (!w || names.isEmpty())
        return;
    if (endRow < 0)
        endRow = w->numRows() - 1;

    double step = yOffset;
    if (autoOffset) {
        QVector<double> spans;
        for (const QString &colName : names) {
            Column *col = w->column(colName);
            if (!col)
                continue;
            double lo = std::numeric_limits<double>::infinity();
            double hi = -std::numeric_limits<double>::infinity();
            const int rEnd = qMin(endRow, col->rowCount() - 1);
            for (int r = qMax(0, startRow); r <= rEnd; ++r) {
                if (col->isInvalid(r) || col->isMasked(r))
                    continue;
                const double v = col->valueAt(r);
                if (std::isfinite(v)) {
                    lo = qMin(lo, v);
                    hi = qMax(hi, v);
                }
            }
            if (std::isfinite(lo) && std::isfinite(hi) && hi > lo)
                spans.append(hi - lo);
        }
        if (!spans.isEmpty()) {
            std::sort(spans.begin(), spans.end());
            step = 1.15 * spans[spans.size() / 2];
        } else {
            step = 1.0;
        }
    }

    const int beforeCurves = n_curves;
    insertCurvesList(w, names, Line, 1, 0, startRow, endRow);
    const QColor canvasCol = d_plot->canvasBackground().color().isValid()
            ? d_plot->canvasBackground().color()
            : QColor(Qt::white);
    const int added = n_curves - beforeCurves;
    for (int k = 0; k < added; ++k) {
        auto *dc = dynamic_cast<DataCurve *>(plotItem(beforeCurves + k));
        if (!dc)
            continue;
        const double dy = k * step;
        if (dy != 0.0)
            dc->setYOffset(dy);
        if (opaqueFill) {
            dc->setBaseline(dy);
            dc->setBrush(QBrush(canvasCol, Qt::SolidPattern));
            // Higher-index curves sit behind lower-index curves for classic waterfall occlusion
            dc->setZ(20.0 + double(added - k));
        }
    }
    updatePlot();
}

namespace {

bool readCurveRowDouble(Column *col, int row, double &out)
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

//! These rows of `col` get or lose their mask in one step: one by one it is quadratic
void maskRows(Column *col, const QSet<int> &rows, bool mask)
{
    if (!col || rows.isEmpty())
        return;
    QVector<bool> state(col->rowCount(), false);
    for (const Interval<int> &iv : col->maskedIntervals())
        for (int r = qMax(0, iv.start()); r <= qMin(iv.end(), int(state.size()) - 1); ++r)
            state[r] = true;
    for (int r : rows)
        if (r >= 0 && r < state.size())
            state[r] = mask;
    QList<Interval<int>> intervals;
    for (int r = 0; r < state.size(); ++r) {
        if (!state[r])
            continue;
        const int first = r;
        while (r + 1 < state.size() && state[r + 1])
            ++r;
        intervals.append(Interval<int>(first, r));
    }
    col->setMaskedIntervals(intervals);
}

bool isDataCurveMaskable(const DataCurve *dc)
{
    if (!dc || !dc->table())
        return false;
    const int t = dc->type();
    return t != Graph::Function && t != Graph::Pie && t != Graph::Box && t != Graph::Histogram
            && t != Graph::ErrorBars && t != Graph::VectXYXY && t != Graph::VectXYAM;
}

QString resolveTargetColumn(Table *src, Table *dst, const QString &fullName, bool matchByName)
{
    if (!src || !dst || fullName.isEmpty())
        return QString();
    QString bare = fullName;
    const QString prefix = src->name() + "_";
    if (bare.startsWith(prefix))
        bare.remove(0, prefix.size());

    int oldIdx = src->colIndex(fullName);
    if (oldIdx < 0)
        oldIdx = src->colIndex(bare);

    if (matchByName) {
        int dstIdx = dst->colIndex(bare);
        if (dstIdx >= 0)
            return dst->colName(dstIdx);
    }
    if (oldIdx >= 0 && oldIdx < dst->numCols())
        return dst->colName(oldIdx);
    return QString();
}

} // namespace

bool Graph::curveRowPosition(const DataCurve *dc, Column *xCol, Column *yCol, int row, double &x,
                             double &y)
{
    if (auto *pc = dynamic_cast<const PolarCurve *>(dc))
        return pc->rowPosition(row, x, y);
    if (auto *tc = dynamic_cast<const TernaryCurve *>(dc))
        return tc->rowPosition(row, x, y);
    if (!readCurveRowDouble(xCol, row, x) || !readCurveRowDouble(yCol, row, y))
        return false;
    y += dc->yOffset();
    return true;
}

int Graph::maskPointsInCanvasRect(const QRect &rect, bool unmask, bool singleClosest,
                                  int curveIndex)
{
    if (!d_plot || rect.isEmpty())
        return 0;

    struct TargetOp {
        Table *table;
        Column *xCol;
        Column *yCol;
        DataCurve *curve;
        int row;
        double dist2;
    };
    QVector<TargetOp> hits;
    const QPointF center = rect.center();

    const int firstIdx = (curveIndex >= 0 && curveIndex < n_curves) ? curveIndex : 0;
    const int lastIdx = (curveIndex >= 0 && curveIndex < n_curves) ? curveIndex : (n_curves - 1);

    for (int i = firstIdx; i <= lastIdx; ++i) {
        QwtPlotItem *item = plotItem(i);
        if (!item || !item->isVisible() || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        auto *dc = dynamic_cast<DataCurve *>(item);
        if (!isDataCurveMaskable(dc))
            continue;
        Table *tbl = dc->table();
        Column *xCol = tbl->column(dc->xColumnName());
        Column *yCol = tbl->column(dc->title().text());
        if (!xCol || !yCol)
            continue;
        Column *plotXCol = (dc->type() == HorizontalBars) ? yCol : xCol;
        Column *plotYCol = (dc->type() == HorizontalBars) ? xCol : yCol;

        const QwtScaleMap xMap = d_plot->canvasMap(dc->xAxis());
        const QwtScaleMap yMap = d_plot->canvasMap(dc->yAxis());

        const int startRow = qMax(0, dc->startRow());
        int endRow = dc->endRow();
        if (endRow < 0 || endRow >= tbl->numRows())
            endRow = tbl->numRows() - 1;
        endRow = qMin(endRow, qMin(plotXCol->rowCount(), plotYCol->rowCount()) - 1);

        for (int r = startRow; r <= endRow; ++r) {
            const bool currentlyMasked = xCol->isMasked(r) || yCol->isMasked(r);
            if (!unmask && currentlyMasked)
                continue;
            if (unmask && !currentlyMasked)
                continue;
            double xv = 0.0, yv = 0.0;
            if (!curveRowPosition(dc, plotXCol, plotYCol, r, xv, yv))
                continue;
            const double px = xMap.transform(xv);
            const double py = yMap.transform(yv);
            if (!std::isfinite(px) || !std::isfinite(py))
                continue;
            if (rect.contains(QPoint(qRound(px), qRound(py)))) {
                const double dx = px - center.x();
                const double dy = py - center.y();
                hits.append({ tbl, xCol, yCol, dc, r, dx * dx + dy * dy });
            }
        }
    }

    if (hits.isEmpty())
        return 0;

    if (singleClosest && hits.size() > 1) {
        auto best = std::min_element(hits.cbegin(), hits.cend(),
                                     [](const TargetOp &a, const TargetOp &b) {
                                         return a.dist2 < b.dist2;
                                     });
        TargetOp picked = *best;
        hits.clear();
        hits.append(picked);
    }

    QMap<Table *, QVector<TargetOp>> byTable;
    for (const TargetOp &op : hits)
        byTable[op.table].append(op);

    int totalChanged = 0;
    QSet<DataCurve *> touchedCurves;
    for (auto it = byTable.begin(); it != byTable.end(); ++it) {
        Table *tbl = it.key();
        if (tbl && tbl->d_future_table) {
            tbl->d_future_table->beginMacro(
                    unmask ? tr("%1: unmask points on graph").arg(tbl->name())
                           : tr("%1: mask points on graph").arg(tbl->name()));
        }
        QHash<Column *, QSet<int>> rows; // two curves may share a column: a row counts once
        for (const TargetOp &op : it.value()) {
            if (rows.value(op.yCol).contains(op.row))
                continue;
            rows[op.yCol].insert(op.row);
            if (unmask)
                rows[op.xCol].insert(op.row);
            ++totalChanged;
            touchedCurves.insert(op.curve);
        }
        for (auto r = rows.cbegin(); r != rows.cend(); ++r)
            maskRows(r.key(), r.value(), !unmask);
        if (tbl && tbl->d_future_table)
            tbl->d_future_table->endMacro();
    }

    for (DataCurve *dc : touchedCurves) {
        if (dc) {
            dc->loadData();
            for (DataCurve *eb : dc->errorBarsList())
                if (eb)
                    eb->loadData();
        }
    }
    if (totalChanged > 0) {
        d_plot->replot();
        emit modifiedGraph();
    }
    return totalChanged;
}

int Graph::maskPointsInRect(double xMin, double xMax, double yMin, double yMax, bool unmask,
                            int curveIndex)
{
    if (!d_plot)
        return 0;
    if (xMin > xMax)
        std::swap(xMin, xMax);
    if (yMin > yMax)
        std::swap(yMin, yMax);

    struct TargetOp {
        Table *table;
        Column *xCol;
        Column *yCol;
        DataCurve *curve;
        int row;
    };
    QMap<Table *, QVector<TargetOp>> byTable;

    const int firstIdx = (curveIndex >= 0 && curveIndex < n_curves) ? curveIndex : 0;
    const int lastIdx = (curveIndex >= 0 && curveIndex < n_curves) ? curveIndex : (n_curves - 1);

    for (int i = firstIdx; i <= lastIdx; ++i) {
        QwtPlotItem *item = plotItem(i);
        if (!item || !item->isVisible() || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        auto *dc = dynamic_cast<DataCurve *>(item);
        if (!isDataCurveMaskable(dc))
            continue;
        Table *tbl = dc->table();
        Column *xCol = tbl->column(dc->xColumnName());
        Column *yCol = tbl->column(dc->title().text());
        if (!xCol || !yCol)
            continue;
        Column *plotXCol = (dc->type() == HorizontalBars) ? yCol : xCol;
        Column *plotYCol = (dc->type() == HorizontalBars) ? xCol : yCol;

        const int startRow = qMax(0, dc->startRow());
        int endRow = dc->endRow();
        if (endRow < 0 || endRow >= tbl->numRows())
            endRow = tbl->numRows() - 1;
        endRow = qMin(endRow, qMin(plotXCol->rowCount(), plotYCol->rowCount()) - 1);

        for (int r = startRow; r <= endRow; ++r) {
            const bool currentlyMasked = xCol->isMasked(r) || yCol->isMasked(r);
            if (!unmask && currentlyMasked)
                continue;
            if (unmask && !currentlyMasked)
                continue;
            double xv = 0.0, yv = 0.0;
            if (!curveRowPosition(dc, plotXCol, plotYCol, r, xv, yv))
                continue;
            if (xv >= xMin && xv <= xMax && yv >= yMin && yv <= yMax)
                byTable[tbl].append({ tbl, xCol, yCol, dc, r });
        }
    }

    int totalChanged = 0;
    QSet<DataCurve *> touchedCurves;
    for (auto it = byTable.begin(); it != byTable.end(); ++it) {
        Table *tbl = it.key();
        if (tbl && tbl->d_future_table) {
            tbl->d_future_table->beginMacro(
                    unmask ? tr("%1: unmask points on graph").arg(tbl->name())
                           : tr("%1: mask points on graph").arg(tbl->name()));
        }
        QHash<Column *, QSet<int>> rows; // two curves may share a column: a row counts once
        for (const TargetOp &op : it.value()) {
            if (rows.value(op.yCol).contains(op.row))
                continue;
            rows[op.yCol].insert(op.row);
            if (unmask)
                rows[op.xCol].insert(op.row);
            ++totalChanged;
            touchedCurves.insert(op.curve);
        }
        for (auto r = rows.cbegin(); r != rows.cend(); ++r)
            maskRows(r.key(), r.value(), !unmask);
        if (tbl && tbl->d_future_table)
            tbl->d_future_table->endMacro();
    }

    for (DataCurve *dc : touchedCurves) {
        if (dc) {
            dc->loadData();
            for (DataCurve *eb : dc->errorBarsList())
                if (eb)
                    eb->loadData();
        }
    }
    if (totalChanged > 0) {
        d_plot->replot();
        emit modifiedGraph();
    }
    return totalChanged;
}

int Graph::unmaskAllPoints(int curveIndex)
{
    if (!d_plot)
        return 0;
    const int firstIdx = (curveIndex >= 0 && curveIndex < n_curves) ? curveIndex : 0;
    const int lastIdx = (curveIndex >= 0 && curveIndex < n_curves) ? curveIndex : (n_curves - 1);

    QMap<Table *, QList<QPair<Column *, DataCurve *>>> colsByTable;
    for (int i = firstIdx; i <= lastIdx; ++i) {
        QwtPlotItem *item = plotItem(i);
        if (!item || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        auto *dc = dynamic_cast<DataCurve *>(item);
        if (!isDataCurveMaskable(dc))
            continue;
        Table *tbl = dc->table();
        if (Column *xCol = tbl->column(dc->xColumnName()))
            if (!xCol->maskedIntervals().isEmpty())
                colsByTable[tbl].append({ xCol, dc });
        if (Column *yCol = tbl->column(dc->title().text()))
            if (!yCol->maskedIntervals().isEmpty())
                colsByTable[tbl].append({ yCol, dc });
    }

    int totalUnmasked = 0;
    QSet<DataCurve *> touchedCurves;
    for (auto it = colsByTable.begin(); it != colsByTable.end(); ++it) {
        Table *tbl = it.key();
        if (tbl && tbl->d_future_table)
            tbl->d_future_table->beginMacro(tr("%1: unmask all points").arg(tbl->name()));
        QSet<Column *> cleared;
        for (const auto &pair : it.value()) {
            Column *col = pair.first;
            if (!col || cleared.contains(col))
                continue;
            cleared.insert(col);
            for (const Interval<int> &iv : col->maskedIntervals())
                totalUnmasked += iv.size();
            col->setMaskedIntervals({});
            touchedCurves.insert(pair.second);
        }
        if (tbl && tbl->d_future_table)
            tbl->d_future_table->endMacro();
    }

    for (DataCurve *dc : touchedCurves) {
        if (dc) {
            dc->loadData();
            for (DataCurve *eb : dc->errorBarsList())
                if (eb)
                    eb->loadData();
        }
    }
    if (totalUnmasked > 0) {
        d_plot->replot();
        emit modifiedGraph();
    }
    return totalUnmasked;
}

Table *Graph::primaryDataTable() const
{
    if (!d_plot)
        return nullptr;
    for (int i = 0; i < n_curves; ++i) {
        QwtPlotItem *item = d_plot->plotItem(c_keys[i]);
        if (!item || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        auto *dc = dynamic_cast<DataCurve *>(item);
        if (dc && dc->type() != Function && dc->table())
            return dc->table();
    }
    return nullptr;
}

int Graph::rebindTable(Table *oldTable, Table *newTable, bool matchByName, bool autoScale)
{
    if (!newTable)
        return 0;
    Table *srcTable = oldTable ? oldTable : primaryDataTable();
    if (!srcTable)
        return 0;

    int rebound = 0;
    QList<QwtErrorPlotCurve *> deferredErrors;
    QStringList newBoxLabels;
    bool hasBoxCurves = false;

    for (int i = 0; i < n_curves; ++i) {
        QwtPlotItem *item = plotItem(i);
        if (!item || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        auto *dc = dynamic_cast<DataCurve *>(item);
        if (!dc || dc->type() == Function || dc->table() != srcTable)
            continue;
        if (dc->type() == ErrorBars) {
            deferredErrors.append(static_cast<QwtErrorPlotCurve *>(dc));
            continue;
        }

        const QString newY = resolveTargetColumn(srcTable, newTable, dc->title().text(), matchByName);
        if (newY.isEmpty())
            continue;

        const bool hadX = !dc->xColumnName().isEmpty();
        QString newX;
        if (hadX) {
            newX = resolveTargetColumn(srcTable, newTable, dc->xColumnName(), matchByName);
            if (newX.isEmpty())
                continue;
        }

        const bool wasFull = dc->isFullRange();
        const int newStart = wasFull ? 0 : qBound(0, dc->startRow(), qMax(0, newTable->numRows() - 1));
        const int newEnd = wasFull
                ? qMax(0, newTable->numRows() - 1)
                : qBound(newStart, dc->endRow(), qMax(0, newTable->numRows() - 1));

        dc->setTable(newTable);
        if (hadX)
            dc->setXColumnName(newX);
        dc->setTitle(newY);

        if (!dc->colorColumnName().isEmpty()) {
            const QString nc = resolveTargetColumn(srcTable, newTable, dc->colorColumnName(), matchByName);
            if (!nc.isEmpty())
                dc->setColorColumnName(nc);
        }
        if (!dc->sizeColumnName().isEmpty()) {
            const QString ns = resolveTargetColumn(srcTable, newTable, dc->sizeColumnName(), matchByName);
            if (!ns.isEmpty())
                dc->setSizeColumnName(ns);
        }
        if (!dc->dataLabelColumn().isEmpty()) {
            const QString nl = resolveTargetColumn(srcTable, newTable, dc->dataLabelColumn(), matchByName);
            if (!nl.isEmpty())
                dc->setDataLabelColumn(nl);
        }

        if (dc->type() == VectXYXY || dc->type() == VectXYAM) {
            auto *vc = static_cast<VectorCurve *>(dc);
            const QString e1 = resolveTargetColumn(srcTable, newTable, vc->vectorEndXAColName(), matchByName);
            const QString e2 = resolveTargetColumn(srcTable, newTable, vc->vectorEndYMColName(), matchByName);
            if (!e1.isEmpty() && !e2.isEmpty())
                vc->setVectorEnd(e1, e2);
        } else if (dc->type() == Ternary) {
            auto *tc = static_cast<TernaryCurve *>(dc);
            const QString nc = resolveTargetColumn(srcTable, newTable, tc->cColumnName(), matchByName);
            if (!nc.isEmpty())
                tc->setCColumnName(nc);
        }

        if (dc->type() == Box) {
            hasBoxCurves = true;
            QString bare = newY;
            if (bare.startsWith(newTable->name() + "_"))
                bare.remove(0, newTable->name().size() + 1);
            newBoxLabels << bare;
        }

        dc->setRowRange(newStart, newEnd);
        ++rebound;
    }

    for (QwtErrorPlotCurve *er : deferredErrors) {
        if (!er)
            continue;
        const QString newErr = resolveTargetColumn(srcTable, newTable, er->title().text(), matchByName);
        if (newErr.isEmpty())
            continue;
        er->setTable(newTable);
        er->setTitle(newErr);
        er->loadData();
        ++rebound;
    }

    if (hasBoxCurves && axisType[QwtPlot::xBottom] == AxisType::ColHeader && !newBoxLabels.isEmpty()) {
        QMap<int, QString> lblMap;
        for (int k = 0; k < newBoxLabels.size(); ++k)
            lblMap.insert(k + 1, newBoxLabels[k]);
        d_plot->setAxisScaleDraw(QwtPlot::xBottom, new QwtTextScaleDraw(lblMap));
    }

    if (Legend *leg = legend()) {
        if (leg->text().contains(srcTable->name() + "_") || leg->text().contains("\\l("))
            leg->setText(legendText());
    }

    if (rebound > 0) {
        if (autoScale) {
            // Re-auto-scale while keeping axis breaks consistent if they no longer fall inside range
            for (int a = 0; a < QwtPlot::axisCnt; ++a)
                d_plot->setAxisAutoScale(a);
            d_plot->replot();
            for (int a = 0; a < QwtPlot::axisCnt; ++a) {
                if (d_axis_breaks[a].enabled) {
                    const QwtScaleDiv div = d_plot->axisScaleDiv(a);
                    const double lo = qMin(div.lowerBound(), div.upperBound());
                    const double hi = qMax(div.lowerBound(), div.upperBound());
                    if (lo < d_axis_breaks[a].start && d_axis_breaks[a].end < hi) {
                        setAxisBreak(a, true, d_axis_breaks[a].start, d_axis_breaks[a].end,
                                     d_axis_breaks[a].pos * 100.0);
                    } else {
                        clearAxisBreak(a);
                    }
                }
            }
            d_zoomer[0]->setZoomBase();
            d_zoomer[1]->setZoomBase();
            updateScale();
        } else {
            d_plot->replot();
        }
        emit modifiedGraph();
    }
    return rebound;
}

bool Graph::exportHtml(const QString &fileName)
{
    return HtmlExport::write(this, fileName);
}

void Graph::plotDoubleY(Table *w, const QStringList &names, int startRow, int endRow)
{
    if (!w || names.size() < 2)
        return;
    if (endRow < 0)
        endRow = w->numRows() - 1;

    const QColor leftColor("#1f77b4");
    const QColor rightColor("#d62728");

    const int beforeCurves = n_curves;
    insertCurvesList(w, names, LineSymbols, 2, 0, startRow, endRow);
    const int added = n_curves - beforeCurves;
    if (added < 2)
        return;

    // Curve 0 -> Left Y axis (blue); Curve 1+ -> Right Y axis (red)
    for (int k = 0; k < added; ++k) {
        auto *c = curve(beforeCurves + k);
        if (!c)
            continue;
        const bool isRight = (k >= 1);
        const QColor col = isRight ? (k == 1 ? rightColor : ColorButton::color(k + 1)) : leftColor;
        QPen p = c->pen();
        p.setColor(col);
        p.setWidthF(qMax(1.5, p.widthF()));
        c->setPen(p);
        Symbol sym = curveSymbol(c);
        sym.setStyle(isRight ? QwtSymbol::Rect : QwtSymbol::Ellipse);
        sym.setSize(QSize(6, 6));
        sym.setPen(QPen(col, 1));
        sym.setBrush(QBrush(col));
        c->setSymbol(sym.clone());
        c->setAxes(QwtPlot::xBottom, isRight ? QwtPlot::yRight : QwtPlot::yLeft);
    }

    enableAxis(QwtPlot::yRight, true);
    QStringList axColors = axesColors();
    QStringList numColors = axesNumColors();
    if (axColors.size() >= 4) {
        axColors[QwtPlot::yLeft] = COLORNAME(leftColor);
        axColors[QwtPlot::yRight] = COLORNAME(rightColor);
        setAxesColors(axColors);
    }
    if (numColors.size() >= 4) {
        numColors[QwtPlot::yLeft] = COLORNAME(leftColor);
        numColors[QwtPlot::yRight] = COLORNAME(rightColor);
        setAxesNumColors(numColors);
    }

    auto bareLabel = [&](const QString &colName) {
        QString s = colName;
        const QString pref = w->name() + "_";
        if (s.startsWith(pref))
            s.remove(0, pref.size());
        if (Column *col = w->column(colName); col && !col->unit().isEmpty())
            s += QString(" (%1)").arg(col->unit());
        return s;
    };

    const QString xColName = w->colName(w->colX(w->colIndex(names[0])));
    if (!xColName.isEmpty())
        setAxisTitle(QwtPlot::xBottom, bareLabel(xColName));
    setAxisTitle(QwtPlot::yLeft, bareLabel(names[0]));
    setAxisTitle(QwtPlot::yRight, bareLabel(names[1]));
    setYAxisTitleColor(leftColor);
    setRightAxisTitleColor(rightColor);

    if (Legend *leg = legend())
        leg->setText(legendText());
    setAutoScale();
}

bool Graph::polarDegrees() const
{
    return d_polar_grid ? d_polar_grid->degrees() : true;
}

void Graph::setPolarDegrees(bool degrees)
{
    if (d_polar_grid)
        d_polar_grid->setDegrees(degrees);
    for (int i = 0; i < n_curves; ++i)
        if (auto *pc = dynamic_cast<PolarCurve *>(plotItem(i)))
            pc->setDegrees(degrees);
    fitPolarScale();
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::restorePolarGrid(bool degrees, double rMax)
{
    if (d_ternary_grid) {
        d_ternary_grid->detach();
        delete d_ternary_grid;
        d_ternary_grid = nullptr;
    }
    if (!d_polar_grid) {
        d_polar_grid = new PolarGridItem(rMax, degrees);
        d_polar_grid->attach(d_plot);
    } else {
        d_polar_grid->setDegrees(degrees);
        d_polar_grid->setRMax(rMax);
    }
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax)
        enableAxis(ax, false);
    if (Grid *g = grid()) {
        g->enableX(false);
        g->enableY(false);
        g->enableXMin(false);
        g->enableYMin(false);
    }
}

void Graph::restoreTernaryGrid(const QString &labelA, const QString &labelB, const QString &labelC)
{
    if (d_polar_grid) {
        d_polar_grid->detach();
        delete d_polar_grid;
        d_polar_grid = nullptr;
    }
    if (!d_ternary_grid) {
        d_ternary_grid = new TernaryGridItem(labelA, labelB, labelC);
        d_ternary_grid->attach(d_plot);
    } else {
        d_ternary_grid->setVertexLabels(labelA, labelB, labelC);
    }
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax)
        enableAxis(ax, false);
    if (Grid *g = grid()) {
        g->enableX(false);
        g->enableY(false);
        g->enableXMin(false);
        g->enableYMin(false);
    }
}

void Graph::insertPolarCurve(Table *w, const QString &thetaCol, const QString &rCol, bool degrees,
                             const QPen &pen, QwtPlotCurve::CurveStyle style, const Symbol &sym,
                             int startRow, int endRow)
{
    if (!w)
        return;
    if (endRow < 0)
        endRow = w->numRows() - 1;
    auto *c = new PolarCurve(w, thetaCol, rCol, degrees, startRow, endRow);
    c->setPen(pen);
    c->setStyle(style);
    c->setSymbol(sym);
    if (!c->loadData()) {
        delete c;
        return;
    }
    c_keys.resize(++n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(c);
    c_type.resize(n_curves);
    c_type[n_curves - 1] = Polar;
}

void Graph::insertTernaryCurve(Table *w, const QString &aCol, const QString &bCol,
                               const QString &cCol, const QPen &pen, QwtPlotCurve::CurveStyle style,
                               const Symbol &sym, int startRow, int endRow)
{
    if (!w)
        return;
    if (endRow < 0)
        endRow = w->numRows() - 1;
    auto *c = new TernaryCurve(w, aCol, bCol, cCol, startRow, endRow);
    c->setPen(pen);
    c->setStyle(style);
    c->setSymbol(sym);
    if (!c->loadData()) {
        delete c;
        return;
    }
    c_keys.resize(++n_curves);
    c_keys[n_curves - 1] = d_plot->insertCurve(c);
    c_type.resize(n_curves);
    c_type[n_curves - 1] = Ternary;
}

void Graph::plotPolar(Table *w, const QStringList &names, bool degrees, int startRow, int endRow)
{
    if (!w || names.isEmpty())
        return;
    if (endRow < 0)
        endRow = w->numRows() - 1;

    double rMax = 0.0;
    for (int k = 0; k < names.size(); ++k) {
        const QString &rCol = names[k];
        const int rIdx = w->colIndex(rCol);
        if (rIdx < 0)
            continue;
        int thIdx = w->colX(rIdx);
        if (thIdx < 0 || thIdx == rIdx)
            thIdx = 0;
        const QString thCol = w->colName(thIdx);
        const QColor col = ColorButton::color(k);
        QPen pen(col, 1.6);
        Symbol sym(QwtSymbol::Ellipse, QBrush(col), QPen(col, 1), QSize(5, 5));
        insertPolarCurve(w, thCol, w->colName(rIdx), degrees, pen, QwtPlotCurve::Lines, sym,
                         startRow, endRow);
        if (n_curves > 0) {
            if (auto *pc = dynamic_cast<PolarCurve *>(plotItem(n_curves - 1)))
                rMax = qMax(rMax, pc->maxRadius());
        }
    }

    if (rMax <= 0.0)
        rMax = 1.0;
    restorePolarGrid(degrees, rMax);
    const double lim = rMax * 1.18;
    setScale(QwtPlot::xBottom, -lim, lim);
    setScale(QwtPlot::yLeft, -lim, lim);
    if (Legend *leg = legend())
        leg->setText(legendText());
    d_plot->replot();
    emit modifiedGraph();
}

void Graph::plotTernary(Table *w, const QString &aCol, const QString &bCol, const QString &cCol,
                        int startRow, int endRow)
{
    if (!w)
        return;
    const int iA = w->colIndex(aCol);
    const int iB = w->colIndex(bCol);
    const int iC = w->colIndex(cCol);
    if (iA < 0 || iB < 0 || iC < 0)
        return;
    if (endRow < 0)
        endRow = w->numRows() - 1;

    const QColor col = ColorButton::color(n_curves);
    QPen pen(col, 1.2);
    Symbol sym(QwtSymbol::Ellipse, QBrush(col), QPen(col.darker(120), 1), QSize(7, 7));
    insertTernaryCurve(w, w->colName(iA), w->colName(iB), w->colName(iC), pen,
                       QwtPlotCurve::NoCurve, sym, startRow, endRow);

    auto bare = [&](int idx) {
        QString s = w->colLabel(idx);
        if (Column *c = w->column(idx); c && !c->unit().isEmpty())
            s += QString(" (%1)").arg(c->unit());
        return s;
    };
    restoreTernaryGrid(bare(iA), bare(iB), bare(iC));
    setScale(QwtPlot::xBottom, -0.18, 1.18);
    setScale(QwtPlot::yLeft, -0.16, 1.04);
    if (Legend *leg = legend())
        leg->setText(legendText());
    d_plot->replot();
    emit modifiedGraph();
}

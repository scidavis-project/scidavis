/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#include "PlotPropertyPanel.h"
#include "Graph.h"
#include "GraphUndo.h"
#include "Grid.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "QwtCompat.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>

PlotPropertyPanel::PlotPropertyPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName("PlotPropertyPanel");
    d_none = new QLabel(tr("Open a graph to see its properties here."), this);
    d_none->setWordWrap(true);
    d_body = new QWidget(this);

    d_title = new QLineEdit(d_body);
    d_title->setObjectName("plotTitle");

    d_curve = new QComboBox(d_body);
    d_curve->setObjectName("curve");
    d_curve->setMinimumContentsLength(10);
    d_curve->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    d_visible = new QCheckBox(tr("Show the curve"), d_body);
    d_plotType = new QComboBox(d_body);
    d_plotType->setObjectName("plotType");
    d_plotType->addItem(tr("Line"), int(Graph::Line));
    d_plotType->addItem(tr("Scatter"), int(Graph::Scatter));
    d_plotType->addItem(tr("Line + Symbol"), int(Graph::LineSymbols));
    d_plotType->addItem(tr("Spline"), int(Graph::Spline));
    d_plotType->addItem(tr("Vertical Drop Lines"), int(Graph::VerticalDropLines));
    d_plotType->addItem(tr("Horizontal Steps"), int(Graph::HorizontalSteps));
    d_plotType->addItem(tr("Vertical Steps"), int(Graph::VerticalSteps));
    d_plotType->addItem(tr("Area"), int(Graph::Area));
    d_plotType->addItem(tr("Vertical Bars"), int(Graph::VerticalBars));
    d_plotType->addItem(tr("Horizontal Bars"), int(Graph::HorizontalBars));
    d_lineStyle = new QComboBox(d_body);
    d_lineStyle->setObjectName("lineStyle");
    d_lineStyle->addItem(tr("No line"), int(Qt::NoPen));
    d_lineStyle->addItem(tr("Solid"), int(Qt::SolidLine));
    d_lineStyle->addItem(tr("Dashed"), int(Qt::DashLine));
    d_lineStyle->addItem(tr("Dotted"), int(Qt::DotLine));
    d_lineStyle->addItem(tr("Dash-dot"), int(Qt::DashDotLine));
    d_lineStyle->addItem(tr("Dash-dot-dot"), int(Qt::DashDotDotLine));
    d_width = new QDoubleSpinBox(d_body);
    d_width->setObjectName("lineWidth");
    d_width->setRange(0, 30);
    d_width->setSingleStep(0.5);
    d_width->setDecimals(1);
    d_lineColor = new QToolButton(d_body);
    d_lineColor->setObjectName("lineColor");
    d_symbol = new QComboBox(d_body);
    d_symbol->setObjectName("symbol");
    d_symbol->addItem(tr("No symbol"), int(QwtSymbol::NoSymbol));
    d_symbol->addItem(tr("Circle"), int(QwtSymbol::Ellipse));
    d_symbol->addItem(tr("Square"), int(QwtSymbol::Rect));
    d_symbol->addItem(tr("Diamond"), int(QwtSymbol::Diamond));
    d_symbol->addItem(tr("Triangle up"), int(QwtSymbol::UTriangle));
    d_symbol->addItem(tr("Triangle down"), int(QwtSymbol::DTriangle));
    d_symbol->addItem(tr("Triangle left"), int(QwtSymbol::LTriangle));
    d_symbol->addItem(tr("Triangle right"), int(QwtSymbol::RTriangle));
    d_symbol->addItem(tr("Plus"), int(QwtSymbol::Cross));
    d_symbol->addItem(tr("Cross"), int(QwtSymbol::XCross));
    d_symbol->addItem(tr("Star"), int(QwtSymbol::Star1));
    d_symbol->addItem(tr("Hexagon"), int(QwtSymbol::Hexagon));
    d_symbolSize = new QSpinBox(d_body);
    d_symbolSize->setObjectName("symbolSize");
    d_symbolSize->setRange(1, 100);
    d_symbolColor = new QToolButton(d_body);
    d_symbolColor->setObjectName("symbolColor");
    d_symbolFill = new QCheckBox(tr("Fill"), d_body);
    d_symbolFill->setObjectName("symbolFill");
    d_symbolFillColor = new QToolButton(d_body);
    d_symbolFillColor->setObjectName("symbolFillColor");
    auto *fillRow = new QWidget(d_body);
    auto *fillLayout = new QHBoxLayout(fillRow);
    fillLayout->setContentsMargins(0, 0, 0, 0);
    fillLayout->addWidget(d_symbolFill);
    fillLayout->addWidget(d_symbolFillColor);
    fillLayout->addStretch();

    auto *curveBox = new QGroupBox(tr("Curve"), d_body);
    auto *cf = new QFormLayout(curveBox);
    cf->addRow(d_curve);
    cf->addRow(d_visible);
    cf->addRow(tr("Type"), d_plotType);
    cf->addRow(tr("Line"), d_lineStyle);
    cf->addRow(tr("Width"), d_width);
    cf->addRow(tr("Line color"), d_lineColor);
    cf->addRow(tr("Symbol"), d_symbol);
    cf->addRow(tr("Size"), d_symbolSize);
    cf->addRow(tr("Symbol color"), d_symbolColor);
    cf->addRow(tr("Symbol fill"), fillRow);

    d_axis = new QComboBox(d_body);
    d_axis->setObjectName("axis");
    d_axis->addItem(tr("Bottom (X)"), int(QwtPlot::xBottom));
    d_axis->addItem(tr("Left (Y)"), int(QwtPlot::yLeft));
    d_axis->addItem(tr("Top"), int(QwtPlot::xTop));
    d_axis->addItem(tr("Right"), int(QwtPlot::yRight));
    d_axisTitle = new QLineEdit(d_body);
    d_axisTitle->setObjectName("axisTitle");
    d_from = new QLineEdit(d_body);
    d_from->setObjectName("axisFrom");
    d_to = new QLineEdit(d_body);
    d_to->setObjectName("axisTo");
    d_log = new QCheckBox(tr("Logarithmic scale"), d_body);
    d_log->setObjectName("axisLog");
    auto *autoScale = new QPushButton(tr("Fit all axes to the data"), d_body);
    autoScale->setObjectName("autoScale");

    auto *axisBox = new QGroupBox(tr("Axis"), d_body);
    auto *af = new QFormLayout(axisBox);
    af->addRow(d_axis);
    af->addRow(tr("Title"), d_axisTitle);
    af->addRow(tr("From"), d_from);
    af->addRow(tr("To"), d_to);
    af->addRow(d_log);
    af->addRow(autoScale);

    d_gridX = new QCheckBox(tr("Grid X"), d_body);
    d_gridX->setObjectName("gridX");
    d_gridY = new QCheckBox(tr("Grid Y"), d_body);
    d_gridY->setObjectName("gridY");
    d_legend = new QCheckBox(tr("Legend"), d_body);
    d_legend->setObjectName("showLegend");
    auto *displayRow = new QHBoxLayout();
    displayRow->addWidget(d_gridX);
    displayRow->addWidget(d_gridY);
    displayRow->addWidget(d_legend);
    displayRow->addStretch();

    auto *all = new QPushButton(tr("All properties..."), d_body);

    auto *bl = new QVBoxLayout(d_body);
    auto *tf = new QFormLayout();
    tf->addRow(tr("Title"), d_title);
    bl->addLayout(tf);
    bl->addLayout(displayRow);
    bl->addWidget(curveBox);
    bl->addWidget(axisBox);
    bl->addWidget(all);
    bl->addStretch();

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(d_body);
    d_body = scroll;
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(4, 4, 4, 4);
    l->addWidget(d_none);
    l->addWidget(scroll, 1);

    connect(d_curve, &QComboBox::currentIndexChanged, this, &PlotPropertyPanel::readCurve);
    connect(d_curve, &QComboBox::activated, this, [this](int idx) {
        if (Graph *g = graph())
            if (idx >= 0 && idx < g->curves())
                g->setHighlightedCurve(g->curveKey(idx));
    });
    connect(d_axis, &QComboBox::currentIndexChanged, this, &PlotPropertyPanel::readAxis);
    connect(d_plotType, &QComboBox::activated, this, &PlotPropertyPanel::applyPlotType);
    connect(d_lineStyle, &QComboBox::activated, this, &PlotPropertyPanel::applyCurve);
    connect(d_symbol, &QComboBox::activated, this, &PlotPropertyPanel::applyCurve);
    connect(d_width, &QDoubleSpinBox::valueChanged, this, &PlotPropertyPanel::applyCurve);
    connect(d_symbolSize, &QSpinBox::valueChanged, this, &PlotPropertyPanel::applyCurve);
    connect(d_lineColor, &QToolButton::clicked, this, [this]() { pickColor(d_lineColor); });
    connect(d_symbolColor, &QToolButton::clicked, this, [this]() { pickColor(d_symbolColor); });
    connect(d_symbolFill, &QCheckBox::toggled, this, [this](bool on) {
        d_symbolFillColor->setEnabled(on && d_symbolFill->isEnabled());
        applyCurve();
    });
    connect(d_symbolFillColor, &QToolButton::clicked, this,
            [this]() { pickColor(d_symbolFillColor); });
    connect(d_gridX, &QCheckBox::toggled, this, [this](bool on) {
        if (d_loading || !graph() || !graph()->grid())
            return;
        GraphUndoScope undo(graph(), tr("Toggle X grid"));
        d_applying = true;
        graph()->grid()->enableX(on);
        graph()->replot();
        graph()->notifyChanges();
        d_applying = false;
    });
    connect(d_gridY, &QCheckBox::toggled, this, [this](bool on) {
        if (d_loading || !graph() || !graph()->grid())
            return;
        GraphUndoScope undo(graph(), tr("Toggle Y grid"));
        d_applying = true;
        graph()->grid()->enableY(on);
        graph()->replot();
        graph()->notifyChanges();
        d_applying = false;
    });
    connect(d_legend, &QCheckBox::toggled, this, [this](bool on) {
        if (d_loading || !graph())
            return;
        GraphUndoScope undo(graph(), on ? tr("Show legend") : tr("Hide legend"));
        d_applying = true;
        if (on && !graph()->hasLegend())
            graph()->newLegend();
        else if (!on && graph()->hasLegend())
            graph()->removeLegend();
        graph()->replot();
        graph()->notifyChanges();
        d_applying = false;
    });
    connect(d_visible, &QCheckBox::toggled, this, [this](bool on) {
        if (d_loading || !graph())
            return;
        GraphUndoScope undo(graph(), on ? tr("Show curve") : tr("Hide curve"));
        d_applying = true;
        graph()->showCurve(d_curve->currentIndex(), on);
        graph()->replot();
        graph()->notifyChanges();
        d_applying = false;
    });
    connect(d_title, &QLineEdit::editingFinished, this, [this]() {
        if (Graph *g = graph())
            if (g->plotWidget()->title().text() != d_title->text()) {
                GraphUndoScope undo(g, tr("Change plot title"), 0x47505001);
                g->setTitle(d_title->text());
                g->replot();
                g->notifyChanges();
            }
    });
    connect(d_axisTitle, &QLineEdit::editingFinished, this, [this]() {
        Graph *g = graph();
        const int a = d_axis->currentData().toInt();
        if (g && g->axisTitle(a) != d_axisTitle->text()) {
            GraphUndoScope undo(g, tr("Change axis title"), 0x47505002);
            g->setAxisTitle(a, d_axisTitle->text());
        }
    });
    connect(d_from, &QLineEdit::editingFinished, this, &PlotPropertyPanel::applyRange);
    connect(d_to, &QLineEdit::editingFinished, this, &PlotPropertyPanel::applyRange);
    connect(d_log, &QCheckBox::toggled, this, &PlotPropertyPanel::applyRange);
    connect(autoScale, &QPushButton::clicked, this, [this]() {
        if (Graph *g = graph()) {
            const GraphAxesSnapshot before = g->captureAxesSnapshot();
            g->setAutoScale();
            g->pushAxesUndo(before, tr("Auto scale"), -1);
            g->notifyChanges();
            readAxis();
        }
    });
    connect(all, &QPushButton::clicked, this, &PlotPropertyPanel::allPropertiesRequested);
    setPlot(nullptr);
}

Graph *PlotPropertyPanel::graph() const
{
    return d_plot ? d_plot->activeGraph() : nullptr;
}

void PlotPropertyPanel::setPlot(MultiLayer *m)
{
    if (d_plot != m) {
        if (d_plot)
            disconnect(d_plot, nullptr, this, nullptr);
        if (m) // a new window is activated before it gets its layers; another layer may be chosen later
            connect(m, &MultiLayer::activeGraphChanged, this, &PlotPropertyPanel::refresh,
                    Qt::QueuedConnection);
    }
    d_plot = m;
    refresh();
}

int PlotPropertyPanel::selectedCurveKey() const
{
    Graph *g = graph();
    if (!g)
        return -1;
    const int idx = d_curve->currentIndex();
    if (idx >= 0 && idx < g->curves())
        return g->curveKey(idx);
    return -1;
}

void PlotPropertyPanel::refresh()
{
    if (d_applying)
        return;
    Graph *g = graph();
    if (d_connected != g) {
        if (d_connected)
            disconnect(d_connected, nullptr, this, nullptr);
        d_connected = g;
        if (g) {
            connect(g, &Graph::modifiedGraph, this, &PlotPropertyPanel::refresh, Qt::QueuedConnection);
            connect(g, &Graph::curveSelected, this, [this](int idx) {
                if (idx >= 0 && idx < d_curve->count())
                    d_curve->setCurrentIndex(idx);
            });
        }
    }
    const bool usable = g && !g->isPiePlot();
    d_none->setVisible(!usable);
    d_body->setVisible(usable);
    if (!usable)
        return;
    d_loading = true;
    if (!d_title->hasFocus())
        d_title->setText(g->plotWidget()->title().text());
    d_gridX->setChecked(g->grid() && g->grid()->xEnabled());
    d_gridY->setChecked(g->grid() && g->grid()->yEnabled());
    d_legend->setChecked(g->hasLegend());
    int current = d_curve->currentIndex();
    d_curve->clear();
    const long hlKey = g->highlightedCurveKey();
    for (int i = 0; i < g->curves(); ++i) {
        d_curve->addItem(g->curve(i) ? g->curve(i)->title().text() : QString::number(i + 1));
        if (hlKey >= 0 && g->curveKey(i) == hlKey)
            current = i;
    }
    d_curve->setCurrentIndex(qBound(0, current, qMax(0, g->curves() - 1)));
    d_loading = false;
    readCurve();
    readAxis();
}

void PlotPropertyPanel::readCurve()
{
    if (d_loading)
        return;
    Graph *g = graph();
    const int idx = d_curve->currentIndex();
    QwtPlotCurve *c = g ? g->curve(idx) : nullptr;
    for (QWidget *w : std::initializer_list<QWidget *> { d_visible, d_plotType, d_lineStyle, d_width,
                                                         d_lineColor, d_symbol, d_symbolSize,
                                                         d_symbolColor, d_symbolFill, d_symbolFillColor })
        w->setEnabled(c != nullptr);
    if (!c)
        return;
    d_loading = true;
    const int ct = g->curveType(idx);
    const int typeIdx = d_plotType->findData(ct);
    const bool convertible = typeIdx >= 0 && g->canConvertTo(c, Graph::Line);
    d_plotType->setEnabled(convertible);
    d_plotType->setCurrentIndex(typeIdx >= 0 ? typeIdx : 0);

    const bool line = c->style() != QwtPlotCurve::NoCurve;
    d_visible->setChecked(c->isVisible());
    d_lineStyle->setCurrentIndex(line ? d_lineStyle->findData(int(c->pen().style())) : 0);
    d_width->setValue(c->pen().widthF());
    setButtonColor(d_lineColor, c->pen().color());
    const Symbol s = curveSymbol(c);
    d_symbol->setCurrentIndex(d_symbol->findData(int(s.style())));
    d_symbolSize->setValue(qMax(1, s.size().width()));
    const bool filled = s.brush().style() != Qt::NoBrush;
    d_symbolFill->setChecked(filled);
    d_symbolFillColor->setEnabled(filled);
    setButtonColor(d_symbolColor, s.pen().color().isValid() ? s.pen().color() : c->pen().color());
    setButtonColor(d_symbolFillColor, filled ? s.brush().color() : s.pen().color());
    d_loading = false;
}

void PlotPropertyPanel::applyPlotType()
{
    Graph *g = graph();
    const int idx = d_curve->currentIndex();
    QwtPlotCurve *c = g ? g->curve(idx) : nullptr;
    if (d_loading || !c || d_plotType->currentIndex() < 0)
        return;
    const auto target = static_cast<Graph::CurveType>(d_plotType->currentData().toInt());
    if (!g->canConvertTo(c, target)) {
        readCurve();
        return;
    }
    const int oldType = g->curveType(idx);
    if (oldType == int(target))
        return;

    GraphUndoScope undo(g, tr("Change plot type"));
    d_applying = true;
    const bool simpleTarget = target == Graph::Line || target == Graph::Scatter
            || target == Graph::LineSymbols;
    const bool simpleOld = oldType == Graph::Line || oldType == Graph::Scatter
            || oldType == Graph::LineSymbols;

    if (simpleTarget && simpleOld) {
        g->setCurveType(idx, target, false);
        QPen pen = c->pen();
        Symbol s = curveSymbol(c);
        auto ensureLine = [&]() {
            if (c->style() == QwtPlotCurve::NoCurve)
                c->setStyle(QwtPlotCurve::Lines);
            if (pen.style() == Qt::NoPen) {
                pen.setStyle(Qt::SolidLine);
                if (pen.widthF() <= 0)
                    pen.setWidthF(1.0);
                c->setPen(pen);
            }
        };
        auto ensureSymbol = [&]() {
            if (s.style() == QwtSymbol::NoSymbol) {
                s.setStyle(QwtSymbol::Ellipse);
                if (s.size().width() <= 1)
                    s.setSize(QSize(7, 7));
                const QColor base = pen.color().isValid() ? pen.color() : Qt::black;
                if (!s.pen().color().isValid() || s.pen().style() == Qt::NoPen)
                    s.setPen(QPen(base, 1));
                if (s.brush().style() == Qt::NoBrush)
                    s.setBrush(QBrush(s.pen().color(), Qt::SolidPattern));
                c->setSymbol(s.clone());
            }
        };
        if (target == Graph::Line) {
            ensureLine();
            s.setStyle(QwtSymbol::NoSymbol);
            c->setSymbol(s.clone());
        } else if (target == Graph::Scatter) {
            c->setStyle(QwtPlotCurve::NoCurve);
            ensureSymbol();
        } else {
            ensureLine();
            ensureSymbol();
        }
        g->replot();
        g->updatePlot();
    } else {
        const QColor prevColor = c->pen().color();
        const double prevWidth = c->pen().widthF();
        g->setCurveType(idx, target, true);
        if (QwtPlotCurve *nc = g->curve(idx); nc && prevColor.isValid()
            && target != Graph::VerticalBars && target != Graph::HorizontalBars) {
            QPen p = nc->pen();
            p.setColor(prevColor);
            if (prevWidth > 0)
                p.setWidthF(prevWidth);
            nc->setPen(p);
            g->replot();
        }
    }
    g->notifyChanges();
    d_applying = false;
    readCurve();
}

void PlotPropertyPanel::applyCurve()
{
    Graph *g = graph();
    QwtPlotCurve *c = g ? g->curve(d_curve->currentIndex()) : nullptr;
    if (d_loading || !c)
        return;
    GraphUndoScope undo(g, tr("Edit curve style"), 0x47505003);
    d_applying = true;
    const int style = d_lineStyle->currentIndex() < 0 ? int(c->pen().style()) : d_lineStyle->currentData().toInt();
    if (style == Qt::NoPen)
        c->setStyle(QwtPlotCurve::NoCurve);
    else {
        if (c->style() == QwtPlotCurve::NoCurve)
            c->setStyle(QwtPlotCurve::Lines);
        QPen p = c->pen();
        p.setStyle(Qt::PenStyle(style));
        p.setWidthF(d_width->value());
        p.setColor(d_lineColor->property("color").value<QColor>());
        c->setPen(p);
    }
    Symbol s = curveSymbol(c);
    if (d_symbol->currentIndex() >= 0) {
        const auto newStyle = QwtSymbol::Style(d_symbol->currentData().toInt());
        s.setStyle(newStyle);
    }
    s.setSize(QSize(d_symbolSize->value(), d_symbolSize->value()));
    const QColor penCol = d_symbolColor->property("color").value<QColor>();
    QPen sp = s.pen();
    sp.setColor(penCol);
    s.setPen(sp);
    if (d_symbolFill->isChecked()) {
        const QColor fillCol = d_symbolFillColor->property("color").value<QColor>();
        const Qt::BrushStyle was = s.brush().style(); // a pattern is chosen in Plot Details
        s.setBrush(QBrush(fillCol.isValid() ? fillCol : penCol,
                          was == Qt::NoBrush ? Qt::SolidPattern : was));
    } else {
        s.setBrush(Qt::NoBrush);
    }
    c->setSymbol(s.clone());
    const int idx = d_curve->currentIndex();
    const int ct = g->curveType(idx);
    if (ct == Graph::Line || ct == Graph::Scatter || ct == Graph::LineSymbols) {
        const bool hasLine = c->style() != QwtPlotCurve::NoCurve;
        const bool hasSym = s.style() != QwtSymbol::NoSymbol;
        const Graph::CurveType nextType = hasLine ? (hasSym ? Graph::LineSymbols : Graph::Line)
                                                  : Graph::Scatter;
        g->setCurveType(idx, nextType, false);
        const int nextIdx = d_plotType->findData(int(nextType));
        if (nextIdx >= 0) {
            const QSignalBlocker blocker(d_plotType);
            d_plotType->setCurrentIndex(nextIdx);
        }
    }
    g->replot();
    g->updatePlot();
    g->notifyChanges();
    d_applying = false;
}

void PlotPropertyPanel::pickColor(QToolButton *b)
{
    const QColor c = QColorDialog::getColor(b->property("color").value<QColor>(), this);
    if (!c.isValid())
        return;
    setButtonColor(b, c);
    applyCurve();
}

void PlotPropertyPanel::setButtonColor(QToolButton *b, const QColor &c)
{
    b->setProperty("color", c);
    QPixmap p(40, 14);
    p.fill(c);
    b->setIconSize(p.size());
    b->setIcon(QIcon(p));
    b->setToolTip(c.name());
}

void PlotPropertyPanel::readAxis()
{
    Graph *g = graph();
    if (d_loading || !g)
        return;
    d_loading = true;
    const int a = d_axis->currentData().toInt();
    const QwtScaleDiv &div = g->plotWidget()->axisScaleDiv(a);
    if (!d_axisTitle->hasFocus())
        d_axisTitle->setText(g->axisTitle(a));
    d_from->setText(QString::number(div.lowerBound(), 'g', 8));
    d_to->setText(QString::number(div.upperBound(), 'g', 8));
    d_log->setChecked(isLogEngine(g->plotWidget()->axisScaleEngine(a)));
    d_loading = false;
}

void PlotPropertyPanel::applyRange()
{
    Graph *g = graph();
    if (d_loading || !g)
        return;
    const int a = d_axis->currentData().toInt();
    const QwtScaleDiv div = g->plotWidget()->axisScaleDiv(a);
    const bool wasLog = isLogEngine(g->plotWidget()->axisScaleEngine(a));
    bool ok1, ok2;
    double from = d_from->text().trimmed().toDouble(&ok1);
    double to = d_to->text().trimmed().toDouble(&ok2);
    const bool same = d_from->text() == QString::number(div.lowerBound(), 'g', 8)
            && d_to->text() == QString::number(div.upperBound(), 'g', 8) && wasLog == d_log->isChecked();
    if (same)
        return;
    if (ok1 && ok2 && d_log->isChecked() && !wasLog && to > 0 && from <= 0) {
        // the axis started at zero or below: begin with the smallest positive value of the data
        from = to / 1000;
        for (int i = 0; i < g->curves(); ++i)
            if (QwtPlotCurve *c = g->curve(i))
                if (c->xAxis() == a || c->yAxis() == a)
                    for (int k = 0; k < int(c->dataSize()); ++k) {
                        const double v = c->xAxis() == a ? c->sample(k).x() : c->sample(k).y();
                        if (v > 0 && v < from)
                            from = v;
                    }
    }
    if (!ok1 || !ok2 || from == to || (d_log->isChecked() && (from <= 0 || to <= 0))) {
        readAxis(); // not a range: show the real one again
        return;
    }
    const GraphAxesSnapshot before = g->captureAxesSnapshot();
    d_applying = true;
    g->setScale(a, qMin(from, to), qMax(from, to), 0.0, 5, 5, d_log->isChecked() ? 1 : 0, from > to);
    g->replot();
    g->pushAxesUndo(before, tr("Change axis scale"), -1);
    g->notifyChanges();
    d_applying = false;
    readAxis();
}

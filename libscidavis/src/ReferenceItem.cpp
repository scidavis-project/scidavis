/***************************************************************************
    File                 : ReferenceItem.cpp
    Project              : SciDAVis
    Description          : Reference lines, shaded regions, and dialogs for
                           reference items and linked layer axes
 ***************************************************************************/
#include "ReferenceItem.h"
#include "ColorButton.h"
#include "Graph.h"
#include "GraphUndo.h"
#include "MultiLayer.h"
#include "MyParser.h"
#include "Plot.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <qwt_plot_curve.h>
#include <qwt_scale_map.h>

#include <cmath>

static int defaultAxisForKind(ReferenceItem::Kind k)
{
    return (k == ReferenceItem::HorizontalLine || k == ReferenceItem::HorizontalBand)
            ? QwtPlot::yLeft
            : QwtPlot::xBottom;
}

ReferenceItem::ReferenceItem(Kind kind, double pos, double pos2, const QColor &color, int width,
                             Qt::PenStyle penStyle, int opacity, const QString &label, int axis)
    : QwtPlotItem(),
      d_kind(kind),
      d_pos(pos),
      d_pos2(pos2),
      d_color(color.isValid() ? color : QColor("#d62728")),
      d_width(qMax(0, width)),
      d_pen_style(penStyle),
      d_opacity(qBound(0, opacity, 100)),
      d_label(label),
      d_axis(axis >= 0 && axis < QwtPlot::axisCnt ? axis : defaultAxisForKind(kind))
{
    setItemAttribute(QwtPlotItem::AutoScale, false);
    setRenderHint(QwtPlotItem::RenderAntialiased, true);
    setKind(kind);
    setReferenceAxis(d_axis);
}

void ReferenceItem::setKind(Kind k)
{
    d_kind = k;
    setZ(isBand() ? 5.0 : 25.0);
    if (isHorizontal() && d_axis != QwtPlot::yLeft && d_axis != QwtPlot::yRight)
        d_axis = QwtPlot::yLeft;
    else if (!isHorizontal() && d_axis != QwtPlot::xBottom && d_axis != QwtPlot::xTop)
        d_axis = QwtPlot::xBottom;
    setReferenceAxis(d_axis);
}

void ReferenceItem::setReferenceAxis(int axis)
{
    if (isHorizontal()) {
        d_axis = (axis == QwtPlot::yRight) ? QwtPlot::yRight : QwtPlot::yLeft;
        setAxes(QwtPlot::xBottom, d_axis);
    } else {
        d_axis = (axis == QwtPlot::xTop) ? QwtPlot::xTop : QwtPlot::xBottom;
        setAxes(d_axis, QwtPlot::yLeft);
    }
}

void ReferenceItem::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                         const QRectF &canvasRect) const
{
    if (!isVisible() || !std::isfinite(d_pos))
        return;

    painter->save();
    painter->setClipRect(canvasRect);

    auto drawBadge = [&](const QPointF &anchor, bool rightAlign, bool topAlign) {
        if (d_label.trimmed().isEmpty())
            return;
        QFont f = painter->font();
        f.setPointSizeF(qMax(8.0, f.pointSizeF() * 0.9));
        painter->setFont(f);
        const QFontMetricsF fm(f);
        const QRectF tb = fm.boundingRect(d_label);
        const double padX = 4.0, padY = 2.0;
        const double w = tb.width() + 2.0 * padX;
        const double h = tb.height() + 2.0 * padY;
        double x = rightAlign ? (anchor.x() - w - 4.0) : (anchor.x() + 4.0);
        double y = topAlign ? (anchor.y() + 4.0) : (anchor.y() - h - 4.0);
        x = qBound(canvasRect.left() + 2.0, x, qMax(canvasRect.left() + 2.0, canvasRect.right() - w - 2.0));
        y = qBound(canvasRect.top() + 2.0, y, qMax(canvasRect.top() + 2.0, canvasRect.bottom() - h - 2.0));
        const QRectF box(x, y, w, h);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(255, 255, 255, 200));
        painter->drawRoundedRect(box, 2.0, 2.0);
        QColor textCol = d_color;
        textCol.setAlpha(255);
        painter->setPen(textCol);
        painter->drawText(box, Qt::AlignCenter, d_label);
    };

    if (d_kind == HorizontalLine) {
        const double py = yMap.transform(d_pos);
        if (std::isfinite(py) && py >= canvasRect.top() - 2.0 && py <= canvasRect.bottom() + 2.0) {
            QPen pen(d_color, qMax(1, d_width), d_pen_style);
            painter->setPen(pen);
            painter->drawLine(QPointF(canvasRect.left(), py), QPointF(canvasRect.right(), py));
            drawBadge(QPointF(canvasRect.right(), py), true, false);
        }
    } else if (d_kind == VerticalLine) {
        const double px = xMap.transform(d_pos);
        if (std::isfinite(px) && px >= canvasRect.left() - 2.0 && px <= canvasRect.right() + 2.0) {
            QPen pen(d_color, qMax(1, d_width), d_pen_style);
            painter->setPen(pen);
            painter->drawLine(QPointF(px, canvasRect.top()), QPointF(px, canvasRect.bottom()));
            drawBadge(QPointF(px, canvasRect.top()), false, true);
        }
    } else if (d_kind == HorizontalBand) {
        if (!std::isfinite(d_pos2)) {
            painter->restore();
            return;
        }
        const double p1 = yMap.transform(d_pos);
        const double p2 = yMap.transform(d_pos2);
        if (std::isfinite(p1) && std::isfinite(p2)) {
            const double top = qMin(p1, p2);
            const double bot = qMax(p1, p2);
            const QRectF band(canvasRect.left(), top, canvasRect.width(), bot - top);
            QColor fill = d_color;
            fill.setAlpha(qRound(d_opacity * 2.55));
            painter->fillRect(band.intersected(canvasRect), fill);
            if (d_width > 0 && d_pen_style != Qt::NoPen) {
                QColor edge = d_color;
                edge.setAlpha(qMin(255, qRound(d_opacity * 2.55) + 90));
                painter->setPen(QPen(edge, d_width, d_pen_style));
                painter->drawLine(QPointF(canvasRect.left(), top), QPointF(canvasRect.right(), top));
                painter->drawLine(QPointF(canvasRect.left(), bot), QPointF(canvasRect.right(), bot));
            }
            drawBadge(QPointF(canvasRect.right(), top), true, true);
        }
    } else if (d_kind == VerticalBand) {
        if (!std::isfinite(d_pos2)) {
            painter->restore();
            return;
        }
        const double p1 = xMap.transform(d_pos);
        const double p2 = xMap.transform(d_pos2);
        if (std::isfinite(p1) && std::isfinite(p2)) {
            const double left = qMin(p1, p2);
            const double right = qMax(p1, p2);
            const QRectF band(left, canvasRect.top(), right - left, canvasRect.height());
            QColor fill = d_color;
            fill.setAlpha(qRound(d_opacity * 2.55));
            painter->fillRect(band.intersected(canvasRect), fill);
            if (d_width > 0 && d_pen_style != Qt::NoPen) {
                QColor edge = d_color;
                edge.setAlpha(qMin(255, qRound(d_opacity * 2.55) + 90));
                painter->setPen(QPen(edge, d_width, d_pen_style));
                painter->drawLine(QPointF(left, canvasRect.top()), QPointF(left, canvasRect.bottom()));
                painter->drawLine(QPointF(right, canvasRect.top()), QPointF(right, canvasRect.bottom()));
            }
            drawBadge(QPointF(left, canvasRect.top()), false, true);
        }
    }

    painter->restore();
}

QString ReferenceItem::summaryText() const
{
    QString base;
    switch (d_kind) {
    case HorizontalLine:
        base = QStringLiteral("y = %1").arg(d_pos, 0, 'g', 6);
        break;
    case VerticalLine:
        base = QStringLiteral("x = %1").arg(d_pos, 0, 'g', 6);
        break;
    case HorizontalBand:
        base = QStringLiteral("y ∈ [%1, %2]").arg(d_pos, 0, 'g', 6).arg(d_pos2, 0, 'g', 6);
        break;
    case VerticalBand:
        base = QStringLiteral("x ∈ [%1, %2]").arg(d_pos, 0, 'g', 6).arg(d_pos2, 0, 'g', 6);
        break;
    }
    if (!d_label.trimmed().isEmpty())
        base += QStringLiteral("  (%1)").arg(d_label.trimmed());
    return base;
}

QString ReferenceItem::saveToString() const
{
    QString esc = d_label;
    esc.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ');
    return QStringLiteral("<ReferenceItem>\t%1\t%2\t%3\t%4\t%5\t%6\t%7\t%8\t%9\n")
            .arg(int(d_kind))
            .arg(d_axis)
            .arg(d_pos, 0, 'g', 15)
            .arg(d_pos2, 0, 'g', 15)
            .arg(d_color.name(QColor::HexArgb))
            .arg(d_width)
            .arg(int(d_pen_style))
            .arg(d_opacity)
            .arg(esc);
}

ReferenceItem *ReferenceItem::fromString(const QString &line)
{
    const QStringList parts = line.split('\t');
    if (parts.size() < 9 || parts[0] != QLatin1String("<ReferenceItem>"))
        return nullptr;
    bool ok1 = false, ok2 = false;
    const int k = parts[1].toInt();
    if (k < HorizontalLine || k > VerticalBand)
        return nullptr;
    const int axis = parts[2].toInt();
    const double p1 = parts[3].toDouble(&ok1);
    const double p2 = parts[4].toDouble(&ok2);
    if (!ok1 || !ok2)
        return nullptr;
    const QColor col(parts[5]);
    const int width = parts[6].toInt();
    const auto style = static_cast<Qt::PenStyle>(parts[7].toInt());
    const int opacity = parts[8].toInt();
    const QString label = parts.size() >= 10 ? parts.mid(9).join('\t') : QString();
    return new ReferenceItem(static_cast<Kind>(k), p1, p2, col, width, style, opacity, label, axis);
}

// ======================= ReferenceDialog =======================

static bool parseNum(const QString &text, double &out)
{
    bool ok = false; // the decimal separator is the point in every language
    out = text.trimmed().toDouble(&ok);
    return ok && std::isfinite(out);
}

ReferenceDialog::ReferenceDialog(Graph *graph, QWidget *parent)
    : QDialog(parent), d_graph(graph)
{
    setWindowTitle(tr("Reference Lines & Shaded Regions"));
    setObjectName("ReferenceDialog");
    resize(560, 360);

    auto *mainLayout = new QHBoxLayout(this);

    auto *leftCol = new QVBoxLayout();
    leftCol->addWidget(new QLabel(tr("Items on this layer:")));
    d_list = new QListWidget();
    d_list->setObjectName("referenceList");
    leftCol->addWidget(d_list, 1);

    auto *quickRow = new QHBoxLayout();
    auto *btnMean = new QPushButton(tr("Curve Mean"));
    btnMean->setObjectName("btnCurveMean");
    auto *btnMeanSd = new QPushButton(tr("Mean ± SD"));
    btnMeanSd->setObjectName("btnCurveMeanSd");
    quickRow->addWidget(btnMean);
    quickRow->addWidget(btnMeanSd);
    leftCol->addLayout(quickRow);
    mainLayout->addLayout(leftCol, 2);

    auto *rightCol = new QVBoxLayout();
    auto *form = new QFormLayout();

    d_kind = new QComboBox();
    d_kind->setObjectName("refKind");
    d_kind->addItem(tr("Horizontal line (y = const)"), int(ReferenceItem::HorizontalLine));
    d_kind->addItem(tr("Vertical line (x = const)"), int(ReferenceItem::VerticalLine));
    d_kind->addItem(tr("Horizontal shaded band"), int(ReferenceItem::HorizontalBand));
    d_kind->addItem(tr("Vertical shaded band"), int(ReferenceItem::VerticalBand));
    form->addRow(tr("Type:"), d_kind);

    d_axis = new QComboBox();
    d_axis->setObjectName("refAxis");
    form->addRow(tr("Axis:"), d_axis);

    d_pos = new QLineEdit("0");
    d_pos->setObjectName("refPos");
    d_pos_label = new QLabel(tr("Value:"));
    form->addRow(d_pos_label, d_pos);

    d_pos2 = new QLineEdit("1");
    d_pos2->setObjectName("refPos2");
    d_pos2_label = new QLabel(tr("To:"));
    form->addRow(d_pos2_label, d_pos2);

    d_color = new ColorButton();
    d_color->setObjectName("refColor");
    d_color->setColor(QColor("#d62728"));
    form->addRow(tr("Color:"), d_color);

    d_style = new QComboBox();
    d_style->setObjectName("refStyle");
    d_style->addItem(tr("Solid"), int(Qt::SolidLine));
    d_style->addItem(tr("Dash"), int(Qt::DashLine));
    d_style->addItem(tr("Dot"), int(Qt::DotLine));
    d_style->addItem(tr("Dash-Dot"), int(Qt::DashDotLine));
    d_style->addItem(tr("None"), int(Qt::NoPen));
    d_style->setCurrentIndex(1);
    form->addRow(tr("Line style:"), d_style);

    d_width = new QSpinBox();
    d_width->setObjectName("refWidth");
    d_width->setRange(0, 10);
    d_width->setValue(1);
    form->addRow(tr("Line width:"), d_width);

    d_opacity = new QSpinBox();
    d_opacity->setObjectName("refOpacity");
    d_opacity->setRange(0, 100);
    d_opacity->setSuffix("%");
    d_opacity->setValue(20);
    d_opacity_label = new QLabel(tr("Opacity:"));
    form->addRow(d_opacity_label, d_opacity);

    d_label = new QLineEdit();
    d_label->setObjectName("refLabel");
    d_label->setPlaceholderText(tr("Optional label"));
    form->addRow(tr("Label:"), d_label);

    rightCol->addLayout(form);
    rightCol->addStretch();

    auto *actionRow = new QHBoxLayout();
    auto *btnAdd = new QPushButton(tr("&Add"));
    btnAdd->setObjectName("btnAddRef");
    d_btn_update = new QPushButton(tr("&Update"));
    d_btn_update->setObjectName("btnUpdateRef");
    d_btn_remove = new QPushButton(tr("&Remove"));
    d_btn_remove->setObjectName("btnRemoveRef");
    auto *btnClose = new QPushButton(tr("Close"));
    actionRow->addWidget(btnAdd);
    actionRow->addWidget(d_btn_update);
    actionRow->addWidget(d_btn_remove);
    actionRow->addStretch();
    actionRow->addWidget(btnClose);
    rightCol->addLayout(actionRow);

    mainLayout->addLayout(rightCol, 3);

    connect(d_list, &QListWidget::currentRowChanged, this, &ReferenceDialog::onSelectionChanged);
    connect(d_kind, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &ReferenceDialog::onKindChanged);
    connect(btnAdd, &QPushButton::clicked, this, &ReferenceDialog::addItem);
    connect(d_btn_update, &QPushButton::clicked, this, &ReferenceDialog::updateItem);
    connect(d_btn_remove, &QPushButton::clicked, this, &ReferenceDialog::removeItem);
    connect(btnMean, &QPushButton::clicked, this, &ReferenceDialog::fillCurveMean);
    connect(btnMeanSd, &QPushButton::clicked, this, &ReferenceDialog::fillCurveMeanSd);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    updateFieldVisibility();
    populateList();
}

void ReferenceDialog::populateList(int selectRow)
{
    d_list->clear();
    if (!d_graph)
        return;
    const auto items = d_graph->referenceItems();
    for (ReferenceItem *it : items)
        d_list->addItem(it->summaryText());
    if (selectRow >= 0 && selectRow < d_list->count())
        d_list->setCurrentRow(selectRow);
    else if (d_list->count() > 0)
        d_list->setCurrentRow(d_list->count() - 1);
    d_btn_update->setEnabled(d_list->currentRow() >= 0);
    d_btn_remove->setEnabled(d_list->currentRow() >= 0);
}

void ReferenceDialog::onSelectionChanged(int row)
{
    d_btn_update->setEnabled(row >= 0);
    d_btn_remove->setEnabled(row >= 0);
    if (!d_graph || row < 0)
        return;
    const auto items = d_graph->referenceItems();
    if (row < items.size())
        loadFromItem(items[row]);
}

void ReferenceDialog::onKindChanged(int)
{
    updateFieldVisibility();
}

void ReferenceDialog::updateFieldVisibility()
{
    const auto kind = static_cast<ReferenceItem::Kind>(d_kind->currentData().toInt());
    const bool band = (kind == ReferenceItem::HorizontalBand || kind == ReferenceItem::VerticalBand);
    const bool horiz = (kind == ReferenceItem::HorizontalLine || kind == ReferenceItem::HorizontalBand);

    d_pos_label->setText(band ? tr("From:") : tr("Value:"));
    d_pos2_label->setVisible(band);
    d_pos2->setVisible(band);
    d_opacity_label->setVisible(band);
    d_opacity->setVisible(band);

    const int prevAxis = d_axis->currentData().toInt();
    d_axis->clear();
    if (horiz) {
        d_axis->addItem(tr("Left (Y)"), int(QwtPlot::yLeft));
        d_axis->addItem(tr("Right (Y2)"), int(QwtPlot::yRight));
    } else {
        d_axis->addItem(tr("Bottom (X)"), int(QwtPlot::xBottom));
        d_axis->addItem(tr("Top (X2)"), int(QwtPlot::xTop));
    }
    int idx = d_axis->findData(prevAxis);
    if (idx >= 0)
        d_axis->setCurrentIndex(idx);
}

void ReferenceDialog::loadFromItem(const ReferenceItem *item)
{
    if (!item)
        return;
    d_kind->setCurrentIndex(d_kind->findData(int(item->kind())));
    updateFieldVisibility();
    const int axIdx = d_axis->findData(item->referenceAxis());
    if (axIdx >= 0)
        d_axis->setCurrentIndex(axIdx);
    d_pos->setText(QString::number(item->pos(), 'g', 15)); // a date or 1e6 + 1e-6 must not move
    d_pos2->setText(QString::number(item->pos2(), 'g', 15));
    d_color->setColor(item->color());
    const int stIdx = d_style->findData(int(item->penStyle()));
    if (stIdx >= 0)
        d_style->setCurrentIndex(stIdx);
    d_width->setValue(item->lineWidth());
    d_opacity->setValue(item->opacity());
    d_label->setText(item->label());
}

bool ReferenceDialog::readFields(ReferenceItem::Kind &kind, int &axis, double &pos, double &pos2,
                                 QColor &color, int &width, Qt::PenStyle &style, int &opacity,
                                 QString &label) const
{
    kind = static_cast<ReferenceItem::Kind>(d_kind->currentData().toInt());
    axis = d_axis->currentData().toInt();
    if (!parseNum(d_pos->text(), pos)) {
        QMessageBox::warning(const_cast<ReferenceDialog *>(this), tr("Invalid value"),
                             tr("Please enter a valid number for the position."));
        return false;
    }
    pos2 = pos;
    if (kind == ReferenceItem::HorizontalBand || kind == ReferenceItem::VerticalBand) {
        if (!parseNum(d_pos2->text(), pos2)) {
            QMessageBox::warning(const_cast<ReferenceDialog *>(this), tr("Invalid value"),
                                 tr("Please enter a valid number for the second boundary."));
            return false;
        }
    }
    color = d_color->color();
    width = d_width->value();
    style = static_cast<Qt::PenStyle>(d_style->currentData().toInt());
    opacity = d_opacity->value();
    label = d_label->text().trimmed();
    return true;
}

void ReferenceDialog::addItem()
{
    if (!d_graph)
        return;
    ReferenceItem::Kind kind;
    int axis = 0, width = 1, opacity = 20;
    double pos = 0.0, pos2 = 0.0;
    QColor color;
    Qt::PenStyle style = Qt::DashLine;
    QString label;
    if (!readFields(kind, axis, pos, pos2, color, width, style, opacity, label))
        return;

    {
        GraphUndoScope undo(d_graph, tr("Add reference item"));
        if (kind == ReferenceItem::HorizontalLine || kind == ReferenceItem::VerticalLine) {
            d_graph->addReferenceLine(kind == ReferenceItem::HorizontalLine, pos, color, width,
                                      style, label, axis);
        } else {
            d_graph->addShadedRegion(kind == ReferenceItem::HorizontalBand, pos, pos2, color,
                                     opacity, label, axis, width, style);
        }
    }
    populateList(d_graph->referenceItems().size() - 1);
}

void ReferenceDialog::updateItem()
{
    if (!d_graph)
        return;
    const int row = d_list->currentRow();
    const auto items = d_graph->referenceItems();
    if (row < 0 || row >= items.size())
        return;

    ReferenceItem::Kind kind;
    int axis = 0, width = 1, opacity = 20;
    double pos = 0.0, pos2 = 0.0;
    QColor color;
    Qt::PenStyle style = Qt::DashLine;
    QString label;
    if (!readFields(kind, axis, pos, pos2, color, width, style, opacity, label))
        return;

    {
        GraphUndoScope undo(d_graph, tr("Edit reference item"));
        ReferenceItem *it = items[row];
        it->setKind(kind);
        it->setReferenceAxis(axis);
        it->setPos(pos);
        it->setPos2(pos2);
        it->setColor(color);
        it->setLineWidth(width);
        it->setPenStyle(style);
        it->setOpacity(opacity);
        it->setLabel(label);
        d_graph->plotWidget()->replot();
        d_graph->notifyChanges();
    }
    populateList(row);
}

void ReferenceDialog::removeItem()
{
    if (!d_graph)
        return;
    const int row = d_list->currentRow();
    if (row < 0)
        return;
    {
        GraphUndoScope undo(d_graph, tr("Remove reference item"));
        d_graph->removeReferenceItem(row);
    }
    populateList(qMin(row, d_graph->referenceItems().size() - 1));
}

static bool computeActiveCurveYStats(Graph *g, double &mean, double &sd)
{
    if (!g || g->curves() <= 0)
        return false;
    QwtPlotCurve *c = nullptr;
    if (g->highlightedCurveKey() >= 0) {
        int idx = g->curveIndex(g->highlightedCurveKey());
        if (idx >= 0)
            c = g->curve(idx);
    }
    if (!c)
        c = g->curve(0);
    if (!c || c->dataSize() == 0)
        return false;
    double sum = 0.0, m2 = 0.0;
    int n = 0;
    for (size_t i = 0; i < c->dataSize(); ++i) {
        const double y = c->sample(i).y();
        if (!std::isfinite(y))
            continue;
        ++n;
        const double delta = y - sum;
        sum += delta / n;
        m2 += delta * (y - sum);
    }
    if (n == 0)
        return false;
    mean = sum;
    sd = (n > 1) ? std::sqrt(m2 / (n - 1)) : 0.0;
    return true;
}

void ReferenceDialog::fillCurveMean()
{
    double mean = 0.0, sd = 0.0;
    if (!computeActiveCurveYStats(d_graph, mean, sd))
        return;
    d_kind->setCurrentIndex(d_kind->findData(int(ReferenceItem::HorizontalLine)));
    updateFieldVisibility();
    d_pos->setText(QString::number(mean, 'g', 8));
    d_label->setText(QStringLiteral("mean = %1").arg(mean, 0, 'g', 5));
}

void ReferenceDialog::fillCurveMeanSd()
{
    double mean = 0.0, sd = 0.0;
    if (!computeActiveCurveYStats(d_graph, mean, sd))
        return;
    d_kind->setCurrentIndex(d_kind->findData(int(ReferenceItem::HorizontalBand)));
    updateFieldVisibility();
    d_pos->setText(QString::number(mean - sd, 'g', 8));
    d_pos2->setText(QString::number(mean + sd, 'g', 8));
    d_color->setColor(QColor("#1f77b4"));
    d_opacity->setValue(20);
    d_label->setText(QStringLiteral("mean ± SD"));
}

// ======================= LinkAxesDialog =======================

LinkAxesDialog::LinkAxesDialog(MultiLayer *ml, Graph *target, QWidget *parent)
    : QDialog(parent), d_ml(ml), d_target(target)
{
    setWindowTitle(tr("Link Axes Scales"));
    setObjectName("LinkAxesDialog");
    resize(420, 240);

    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout();

    d_source = new QComboBox();
    d_source->setObjectName("linkSourceLayer");
    d_source->addItem(tr("None (unlinked)"), -1);
    if (d_ml) {
        const QWidgetList layers = d_ml->layerWidgets();
        for (int i = 0; i < layers.size(); ++i) {
            if (layers[i] == d_target)
                continue;
            d_source->addItem(tr("Layer %1").arg(i + 1), i + 1);
        }
    }
    form->addRow(tr("Link to layer:"), d_source);
    lay->addLayout(form);

    auto *xGroup = new QGroupBox(tr("X Axis"));
    auto *xForm = new QFormLayout(xGroup);
    d_link_x = new QCheckBox(tr("Link X axis scale"));
    d_link_x->setObjectName("linkX");
    d_x_mode = new QComboBox();
    d_x_mode->setObjectName("linkXMode");
    d_x_mode->addItem(tr("Straight (1 to 1)"), 0);
    d_x_mode->addItem(tr("Custom formula"), 1);
    d_x_formula = new QLineEdit("x");
    d_x_formula->setObjectName("linkXFormula");
    d_x_formula->setToolTip(tr("Expression in x (source axis value), e.g. x*10 or 1239.84/x"));
    xForm->addRow(d_link_x);
    xForm->addRow(tr("Scale:"), d_x_mode);
    xForm->addRow(tr("Formula:"), d_x_formula);
    lay->addWidget(xGroup);

    auto *yGroup = new QGroupBox(tr("Y Axis"));
    auto *yForm = new QFormLayout(yGroup);
    d_link_y = new QCheckBox(tr("Link Y axis scale"));
    d_link_y->setObjectName("linkY");
    d_y_mode = new QComboBox();
    d_y_mode->setObjectName("linkYMode");
    d_y_mode->addItem(tr("Straight (1 to 1)"), 0);
    d_y_mode->addItem(tr("Custom formula"), 1);
    d_y_formula = new QLineEdit("x");
    d_y_formula->setObjectName("linkYFormula");
    d_y_formula->setToolTip(tr("Expression in x (source axis value), e.g. 2*x + 1"));
    yForm->addRow(d_link_y);
    yForm->addRow(tr("Scale:"), d_y_mode);
    yForm->addRow(tr("Formula:"), d_y_formula);
    lay->addWidget(yGroup);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply
                                         | QDialogButtonBox::Cancel);
    lay->addWidget(buttons);

    // Load current links
    if (d_target && d_ml) {
        Graph *srcX = d_target->linkedSourceLayer(QwtPlot::xBottom);
        Graph *srcY = d_target->linkedSourceLayer(QwtPlot::yLeft);
        Graph *src = srcX ? srcX : srcY;
        if (src) {
            int idx = d_ml->layerWidgets().indexOf(src);
            if (idx >= 0) {
                int cIdx = d_source->findData(idx + 1);
                if (cIdx >= 0)
                    d_source->setCurrentIndex(cIdx);
            }
        }
        if (srcX) {
            d_link_x->setChecked(true);
            const QString fx = d_target->linkedFormula(QwtPlot::xBottom);
            if (!fx.isEmpty() && fx.trimmed() != "x") {
                d_x_mode->setCurrentIndex(1);
                d_x_formula->setText(fx);
            }
        }
        if (srcY) {
            d_link_y->setChecked(true);
            const QString fy = d_target->linkedFormula(QwtPlot::yLeft);
            if (!fy.isEmpty() && fy.trimmed() != "x") {
                d_y_mode->setCurrentIndex(1);
                d_y_formula->setText(fy);
            }
        }
    }

    connect(d_source, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &LinkAxesDialog::updateControls);
    connect(d_link_x, &QCheckBox::toggled, this, &LinkAxesDialog::updateControls);
    connect(d_x_mode, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &LinkAxesDialog::updateControls);
    connect(d_link_y, &QCheckBox::toggled, this, &LinkAxesDialog::updateControls);
    connect(d_y_mode, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &LinkAxesDialog::updateControls);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this,
            &LinkAxesDialog::applyLinks);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        if (applyLinks())
            accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateControls();
}

void LinkAxesDialog::updateControls()
{
    const bool hasSource = d_source->currentData().toInt() > 0;
    d_link_x->setEnabled(hasSource);
    d_link_y->setEnabled(hasSource);
    const bool xOn = hasSource && d_link_x->isChecked();
    d_x_mode->setEnabled(xOn);
    d_x_formula->setEnabled(xOn && d_x_mode->currentData().toInt() == 1);
    const bool yOn = hasSource && d_link_y->isChecked();
    d_y_mode->setEnabled(yOn);
    d_y_formula->setEnabled(yOn && d_y_mode->currentData().toInt() == 1);
}

bool LinkAxesDialog::applyLinks()
{
    if (!d_ml || !d_target)
        return true;
    for (QLineEdit *edit : { d_x_formula, d_y_formula }) {
        const QString formula = edit->isEnabled() ? edit->text().trimmed() : QString();
        if (formula.isEmpty())
            continue;
        try {
            MyParser parser;
            double x = 1.0;
            parser.DefineVar(_T("x"), &x);
            parser.SetExpr(formula);
            parser.Eval();
        } catch (mu::ParserError &e) {
            QMessageBox::critical(this, windowTitle(), QStringFromString(e.GetMsg()));
            edit->setFocus();
            return false;
        }
    }
    const int srcNum = d_source->currentData().toInt();
    Graph *src = (srcNum > 0) ? d_ml->layer(srcNum) : nullptr;
    GraphUndoScope undo(d_target, tr("Link axes scales"));
    if (!src) {
        d_target->unlinkAxis(QwtPlot::xBottom);
        d_target->unlinkAxis(QwtPlot::yLeft);
    } else {
        if (d_link_x->isChecked()) {
            const QString f = (d_x_mode->currentData().toInt() == 1) ? d_x_formula->text().trimmed()
                                                                     : QString();
            d_target->linkAxis(QwtPlot::xBottom, src, QwtPlot::xBottom, f);
        } else {
            d_target->unlinkAxis(QwtPlot::xBottom);
        }
        if (d_link_y->isChecked()) {
            const QString f = (d_y_mode->currentData().toInt() == 1) ? d_y_formula->text().trimmed()
                                                                     : QString();
            d_target->linkAxis(QwtPlot::yLeft, src, QwtPlot::yLeft, f);
        } else {
            d_target->unlinkAxis(QwtPlot::yLeft);
        }
    }
    d_target->notifyChanges();
    return true;
}

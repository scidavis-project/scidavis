/***************************************************************************
    File                 : MergeGraphsDialog.cpp
    Project              : SciDAVis
    Description          : 1-click dialog to merge multiple 2D Graph windows
                           into a single aligned multi-panel MultiLayer grid.
 ***************************************************************************/
#include "MergeGraphsDialog.h"
#include "MultiLayer.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <cmath>

MergeGraphsDialog::MergeGraphsDialog(const QList<MultiLayer *> &graphs, MultiLayer *activeGraph,
                                     QWidget *parent)
    : QDialog(parent), d_graphs(graphs)
{
    Q_UNUSED(activeGraph);
    setWindowTitle(tr("Merge Graphs into Multi-Panel Grid"));
    resize(450, 440);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->addWidget(
            new QLabel(tr("Select graphs to merge (drag or use Up/Down to set panel order):"), this));

    auto *listRow = new QHBoxLayout();
    d_list = new QListWidget(this);
    d_list->setDragDropMode(QAbstractItemView::InternalMove);
    for (int i = 0; i < d_graphs.size(); ++i) {
        MultiLayer *ml = d_graphs.at(i);
        if (!ml)
            continue;
        const QString lbl =
                QString("%1 (%2)").arg(ml->name(), tr("%1 layer(s)").arg(ml->layers()));
        auto *item = new QListWidgetItem(lbl, d_list);
        item->setData(Qt::UserRole, i);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    }
    listRow->addWidget(d_list, 1);

    auto *orderCol = new QVBoxLayout();
    auto *btnUp = new QPushButton(tr("Move Up"), this);
    auto *btnDown = new QPushButton(tr("Move Down"), this);
    auto *btnAll = new QPushButton(tr("Select All"), this);
    auto *btnNone = new QPushButton(tr("Select None"), this);
    orderCol->addWidget(btnUp);
    orderCol->addWidget(btnDown);
    orderCol->addSpacing(12);
    orderCol->addWidget(btnAll);
    orderCol->addWidget(btnNone);
    orderCol->addStretch();
    listRow->addLayout(orderCol);
    mainLayout->addLayout(listRow, 1);

    auto *form = new QFormLayout();
    auto *gridRow = new QHBoxLayout();
    d_rows = new QSpinBox(this);
    d_rows->setRange(1, 20);
    d_cols = new QSpinBox(this);
    d_cols->setRange(1, 20);
    gridRow->addWidget(new QLabel(tr("Rows:"), this));
    gridRow->addWidget(d_rows);
    gridRow->addSpacing(10);
    gridRow->addWidget(new QLabel(tr("Cols:"), this));
    gridRow->addWidget(d_cols);
    gridRow->addStretch();
    form->addRow(tr("Grid layout:"), gridRow);

    d_gap = new QSpinBox(this);
    d_gap->setRange(0, 120);
    d_gap->setValue(18);
    d_gap->setSuffix(QStringLiteral(" px"));
    form->addRow(tr("Panel spacing:"), d_gap);
    mainLayout->addLayout(form);

    d_share_x = new QCheckBox(tr("Share X axis across columns (link scales & hide inner labels)"), this);
    d_share_x->setChecked(false);
    mainLayout->addWidget(d_share_x);

    d_share_y = new QCheckBox(tr("Share Y axis across rows (link scales & hide inner labels)"), this);
    d_share_y->setChecked(false);
    mainLayout->addWidget(d_share_y);

    d_panel_labels = new QCheckBox(tr("Add panel labels (a), (b), (c)..."), this);
    d_panel_labels->setChecked(true);
    mainLayout->addWidget(d_panel_labels);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttons);

    connect(btnUp, &QPushButton::clicked, this, &MergeGraphsDialog::moveUp);
    connect(btnDown, &QPushButton::clicked, this, &MergeGraphsDialog::moveDown);
    connect(btnAll, &QPushButton::clicked, this, &MergeGraphsDialog::selectAll);
    connect(btnNone, &QPushButton::clicked, this, &MergeGraphsDialog::selectNone);
    connect(d_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *) { updateAutoGrid(); });
    connect(d_rows, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { d_user_edited_grid = true; });
    connect(d_cols, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { d_user_edited_grid = true; });
    connect(d_share_x, &QCheckBox::toggled, this, [this](bool on) {
        if (on && d_gap->value() > 12)
            d_gap->setValue(8);
    });
    connect(d_share_y, &QCheckBox::toggled, this, [this](bool on) {
        if (on && d_gap->value() > 12)
            d_gap->setValue(8);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateAutoGrid();
}

QList<MultiLayer *> MergeGraphsDialog::selectedGraphs() const
{
    QList<MultiLayer *> out;
    for (int i = 0; i < d_list->count(); ++i) {
        QListWidgetItem *it = d_list->item(i);
        if (it->checkState() == Qt::Checked) {
            const int idx = it->data(Qt::UserRole).toInt();
            if (idx >= 0 && idx < d_graphs.size() && d_graphs.at(idx))
                out << d_graphs.at(idx);
        }
    }
    return out;
}

int MergeGraphsDialog::rows() const
{
    return d_rows->value();
}

int MergeGraphsDialog::cols() const
{
    return d_cols->value();
}

bool MergeGraphsDialog::shareX() const
{
    return d_share_x->isChecked();
}

bool MergeGraphsDialog::shareY() const
{
    return d_share_y->isChecked();
}

bool MergeGraphsDialog::addPanelLabels() const
{
    return d_panel_labels->isChecked();
}

int MergeGraphsDialog::gap() const
{
    return d_gap->value();
}

void MergeGraphsDialog::moveUp()
{
    const int row = d_list->currentRow();
    if (row <= 0)
        return;
    QListWidgetItem *it = d_list->takeItem(row);
    d_list->insertItem(row - 1, it);
    d_list->setCurrentRow(row - 1);
}

void MergeGraphsDialog::moveDown()
{
    const int row = d_list->currentRow();
    if (row < 0 || row >= d_list->count() - 1)
        return;
    QListWidgetItem *it = d_list->takeItem(row);
    d_list->insertItem(row + 1, it);
    d_list->setCurrentRow(row + 1);
}

void MergeGraphsDialog::selectAll()
{
    for (int i = 0; i < d_list->count(); ++i)
        d_list->item(i)->setCheckState(Qt::Checked);
}

void MergeGraphsDialog::selectNone()
{
    for (int i = 0; i < d_list->count(); ++i)
        d_list->item(i)->setCheckState(Qt::Unchecked);
}

void MergeGraphsDialog::updateAutoGrid()
{
    if (d_user_edited_grid)
        return;
    int totalLayers = 0;
    for (MultiLayer *ml : selectedGraphs())
        totalLayers += qMax(1, ml->layers());
    const int c = qMax(1, int(std::ceil(std::sqrt(double(qMax(1, totalLayers))))));
    const int r = qMax(1, (totalLayers + c - 1) / c);
    d_cols->blockSignals(true);
    d_rows->blockSignals(true);
    d_cols->setValue(c);
    d_rows->setValue(r);
    d_cols->blockSignals(false);
    d_rows->blockSignals(false);
}

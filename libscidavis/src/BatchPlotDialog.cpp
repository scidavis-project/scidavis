/***************************************************************************
    File                 : BatchPlotDialog.cpp
    Project              : SciDAVis
    Description          : Dialog to clone a styled Graph / MultiLayer onto
                           one or more target Tables (Batch Plotting).
 ***************************************************************************/
#include "BatchPlotDialog.h"
#include "MultiLayer.h"
#include "Table.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

BatchPlotDialog::BatchPlotDialog(MultiLayer *source, const QList<Table *> &tables,
                                 Table *sourceTable, QWidget *parent)
    : QDialog(parent), d_tables(tables)
{
    setWindowTitle(tr("Clone Graph with New Data (Batch Plot)"));
    resize(440, 420);

    auto *mainLayout = new QVBoxLayout(this);

    const QString srcName = source ? source->name() : QString();
    const QString tblName = sourceTable ? sourceTable->name() : tr("(none)");
    auto *infoLabel = new QLabel(
            tr("Template graph: <b>%1</b> &nbsp; (source table: <b>%2</b>)").arg(srcName, tblName),
            this);
    infoLabel->setWordWrap(true);
    mainLayout->addWidget(infoLabel);

    d_filter_edit = new QLineEdit(this);
    d_filter_edit->setPlaceholderText(tr("Filter tables..."));
    d_filter_edit->setClearButtonEnabled(true);
    mainLayout->addWidget(d_filter_edit);

    d_table_list = new QListWidget(this);
    d_table_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (int i = 0; i < d_tables.size(); ++i) {
        Table *t = d_tables.at(i);
        if (!t)
            continue;
        QString label = t->name();
        if (t == sourceTable)
            label += tr(" (current source)");
        auto *item = new QListWidgetItem(label, d_table_list);
        item->setData(Qt::UserRole, i);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(t == sourceTable ? Qt::Unchecked : Qt::Checked);
    }
    mainLayout->addWidget(d_table_list, 1);

    auto *selRow = new QHBoxLayout();
    auto *btnAll = new QPushButton(tr("Select All"), this);
    auto *btnNone = new QPushButton(tr("Select None"), this);
    selRow->addWidget(btnAll);
    selRow->addWidget(btnNone);
    selRow->addStretch();
    mainLayout->addLayout(selRow);

    auto *form = new QFormLayout();
    d_match_combo = new QComboBox(this);
    d_match_combo->addItem(tr("By column name (fallback to index)"), true);
    d_match_combo->addItem(tr("By column position (index)"), false);
    form->addRow(tr("Column matching:"), d_match_combo);
    mainLayout->addLayout(form);

    d_autoscale_check = new QCheckBox(tr("Auto-scale axes to fit new data"), this);
    d_autoscale_check->setChecked(true);
    mainLayout->addWidget(d_autoscale_check);

    d_combine_check = new QCheckBox(tr("Combine cloned graphs into one multi-panel window"), this);
    d_combine_check->setChecked(false);
    mainLayout->addWidget(d_combine_check);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttons);

    connect(d_filter_edit, &QLineEdit::textChanged, this, &BatchPlotDialog::filterTables);
    connect(btnAll, &QPushButton::clicked, this, &BatchPlotDialog::selectAllVisible);
    connect(btnNone, &QPushButton::clicked, this, &BatchPlotDialog::selectNoneVisible);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QList<Table *> BatchPlotDialog::selectedTables() const
{
    QList<Table *> out;
    for (int i = 0; i < d_table_list->count(); ++i) {
        QListWidgetItem *item = d_table_list->item(i);
        if (item->checkState() == Qt::Checked && !item->isHidden()) { // hidden by the filter
            const int idx = item->data(Qt::UserRole).toInt();
            if (idx >= 0 && idx < d_tables.size() && d_tables.at(idx))
                out << d_tables.at(idx);
        }
    }
    return out;
}

bool BatchPlotDialog::matchByName() const
{
    return d_match_combo->currentData().toBool();
}

bool BatchPlotDialog::autoScaleAxes() const
{
    return d_autoscale_check->isChecked();
}

bool BatchPlotDialog::combineIntoSingleGraph() const
{
    return d_combine_check->isChecked();
}

void BatchPlotDialog::filterTables(const QString &text)
{
    const QString needle = text.trimmed();
    for (int i = 0; i < d_table_list->count(); ++i) {
        QListWidgetItem *item = d_table_list->item(i);
        const bool match = needle.isEmpty() || item->text().contains(needle, Qt::CaseInsensitive);
        item->setHidden(!match);
    }
}

void BatchPlotDialog::selectAllVisible()
{
    for (int i = 0; i < d_table_list->count(); ++i) {
        QListWidgetItem *item = d_table_list->item(i);
        if (!item->isHidden())
            item->setCheckState(Qt::Checked);
    }
}

void BatchPlotDialog::selectNoneVisible()
{
    for (int i = 0; i < d_table_list->count(); ++i) {
        QListWidgetItem *item = d_table_list->item(i);
        if (!item->isHidden())
            item->setCheckState(Qt::Unchecked);
    }
}

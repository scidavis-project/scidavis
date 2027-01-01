/***************************************************************************
    File                 : TableView.cpp
    Project              : SciDAVis
    Description          : View class for Table
    --------------------------------------------------------------------
    Copyright            : (C) 2007 Tilman Benkert (thzs*gmx.net)
                           (replace * with @ in the email addresses)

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

#include "table/future_Table.h"
#include "table/TableView.h"
#include "table/TableModel.h"
#include "table/TableItemDelegate.h"
#include "table/tablecommands.h"
#include "table/TableDoubleHeaderView.h"

#include "core/column/Column.h"
#include "lib/DateNames.h"
#include "core/AbstractFilter.h"
#include "core/datatypes/SimpleCopyThroughFilter.h"
#include "core/datatypes/Double2StringFilter.h"
#include "core/datatypes/String2DoubleFilter.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "core/datatypes/String2DateTimeFilter.h"
#include "core/datatypes/Double2DateTimeFilter.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QBitArray>
#include <QCheckBox>
#include <QLineEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <cmath>
#include <functional>
#include <QComboBox>
#include <QEvent>
#include <QKeyEvent>
#include <QTimer>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QtDebug>
#include <QHeaderView>
#include <QRect>
#include <QPoint>
#include <QSize>
#include <QFontMetrics>
#include <QFont>
#include <QItemSelectionModel>
#include <QItemSelection>
#include <QShortcut>
#include <QModelIndex>
#include <QGridLayout>
#include <QScrollArea>
#include <QMenu>
#include "ApplicationWindow.h"

namespace {
//! Field over a section of the header: Enter or a click elsewhere keeps the text, Esc drops it.
class HeaderEdit : public QLineEdit
{
public:
    HeaderEdit(const QString &text, QWidget *parent) : QLineEdit(text, parent) { }
    std::function<void(bool keep)> finish;
    void end(bool keep)
    {
        if (d_ended) // hiding takes the focus away once more
            return;
        d_ended = true;
        finish(keep);
    }

protected:
    bool event(QEvent *e) override
    {
        // Esc and Enter belong to the field, not to a shortcut of the window
        if (e->type() == QEvent::ShortcutOverride && isEnd(static_cast<QKeyEvent *>(e)->key())) {
            e->accept();
            return true;
        }
        return QLineEdit::event(e);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (!isEnd(e->key())) {
            QLineEdit::keyPressEvent(e);
            return;
        }
        e->accept(); // the table would go to the next cell
        end(e->key() != Qt::Key_Escape);
    }
    void focusOutEvent(QFocusEvent *e) override
    {
        QLineEdit::focusOutEvent(e);
        if (e->reason() != Qt::PopupFocusReason) // its own context menu
            end(true);
    }

private:
    static bool isEnd(int key)
    {
        return key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter;
    }
    bool d_ended = false;
};
}

#ifndef LEGACY_CODE_0_2_x
TableView::TableView(future::Table *table) : d_table(table)
#else
TableView::TableView(const QString &label, QWidget *parent, const QString name, Qt::WindowFlags f)
    : MyWidget(label, parent, name, f)
#endif
{
#ifndef LEGACY_CODE_0_2_x
    d_model = new TableModel(table);
    init();
#else
    d_model = NULL;
#endif
}

TableView::~TableView()
{
    delete d_model;
}

void TableView::setTable(future::Table *table)
{
    if (nullptr != table) {
        d_table = table;
        d_model = new TableModel(table);
        init();
        d_table->setView(this);
    }
}

void TableView::init()
{
    QWidget *d_main_widget = new QWidget();
    d_main_layout = new QHBoxLayout();
    d_main_widget->setLayout(d_main_layout);
    d_main_layout->setSpacing(0);
    d_main_layout->setContentsMargins(0, 0, 0, 0);

    QWidget *tableContainer = new QWidget(d_main_widget);
    auto *tableContainerLayout = new QVBoxLayout(tableContainer);
    tableContainerLayout->setSpacing(0);
    tableContainerLayout->setContentsMargins(0, 0, 0, 0);
    initFindBar(tableContainer);
    tableContainerLayout->addWidget(d_find_bar);
    initFilterBar(tableContainer);
    tableContainerLayout->addWidget(d_filter_bar);

    d_view_widget = new TableViewWidget(tableContainer);
    auto &settings = ApplicationWindow::getSettings();
    settings.beginGroup("[Table]");
    int defaultRowHeight = settings.value("DefaultRowHeight", 20).toInt();
    settings.endGroup();
    d_view_widget->verticalHeader()->setDefaultSectionSize(defaultRowHeight);
    d_view_widget->setModel(d_model);
    d_view_widget->setAlternatingRowColors(true);
    connect(d_view_widget, SIGNAL(advanceCell()), this, SLOT(advanceCell()));
    connect(d_view_widget, SIGNAL(fillDownRequested()), this, SLOT(fillSelectionDown()));
    connect(d_view_widget, &TableViewWidget::findRequested, this, &TableView::showFindBar);
    connect(d_view_widget, &TableViewWidget::filterRequested, this, &TableView::showFilterBar);
    connect(d_view_widget, &TableViewWidget::findNextRequested, this, [this](bool forward) {
        if (d_find_edit && !d_find_edit->text().isEmpty()) {
            int count = 0, idx = 0;
            const bool ok = findInTable(d_find_edit->text(), forward, d_find_case->isChecked(),
                                        d_find_regex->isChecked(), d_find_numeric->isChecked(),
                                        d_find_sel_only->isChecked(), &count, &idx);
            setFindStatus(ok ? tr("%1 of %2").arg(idx).arg(count) : tr("No matches"));
        } else {
            showFindBar(false);
        }
    });
    tableContainerLayout->addWidget(d_view_widget, 1);
    d_main_layout->addWidget(tableContainer);

    d_horizontal_header = new TableDoubleHeaderView();
    d_horizontal_header->setSectionsClickable(true);
    d_horizontal_header->setHighlightSections(true);
    d_view_widget->setHorizontalHeader(d_horizontal_header);

    d_hide_button = new QToolButton();
    d_hide_button->setArrowType(Qt::RightArrow);
    d_hide_button->setSizePolicy(QSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding));
    d_hide_button->setCheckable(false);
    d_main_layout->addWidget(d_hide_button);
    connect(d_hide_button, SIGNAL(pressed()), this, SLOT(toggleControlTabBar()));
    d_control_tabs = new QWidget();
    ui.setupUi(d_control_tabs);
    // the formula is plain text: no pasted rich text (white background of a copied cell) in it
    ui.formula_box->setAcceptRichText(false);
    ui.formula_box->setPalette(QPalette());
    {
        // the .ui hard-codes a light-grey background for this box, which was the brightest thing on
        // the dark theme: use the colours of the theme
        ui.type_info->setPalette(QPalette());
    }
    d_main_layout->addWidget(d_control_tabs);

    d_delegate = new TableItemDelegate(d_view_widget);
    d_view_widget->setItemDelegate(d_delegate);

    d_view_widget->setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding));
    d_main_layout->setStretchFactor(tableContainer, 1);

    setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding));

    d_view_widget->setFocusPolicy(Qt::StrongFocus);
    tableContainer->setFocusPolicy(Qt::StrongFocus);
    tableContainer->setFocusProxy(d_view_widget);
    d_main_widget->setFocusProxy(d_view_widget);
    setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(d_view_widget);
    d_view_widget->setFocus();
    d_view_widget->setCornerButtonEnabled(true);

    d_view_widget->setSelectionMode(QAbstractItemView::ExtendedSelection);

    QHeaderView *v_header = d_view_widget->verticalHeader();
    v_header->setSectionResizeMode(QHeaderView::Interactive);
    v_header->setSectionsMovable(false);
    d_horizontal_header->setSectionResizeMode(QHeaderView::Interactive);
    d_horizontal_header->setSectionsMovable(false); // moved only with Alt held down (see eventFilter)
    connect(d_horizontal_header, SIGNAL(sectionMoved(int, int, int)), this,
            SLOT(handleHorizontalSectionMoved(int, int, int)));
    connect(d_horizontal_header, SIGNAL(sectionDoubleClicked(int)), this,
            SLOT(handleHorizontalHeaderDoubleClicked(int)));
    connect(d_horizontal_header, SIGNAL(sectionHandleDoubleClicked(int)), this,
            SLOT(fitColumns(int)));

    d_horizontal_header->setDefaultSectionSize(future::Table::defaultColumnWidth());

    v_header->installEventFilter(this);
    d_horizontal_header->installEventFilter(this);
    d_horizontal_header->viewport()->installEventFilter(this);
    d_view_widget->installEventFilter(this);

    connect(d_model, SIGNAL(headerDataChanged(Qt::Orientation, int, int)), d_view_widget,
            SLOT(updateHeaderGeometry(Qt::Orientation, int, int)));
    connect(d_model, SIGNAL(headerDataChanged(Qt::Orientation, int, int)), this,
            SLOT(handleHeaderDataChanged(Qt::Orientation, int, int)));
    connect(d_table, SIGNAL(aspectDescriptionChanged(const AbstractAspect *)), this,
            SLOT(handleAspectDescriptionChanged(const AbstractAspect *)));
    connect(d_table, SIGNAL(aspectAdded(const AbstractAspect *)), this,
            SLOT(handleAspectAdded(const AbstractAspect *)));
    connect(d_table, SIGNAL(aspectAboutToBeRemoved(const AbstractAspect *, int)), this,
            SLOT(handleAspectAboutToBeRemoved(const AbstractAspect *, int)));

    this->setWidget(d_main_widget);
    rereadSectionSizes();
    if (d_table && d_table->frozenColumns() > 0)
        setFrozenColumns(d_table->frozenColumns());

    // keyboard shortcuts
    QShortcut *sel_all =
            new QShortcut(QKeySequence(tr("Ctrl+A", "Table: select all")), d_view_widget);
    connect(sel_all, SIGNAL(activated()), d_view_widget, SLOT(selectAll()));

    connect(ui.type_box, SIGNAL(currentIndexChanged(int)), this, SLOT(updateFormatBox()));
    connect(ui.format_box, SIGNAL(currentIndexChanged(int)), this, SLOT(updateTypeInfo()));
    connect(ui.formatLineEdit, SIGNAL(textEdited(const QString)), this,
            SLOT(handleFormatLineEditChange()));
    connect(ui.digits_box, SIGNAL(valueChanged(int)), this, SLOT(updateTypeInfo()));
    connect(ui.previous_column_button, SIGNAL(clicked()), this, SLOT(goToPreviousColumn()));
    connect(ui.next_column_button, SIGNAL(clicked()), this, SLOT(goToNextColumn()));
    retranslateStrings();

    QItemSelectionModel *sel_model = d_view_widget->selectionModel();

    connect(sel_model, SIGNAL(currentColumnChanged(const QModelIndex &, const QModelIndex &)), this,
            SLOT(currentColumnChanged(const QModelIndex &, const QModelIndex &)));
    connect(sel_model, SIGNAL(selectionChanged(const QItemSelection &, const QItemSelection &)),
            this, SLOT(selectionChanged(const QItemSelection &, const QItemSelection &)));
    connect(ui.button_set_description, SIGNAL(clicked()), this, SLOT(applyDescription()));
    connect(ui.name_edit, SIGNAL(returnPressed()), this, SLOT(applyDescription()));
    connect(ui.unit_edit, SIGNAL(returnPressed()), this, SLOT(applyDescription()));
    connect(ui.name_edit, &QLineEdit::textChanged, this, [this]() {
        if (!d_updating_tabs) {
            d_name_dirty = true;
            updateDescriptionControls();
        }
    });
    connect(ui.unit_edit, &QLineEdit::textChanged, this, [this]() {
        if (!d_updating_tabs) {
            d_unit_dirty = true;
            updateDescriptionControls();
        }
    });
    connect(ui.role_box, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (!d_updating_tabs && idx >= 0) {
                    d_role_dirty = true;
                    updateDescriptionControls();
                }
            });
    connect(ui.comment_box, &QTextEdit::textChanged, this, [this]() {
        if (!d_updating_tabs) {
            d_comment_dirty = true;
            updateDescriptionControls();
        }
    });
    connect(ui.button_set_type, SIGNAL(pressed()), this, SLOT(applyType()));

    QFont colLabelFont = ui.column_label->font();
    colLabelFont.setBold(true);
    ui.column_label->setFont(colLabelFont);
    updateDescriptionControls();
}

void TableView::rereadSectionSizes()
{
    disconnect(d_horizontal_header, SIGNAL(sectionResized(int, int, int)), this,
               SLOT(handleHorizontalSectionResized(int, int, int)));

    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++) {
            d_horizontal_header->resizeSection(i, d_table->columnWidth(i));
            if (d_frozen_view)
                d_frozen_view->setColumnWidth(i, d_table->columnWidth(i));
        }
    }
    updateFrozenTableGeometry();

    connect(d_horizontal_header, SIGNAL(sectionResized(int, int, int)), this,
            SLOT(handleHorizontalSectionResized(int, int, int)));
}

void TableView::setColumnWidth(int col, int width)
{
    d_horizontal_header->resizeSection(col, width);
    if (d_frozen_view) {
        d_frozen_view->setColumnWidth(col, width);
        updateFrozenTableGeometry();
    }
}

int TableView::columnWidth(int col) const
{
    return d_horizontal_header->sectionSize(col);
}

void TableView::handleHorizontalSectionResized(int logicalIndex, int, int newSize)
{
    static bool inside = false;
    if (d_table) {
        d_table->setColumnWidth(logicalIndex, newSize);
        if (inside)
            return;
        inside = true;

        int cols = d_table->columnCount();
        if (isColumnSelected(logicalIndex, true)) // the selected ones together, another one alone
            for (int i = 0; i < cols; i++)
                if (isColumnSelected(i, true))
                    d_horizontal_header->resizeSection(i, newSize);
    }

    if (d_frozen_view && logicalIndex < d_frozen_columns) {
        d_frozen_view->setColumnWidth(logicalIndex, newSize);
        updateFrozenTableGeometry();
    }

    inside = false;
}

void TableView::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateStrings();
        d_view_widget->viewport()->update(); // names of months and days
        if (d_frozen_view)
            d_frozen_view->viewport()->update();
    }
    MyWidget::changeEvent(event);
}

void TableView::retranslateStrings()
{
    d_hide_button->setToolTip(tr("Show/hide control tabs"));
    ui.retranslateUi(d_control_tabs);

    const bool prev_updating = d_updating_tabs;
    d_updating_tabs = true;
    const int role = ui.role_box->currentIndex();
    ui.role_box->clear();
    for (auto pd : { SciDAVis::X, SciDAVis::Y, SciDAVis::Z, SciDAVis::xErr, SciDAVis::yErr,
                     SciDAVis::noDesignation })
        ui.role_box->addItem(future::Table::roleText(pd), int(pd));
    ui.role_box->setCurrentIndex(role);
    d_updating_tabs = prev_updating;

    // prevent losing current selection on retranslate
    auto index = ui.type_box->currentIndex();
    if (-1 == index)
        index = 0;
    ui.type_box->clear();
    ui.type_box->addItem(tr("Numeric"), QVariant(int(SciDAVis::ColumnMode::Numeric)));
    ui.type_box->addItem(tr("Text"), QVariant(int(SciDAVis::ColumnMode::Text)));
    ui.type_box->addItem(tr("Month names"), QVariant(int(SciDAVis::ColumnMode::Month)));
    ui.type_box->addItem(tr("Day names"), QVariant(int(SciDAVis::ColumnMode::Day)));
    ui.type_box->addItem(tr("Date and time"), QVariant(int(SciDAVis::ColumnMode::DateTime)));
    ui.type_box->setCurrentIndex(index);

    // prevent losing current selection on retranslate
    index = ui.date_time_interval->currentIndex();
    if (-1 == index)
        index = 0;
    ui.date_time_interval->clear();
    ui.date_time_interval->addItem(tr("years"), int(NumericDateTimeBaseFilter::UnitInterval::Year));
    ui.date_time_interval->addItem(tr("months"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Month));
    ui.date_time_interval->addItem(tr("days"), int(NumericDateTimeBaseFilter::UnitInterval::Day));
    ui.date_time_interval->addItem(tr("hours"), int(NumericDateTimeBaseFilter::UnitInterval::Hour));
    ui.date_time_interval->addItem(tr("minutes"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Minute));
    ui.date_time_interval->addItem(tr("seconds"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Second));
    ui.date_time_interval->addItem(tr("milliseconds"),
                                   int(NumericDateTimeBaseFilter::UnitInterval::Millisecond));
    ui.date_time_interval->setCurrentIndex(index);

    // TODO: implement formula stuff
    // ui.formula_info->document()->setPlainText("not implemented yet");
    if (d_table && !d_tabs_columns.isEmpty() && !hasPendingDescriptionChanges())
        setColumnsForControlTabs(descriptionTargetColumns());
    else
        updateDescriptionControls();
}

void TableView::advanceCell()
{
    if (d_table) {
        QModelIndex idx = d_view_widget->currentIndex();
        if (idx.row() + 1 >= d_table->rowCount()) {
            int new_size = d_table->rowCount() + 1;
            d_table->setRowCount(new_size);
        }
        d_view_widget->setCurrentIndex(idx.sibling(idx.row() + 1, idx.column()));
    }
}

void TableView::goToCell(int row, int col)
{
    QModelIndex index = d_model->index(row, col);
    d_view_widget->scrollTo(index);
    d_view_widget->setCurrentIndex(index);
}

void TableView::selectAll()
{
    d_view_widget->selectAll();
}

void TableView::deselectAll()
{
    d_view_widget->clearSelection();
}

void TableView::toggleControlTabBar()
{
    d_control_tabs->setVisible(!d_control_tabs->isVisible());
    if (d_control_tabs->isVisible())
        d_hide_button->setArrowType(Qt::RightArrow);
    else
        d_hide_button->setArrowType(Qt::LeftArrow);
}

void TableView::handleHorizontalSectionMoved(int, int from, int to)
{
    static bool inside = false;
    if (inside)
        return;

    inside = true;
    d_view_widget->horizontalHeader()->moveSection(to, from);
    inside = false;
    if (d_table)
        d_table->moveColumn(from, to);
}

void TableView::handleHorizontalHeaderDoubleClicked(int index)
{
    editInHeader(index, int(d_horizontal_header->lineAt(d_header_click_y)));
}

void TableView::editInHeader(int col, int line_number)
{
    if (!d_table || col < 0 || col >= d_table->columnCount())
        return;
    using Line = TableDoubleHeaderView::Line;
    const Line line = Line(line_number);
    if (line == Line::Sparkline)
        return;
    const QPointer<Column> column = d_table->column(col);
    if (line == Line::Comment && column->comment().contains('\n')) { // does not fit into one line
        setColumnForControlTabs(col);
        showControlDescriptionTab();
        return;
    }

    auto *edit = new HeaderEdit(line == Line::Comment ? column->comment()
                                        : line == Line::Unit ? column->unit()
                                                             : column->name(),
                                d_horizontal_header->viewport());
    d_header_edit = edit;
    edit->setObjectName("headerEdit");
    edit->setFrame(false);
    edit->setFont(d_horizontal_header->font());
    const QPointer<TableView> self = this; // the focus is also lost while the window is deleted
    edit->finish = [self, edit, column, line](bool keep) {
        const QString text = edit->text();
        const bool had_focus = edit->hasFocus();
        // Move focus away BEFORE hiding the focused line edit: hiding a focused child of
        // QAbstractItemView makes Qt call focusNextPrevChild(true), which jumps to the next cell
        // (or next row, column 0 on the last column).
        if (self && had_focus)
            self->d_view_widget->setFocus();
        edit->hide();
        edit->deleteLater();
        if (!self)
            return;
        const int col_idx =
                (column && self->d_table) ? self->d_table->columnIndex(column) : -1;
        if (keep && col_idx >= 0) {
            Description d = descriptionOf(column);
            (line == Line::Name ? d.name : line == Line::Unit ? d.unit : d.comment) = text;
            self->describeColumn(column, d);
        }
        if (had_focus && col_idx >= 0 && self->d_table && self->d_table->rowCount() > 0) {
            const QModelIndex first_cell = self->d_model->index(0, col_idx);
            self->d_view_widget->selectionModel()->setCurrentIndex(
                    first_cell,
                    QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Current);
        }
    };
    // the field follows its column when the table is scrolled or a column gets another width
    auto place = [this, edit, column, line]() {
        const int c = column && d_table ? d_table->columnIndex(column) : -1;
        if (c < 0)
            return;
        const QRect r = d_horizontal_header->lineRect(line);
        edit->setGeometry(d_horizontal_header->sectionViewportPosition(c), r.top(),
                          qMax(60, d_horizontal_header->sectionSize(c)), r.height());
    };
    connect(d_horizontal_header, &QHeaderView::sectionResized, edit, place);
    connect(d_horizontal_header, &QHeaderView::geometriesChanged, edit, place, Qt::QueuedConnection);
    connect(d_view_widget->horizontalScrollBar(), &QScrollBar::valueChanged, edit, place);
    place();
    edit->selectAll();
    edit->show();
    edit->setFocus();
}

void TableView::fitColumns(int index)
{
    if (!d_table)
        return;
    QList<int> cols { index };
    if (isColumnSelected(index, true)) // the selected ones together, each with its own width
        for (int i = 0; i < d_table->columnCount(); i++)
            if (i != index && isColumnSelected(i, true))
                cols << i;
    disconnect(d_horizontal_header, SIGNAL(sectionResized(int, int, int)), this,
               SLOT(handleHorizontalSectionResized(int, int, int)));
    for (int i : cols) {
        d_view_widget->resizeColumnToContents(i);
        d_table->setColumnWidth(i, d_horizontal_header->sectionSize(i));
    }
    connect(d_horizontal_header, SIGNAL(sectionResized(int, int, int)), this,
            SLOT(handleHorizontalSectionResized(int, int, int)));
}

bool TableView::areCommentsShown() const
{
    return d_horizontal_header->areCommentsShown();
}

void TableView::toggleComments()
{
    showComments(!areCommentsShown());
    emit commentsToggled(areCommentsShown());
}

void TableView::showComments(bool on)
{
    d_horizontal_header->showComments(on);
    if (d_frozen_header)
        d_frozen_header->showComments(on);
    updateFrozenTableGeometry();
    update();
}

bool TableView::areSparklinesShown() const
{
    return d_horizontal_header->areSparklinesShown();
}

void TableView::toggleSparklines()
{
    showSparklines(!areSparklinesShown());
}

void TableView::showSparklines(bool on)
{
    d_horizontal_header->showSparklines(on);
    if (d_frozen_header)
        d_frozen_header->showSparklines(on);
    updateFrozenTableGeometry();
    update();
}

static bool sameColumnList(const QList<QPointer<Column>> &a, const QList<Column *> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); i++)
        if (a.at(i).data() != b.at(i))
            return false;
    return true;
}

QList<Column *> TableView::descriptionTargetColumns() const
{
    QList<Column *> cols;
    if (!d_table)
        return cols;
    if (QItemSelectionModel *sel_model = d_view_widget->selectionModel()) {
        const int n = d_table->columnCount();
        for (int i = 0; i < n; i++)
            if (sel_model->columnIntersectsSelection(i, QModelIndex()))
                cols << d_table->column(i);
        if (cols.isEmpty()) {
            const int cur = sel_model->currentIndex().column();
            if (cur >= 0 && cur < n)
                cols << d_table->column(cur);
        }
    }
    if (cols.isEmpty() && d_table->currentColumn())
        cols << d_table->currentColumn();
    return cols;
}

void TableView::currentColumnChanged(const QModelIndex &current, const QModelIndex &previous)
{
    Q_UNUSED(previous);
    int col = current.column();
    if (col < 0 || (d_table && col >= d_table->columnCount()))
        return;
    const QList<Column *> targets = descriptionTargetColumns();
    if (!sameColumnList(d_tabs_columns, targets)) {
        keepTypedDescription();
        setColumnsForControlTabs(targets);
    }
    d_table->setCurrentColumn(col);
}

void TableView::setColumnForControlTabs(int col)
{
    if (!d_table || col < 0 || col >= d_table->columnCount())
        return;
    setColumnsForControlTabs({ d_table->column(col) });
}

void TableView::setColumnsForControlTabs(const QList<Column *> &cols)
{
    if (!d_table || cols.isEmpty())
        return;

    d_tabs_columns.clear();
    for (Column *c : cols)
        if (c && d_table->columnIndex(c) >= 0)
            d_tabs_columns << c;
    if (d_tabs_columns.isEmpty())
        return;

    const bool prev_updating = d_updating_tabs;
    d_updating_tabs = true;

    Column *first = d_tabs_columns.first();
    const bool multi = d_tabs_columns.size() > 1;

    if (!multi) {
        ui.name_edit->setEnabled(true);
        ui.name_edit->setPlaceholderText(QString());
        ui.name_edit->setText(first->name());
        ui.name_edit->setModified(false);

        ui.unit_edit->setPlaceholderText(QString());
        ui.unit_edit->setText(first->unit());
        ui.unit_edit->setModified(false);

        ui.role_box->setPlaceholderText(QString());
        ui.role_box->setCurrentIndex(ui.role_box->findData(int(first->plotDesignation())));

        ui.comment_box->setPlaceholderText(QString());
        ui.comment_box->document()->setPlainText(first->comment());
        ui.comment_box->document()->setModified(false);
    } else {
        ui.name_edit->setEnabled(false);
        ui.name_edit->clear();
        ui.name_edit->setPlaceholderText(tr("(multiple columns)"));
        ui.name_edit->setModified(false);

        bool same_unit = true, same_role = true, same_comment = true;
        for (int i = 1; i < d_tabs_columns.size(); i++) {
            const Column *c = d_tabs_columns.at(i);
            if (c->unit() != first->unit())
                same_unit = false;
            if (c->plotDesignation() != first->plotDesignation())
                same_role = false;
            if (c->comment() != first->comment())
                same_comment = false;
        }

        ui.unit_edit->setPlaceholderText(same_unit ? QString() : tr("(varies)"));
        ui.unit_edit->setText(same_unit ? first->unit() : QString());
        ui.unit_edit->setModified(false);

        ui.role_box->setPlaceholderText(same_role ? QString() : tr("(varies)"));
        ui.role_box->setCurrentIndex(
                same_role ? ui.role_box->findData(int(first->plotDesignation())) : -1);

        ui.comment_box->setPlaceholderText(same_comment ? QString() : tr("(varies)"));
        ui.comment_box->document()->setPlainText(same_comment ? first->comment() : QString());
        ui.comment_box->document()->setModified(false);
    }

    d_name_dirty = false;
    d_unit_dirty = false;
    d_role_dirty = false;
    d_comment_dirty = false;

    Column *col_ptr = first;
    if (QItemSelectionModel *sel_model = d_view_widget->selectionModel()) {
        const int cur = sel_model->currentIndex().column();
        if (cur >= 0 && cur < d_table->columnCount()) {
            Column *cur_col = d_table->column(cur);
            if (d_tabs_columns.contains(cur_col))
                col_ptr = cur_col;
        }
    }

    ui.type_box->setCurrentIndex(ui.type_box->findData((int)col_ptr->columnMode()));
    switch (col_ptr->columnMode()) {
    case SciDAVis::ColumnMode::Numeric: {
        Double2StringFilter *filter = static_cast<Double2StringFilter *>(col_ptr->outputFilter());
        ui.format_box->setCurrentIndex(ui.format_box->findData(filter->numericFormat()));
        ui.digits_box->setValue(filter->numDigits());
        ui.date_time_interval->setVisible(false);
        ui.date_time_interval_label->setVisible(false);
        ui.date_time_0->setVisible(false);
        ui.date_time_0_label->setVisible(false);
        break;
    }
    case SciDAVis::ColumnMode::Month:
    case SciDAVis::ColumnMode::Day:
    case SciDAVis::ColumnMode::DateTime: {
        DateTime2StringFilter *filter =
                static_cast<DateTime2StringFilter *>(col_ptr->outputFilter());
        ui.formatLineEdit->setText(filter->format());
        ui.format_box->setCurrentIndex(ui.format_box->findData(filter->format()));
        auto num_filter = col_ptr->numericDateTimeBaseFilter();
        ui.date_time_0->setDateTime(num_filter->getBaseDateTime());
        auto unit = static_cast<int>(num_filter->getUnitInterval());
        ui.date_time_interval->setCurrentIndex(ui.date_time_interval->findData(unit));
        break;
    }
    default:
        ui.date_time_interval->setVisible(false);
        ui.date_time_interval_label->setVisible(false);
        ui.date_time_0->setVisible(false);
        ui.date_time_0_label->setVisible(false);
        break;
    }
    ui.formula_box->setPlainText(col_ptr->formula(0));
    ui.auto_recalc_checkbox->setChecked(col_ptr->autoRecalculate());

    d_updating_tabs = prev_updating;
    updateDescriptionControls();
}

void TableView::handleAspectDescriptionChanged(const AbstractAspect *aspect)
{
    if (d_table) {
        const Column *col = qobject_cast<const Column *>(aspect);
        if (!col || col->parentAspect() != static_cast<AbstractAspect *>(d_table))
            return;
        ui.add_reference_combobox->setItemText(d_table->columnIndex(col),
                                               "col(\"" + col->name() + "\")");
    }
}

void TableView::handleAspectAdded(const AbstractAspect *aspect)
{
    if (d_table) {
        const Column *col = qobject_cast<const Column *>(aspect);
        if (!col || col->parentAspect() != static_cast<AbstractAspect *>(d_table))
            return;
        ui.add_reference_combobox->insertItem(d_table->indexOfChild(aspect),
                                              "col(\"" + col->name() + "\")");
    }
}

void TableView::handleAspectAboutToBeRemoved(const AbstractAspect *parent, int index)
{
    if (parent != d_table)
        return;
    ui.add_reference_combobox->removeItem(index);
}

void TableView::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    Q_UNUSED(selected);
    Q_UNUSED(deselected);
    const QList<Column *> targets = descriptionTargetColumns();
    if (!sameColumnList(d_tabs_columns, targets)) {
        keepTypedDescription();
        setColumnsForControlTabs(targets);
    }
}

void TableView::updateFormatBox()
{
    int type_index = ui.type_box->currentIndex();
    if (type_index < 0)
        return; // should never happen
    ui.format_box->clear();
    ui.digits_box->setEnabled(false);
    ui.formatLineEdit->setEnabled(false);
    ui.date_time_interval->setEnabled(false);
    ui.date_time_0->setEnabled(false);
    const auto mode = static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt());
    switch (mode) {
    case SciDAVis::ColumnMode::Numeric:
        ui.digits_box->setEnabled(true);
        ui.format_box->addItem(tr("Decimal"), QVariant('f'));
        ui.format_box->addItem(tr("Scientific (e)"), QVariant('e'));
        ui.format_box->addItem(tr("Scientific (E)"), QVariant('E'));
        ui.format_box->addItem(tr("Automatic (e)"), QVariant('g'));
        ui.format_box->addItem(tr("Automatic (E)"), QVariant('G'));
        break;
    case SciDAVis::ColumnMode::Text:
        ui.format_box->addItem(tr("Text"), QVariant());
        break;
    case SciDAVis::ColumnMode::Month:
        ui.format_box->addItem(tr("Number without leading zero"), QVariant("M"));
        ui.format_box->addItem(tr("Number with leading zero"), QVariant("MM"));
        ui.format_box->addItem(tr("Abbreviated month name"), QVariant("MMM"));
        ui.format_box->addItem(tr("Full month name"), QVariant("MMMM"));
        break;
    case SciDAVis::ColumnMode::Day:
        ui.format_box->addItem(tr("Number without leading zero"), QVariant("d"));
        ui.format_box->addItem(tr("Number with leading zero"), QVariant("dd"));
        ui.format_box->addItem(tr("Abbreviated day name"), QVariant("ddd"));
        ui.format_box->addItem(tr("Full day name"), QVariant("dddd"));
        break;
    case SciDAVis::ColumnMode::DateTime: {
        // TODO: allow adding of the combo box entries here
        const char *date_strings[] = {
            "yyyy-MM-dd", "yyyy/MM/dd", "dd/MM/yyyy", "dd/MM/yy", "dd.MM.yyyy",
            "dd.MM.yy",   "MM/yyyy",    "dd.MM.",     "yyyyMMdd", 0
        };

        const char *time_strings[] = {
            "hh",           "hh ap",        "hh:mm",     "hh:mm ap", "hh:mm:ss",
            "hh:mm:ss.zzz", "hh:mm:ss:zzz", "mm:ss.zzz", "hhmmss",   0
        };
        int j, i;
        for (i = 0; date_strings[i] != 0; i++)
            ui.format_box->addItem(QString(date_strings[i]), QVariant(date_strings[i]));
        for (j = 0; time_strings[j] != 0; j++)
            ui.format_box->addItem(QString(time_strings[j]), QVariant(time_strings[j]));
        for (i = 0; date_strings[i] != 0; i++)
            for (j = 0; time_strings[j] != 0; j++)
                ui.format_box->addItem(
                        QString("%1 %2").arg(date_strings[i]).arg(time_strings[j]),
                        QVariant(QString(date_strings[i]) + " " + QString(time_strings[j])));
        ui.formatLineEdit->setEnabled(true);
        ui.date_time_interval->setEnabled(true);
        ui.date_time_0->setEnabled(true);
        break;
    }
    default:
        ui.format_box->addItem(QString()); // just for savety to have at least one item in any case
    }
    // "Month names" and "Day names" are names and not numbers, as in a column that has just got this type
    const bool names = mode == SciDAVis::ColumnMode::Month || mode == SciDAVis::ColumnMode::Day;
    ui.format_box->setCurrentIndex(names ? ui.format_box->count() - 1 : 0);
    ui.digits_box->setVisible(ui.digits_box->isEnabled());
    ui.digits_label->setVisible(ui.digits_box->isEnabled());
    ui.formatLineEdit->setVisible(ui.formatLineEdit->isEnabled());
    ui.format_label2->setVisible(ui.formatLineEdit->isEnabled());
    if (ui.format_label2->isVisible())
        ui.format_label->setText(tr("Predefined:"));
    else
        ui.format_label->setText(tr("Format:"));
    ui.date_time_interval->setVisible(ui.date_time_interval->isEnabled());
    ui.date_time_interval_label->setVisible(ui.date_time_interval->isEnabled());
    ui.date_time_0->setVisible(ui.date_time_0->isEnabled());
    ui.date_time_0_label->setVisible(ui.date_time_0->isEnabled());
}

void TableView::updateTypeInfo()
{
    int format_index = ui.format_box->currentIndex();
    int type_index = ui.type_box->currentIndex();

    QString str = tr("Selected column type:\n");
    if (format_index >= 0 && type_index >= 0) {
        SciDAVis::ColumnMode type = static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt());
        switch (type) {
        case SciDAVis::ColumnMode::Numeric:
            str += tr("Double precision\nfloating point values\n");
            ui.digits_box->setEnabled(true);
            break;
        case SciDAVis::ColumnMode::Text:
            str += tr("Text\n");
            break;
        case SciDAVis::ColumnMode::Month:
            str += tr("Month names\n");
            break;
        case SciDAVis::ColumnMode::Day:
            str += tr("Days of the week\n");
            break;
        case SciDAVis::ColumnMode::DateTime:
            str += tr("Dates and/or times\n");
            ui.formatLineEdit->setEnabled(true);
            break;
        }
        str += tr("Example: ");
        switch (type) {
        case SciDAVis::ColumnMode::Numeric:
            str += QString::number(123.1234567890123456,
                                   ui.format_box->itemData(format_index).toChar().toLatin1(),
                                   ui.digits_box->value());
            break;
        case SciDAVis::ColumnMode::Text:
            str += tr("Hello world!\n");
            break;
        case SciDAVis::ColumnMode::Month:
        case SciDAVis::ColumnMode::Day: // a Monday, the first day of the month and of the week
            str += DateNames::toString(QDate(1900, 1, 1),
                                       ui.format_box->itemData(format_index).toString());
            break;
        case SciDAVis::ColumnMode::DateTime:
            ui.formatLineEdit->setText(ui.format_box->itemData(format_index).toString());
            ui.date_time_0->setDisplayFormat(ui.format_box->itemData(format_index).toString());
            str += DateNames::toString(QDateTime(QDate(1900, 1, 1), QTime(23, 59, 59, 999)),
                                       ui.formatLineEdit->text());
            break;
        }
    } else if (format_index == -1 && type_index >= 0
               && static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt())
                       == SciDAVis::ColumnMode::DateTime) {
        str += tr("Dates and/or times\n");
        ui.formatLineEdit->setEnabled(true);
        str += tr("Example: ");
        str += DateNames::toString(QDateTime(QDate(1900, 1, 1), QTime(23, 59, 59, 999)),
                                   ui.formatLineEdit->text());
    }

    ui.type_info->setText(str);
    ui.digits_box->setVisible(ui.digits_box->isEnabled());
    ui.digits_label->setVisible(ui.digits_box->isEnabled());
    ui.formatLineEdit->setVisible(ui.formatLineEdit->isEnabled());
    ui.format_label2->setVisible(ui.formatLineEdit->isEnabled());
    if (ui.format_label2->isVisible())
        ui.format_label->setText(tr("Predefined:"));
    else
        ui.format_label->setText(tr("Format:"));
}

void TableView::handleFormatLineEditChange()
{
    int type_index = ui.type_box->currentIndex();

    if (type_index >= 0) {
        SciDAVis::ColumnMode type = static_cast<SciDAVis::ColumnMode>(ui.type_box->itemData(type_index).toInt());
        if (type == SciDAVis::ColumnMode::DateTime) {
            QString str = tr("Selected column type:\n");
            str += tr("Dates and/or times\n");
            str += tr("Example: ");
            str += DateNames::toString(QDateTime(QDate(1900, 1, 1), QTime(23, 59, 59, 999)),
                                       ui.formatLineEdit->text());
            ui.type_info->setText(str);
            ui.date_time_0->setDisplayFormat(ui.formatLineEdit->text());
        }
    }
}

void TableView::showControlDescriptionTab()
{
    d_control_tabs->setVisible(true);
    d_hide_button->setArrowType(Qt::RightArrow);
    ui.tab_widget->setCurrentIndex(0);
    ui.tab_widget->setFocus();
}

void TableView::showControlTypeTab()
{
    d_control_tabs->setVisible(true);
    d_hide_button->setArrowType(Qt::RightArrow);
    ui.tab_widget->setCurrentIndex(1);
    ui.tab_widget->setFocus();
}

void TableView::showControlFormulaTab()
{
    d_control_tabs->setVisible(true);
    d_hide_button->setArrowType(Qt::RightArrow);
    ui.tab_widget->setCurrentIndex(2);
    ui.tab_widget->setFocus();
}

bool TableView::hasPendingDescriptionChanges() const
{
    if (!d_table)
        return false;
    QList<Column *> live;
    for (const QPointer<Column> &p : d_tabs_columns)
        if (p && d_table->columnIndex(p) >= 0)
            live << p;
    if (live.isEmpty())
        return false;

    const bool multi = live.size() > 1;
    if (!multi && d_name_dirty) {
        const QString n = ui.name_edit->text();
        if (!n.trimmed().isEmpty() && n != live.first()->name())
            return true;
    }
    if (d_unit_dirty) {
        const QString u = ui.unit_edit->text().simplified();
        for (Column *c : live)
            if (c->unit() != u)
                return true;
    }
    if (d_role_dirty && ui.role_box->currentIndex() >= 0) {
        const auto r = SciDAVis::PlotDesignation(ui.role_box->currentData().toInt());
        for (Column *c : live)
            if (c->plotDesignation() != r)
                return true;
    }
    if (d_comment_dirty) {
        const QString cm = ui.comment_box->document()->toPlainText();
        for (Column *c : live)
            if (c->comment() != cm)
                return true;
    }
    return false;
}

void TableView::updateDescriptionControls()
{
    QList<Column *> live;
    if (d_table) {
        for (const QPointer<Column> &p : d_tabs_columns)
            if (p && d_table->columnIndex(p) >= 0)
                live << p;
    }
    if (live.size() > 1) {
        ui.column_label->setText(tr("%1 columns selected").arg(live.size()));
    } else if (live.size() == 1) {
        const int idx = d_table->columnIndex(live.first());
        ui.column_label->setText(tr("Column %1").arg(idx + 1));
    } else {
        ui.column_label->clear();
    }
    ui.button_set_description->setEnabled(hasPendingDescriptionChanges());
}

void TableView::applyDescription()
{
    if (!d_table)
        return;
    QList<Column *> cols = descriptionTargetColumns();
    if (cols.isEmpty())
        return;
    const DescriptionPatch patch = takeDescriptionPatch();
    describeColumns(cols, patch);
    if (!hasPendingDescriptionChanges())
        setColumnsForControlTabs(descriptionTargetColumns());
}

TableView::Description TableView::descriptionOf(const Column *col)
{
    return { col->name(), col->unit(), col->comment(), col->plotDesignation() };
}

TableView::DescriptionPatch TableView::takeDescriptionPatch()
{
    DescriptionPatch p;
    const bool multi = d_tabs_columns.size() > 1;
    if (!multi && d_name_dirty) {
        p.has_name = true;
        p.name = ui.name_edit->text();
    }
    if (d_unit_dirty) {
        p.has_unit = true;
        p.unit = ui.unit_edit->text().simplified();
    }
    if (d_role_dirty && ui.role_box->currentIndex() >= 0) {
        p.has_role = true;
        p.role = SciDAVis::PlotDesignation(ui.role_box->currentData().toInt());
    }
    if (d_comment_dirty) {
        p.has_comment = true;
        p.comment = ui.comment_box->document()->toPlainText();
    }
    ui.name_edit->setModified(false);
    ui.unit_edit->setModified(false);
    ui.comment_box->document()->setModified(false);
    d_name_dirty = d_unit_dirty = d_role_dirty = d_comment_dirty = false;
    return p;
}

void TableView::describeColumn(Column *col, Description d)
{
    DescriptionPatch patch;
    patch.has_name = true;
    patch.name = d.name;
    patch.has_unit = true;
    patch.unit = d.unit.simplified();
    patch.has_role = true;
    patch.role = d.role;
    patch.has_comment = true;
    patch.comment = d.comment;
    describeColumns({ col }, patch);
}

void TableView::describeColumns(const QList<Column *> &cols, const DescriptionPatch &patch)
{
    if (!d_table || cols.isEmpty() || !patch.any())
        return;

    QList<Column *> live;
    bool any_change = false;
    bool show_comments_after = false;
    for (Column *col : cols) {
        if (!col || d_table->columnIndex(col) < 0)
            continue;
        live << col;
        const Description old = descriptionOf(col);
        const QString new_name =
                (patch.has_name && cols.size() == 1 && !patch.name.trimmed().isEmpty())
                        ? patch.name
                        : old.name;
        const QString new_unit = patch.has_unit ? patch.unit : old.unit;
        const SciDAVis::PlotDesignation new_role = patch.has_role ? patch.role : old.role;
        const QString new_comment = patch.has_comment ? patch.comment : old.comment;
        if (new_name != old.name || new_unit != old.unit || new_role != old.role
            || new_comment != old.comment) {
            any_change = true;
            if (old.comment.isEmpty() && !new_comment.isEmpty() && !areCommentsShown())
                show_comments_after = true;
        }
    }
    if (!any_change) {
        updateDescriptionControls();
        return;
    }

    const QString macro_name = live.size() > 1
            ? tr("%1: change the description of columns").arg(d_table->name())
            : tr("%1: change the description of a column").arg(d_table->name());
    d_applying_description = true;
    d_table->beginMacro(macro_name);
    for (Column *col : live) {
        if (patch.has_name && live.size() == 1 && !patch.name.trimmed().isEmpty())
            col->setName(patch.name);
        if (patch.has_unit)
            col->setUnit(patch.unit);
        if (patch.has_role)
            col->setPlotDesignation(patch.role);
        if (patch.has_comment)
            col->setComment(patch.comment);
    }
    d_table->endMacro();
    d_applying_description = false;
    // with the comment line hidden a new comment seemed to be lost; who hides the line again
    // keeps it hidden while the comment is only edited
    if (show_comments_after)
        showComments(true);
    const QList<Column *> targets = descriptionTargetColumns();
    for (Column *c : targets) {
        if (live.contains(c) && !hasPendingDescriptionChanges()) {
            setColumnsForControlTabs(targets);
            break;
        }
    }
}

void TableView::keepTypedDescription(bool now)
{
    if (d_tabs_columns.isEmpty()
        || !(d_name_dirty || d_unit_dirty || d_role_dirty || d_comment_dirty))
        return;
    const QList<QPointer<Column>> columns = d_tabs_columns;
    const DescriptionPatch patch = takeDescriptionPatch();
    if (!patch.any())
        return;
    auto apply = [this, columns, patch]() {
        if (!d_table)
            return;
        QList<Column *> live;
        for (const QPointer<Column> &c : columns)
            if (c && d_table->columnIndex(c) >= 0)
                live << c;
        if (!live.isEmpty())
            describeColumns(live, patch);
    };
    if (now)
        apply();
    else // the current column also changes in the middle of removing or inserting columns
        QTimer::singleShot(0, this, apply);
}

void TableView::applyTypedDescription()
{
    if (d_header_edit)
        static_cast<HeaderEdit *>(d_header_edit.data())->end(true);
    keepTypedDescription(true);
}

void TableView::applyType()
{
    int format_index = ui.format_box->currentIndex();
    int type_index = ui.type_box->currentIndex();
    if (type_index < 0 || format_index < 0)
        return;

    SciDAVis::ColumnMode new_mode = (SciDAVis::ColumnMode)ui.type_box->itemData(type_index).toInt();
    QList<Column *> list = selectedColumns();
    if ((0 == list.size()) && (nullptr != d_table->currentColumn()))
        list.append(d_table->currentColumn());
    switch (new_mode) {
    case SciDAVis::ColumnMode::Numeric: {
        foreach (Column *col, list) {
            col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
            col->setColumnMode(new_mode);
            Double2StringFilter *filter = static_cast<Double2StringFilter *>(col->outputFilter());
            int digits =
                    ui.digits_box->value(); // setNumericFormat causes digits_box to be modified...
            filter->setNumericFormat(ui.format_box->itemData(format_index).toChar().toLatin1());
            filter->setNumDigits(digits);
            col->endMacro();
        }
        break;
    }
    case SciDAVis::ColumnMode::Text:
        foreach (Column *col, list)
            col->setColumnMode(new_mode);
        break;
    case SciDAVis::ColumnMode::Month:
    case SciDAVis::ColumnMode::Day:
    case SciDAVis::ColumnMode::DateTime:
        QString format;
        if (ui.formatLineEdit->isEnabled())
            format = ui.formatLineEdit->text();
        else
            format = ui.format_box->itemData(format_index).toString();
        foreach (Column *col, list) {
            col->beginMacro(QObject::tr("%1: change column type").arg(col->name()));
            SciDAVis::ColumnMode old_mode = col->columnMode();
            AbstractFilter *converter = 0;
            switch (old_mode) {
            case SciDAVis::ColumnMode::Numeric: // the mode is changed
            case SciDAVis::ColumnMode::DateTime: // the mode is not changed, but numeric converter parameters is
                                     // (possibly) changed
                if (ui.date_time_interval->isVisible()) {
                    Double2DateTimeFilter::UnitInterval unit =
                            (Double2DateTimeFilter::UnitInterval)ui.date_time_interval
                                    ->itemData(ui.date_time_interval->currentIndex())
                                    .toInt();
                    QDateTime date_time_0 = ui.date_time_0->dateTime();
                    converter = new Double2DateTimeFilter(unit, date_time_0);
                }
                break;
            case SciDAVis::ColumnMode::Text:
                // months and days have filters of their own, for names and numbers in any form
                if (new_mode == SciDAVis::ColumnMode::DateTime)
                    converter = new String2DateTimeFilter(format);
                break;
            default:
                break;
            }
            col->setColumnMode(new_mode, converter);
            {
                auto filter = dynamic_cast<DateTime2StringFilter *>(col->outputFilter());
                if (nullptr != filter)
                    filter->setFormat(format);
            }
            {
                auto filter = dynamic_cast<String2DateTimeFilter *>(col->inputFilter());
                if (nullptr != filter)
                    filter->setFormat(format);
            }
            col->endMacro();
        }
        break;
    }
}

void TableView::handleHeaderDataChanged(Qt::Orientation orientation, int first, int last)
{
    if (orientation != Qt::Horizontal || !d_table || d_applying_description)
        return;

    const QList<Column *> targets = descriptionTargetColumns();
    bool affected = false;
    for (Column *c : targets) {
        const int idx = d_table->columnIndex(c);
        if (idx >= first && idx <= last) {
            affected = true;
            break;
        }
    }
    if (!affected)
        return;
    setColumnsForControlTabs(targets);
}

int TableView::selectedColumnCount(bool full)
{
    int count = 0;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++)
            if (isColumnSelected(i, full))
                count++;
    }
    return count;
}

int TableView::selectedColumnCount(SciDAVis::PlotDesignation pd)
{
    int count = 0;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++)
            if (isColumnSelected(i, false) && (d_table->column(i)->plotDesignation() == pd))
                count++;
    }
    return count;
}

bool TableView::isColumnSelected(int col, bool full)
{
    if (full)
        return d_view_widget->selectionModel()->isColumnSelected(col, QModelIndex());
    else
        return d_view_widget->selectionModel()->columnIntersectsSelection(col, QModelIndex());
}

QList<Column *> TableView::selectedColumns(bool full)
{
    QList<Column *> list;
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++)
            if (isColumnSelected(i, full))
                list << d_table->column(i);
    }
    return list;
}

int TableView::selectedRowCount(bool full)
{
    int count = 0;
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = 0; i < rows; i++)
            if (isRowSelected(i, full))
                count++;
    }
    return count;
}

// Rows hidden by the quick filter are never selected: a drag over the visible rows takes them too,
// and a command would change cells that nobody sees.
bool TableView::isRowSelected(int row, bool full)
{
    if (d_view_widget->isRowHidden(row))
        return false;
    if (full)
        return d_view_widget->selectionModel()->isRowSelected(row, QModelIndex());
    else
        return d_view_widget->selectionModel()->rowIntersectsSelection(row, QModelIndex());
}

int TableView::firstSelectedColumn(bool full)
{
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = 0; i < cols; i++) {
            if (isColumnSelected(i, full))
                return i;
        }
    }
    return -1;
}

int TableView::lastSelectedColumn(bool full)
{
    if (d_table) {
        int cols = d_table->columnCount();
        for (int i = cols - 1; i >= 0; i--)
            if (isColumnSelected(i, full))
                return i;
    }
    return -2;
}

int TableView::firstSelectedRow(bool full)
{
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = 0; i < rows; i++) {
            if (isRowSelected(i, full))
                return i;
        }
    }
    return -1;
}

int TableView::lastSelectedRow(bool full)
{
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = rows - 1; i >= 0; i--)
            if (isRowSelected(i, full))
                return i;
    }
    return -2;
}

IntervalAttribute<bool> TableView::selectedRows(bool full)
{
    IntervalAttribute<bool> result;
    if (d_table) {
        int rows = d_table->rowCount();
        for (int i = 0; i < rows; i++)
            if (isRowSelected(i, full))
                result.setValue(i, true);
    }
    return result;
}

bool TableView::hasMultiSelection()
{
    QModelIndexList indexes = d_view_widget->selectionModel()->selectedIndexes();
    if (indexes.size() < 2)
        return false;

    QModelIndex index;
    int minrow = indexes.at(0).row();
    int maxrow = minrow;
    int mincol = indexes.at(0).column();
    int maxcol = mincol;
    foreach (index, indexes) {
        minrow = std::min(minrow, index.row());
        maxrow = std::max(maxrow, index.row());
        mincol = std::min(mincol, index.column());
        maxcol = std::max(maxcol, index.column());
    }
    int spanned = (maxrow - minrow + 1) * (maxcol - mincol + 1);
    return (spanned > d_view_widget->selectionModel()->selectedIndexes().size());
}

bool TableView::isCellSelected(int row, int col)
{
    if (!d_table || row < 0 || col < 0 || row >= d_table->rowCount()
        || col >= d_table->columnCount() || d_view_widget->isRowHidden(row))
        return false;

    return d_view_widget->selectionModel()->isSelected(d_model->index(row, col));
}

void TableView::setCellSelected(int row, int col, bool select)
{
    d_view_widget->selectionModel()->select(d_model->index(row, col),
                                            select ? QItemSelectionModel::Select
                                                   : QItemSelectionModel::Deselect);
}

void TableView::setCellsSelected(int first_row, int first_col, int last_row, int last_col,
                                 bool select)
{
    QModelIndex top_left = d_model->index(first_row, first_col);
    QModelIndex bottom_right = d_model->index(last_row, last_col);
    d_view_widget->selectionModel()->select(QItemSelection(top_left, bottom_right),
                                            select ? QItemSelectionModel::SelectCurrent
                                                   : QItemSelectionModel::Deselect);
}

void TableView::getCurrentCell(int *row, int *col)
{
    QModelIndex index = d_view_widget->selectionModel()->currentIndex();
    if (index.isValid()) {
        *row = index.row();
        *col = index.column();
    } else {
        *row = -1;
        *col = -1;
    }
}

bool TableView::eventFilter(QObject *watched, QEvent *event)
{
    QHeaderView *v_header = d_view_widget->verticalHeader();

    if ((watched == d_view_widget || watched == d_horizontal_header || watched == v_header)
        && event->type() == QEvent::Resize) {
        updateFrozenTableGeometry();
    }
    if (d_find_bar && (watched == d_find_edit || watched == d_replace_edit)
        && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape) {
            hideFindBar();
            return true;
        }
    }

    // As in Origin and Excel: a plain click or drag on a column header selects columns; a column is
    // moved only by dragging its header with Alt held down.
    if (watched == d_horizontal_header->viewport() && event->type() == QEvent::MouseButtonPress) {
        auto *press = static_cast<QMouseEvent *>(event);
        const bool alt = press->modifiers() & Qt::AltModifier;
        d_horizontal_header->setSectionsMovable(alt);
        // a click on the letter of the role opens the menu of the roles when the button is released
        d_role_pressed = -1;
        d_role_press_pos = press->position().toPoint();
        const int col = d_horizontal_header->logicalIndexAt(d_role_press_pos);
        if (press->button() == Qt::LeftButton && press->modifiers() == Qt::NoModifier
            && d_horizontal_header->roleRect(col).contains(d_role_press_pos)) {
            d_role_pressed = col;
            return isColumnSelected(col, true); // several selected columns stay selected
        }
        return false;
    }
    if (watched == d_horizontal_header->viewport() && event->type() == QEvent::MouseButtonRelease
        && d_role_pressed >= 0) {
        const int col = d_role_pressed;
        d_role_pressed = -1;
        const QPoint pos = static_cast<QMouseEvent *>(event)->position().toPoint();
        if (d_horizontal_header->logicalIndexAt(pos) == col // not the end of a selection by dragging
            && (pos - d_role_press_pos).manhattanLength() < QApplication::startDragDistance())
            QTimer::singleShot(0, this, [this, col]() { // the header has to see the release first
                if (!d_table || col >= d_table->columnCount())
                    return;
                const QRect r = d_horizontal_header->roleRect(col);
                d_table->showRoleMenu(d_horizontal_header->viewport()->mapToGlobal(r.bottomLeft()),
                                      col);
            });
        return false;
    }

    if (watched == d_horizontal_header->viewport() && event->type() == QEvent::MouseButtonDblClick)
        d_header_click_y = qRound(static_cast<QMouseEvent *>(event)->position().y());

    if (d_table && event->type() == QEvent::ContextMenu) {
        QContextMenuEvent *cm_event = static_cast<QContextMenuEvent *>(event);
        QPoint global_pos = cm_event->globalPos();
        if (watched == v_header)
            d_table->showTableViewRowContextMenu(global_pos);
        else if (watched == d_horizontal_header) {
            int col = d_horizontal_header->logicalIndexAt(cm_event->pos());
            if (col < 0)
                return true;
            if (!isColumnSelected(col, true)) {
                QItemSelectionModel *sel_model = d_view_widget->selectionModel();
                sel_model->clearSelection();
                sel_model->select(
                        QItemSelection(d_model->index(0, col, QModelIndex()),
                                       d_model->index(d_model->rowCount() - 1, col, QModelIndex())),
                        QItemSelectionModel::Select);
            }
            d_table->showTableViewColumnContextMenu(global_pos);
        } else if (watched == d_view_widget)
            d_table->showTableViewContextMenu(global_pos);
        else
            return MyWidget::eventFilter(watched, event);

        return true;
    } else
        return MyWidget::eventFilter(watched, event);
}

bool TableView::formulaModeActive() const
{
    return d_model->formulaModeActive();
}

void TableView::activateFormulaMode(bool on)
{
    d_model->activateFormulaMode(on);
}

void TableView::goToNextColumn()
{
    if (!d_table || d_table->columnCount() == 0)
        return;

    QModelIndex idx = d_view_widget->currentIndex();
    int col = idx.column() + 1;
    if (col >= d_table->columnCount())
        col = 0;
    d_view_widget->setCurrentIndex(idx.sibling(idx.row(), col));
}

void TableView::goToPreviousColumn()
{
    if (!d_table || d_table->columnCount() == 0)
        return;

    QModelIndex idx = d_view_widget->currentIndex();
    int col = idx.column() - 1;
    if (col < 0)
        col = d_table->columnCount() - 1;
    d_view_widget->setCurrentIndex(idx.sibling(idx.row(), col));
}

void TableView::fillSelectionDown()
{
    if (!d_table || !d_view_widget || !d_view_widget->selectionModel())
        return;

    QItemSelection sel = d_view_widget->selectionModel()->selection();
    if (sel.isEmpty()) {
        const QModelIndex cur = d_view_widget->currentIndex();
        if (cur.isValid())
            sel.select(cur, cur);
    }
    if (sel.isEmpty())
        return;

    bool hasWork = false;
    for (const QItemSelectionRange &r : sel) {
        if (r.bottom() > r.top() || (r.top() == r.bottom() && r.top() > 0)) {
            hasWork = true;
            break;
        }
    }
    if (!hasWork)
        return;

    d_table->beginMacro(tr("%1: fill selection down").arg(d_table->name()));
    for (const QItemSelectionRange &r : sel) {
        // only the rows that are seen: the quick filter may have hidden some of them
        QVector<int> seen;
        for (int row = r.top(); row <= r.bottom() && row < d_table->rowCount(); ++row)
            if (!d_view_widget->isRowHidden(row))
                seen << row;
        if (seen.isEmpty())
            continue;
        int srcRow = seen.first();
        if (seen.size() > 1)
            seen.removeFirst();
        else // one cell takes the value above it
            for (--srcRow; srcRow >= 0 && d_view_widget->isRowHidden(srcRow);)
                --srcRow;
        if (srcRow < 0)
            continue;
        for (int c = r.left(); c <= r.right() && c < d_table->columnCount(); ++c) {
            Column *col = d_table->column(c);
            if (!col)
                continue;
            const bool invalid = col->isInvalid(srcRow);
            const auto mode = col->columnMode();
            const double numVal = (!invalid && mode == SciDAVis::ColumnMode::Numeric)
                    ? col->valueAt(srcRow)
                    : 0.0;
            const QString textVal = (!invalid && mode == SciDAVis::ColumnMode::Text)
                    ? col->textAt(srcRow)
                    : QString();
            const QDateTime dtVal = (!invalid
                                     && (mode == SciDAVis::ColumnMode::DateTime
                                         || mode == SciDAVis::ColumnMode::Month
                                         || mode == SciDAVis::ColumnMode::Day))
                    ? col->dateTimeAt(srcRow)
                    : QDateTime();
            for (int i = 0; i < seen.size();) { // neighbours together: each command copies the column
                const int first = seen.at(i);
                int n = 1;
                while (i + n < seen.size() && seen.at(i + n) == first + n)
                    ++n;
                if (invalid)
                    col->setInvalid(Interval<int>(first, first + n - 1), true);
                else if (mode == SciDAVis::ColumnMode::Numeric)
                    col->replaceValues(first, QVector<qreal>(n, numVal));
                else if (mode == SciDAVis::ColumnMode::Text)
                    col->replaceTexts(first, QStringList(n, textVal));
                else
                    col->replaceDateTimes(first, QList<QDateTime>(n, dtVal));
                i += n;
            }
        }
    }
    d_table->endMacro();
}

void TableView::initFindBar(QWidget *parent)
{
    d_find_bar = new QWidget(parent);
    d_find_bar->setObjectName(QStringLiteral("tableFindBar"));
    auto *root = new QVBoxLayout(d_find_bar);
    root->setContentsMargins(6, 4, 6, 4);
    root->setSpacing(4);

    auto *findRow = new QHBoxLayout();
    findRow->setContentsMargins(0, 0, 0, 0);
    findRow->setSpacing(4);

    findRow->addWidget(new QLabel(tr("Find:"), d_find_bar));
    d_find_edit = new QLineEdit(d_find_bar);
    d_find_edit->setObjectName(QStringLiteral("tableFindEdit"));
    d_find_edit->setPlaceholderText(tr("Text, regex, or numeric (e.g. 1..10, >=5, 1.5 +- 0.1)"));
    d_find_edit->setClearButtonEnabled(true);
    d_find_edit->installEventFilter(this);
    findRow->addWidget(d_find_edit, 1);

    auto *btnPrev = new QToolButton(d_find_bar);
    btnPrev->setText(tr("Prev"));
    btnPrev->setToolTip(tr("Find previous match (Shift+F3)"));
    auto *btnNext = new QToolButton(d_find_bar);
    btnNext->setText(tr("Next"));
    btnNext->setToolTip(tr("Find next match (F3 / Enter)"));
    findRow->addWidget(btnPrev);
    findRow->addWidget(btnNext);

    d_find_case = new QCheckBox(tr("Case"), d_find_bar);
    d_find_regex = new QCheckBox(tr("Regex"), d_find_bar);
    d_find_numeric = new QCheckBox(tr("Numeric"), d_find_bar);
    d_find_sel_only = new QCheckBox(tr("Selection"), d_find_bar);
    // a row of their own: beside the text they do not fit into a table of the usual width
    auto *optionsRow = new QHBoxLayout();
    optionsRow->setContentsMargins(0, 0, 0, 0);
    optionsRow->setSpacing(4);
    optionsRow->addWidget(d_find_case);
    optionsRow->addWidget(d_find_regex);
    optionsRow->addWidget(d_find_numeric);
    optionsRow->addWidget(d_find_sel_only);
    optionsRow->addStretch(1);

    d_find_status = new QLabel(d_find_bar);
    d_find_status->setObjectName(QStringLiteral("tableFindStatus"));

    auto *btnToggleReplace = new QToolButton(d_find_bar);
    btnToggleReplace->setObjectName(QStringLiteral("tableReplaceToggle"));
    btnToggleReplace->setText(tr("Replace"));
    btnToggleReplace->setCheckable(true);
    findRow->addWidget(btnToggleReplace);

    auto *btnClose = new QToolButton(d_find_bar);
    btnClose->setText(QStringLiteral("×"));
    btnClose->setToolTip(tr("Close (Esc)"));
    findRow->addWidget(btnClose);
    root->addLayout(findRow);
    root->addLayout(optionsRow);

    d_replace_row = new QWidget(d_find_bar);
    auto *repLay = new QHBoxLayout(d_replace_row);
    repLay->setContentsMargins(0, 0, 0, 0);
    repLay->setSpacing(4);
    repLay->addWidget(new QLabel(tr("Replace:"), d_replace_row));
    d_replace_edit = new QLineEdit(d_replace_row);
    d_replace_edit->setObjectName(QStringLiteral("tableReplaceEdit"));
    d_replace_edit->installEventFilter(this);
    repLay->addWidget(d_replace_edit, 1);

    auto *btnReplace = new QPushButton(tr("Replace"), d_replace_row);
    auto *btnReplaceAll = new QPushButton(tr("Replace All"), d_replace_row);
    repLay->addWidget(btnReplace);
    repLay->addWidget(btnReplaceAll);
    root->addWidget(d_replace_row);
    root->addWidget(d_find_status);
    d_find_status->hide(); // until there is something to say
    d_replace_row->hide();
    d_find_bar->hide();

    auto runFind = [this](bool forward) {
        int count = 0, idx = 0;
        const bool ok = findInTable(d_find_edit->text(), forward, d_find_case->isChecked(),
                                    d_find_regex->isChecked(), d_find_numeric->isChecked(),
                                    d_find_sel_only->isChecked(), &count, &idx);
        setFindStatus(ok ? tr("%1 of %2").arg(idx).arg(count) : tr("No matches"));
    };

    connect(d_find_edit, &QLineEdit::returnPressed, this, [runFind]() { runFind(true); });
    connect(btnNext, &QToolButton::clicked, this, [runFind]() { runFind(true); });
    connect(btnPrev, &QToolButton::clicked, this, [runFind]() { runFind(false); });
    connect(btnClose, &QToolButton::clicked, this, &TableView::hideFindBar);
    connect(btnToggleReplace, &QToolButton::toggled, d_replace_row, &QWidget::setVisible);
    connect(btnReplace, &QPushButton::clicked, this, [this, runFind]() {
        if (replaceSingleMatch())
            runFind(true);
    });
    connect(btnReplaceAll, &QPushButton::clicked, this, [this]() {
        const int n = replaceInTable(d_find_edit->text(), d_replace_edit->text(),
                                     d_find_case->isChecked(), d_find_regex->isChecked(),
                                     d_find_numeric->isChecked(), d_find_sel_only->isChecked());
        setFindStatus(tr("Replaced %1").arg(n));
    });
}

void TableView::showFindBar(bool showReplace)
{
    if (!d_find_bar)
        return;
    d_find_bar->show();
    if (d_replace_row)
        d_replace_row->setVisible(showReplace);
    if (auto *toggle = d_find_bar->findChild<QToolButton *>(QStringLiteral("tableReplaceToggle")))
        toggle->setChecked(showReplace);
    d_find_edit->setFocus();
    d_find_edit->selectAll();
}

void TableView::setFindStatus(const QString &text)
{
    if (!d_find_status)
        return;
    d_find_status->setText(text);
    if (d_find_status->isVisibleTo(d_find_bar))
        return;
    d_find_status->show(); // the table becomes lower: the found cell must stay in sight
    if (QWidget *box = d_find_bar->parentWidget(); box && box->layout())
        box->layout()->activate();
    if (d_view_widget)
        d_view_widget->scrollTo(d_view_widget->currentIndex());
}

void TableView::hideFindBar()
{
    if (d_find_bar)
        d_find_bar->hide();
    if (d_find_status)
        d_find_status->hide();
    if (d_view_widget)
        d_view_widget->setFocus();
}

bool TableView::isFindBarVisible() const
{
    return d_find_bar && d_find_bar->isVisible();
}

bool TableView::cellMatchesQuery(int row, int col, const QString &pattern, bool caseSensitive,
                                 bool regex, bool numeric, QString *cellTextOut) const
{
    if (!d_table || col < 0 || col >= d_table->columnCount() || row < 0 || row >= d_table->rowCount())
        return false;
    Column *c = d_table->column(col);
    if (!c)
        return false;
    const QString text = d_table->text(row, col);
    if (cellTextOut)
        *cellTextOut = text;

    if (numeric) {
        if (c->columnMode() != SciDAVis::ColumnMode::Numeric || c->isInvalid(row))
            return false;
        const double v = c->valueAt(row);
        if (!std::isfinite(v))
            return false;
        const QString q = pattern.trimmed();
        if (q.isEmpty())
            return false;

        static const QRegularExpression reRange(
                QStringLiteral("^\\s*([+-]?\\d*\\.?\\d+(?:[eE][+-]?\\d+)?)\\s*\\.\\.\\s*([+-]?\\d*\\.?\\d+(?:[eE][+-]?\\d+)?)\\s*$"));
        static const QRegularExpression reTol(
                QStringLiteral("^\\s*([+-]?\\d*\\.?\\d+(?:[eE][+-]?\\d+)?)\\s*(?:\\+-|±)\\s*([+-]?\\d*\\.?\\d+(?:[eE][+-]?\\d+)?)\\s*$"));
        static const QRegularExpression reCmp(
                QStringLiteral("^\\s*(>=|<=|!=|==|>|<)\\s*([+-]?\\d*\\.?\\d+(?:[eE][+-]?\\d+)?)\\s*$"));

        auto m = reRange.match(q);
        if (m.hasMatch()) {
            const double lo = m.captured(1).toDouble();
            const double hi = m.captured(2).toDouble();
            return v >= qMin(lo, hi) && v <= qMax(lo, hi);
        }
        m = reTol.match(q);
        if (m.hasMatch()) {
            const double target = m.captured(1).toDouble();
            const double tol = std::abs(m.captured(2).toDouble());
            return std::abs(v - target) <= tol;
        }
        m = reCmp.match(q);
        if (m.hasMatch()) {
            const QString op = m.captured(1);
            const double rhs = m.captured(2).toDouble();
            if (op == QLatin1String(">=")) return v >= rhs;
            if (op == QLatin1String("<=")) return v <= rhs;
            if (op == QLatin1String(">"))  return v > rhs;
            if (op == QLatin1String("<"))  return v < rhs;
            return Column::sameNumber(v, rhs) == (op != QLatin1String("!="));
        }
        bool ok = false;
        const double target = q.toDouble(&ok);
        if (!ok)
            return false;
        return Column::sameNumber(v, target);
    }

    if (pattern.isEmpty())
        return false;
    if (regex) {
        static QRegularExpression re; // compiled once for all cells of a search
        const auto options = caseSensitive ? QRegularExpression::NoPatternOption
                                           : QRegularExpression::CaseInsensitiveOption;
        if (re.pattern() != pattern || re.patternOptions() != options)
            re = QRegularExpression(pattern, options);
        return re.isValid() && re.match(text).hasMatch();
    }
    return text.contains(pattern, caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
}

bool TableView::findInTable(const QString &pattern, bool forward, bool caseSensitive, bool regex,
                            bool numeric, bool selectionOnly, int *matchCount, int *matchIndex)
{
    if (matchCount)
        *matchCount = 0;
    if (matchIndex)
        *matchIndex = 0;
    if (!d_table || pattern.isEmpty())
        return false;

    const int rows = d_table->rowCount();
    const int cols = d_table->columnCount();
    QVector<QPair<int, int>> matches;
    for (int r = 0; r < rows; ++r) {
        if (d_view_widget->isRowHidden(r))
            continue;
        for (int c = 0; c < cols; ++c) {
            if (selectionOnly && !isCellSelected(r, c))
                continue;
            if (cellMatchesQuery(r, c, pattern, caseSensitive, regex, numeric))
                matches.append({ r, c });
        }
    }
    if (matchCount)
        *matchCount = matches.size();
    if (matches.isEmpty())
        return false;

    int curR = -1, curC = -1;
    getCurrentCell(&curR, &curC);

    int pick = forward ? 0 : (matches.size() - 1);
    if (curR >= 0 && curC >= 0) {
        if (forward) {
            for (int i = 0; i < matches.size(); ++i) {
                if (matches[i].first > curR
                    || (matches[i].first == curR && matches[i].second > curC)) {
                    pick = i;
                    break;
                }
            }
        } else {
            for (int i = matches.size() - 1; i >= 0; --i) {
                if (matches[i].first < curR
                    || (matches[i].first == curR && matches[i].second < curC)) {
                    pick = i;
                    break;
                }
            }
        }
    }

    if (matchIndex)
        *matchIndex = pick + 1;
    goToCell(matches[pick].first, matches[pick].second);
    return true;
}

bool TableView::replaceSingleMatch()
{
    if (!d_table || !d_find_edit || !d_replace_edit)
        return false;
    int r = -1, c = -1;
    getCurrentCell(&r, &c);
    const QString pat = d_find_edit->text();
    const QString rep = d_replace_edit->text();
    const bool cs = d_find_case->isChecked();
    const bool rx = d_find_regex->isChecked();
    const bool num = d_find_numeric->isChecked();
    QString text;
    if (r < 0 || c < 0 || !cellMatchesQuery(r, c, pat, cs, rx, num, &text))
        return findInTable(pat, true, cs, rx, num, d_find_sel_only->isChecked());

    Column *col = d_table->column(c);
    if (!col)
        return false;
    d_table->beginMacro(tr("%1: replace in table").arg(d_table->name()));
    if (num) {
        if (rep.trimmed().isEmpty()) {
            col->setInvalid(r, true);
        } else {
            bool ok = false;
            const double val = rep.trimmed().toDouble(&ok);
            if (ok)
                col->setValueAt(r, val);
            else
                col->asStringColumn()->setTextAt(r, rep);
        }
    } else if (rx) {
        QRegularExpression re(pat,
                              cs ? QRegularExpression::NoPatternOption
                                 : QRegularExpression::CaseInsensitiveOption);
        QString next = text;
        next.replace(re, rep);
        col->asStringColumn()->setTextAt(r, next);
    } else {
        QString next = text;
        next.replace(pat, rep, cs ? Qt::CaseSensitive : Qt::CaseInsensitive);
        col->asStringColumn()->setTextAt(r, next);
    }
    d_table->endMacro();
    return true;
}

int TableView::replaceInTable(const QString &pattern, const QString &replacement,
                              bool caseSensitive, bool regex, bool numeric, bool selectionOnly)
{
    if (!d_table || pattern.isEmpty())
        return 0;

    const int rows = d_table->rowCount();
    const int cols = d_table->columnCount();
    QVector<QPair<int, int>> hits;
    for (int r = 0; r < rows; ++r) {
        if (d_view_widget->isRowHidden(r))
            continue;
        for (int c = 0; c < cols; ++c) {
            if (selectionOnly && !isCellSelected(r, c))
                continue;
            if (cellMatchesQuery(r, c, pattern, caseSensitive, regex, numeric))
                hits.append({ r, c });
        }
    }
    if (hits.isEmpty())
        return 0;

    QRegularExpression re;
    if (regex) {
        re = QRegularExpression(pattern,
                                caseSensitive ? QRegularExpression::NoPatternOption
                                              : QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid())
            return 0;
    }

    d_table->beginMacro(tr("%1: replace all in table").arg(d_table->name()));
    for (const auto &rc : hits) {
        Column *col = d_table->column(rc.second);
        if (!col)
            continue;
        const QString text = d_table->text(rc.first, rc.second);
        if (numeric) {
            if (replacement.trimmed().isEmpty()) {
                col->setInvalid(rc.first, true);
            } else {
                bool ok = false;
                const double val = replacement.trimmed().toDouble(&ok);
                if (ok)
                    col->setValueAt(rc.first, val);
                else
                    col->asStringColumn()->setTextAt(rc.first, replacement);
            }
        } else if (regex) {
            QString next = text;
            next.replace(re, replacement);
            col->asStringColumn()->setTextAt(rc.first, next);
        } else {
            QString next = text;
            next.replace(pattern, replacement,
                         caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
            col->asStringColumn()->setTextAt(rc.first, next);
        }
    }
    d_table->endMacro();
    return hits.size();
}

void TableView::initFrozenView()
{
    d_frozen_view = new QTableView(d_view_widget);
    d_frozen_view->setObjectName(QStringLiteral("frozenColumnsView"));
    d_frozen_view->setModel(d_model);
    d_frozen_view->setSelectionModel(d_view_widget->selectionModel());
    d_frozen_view->setItemDelegate(d_delegate);
    d_frozen_view->setAlternatingRowColors(true);
    d_frozen_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    d_frozen_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    d_frozen_view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    d_frozen_view->setVerticalScrollMode(d_view_widget->verticalScrollMode());
    d_frozen_view->verticalHeader()->hide();
    d_frozen_view->verticalHeader()->setDefaultSectionSize(
            d_view_widget->verticalHeader()->defaultSectionSize());
    d_frozen_view->setFrameStyle(QFrame::NoFrame);
    d_frozen_view->setStyleSheet(
            QStringLiteral("QTableView#frozenColumnsView { border: none; border-right: 2px solid palette(mid); }"));

    d_frozen_header = new TableDoubleHeaderView(d_frozen_view);
    d_frozen_header->setSectionsClickable(true);
    d_frozen_header->setHighlightSections(true);
    d_frozen_header->setSectionResizeMode(QHeaderView::Interactive);
    d_frozen_header->setSectionsMovable(false);
    d_frozen_header->setDefaultSectionSize(future::Table::defaultColumnWidth());
    d_frozen_header->showComments(d_horizontal_header->areCommentsShown());
    d_frozen_header->showSparklines(d_horizontal_header->areSparklinesShown());
    d_frozen_view->setHorizontalHeader(d_frozen_header);

    d_view_widget->viewport()->stackUnder(d_frozen_view);

    // Bidirectional vertical scrollbar & row height sync
    connect(d_view_widget->verticalScrollBar(), &QScrollBar::valueChanged,
            d_frozen_view->verticalScrollBar(), &QScrollBar::setValue);
    connect(d_frozen_view->verticalScrollBar(), &QScrollBar::valueChanged,
            d_view_widget->verticalScrollBar(), &QScrollBar::setValue);
    connect(d_view_widget->verticalHeader(), &QHeaderView::sectionResized, this,
            [this](int logicalIndex, int, int newSize) {
                if (d_frozen_view)
                    d_frozen_view->setRowHeight(logicalIndex, newSize);
            });
    connect(d_frozen_header, &QHeaderView::sectionResized, this,
            [this](int logicalIndex, int, int newSize) {
                if (logicalIndex < d_frozen_columns) {
                    d_horizontal_header->resizeSection(logicalIndex, newSize);
                    updateFrozenTableGeometry();
                }
            });
    connect(d_view_widget, &TableViewWidget::fontZoomChanged, this, [this]() {
        if (!d_frozen_view)
            return;
        d_frozen_view->setFont(d_view_widget->font());
        d_frozen_view->verticalHeader()->setDefaultSectionSize(
                d_view_widget->verticalHeader()->defaultSectionSize());
        updateFrozenTableGeometry();
    });
    connect(d_model, &QAbstractItemModel::columnsInserted, this, &TableView::syncFrozenColumns);
    connect(d_model, &QAbstractItemModel::columnsRemoved, this, &TableView::syncFrozenColumns);
    connect(d_model, &QAbstractItemModel::headerDataChanged, this,
            [this](Qt::Orientation o, int, int) {
                if (o == Qt::Horizontal)
                    updateFrozenTableGeometry();
            });
    d_frozen_view->hide();
}

void TableView::setFrozenColumns(int count)
{
    const int maxFreeze = d_table ? qMax(0, d_table->columnCount() - 1) : 0;
    const int clamped = qBound(0, count, maxFreeze);
    d_frozen_columns = clamped;
    if (clamped > 0 && !d_frozen_view)
        initFrozenView();
    if (d_table && d_table->frozenColumns() != clamped)
        d_table->setFrozenColumns(clamped);
    syncFrozenColumns();
}

void TableView::freezeCurrentColumns()
{
    if (!d_table || d_table->columnCount() <= 1)
        return;
    int col = lastSelectedColumn(false);
    if (col < 0) {
        int r = -1;
        getCurrentCell(&r, &col);
    }
    const int target = (col >= 0) ? (col + 1) : 1;
    setFrozenColumns(qMin(target, d_table->columnCount() - 1));
}

void TableView::syncFrozenColumns()
{
    if (!d_frozen_view || !d_table)
        return;
    const int cols = d_table->columnCount();
    if (d_frozen_columns >= cols)
        d_frozen_columns = qMax(0, cols - 1);
    if (d_frozen_columns <= 0) {
        d_frozen_view->hide();
        return;
    }
    for (int c = 0; c < cols; ++c) {
        d_frozen_view->setColumnHidden(c, c >= d_frozen_columns);
        if (c < d_frozen_columns)
            d_frozen_view->setColumnWidth(c, d_view_widget->columnWidth(c));
    }
    const int rows = d_table->rowCount();
    for (int r = 0; r < rows; ++r)
        d_frozen_view->setRowHidden(r, d_view_widget->isRowHidden(r));
    d_frozen_view->setFont(d_view_widget->font());
    d_frozen_view->verticalHeader()->setDefaultSectionSize(
            d_view_widget->verticalHeader()->defaultSectionSize());
    d_frozen_view->show();
    updateFrozenTableGeometry();
}

void TableView::updateFrozenTableGeometry()
{
    if (!d_frozen_view || d_frozen_columns <= 0 || !d_table)
        return;
    int width = 0;
    const int cols = qMin(d_frozen_columns, d_table->columnCount());
    for (int c = 0; c < cols; ++c)
        width += d_view_widget->columnWidth(c);
    if (width <= 0) {
        d_frozen_view->hide();
        return;
    }
    const int x = d_view_widget->verticalHeader()->width() + d_view_widget->frameWidth();
    const int y = d_view_widget->frameWidth();
    const int maxW = qMax(0, d_view_widget->viewport()->width());
    const int h = d_view_widget->viewport()->height() + d_horizontal_header->height();
    d_frozen_view->setGeometry(x, y, qMin(width + 2, maxW), h);
    d_frozen_view->verticalScrollBar()->setValue(d_view_widget->verticalScrollBar()->value());
}

void TableView::initFilterBar(QWidget *parent)
{
    d_filter_bar = new QWidget(parent);
    d_filter_bar->setObjectName(QStringLiteral("tableFilterBar"));
    auto *root = new QVBoxLayout(d_filter_bar); // lines: one of them is too long for a table of the usual width
    root->setContentsMargins(6, 4, 6, 4);
    root->setSpacing(4);
    auto *row = new QHBoxLayout();
    row->setSpacing(4);
    root->addLayout(row);

    row->addWidget(new QLabel(tr("Filter:"), d_filter_bar));

    d_filter_col = new QComboBox(d_filter_bar);
    // a long name of a column must not take the room of the value; the list shows it whole
    d_filter_col->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    d_filter_col->setMinimumContentsLength(4);
    row->addWidget(d_filter_col, 1);

    d_filter_op = new QComboBox(d_filter_bar);
    d_filter_op->addItem(tr("Contains"), QStringLiteral("contains"));
    d_filter_op->addItem(tr("Equals (=)"), QStringLiteral("=="));
    d_filter_op->addItem(tr("Not equal (!=)"), QStringLiteral("!="));
    d_filter_op->addItem(tr("Greater (>)"), QStringLiteral(">"));
    d_filter_op->addItem(tr("Greater or equal (>=)"), QStringLiteral(">="));
    d_filter_op->addItem(tr("Less (<)"), QStringLiteral("<"));
    d_filter_op->addItem(tr("Less or equal (<=)"), QStringLiteral("<="));
    d_filter_op->addItem(tr("Between (lo..hi)"), QStringLiteral("between"));
    d_filter_op->addItem(tr("Non-empty"), QStringLiteral("nonempty"));
    d_filter_op->addItem(tr("Empty / NaN"), QStringLiteral("empty"));
    d_filter_op->addItem(tr("Outliers (|z| > k)"), QStringLiteral("zscore"));
    d_filter_op->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    d_filter_op->setMinimumContentsLength(8);
    d_filter_op->view()->setMinimumWidth(d_filter_op->view()->sizeHintForColumn(0) + 24);
    row->addWidget(d_filter_op, 1);

    d_filter_val = new QLineEdit(d_filter_bar);
    d_filter_val->setPlaceholderText(tr("Value, lo..hi, or z-threshold..."));
    d_filter_val->setClearButtonEnabled(true);

    auto *btnApply = new QPushButton(tr("Apply"), d_filter_bar);
    auto *btnClear = new QPushButton(tr("Clear"), d_filter_bar);
    auto *btnMask = new QPushButton(tr("Mask Hidden"), d_filter_bar);
    btnMask->setToolTip(tr("Mask currently hidden rows so plots and fits exclude them"));
    auto *btnClose = new QToolButton(d_filter_bar);
    btnClose->setText(QStringLiteral("×"));
    btnClose->setAutoRaise(true);

    d_filter_status = new QLabel(d_filter_bar);
    row->addWidget(btnClose);
    auto *valueRow = new QHBoxLayout();
    valueRow->setSpacing(4);
    valueRow->addWidget(d_filter_val, 1);
    valueRow->addWidget(btnApply);
    valueRow->addWidget(btnClear);
    root->addLayout(valueRow);
    auto *resultRow = new QHBoxLayout();
    resultRow->setSpacing(4);
    resultRow->addWidget(d_filter_status, 1);
    resultRow->addWidget(btnMask);
    root->addLayout(resultRow);

    auto runApply = [this]() {
        if (!d_filter_col || !d_filter_op || !d_filter_val)
            return;
        applyQuickFilter(d_filter_col->currentText(), d_filter_op->currentData().toString(),
                         d_filter_val->text());
    };
    connect(btnApply, &QPushButton::clicked, this, runApply);
    connect(d_filter_val, &QLineEdit::returnPressed, this, runApply);
    connect(btnClear, &QPushButton::clicked, this, &TableView::clearQuickFilter);
    connect(btnMask, &QPushButton::clicked, this, [this]() {
        const int n = maskFilteredRows();
        if (d_filter_status)
            d_filter_status->setText(tr("Masked %1 hidden row(s)").arg(n));
    });
    connect(btnClose, &QToolButton::clicked, this, &TableView::hideFilterBar);
    connect(d_filter_op, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        const QString op = d_filter_op->currentData().toString();
        d_filter_val->setEnabled(op != QLatin1String("nonempty") && op != QLatin1String("empty"));
    });

    d_filter_bar->hide();
}

void TableView::refreshFilterColumns()
{
    if (!d_filter_col || !d_table)
        return;
    const QString prev = d_filter_col->currentText();
    d_filter_col->clear();
    for (int c = 0; c < d_table->columnCount(); ++c) {
        if (Column *col = d_table->column(c))
            d_filter_col->addItem(col->name());
    }
    d_filter_col->view()->setMinimumWidth(d_filter_col->view()->sizeHintForColumn(0) + 24);
    const int idx = d_filter_col->findText(prev);
    if (idx >= 0) {
        d_filter_col->setCurrentIndex(idx);
    } else {
        const int selCol = firstSelectedColumn(false);
        if (selCol >= 0 && selCol < d_filter_col->count())
            d_filter_col->setCurrentIndex(selCol);
    }
}

void TableView::showFilterBar()
{
    if (!d_filter_bar)
        return;
    refreshFilterColumns();
    d_filter_bar->show();
    if (d_filter_val && d_filter_val->isEnabled()) {
        d_filter_val->setFocus();
        d_filter_val->selectAll();
    }
    if (d_filter_status && d_table)
        d_filter_status->setText(
                tr("Showing %1 / %2").arg(visibleRowCount()).arg(d_table->rowCount()));
}

void TableView::hideFilterBar()
{
    clearQuickFilter(); // without the bar nothing would tell that rows are hidden
    if (d_filter_bar)
        d_filter_bar->hide();
    if (d_view_widget)
        d_view_widget->setFocus();
}

bool TableView::isFilterBarVisible() const
{
    return d_filter_bar && d_filter_bar->isVisible();
}

int TableView::applyQuickFilter(const QString &colName, const QString &op, const QString &value)
{
    if (!d_table || !d_view_widget)
        return 0;
    Column *col = d_table->column(colName);
    if (!col) {
        for (int c = 0; c < d_table->columnCount(); ++c) {
            if (Column *cand = d_table->column(c); cand && cand->name() == colName) {
                col = cand;
                break;
            }
        }
    }
    if (!col)
        return visibleRowCount();
    d_quick_filter = { op, value };
    d_quick_filter_column = col;

    const int nRows = d_table->rowCount();
    const QString opLow = op.trimmed().toLower();
    const QString valTrim = value.trimmed();

    bool okNum = false;
    const double numTarget = valTrim.toDouble(&okNum);
    double loVal = 0.0, hiVal = 0.0;
    bool okRange = false;
    if (opLow == QLatin1String("between")) {
        const QStringList parts = valTrim.split(QStringLiteral(".."));
        if (parts.size() == 2) {
            bool ok1 = false, ok2 = false;
            loVal = parts[0].trimmed().toDouble(&ok1);
            hiVal = parts[1].trimmed().toDouble(&ok2);
            okRange = ok1 && ok2;
            if (okRange && loVal > hiVal)
                std::swap(loVal, hiVal);
        }
    }

    double mean = 0.0, sd = 0.0;
    if (opLow == QLatin1String("zscore") && col->dataType() == SciDAVis::TypeDouble) {
        double sum = 0.0;
        int cnt = 0;
        for (int r = 0; r < nRows; ++r) {
            if (!col->isInvalid(r) && std::isfinite(col->valueAt(r))) {
                sum += col->valueAt(r);
                ++cnt;
            }
        }
        if (cnt > 1) {
            mean = sum / double(cnt);
            double sq = 0.0;
            for (int r = 0; r < nRows; ++r) {
                if (!col->isInvalid(r) && std::isfinite(col->valueAt(r))) {
                    const double d = col->valueAt(r) - mean;
                    sq += d * d;
                }
            }
            sd = std::sqrt(sq / double(cnt - 1));
        }
    }

    int shown = 0;
    for (int r = 0; r < nRows; ++r) {
        const bool inv = (r >= col->rowCount() || col->isInvalid(r));
        const QString txt = inv ? QString() : col->asStringColumn()->textAt(r);
        const bool isNum = !inv && col->dataType() == SciDAVis::TypeDouble
                && std::isfinite(col->valueAt(r));
        const double num = isNum ? col->valueAt(r) : 0.0;

        bool keep = true;
        if (opLow == QLatin1String("nonempty")) {
            keep = !inv && !txt.trimmed().isEmpty();
        } else if (opLow == QLatin1String("empty")) {
            keep = inv || txt.trimmed().isEmpty();
        } else if (opLow == QLatin1String("contains")) {
            keep = valTrim.isEmpty() || txt.contains(valTrim, Qt::CaseInsensitive);
        } else if (opLow == QLatin1String("==") || opLow == QLatin1String("=")) {
            if (isNum && okNum)
                keep = Column::sameNumber(num, numTarget);
            else
                keep = (txt.compare(valTrim, Qt::CaseInsensitive) == 0);
        } else if (opLow == QLatin1String("!=")) {
            if (isNum && okNum)
                keep = !Column::sameNumber(num, numTarget);
            else
                keep = (txt.compare(valTrim, Qt::CaseInsensitive) != 0);
        } else if (opLow == QLatin1String(">")) {
            keep = isNum && okNum && (num > numTarget);
        } else if (opLow == QLatin1String(">=")) {
            keep = isNum && okNum && (num >= numTarget);
        } else if (opLow == QLatin1String("<")) {
            keep = isNum && okNum && (num < numTarget);
        } else if (opLow == QLatin1String("<=")) {
            keep = isNum && okNum && (num <= numTarget);
        } else if (opLow == QLatin1String("between")) {
            keep = isNum && okRange && (num >= loVal && num <= hiVal);
        } else if (opLow == QLatin1String("zscore")) {
            const double k = (okNum && numTarget > 0.0) ? numTarget : 2.5;
            keep = isNum && sd > 0.0 && (std::fabs(num - mean) / sd > k);
        }

        d_view_widget->setRowHidden(r, !keep);
        if (d_frozen_view)
            d_frozen_view->setRowHidden(r, !keep);
        if (keep)
            ++shown;
    }

    if (d_filter_status)
        d_filter_status->setText(tr("Showing %1 / %2").arg(shown).arg(nRows));
    return shown;
}

void TableView::clearQuickFilter()
{
    if (!d_table || !d_view_widget)
        return;
    d_quick_filter.clear();
    const int nRows = d_table->rowCount();
    for (int r = 0; r < nRows; ++r) {
        d_view_widget->setRowHidden(r, false);
        if (d_frozen_view)
            d_frozen_view->setRowHidden(r, false);
    }
    if (d_filter_val)
        d_filter_val->clear();
    if (d_filter_status)
        d_filter_status->setText(tr("Showing %1 / %2").arg(nRows).arg(nRows));
}

void TableView::reapplyQuickFilter()
{
    if (d_quick_filter.isEmpty())
        return;
    const QStringList rule = d_quick_filter;
    if (d_quick_filter_column)
        applyQuickFilter(d_quick_filter_column->name(), rule[0], rule[1]);
    else // the column was removed
        clearQuickFilter();
}

int TableView::visibleRowCount() const
{
    if (!d_table || !d_view_widget)
        return 0;
    int shown = 0;
    const int nRows = d_table->rowCount();
    for (int r = 0; r < nRows; ++r)
        if (!d_view_widget->isRowHidden(r))
            ++shown;
    return shown;
}

bool TableView::isRowFiltered(int row) const
{
    if (!d_table || !d_view_widget || row < 0 || row >= d_table->rowCount())
        return false;
    return d_view_widget->isRowHidden(row);
}

int TableView::maskFilteredRows()
{
    if (!d_table || !d_view_widget)
        return 0;
    QBitArray hidden(d_table->rowCount());
    for (int r = 0; r < hidden.size(); ++r)
        hidden.setBit(r, d_view_widget->isRowHidden(r));
    const int count = int(hidden.count(true));
    if (count == 0)
        return 0;

    d_table->beginMacro(tr("%1: mask filtered-out rows").arg(d_table->name()));
    for (int c = 0; c < d_table->columnCount(); ++c) {
        Column *col = d_table->column(c);
        if (!col)
            continue;
        const QBitArray masked = future::Table::rowBits(col->maskedIntervals(), hidden.size());
        col->setMaskedIntervals(future::Table::rowIntervals(masked | hidden));
    }
    d_table->endMacro();
    return count;
}

/* ================== TableViewWidget ================ */

void TableViewWidget::selectAll()
{
    // the original QTableView::selectAll() toggles all cells which is strange behavior IMHO - thzs
    QItemSelectionModel *sel_model = selectionModel();
    QItemSelection sel(
            model()->index(0, 0, QModelIndex()),
            model()->index(model()->rowCount() - 1, model()->columnCount() - 1, QModelIndex()));
    sel_model->select(sel, QItemSelectionModel::Select);
}

void TableViewWidget::updateHeaderGeometry(Qt::Orientation o, int first, int last)
{
    Q_UNUSED(first)
    Q_UNUSED(last)
    if (o != Qt::Horizontal)
        return;
    emit horizontalHeader()->geometriesChanged(); // the height of the header may have changed
}

bool TableViewWidget::event(QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if ((ke->modifiers() == Qt::ControlModifier
             && (ke->key() == Qt::Key_F || ke->key() == Qt::Key_H))
            || (ke->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)
                && ke->key() == Qt::Key_L)
            || ke->key() == Qt::Key_F3) {
            event->accept();
            return true;
        }
    }
    return QTableView::event(event);
}

void TableViewWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        emit advanceCell();
    if (event->key() == Qt::Key_D && event->modifiers() == Qt::ControlModifier) {
        emit fillDownRequested();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_F && event->modifiers() == Qt::ControlModifier) {
        emit findRequested(false);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_H && event->modifiers() == Qt::ControlModifier) {
        emit findRequested(true);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_L
        && event->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
        emit filterRequested();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_F3) {
        emit findNextRequested(!(event->modifiers() & Qt::ShiftModifier));
        event->accept();
        return;
    }
    QTableView::keyPressEvent(event);
}

void TableViewWidget::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() == Qt::ControlModifier) {
        const int delta = event->angleDelta().y() ? event->angleDelta().y() : event->angleDelta().x();
        if (delta != 0) {
            QFont f = font();
            int pt = f.pointSize();
            if (pt <= 0)
                pt = QApplication::font().pointSize();
            if (pt <= 0)
                pt = 10;
            const int next = qBound(6, pt + (delta > 0 ? 1 : -1), 36);
            if (next != pt) {
                f.setPointSize(next);
                setFont(f);
                const int rowH = qMax(16, fontMetrics().height() + 6);
                verticalHeader()->setDefaultSectionSize(rowH);
                viewport()->update();
                emit fontZoomChanged();
            }
        }
        event->accept();
        return;
    }
    QTableView::wheelEvent(event);
}

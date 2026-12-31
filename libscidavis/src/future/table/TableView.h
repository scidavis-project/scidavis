/***************************************************************************
    File                 : TableView.h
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

#ifndef TABLEVIEW_H
#define TABLEVIEW_H

#include <QWidget>
#include <QPointer>
#include <QStringList>
#include <QTableView>
#include <QMessageBox>
#include <QHeaderView>
#include <QSize>
#include <QTabWidget>
#include <QPushButton>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTextEdit>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QScrollArea>
#include "ui_controltabs.h"
#include <QtDebug>
#include <QPointer>
#include "globals.h"
#include "MyWidget.h"
#include "lib/IntervalAttribute.h"

class Column;
namespace future {
class Table;
}
class TableModel;
class TableItemDelegate;
class TableDoubleHeaderView;
class AbstractAspect;

//! Helper class for TableView
class TableViewWidget : public QTableView
{
    Q_OBJECT

public:
    //! Constructor
    TableViewWidget(QWidget *parent = 0) : QTableView(parent) {};

protected:
    //! Overloaded function (cf. Qt documentation)
    virtual bool event(QEvent *event) override;
    virtual void keyPressEvent(QKeyEvent *event);
    virtual void wheelEvent(QWheelEvent *event);

signals:
    void advanceCell();
    void fillDownRequested();
    void findRequested(bool replace);
    void findNextRequested(bool forward);
    void filterRequested();
    void fontZoomChanged();

protected slots:
    //! Cause a repaint of the header
    void updateHeaderGeometry(Qt::Orientation o, int first, int last);
public slots:
    void selectAll();
};

//! View class for Table
class TableView : public MyWidget
{
    Q_OBJECT

public:
    //! Constructor
#ifndef LEGACY_CODE_0_2_x
    TableView(future::Table *table);
#else
    TableView(const QString &label, QWidget *parent = 0, const QString name = 0,
              Qt::WindowFlags f = Qt::Widget);
    void setTable(future::Table *table);
#endif
    //! Destructor
    virtual ~TableView();
    bool isControlTabBarVisible() { return d_control_tabs->isVisible(); }
    //! Show or hide (if on = false) the column comments
    void showComments(bool on = true);
    //! Return whether comments are show currently
    bool areCommentsShown() const;
    //! Show or hide column sparklines
    void showSparklines(bool on = true);
    //! Return whether sparklines are currently shown
    bool areSparklinesShown() const;
    //! Freeze the first N leading columns (0 disables freeze pane)
    void setFrozenColumns(int count);
    //! Return the number of currently frozen leading columns
    int frozenColumns() const { return d_frozen_columns; }
    //! Open the inline Find / Find & Replace bar
    void showFindBar(bool showReplace = false);
    //! Hide the inline Find / Find & Replace bar
    void hideFindBar();
    //! Whether the inline Find / Find & Replace bar is visible
    bool isFindBarVisible() const;
    //! Find next (or previous) matching cell; returns true if found and selects it
    bool findInTable(const QString &pattern, bool forward = true, bool caseSensitive = false,
                     bool regex = false, bool numeric = false, bool selectionOnly = false,
                     int *matchCount = nullptr, int *matchIndex = nullptr);
    //! Replace all matching cells in one undoable step; returns number of replacements
    int replaceInTable(const QString &pattern, const QString &replacement, bool caseSensitive = false,
                       bool regex = false, bool numeric = false, bool selectionOnly = false);
    //! Inline non-destructive Quick AutoFilter bar (hides rows without deleting data)
    void showFilterBar();
    void hideFilterBar();
    bool isFilterBarVisible() const;
    int applyQuickFilter(const QString &colName, const QString &op, const QString &value);
    void clearQuickFilter();
    int visibleRowCount() const;
    bool isRowFiltered(int row) const;
    int maskFilteredRows();
    //! Hide the rows again by the same rule: after a sort the values are in other rows
    void reapplyQuickFilter();
    //! Apply what is typed in the header or on the description page, before the project is saved
    void applyTypedDescription();

    //! \name selection related functions
    //@{
    //! Return how many columns are selected
    /**
     * If full is true, this function only returns the number of fully
     * selected columns.
     */
    int selectedColumnCount(bool full = false);
    //! Return how many columns with the given plot designation are (at least partly) selected
    int selectedColumnCount(SciDAVis::PlotDesignation pd);
    //! Returns true if column 'col' is selected; otherwise false
    /**
     * If full is true, this function only returns true if the whole
     * column is selected.
     */
    bool isColumnSelected(int col, bool full = false);
    //! Return all selected columns
    /**
     * If full is true, this function only returns a column if the whole
     * column is selected.
     */
    QList<Column *> selectedColumns(bool full = false);
    //! Return how many rows are (at least partly) selected
    /**
     * If full is true, this function only returns the number of fully
     * selected rows.
     */
    int selectedRowCount(bool full = false);
    //! Returns true if row 'row' is selected; otherwise false
    /**
     * If full is true, this function only returns true if the whole
     * row is selected.
     */
    bool isRowSelected(int row, bool full = false);
    //! Return the index of the first selected column
    /**
     * If full is true, this function only looks for fully
     * selected columns.
     */
    int firstSelectedColumn(bool full = false);
    //! Return the index of the last selected column
    /**
     * If full is true, this function only looks for fully
     * selected columns.
     */
    int lastSelectedColumn(bool full = false);
    //! Return the index of the first selected row
    /**
     * If full is true, this function only looks for fully
     * selected rows.
     */
    int firstSelectedRow(bool full = false);
    //! Return the index of the last selected row
    /**
     * If full is true, this function only looks for fully
     * selected rows.
     */
    int lastSelectedRow(bool full = false);
    //! Get the complete set of selected rows.
    IntervalAttribute<bool> selectedRows(bool full = false);
    //! Return whether multiple regions are selected
    bool hasMultiSelection();
    //! Return whether a cell is selected
    bool isCellSelected(int row, int col);
    //! Select/Deselect a cell
    void setCellSelected(int row, int col, bool select = true);
    //! Select/Deselect a range of cells
    void setCellsSelected(int first_row, int first_col, int last_row, int last_col,
                          bool select = true);
    //! Determine the current cell (-1 if no cell is designated as the current)
    void getCurrentCell(int *row, int *col);
    //@}

    void setColumnWidth(int col, int width);
    int columnWidth(int col) const;
    bool formulaModeActive() const;

signals:
    //! The user has shown or hidden the comments with the menu
    void commentsToggled(bool on);

public slots:
    void activateFormulaMode(bool on);
    void goToCell(int row, int col);
    void rereadSectionSizes();
    void selectAll();
    void deselectAll();
    void toggleControlTabBar();
    void toggleComments();
    void toggleSparklines();
    void showControlDescriptionTab();
    void showControlTypeTab();
    void showControlFormulaTab();
    void handleHorizontalSectionResized(int logicalIndex, int oldSize, int newSize);
    void goToNextColumn();
    void goToPreviousColumn();
    void fillSelectionDown();
    void openFindBar() { showFindBar(false); }
    void openFindReplaceBar() { showFindBar(true); }
    void freezeCurrentColumns();
    void unfreezeColumns() { setFrozenColumns(0); }

protected slots:
    //! Advance current cell after [Return] or [Enter] was pressed
    void advanceCell();
    void handleHorizontalSectionMoved(int index, int from, int to);
    void handleHorizontalHeaderDoubleClicked(int index);
    //! Make the column, and all selected ones with it, as wide as their contents
    void fitColumns(int index);
    void handleFormatLineEditChange();
    void handleAspectDescriptionChanged(const AbstractAspect *aspect);
    void handleAspectAdded(const AbstractAspect *aspect);
    void handleAspectAboutToBeRemoved(const AbstractAspect *aspect, int index);
    void updateTypeInfo();
    void updateFormatBox();
    void handleHeaderDataChanged(Qt::Orientation orientation, int first, int last);
    void currentColumnChanged(const QModelIndex &current, const QModelIndex &previous);
    void selectionChanged(const QItemSelection &selected, const QItemSelection &deselected);
    void applyDescription();
    void applyType();

protected:
    //! Pointer to the item delegate
    TableItemDelegate *d_delegate;
    //! Pointer to the current underlying model
    TableModel *d_model;

    virtual void changeEvent(QEvent *event);
    void retranslateStrings();
    void setColumnForControlTabs(int col);
    void setColumnsForControlTabs(const QList<Column *> &cols);
    QList<Column *> descriptionTargetColumns() const;
    void updateDescriptionControls();
    bool hasPendingDescriptionChanges() const;
    //! What the description page shows of a column
    struct Description
    {
        QString name, unit, comment;
        SciDAVis::PlotDesignation role;
    };
    //! Subset of Description fields actually edited on the Description page
    struct DescriptionPatch
    {
        bool has_name = false, has_unit = false, has_role = false, has_comment = false;
        QString name, unit, comment;
        SciDAVis::PlotDesignation role = SciDAVis::noDesignation;
        bool any() const { return has_name || has_unit || has_role || has_comment; }
    };
    static Description descriptionOf(const Column *col);
    //! What was edited on the page now; resets the dirty state
    DescriptionPatch takeDescriptionPatch();
    //! Change what is different, in one step of Undo
    void describeColumn(Column *col, Description d);
    void describeColumns(const QList<Column *> &cols, const DescriptionPatch &patch);
    //! Apply what was typed in the description tab and not applied before another column is shown there
    void keepTypedDescription(bool now = false);
    //! Edit the name, the unit or the comment (see TableDoubleHeaderView::Line) of a column in the header
    void editInHeader(int col, int line);

    bool eventFilter(QObject *watched, QEvent *event);

    //! UI with options tabs (description, format, formula etc.)
    Ui::ControlTabs ui;
    //! The table view (first part of the UI)
    TableViewWidget *d_view_widget;
    //! Widget that contains the control tabs UI from #ui
    QWidget *d_control_tabs;
    //! Button to toogle the visibility of #d_tool_box
    QToolButton *d_hide_button;
    QHBoxLayout *d_main_layout;
    TableDoubleHeaderView *d_horizontal_header;
    QPointer<future::Table> d_table;
    //! The column(s) currently shown in the control tabs
    QList<QPointer<Column>> d_tabs_columns;
    //! Where the header was double-clicked
    int d_header_click_y = 0;
    //! The column whose letter of the role was pressed in the header, and where; -1: none
    int d_role_pressed = -1;
    QPoint d_role_press_pos;
    //! Guard against marking fields dirty while populating the control tabs programmatically
    bool d_updating_tabs = false;
    bool d_applying_description = false;
    bool d_name_dirty = false;
    bool d_unit_dirty = false;
    bool d_role_dirty = false;
    bool d_comment_dirty = false;
    //! The field that is open in the header
    QPointer<QLineEdit> d_header_edit;
    //! Inline Find / Find & Replace bar widget
    QWidget *d_find_bar = nullptr;
    QWidget *d_replace_row = nullptr;
    QLineEdit *d_find_edit = nullptr;
    QLineEdit *d_replace_edit = nullptr;
    QCheckBox *d_find_case = nullptr;
    QCheckBox *d_find_regex = nullptr;
    QCheckBox *d_find_numeric = nullptr;
    QCheckBox *d_find_sel_only = nullptr;
    QLabel *d_find_status = nullptr;
    //! What the search has found, in a line that is there only when it has something to say
    void setFindStatus(const QString &text);
    //! Inline Quick AutoFilter bar widget
    QWidget *d_filter_bar = nullptr;
    QComboBox *d_filter_col = nullptr;
    QComboBox *d_filter_op = nullptr;
    QLineEdit *d_filter_val = nullptr;
    QLabel *d_filter_status = nullptr;
    //! The rule that hides rows now: the operator and the value, empty if none; and its column
    QStringList d_quick_filter;
    QPointer<Column> d_quick_filter_column;
    //! Frozen leading columns overlay view
    QTableView *d_frozen_view = nullptr;
    TableDoubleHeaderView *d_frozen_header = nullptr;
    int d_frozen_columns = 0;

    void initFindBar(QWidget *parent);
    void initFilterBar(QWidget *parent);
    void refreshFilterColumns();
    void initFrozenView();
    void syncFrozenColumns();
    void updateFrozenTableGeometry();
    bool cellMatchesQuery(int row, int col, const QString &pattern, bool caseSensitive, bool regex,
                          bool numeric, QString *cellTextOut = nullptr) const;
    bool replaceSingleMatch();

    //! Initialization
    void init();
};

#endif

/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#ifndef ROWFILTER_H
#define ROWFILTER_H

#include <QBitArray>
#include <QDialog>
#include <QList>
#include <QString>

class Column;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace future {
class Table;
}

//! Conditions for the rows of a table; the rows that do not meet them are excluded (masked), not deleted.
/**
 * An empty cell meets only "is empty". Rows without any value do not count.
 */
class RowFilter
{
public:
    enum Op { Equal, NotEqual, Less, LessOrEqual, Greater, GreaterOrEqual, Between, Contains, NotContains, StartsWith,
              Empty, NotEmpty, OpCount };
    struct Condition
    {
        QString column;
        Op op = Equal;
        QString value, value2; //!< as typed; value2 for Between
    };

    bool any = false; //!< one of the conditions is enough
    bool keepExcluded = false; //!< what is excluded already stays so
    QList<Condition> conditions;

    static RowFilter fromJson(const QString &json);
    QString toJson() const; //!< empty without conditions

    //! The rows that meet the conditions; *error tells what is wrong with a condition
    QBitArray passing(const future::Table *table, QString *error) const;
    //! The rows with at least one value
    static QBitArray filled(const future::Table *table);
    //! Text of an operator for the user
    static QString text(Op op);
};

//! Table > Filter rows
class RowFilterDialog : public QDialog
{
    Q_OBJECT
public:
    RowFilterDialog(future::Table *table, QWidget *parent = nullptr);
    RowFilter filter() const;
    //! The button that closed the dialog: exclude the other rows, include all, or copy to a new table
    enum Choice { Apply, IncludeAll, CopyRows };
    Choice choice() const { return d_choice; }

private:
    struct Line
    {
        QWidget *box;
        QComboBox *column, *op, *value, *value2;
        QLabel *and_;
        QPushButton *remove;
    };
    void addLine(const RowFilter::Condition &c = RowFilter::Condition());
    void adjust(const Line &line, bool newColumn);
    void preview();
    void choose(Choice c);

    future::Table *const d_table;
    QList<Line> d_lines;
    QComboBox *d_any;
    QCheckBox *d_keep;
    QLabel *d_count;
    QVBoxLayout *d_box;
    QPushButton *d_apply, *d_copy;
    Choice d_choice = Apply;
};

#endif

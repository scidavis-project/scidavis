/***************************************************************************
    File                 : TableDoubleHeaderView.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Tilman Benkert,
    Email (use @ for *)  : thzs*gmx.net
    Description          : Horizontal header for TableView displaying comments in a second header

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

#ifndef TABLEDOUBLEHEADERVIEW_H
#define TABLEDOUBLEHEADERVIEW_H

#include <QHash>
#include <QHeaderView>
#include <QPointF>
#include <QVector>
#include "TableModel.h"

//! Slave header for TableDoubleHeaderView
/**
 * This class is only to be used by TableDoubleHeaderView.
 * It allows for displaying two horizontal headers in a TableView.
 * A TableCommentsHeaderView displays the column comments
 * in a second header below the normal header. It is completely
 * controlled by a TableDoubleHeaderView object and thus has
 * a master-slave relationship to it. This would be an inner class
 * of TableDoubleHeaderView if Qt allowed this.
 */
class TableCommentsHeaderView : public QHeaderView
{
    Q_OBJECT

public:
    //! role: what is shown, TableModel::CommentRole or TableModel::UnitRole
    TableCommentsHeaderView(QWidget *parent = 0, int role = TableModel::CommentRole);
    virtual ~TableCommentsHeaderView();

    virtual void setModel(QAbstractItemModel *model);

    friend class TableDoubleHeaderView; // access to paintSection (protected)

private:
    int d_role;
};

//! Horizontal header for TableView displaying comments in a second header
/*
 * This class is only to be used by TableView.
 * It allows for displaying two horizontal headers.
 * A TableDoubleHeaderView displays the column name, plot designation, and
 * type icon in a normal QHeaderView and below that a second header
 * which displays the column comments.
 *
 * \sa TableCommentsHeaderView
 * \sa QHeaderView
 */
class TableDoubleHeaderView : public QHeaderView
{
    Q_OBJECT

private:
    TableCommentsHeaderView *d_slave;
    TableCommentsHeaderView *d_units;

    int unitsHeight() const;
    int commentsHeight() const;
    int sparklinesHeight() const;

    struct SparklineCache
    {
        QVector<QPointF> points; // normalized [0,1] x [0,1]
        int validCount = 0;
        bool numeric = false;
    };
    const SparklineCache &sparklineFor(int logicalIndex) const;
    void invalidateSparklines(int first = -1, int last = -1);

public:
    //! The lines of the header, from the top
    enum class Line { Name, Unit, Comment, Sparkline };

    TableDoubleHeaderView(QWidget *parent = 0);
    ~TableDoubleHeaderView();

    virtual void setModel(QAbstractItemModel *model);
    virtual QSize sizeHint() const;
    //! Show or hide (if on = false) the column comments
    void showComments(bool on = true);
    //! Return whether comments are show currently
    bool areCommentsShown() const;
    //! Show or hide column sparklines (mini-plots in the header)
    void showSparklines(bool on = true);
    //! Return whether sparklines are currently shown
    bool areSparklinesShown() const;
    //! The line of the units is there as soon as one column has a unit
    bool areUnitsShown() const;
    //! The line at the height y
    Line lineAt(int y) const;
    //! Where the letter of the role (X, Y, ...) can be clicked; empty for a column without a role
    QRect roleRect(int logicalIndex) const;
    //! Top and height of a line; empty when it is not shown
    QRect lineRect(Line line) const;

public slots:
    // adjust geometry and repaint header
    void refresh();
    // React to a header data change
    void headerDataChanged(Qt::Orientation orientation, int logicalFirst, int logicalLast);

protected slots:
    void sectionsInserted(const QModelIndex &parent, int logicalFirst, int logicalLast);

protected:
    virtual void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const;
    //! The width takes the shown comment into account
    virtual QSize sectionSizeFromContents(int logicalIndex) const;

    //! Flag: show/high column comments
    bool d_show_comments;
    //! Flag: show/hide sparkline mini-plots
    bool d_show_sparklines = false;
    mutable QHash<int, SparklineCache> d_spark_cache;
};

#endif // #ifndef TABLEDOUBLEHEADERVIEW_H

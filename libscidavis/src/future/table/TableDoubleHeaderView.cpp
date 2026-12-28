/***************************************************************************
    File                 : TableDoubleHeaderView.cpp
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

#include "TableDoubleHeaderView.h"
#include "TableCommentsHeaderModel.h"
#include <QApplication>
#include <QEvent>
#include <QLayout>
#include <QPainter>
#include <QRegularExpression>
#include <QStyleOptionHeader>

TableCommentsHeaderView::TableCommentsHeaderView(QWidget *parent, int role)
    : QHeaderView(Qt::Horizontal, parent), d_role(role)
{
}

TableCommentsHeaderView::~TableCommentsHeaderView()
{
    delete model();
}

void TableCommentsHeaderView::setModel(QAbstractItemModel *model)
{
    Q_ASSERT(model->inherits("TableModel"));
    QAbstractItemModel *old_model = QHeaderView::model();
    TableCommentsHeaderModel *new_model =
            new TableCommentsHeaderModel(static_cast<TableModel *>(model), d_role);
    QHeaderView::setModel(new_model);
    QObject::disconnect(
            new_model, SIGNAL(columnsInserted(QModelIndex, int, int)), this,
            SLOT(sectionsInserted(
                    QModelIndex, int,
                    int))); // We have to make sure sectionsInserted is called in the right order
    delete old_model;
}

TableDoubleHeaderView::TableDoubleHeaderView(QWidget *parent) : QHeaderView(Qt::Horizontal, parent)
{
    setDefaultAlignment(Qt::AlignLeft | Qt::AlignTop);
    d_slave = new TableCommentsHeaderView(this);
    d_slave->setDefaultAlignment(Qt::AlignLeft | Qt::AlignTop);
    d_slave->hide(); // painted directly by TableDoubleHeaderView::paintSection
    d_units = new TableCommentsHeaderView(this, TableModel::UnitRole);
    d_units->setDefaultAlignment(Qt::AlignLeft | Qt::AlignTop);
    d_units->hide();
    d_show_comments = true;
    // the only column with a unit may be removed
    connect(this, &QHeaderView::sectionCountChanged, this, &TableDoubleHeaderView::refresh,
            Qt::QueuedConnection);
}

TableDoubleHeaderView::~TableDoubleHeaderView()
{
    delete d_units;
    delete d_slave;
}

QSize TableDoubleHeaderView::sizeHint() const
{
    QSize size = QHeaderView::sizeHint();
    size.setHeight(size.height() + unitsHeight() + commentsHeight());
    return size;
}

void TableDoubleHeaderView::setModel(QAbstractItemModel *model)
{
    Q_ASSERT(model->inherits("TableModel"));
    d_slave->setModel(model);
    d_units->setModel(model);
    QHeaderView::setModel(model);
    connect(model, SIGNAL(headerDataChanged(Qt::Orientation, int, int)), this,
            SLOT(headerDataChanged(Qt::Orientation, int, int)));
}

// "name[X2]": the name, the role and its number
static QRegularExpressionMatch splitRole(const QString &shown)
{
    static const QRegularExpression tagged(QStringLiteral("^(.*)\\[(X|Y|Z|xEr|yEr)(\\d*)\\]$"),
                                           QRegularExpression::DotMatchesEverythingOption);
    return tagged.match(shown);
}

static int roleWidth(QFont font, const QString &tag)
{
    font.setBold(true);
    return QFontMetrics(font).horizontalAdvance(tag) + 8;
}

QRect TableDoubleHeaderView::roleRect(int logicalIndex) const
{
    if (!model() || logicalIndex < 0 || logicalIndex >= count())
        return QRect();
    const QRegularExpressionMatch m = splitRole(
            model()->headerData(logicalIndex, Qt::Horizontal, Qt::DisplayRole).toString());
    if (!m.hasMatch())
        return QRect();
    // the last pixels are the border that changes the width of the column
    const int grip = style()->pixelMetric(QStyle::PM_HeaderGripMargin, nullptr, this);
    const int width = roleWidth(font(), m.captured(2) + m.captured(3));
    const int right = sectionViewportPosition(logicalIndex) + sectionSize(logicalIndex);
    if (sectionSize(logicalIndex) < 2 * (width + grip))
        return QRect(); // a narrow column: hardly any room is left for the click that selects it
    const QRect line = lineRect(Line::Name);
    return QRect(right - width - 2, line.top(), width + 2 - grip, line.height());
}

void TableDoubleHeaderView::paintSection(QPainter *painter, const QRect &rect,
                                         int logicalIndex) const
{
    const QRect master_rect = rect.adjusted(0, 0, 0, -unitsHeight() - commentsHeight());
    // "name[X]" is drawn as the name with a coloured tag for the role (X, Y, Z, error) on the right,
    // like the column header of Origin; the comment (long name) sits in the second line
    const QString shown = model()->headerData(logicalIndex, Qt::Horizontal, Qt::DisplayRole).toString();
    const QRegularExpressionMatch m = splitRole(shown);
    if (!m.hasMatch()) {
        QHeaderView::paintSection(painter, master_rect, logicalIndex);
    } else {
        const QString tag = m.captured(2) + m.captured(3);
        QStyleOptionHeader opt;
        initStyleOptionForIndex(&opt, logicalIndex);
        opt.rect = master_rect;
        opt.text = m.captured(1);
        style()->drawControl(QStyle::CE_HeaderSection, &opt, painter, this);

        QFont f = painter->font();
        f.setBold(true);
        const int tw = roleWidth(f, tag);

        QStyleOptionHeader label = opt;
        if (master_rect.width() > tw + 8)
            label.rect = master_rect.adjusted(6, 0, -(tw + 2), 0); // 6: clear of the stripe
        else
            label.rect = master_rect.adjusted(4, 0, -2, 0);
        style()->drawControl(QStyle::CE_HeaderLabel, &label, painter, this);

        const bool dark = palette().color(QPalette::Window).lightness() < 128;
        QColor c;
        if (m.captured(2) == "X")
            c = dark ? QColor(100, 170, 255) : QColor(46, 117, 204);
        else if (m.captured(2) == "Y")
            c = dark ? QColor(235, 115, 80) : QColor(201, 82, 48);
        else if (m.captured(2) == "Z")
            c = dark ? QColor(78, 196, 130) : QColor(46, 150, 90);
        else
            c = dark ? QColor(225, 180, 65) : QColor(176, 132, 20); // errors
        // the role: a coloured stripe on the left edge of the column and the letter on the right
        // (a filled box with an "X" looked like a close button)
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(c);
        painter->drawRect(QRect(master_rect.left(), master_rect.top() + 2, 3, master_rect.height() - 4));
        painter->setFont(f);
        painter->setPen(c);
        painter->drawText(QRect(master_rect.right() - tw, master_rect.top(), tw - 2, master_rect.height()),
                          Qt::AlignRight | Qt::AlignVCenter, tag);
        painter->restore();
    }
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    int top = rect.top() + QHeaderView::sizeHint().height();
    if (const int height = unitsHeight(); height > 0 && top < rect.bottom()) {
        const QRect unit_rect(rect.left(), top, rect.width(), height);
        QStyleOptionHeader opt;
        initStyleOptionForIndex(&opt, logicalIndex);
        opt.rect = unit_rect;
        opt.text.clear();
        opt.icon = QIcon();
        style()->drawControl(QStyle::CE_HeaderSection, &opt, painter, this);

        painter->save();
        // subtle tinted band so the Unit row stands out from Name and Comment (as in Origin)
        painter->fillRect(unit_rect.adjusted(0, 0, -1, -1),
                          dark ? QColor(100, 170, 255, 22) : QColor(46, 117, 204, 18));
        const QString unit =
                model()->headerData(logicalIndex, Qt::Horizontal, TableModel::UnitRole).toString();
        if (!unit.isEmpty()) {
            QFont uf = painter->font();
            uf.setItalic(true);
            painter->setFont(uf);
            painter->setPen(dark ? QColor(140, 195, 255) : QColor(36, 92, 165));
            const QRect text_rect = unit_rect.adjusted(6, 0, -4, 0);
            const QString shown_unit =
                    QFontMetrics(uf).elidedText("[" + unit + "]", Qt::ElideRight, text_rect.width());
            painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, shown_unit);
        }
        painter->restore();
        top += height;
    }
    if (d_show_comments && top < rect.bottom()) {
        const QRect comment_rect(QPoint(rect.left(), top), rect.bottomRight());
        QStyleOptionHeader opt;
        initStyleOptionForIndex(&opt, logicalIndex);
        opt.rect = comment_rect;
        opt.text.clear();
        opt.icon = QIcon();
        style()->drawControl(QStyle::CE_HeaderSection, &opt, painter, this);

        const QString comment =
                model()->headerData(logicalIndex, Qt::Horizontal, TableModel::CommentRole)
                        .toString();
        if (!comment.isEmpty()) {
            painter->save();
            const QColor fg = palette().color(QPalette::ButtonText);
            const QColor bg = palette().color(QPalette::Window);
            const QColor muted((fg.red() * 3 + bg.red()) / 4, (fg.green() * 3 + bg.green()) / 4,
                               (fg.blue() * 3 + bg.blue()) / 4);
            painter->setPen(muted);
            const QRect text_rect = comment_rect.adjusted(6, 0, -4, 0);
            const QString first_line = comment.section('\n', 0, 0);
            const QString shown_comment = QFontMetrics(painter->font())
                                                  .elidedText(first_line, Qt::ElideRight,
                                                              text_rect.width());
            painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, shown_comment);
            painter->restore();
        }
    }
}

bool TableDoubleHeaderView::areCommentsShown() const
{
    return d_show_comments;
}

bool TableDoubleHeaderView::areUnitsShown() const
{
    if (!model())
        return false;
    for (int i = 0; i < model()->columnCount(); i++)
        if (!model()->headerData(i, Qt::Horizontal, TableModel::UnitRole).toString().isEmpty())
            return true;
    return false;
}

int TableDoubleHeaderView::unitsHeight() const
{
    return areUnitsShown() ? d_units->sizeHint().height() : 0;
}

int TableDoubleHeaderView::commentsHeight() const
{
    return d_show_comments ? d_slave->sizeHint().height() : 0;
}

QRect TableDoubleHeaderView::lineRect(Line line) const
{
    const int units = unitsHeight();
    const int below = units + commentsHeight();
    const int name = below > 0 ? qMin(height(), QHeaderView::sizeHint().height()) : height();
    switch (line) {
    case Line::Unit:
        return QRect(0, name, width(), units);
    case Line::Comment:
        return QRect(0, name + units, width(), d_show_comments ? height() - name - units : 0);
    default:
        return QRect(0, 0, width(), name);
    }
}

TableDoubleHeaderView::Line TableDoubleHeaderView::lineAt(int y) const
{
    for (Line line : { Line::Unit, Line::Comment }) {
        const QRect r = lineRect(line);
        if (r.height() > 0 && y >= r.top() && y <= r.bottom())
            return line;
    }
    return Line::Name;
}

QSize TableDoubleHeaderView::sectionSizeFromContents(int logicalIndex) const
{
    QSize size = QHeaderView::sectionSizeFromContents(logicalIndex);
    // only the width: the height of one line is needed by sizeHint() and paintSection().
    // A long remark does not make the column wider than 300.
    if (d_show_comments)
        size.setWidth(qMax(size.width(),
                           qMin(300, d_slave->sectionSizeFromContents(logicalIndex).width())));
    if (areUnitsShown()) {
        const QString unit =
                model()->headerData(logicalIndex, Qt::Horizontal, TableModel::UnitRole).toString();
        if (!unit.isEmpty()) {
            QFont uf = font();
            uf.setItalic(true);
            size.setWidth(qMax(size.width(), QFontMetrics(uf).horizontalAdvance("[" + unit + "]") + 14));
        }
    }
    return size;
}

void TableDoubleHeaderView::showComments(bool on)
{
    d_show_comments = on;
    refresh();
}

void TableDoubleHeaderView::refresh()
{
    // the height changes with the comment line: the table asks for sizeHint() again. Widths are not
    // touched: stretching the last section for this left a selected column as wide as the view
    emit geometriesChanged();
    update();
}

void TableDoubleHeaderView::headerDataChanged(Qt::Orientation orientation, int logicalFirst,
                                              int logicalLast)
{
    Q_UNUSED(logicalFirst);
    Q_UNUSED(logicalLast);
    if (orientation == Qt::Horizontal)
        refresh();
}

void TableDoubleHeaderView::sectionsInserted(const QModelIndex &parent, int logicalFirst,
                                             int logicalLast)
{
    d_slave->sectionsInserted(parent, logicalFirst, logicalLast);
    d_units->sectionsInserted(parent, logicalFirst, logicalLast);
    QHeaderView::sectionsInserted(parent, logicalFirst, logicalLast);
    Q_ASSERT(d_slave->count() == QHeaderView::count());
}

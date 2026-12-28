/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#include "RowFilter.h"

#include "core/column/Column.h"
#include "future_Table.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>
#include <functional>

using Mode = SciDAVis::ColumnMode;
using Test = std::function<bool(int)>;

static bool toNumber(const QString &text, double *value)
{
    const QString s = text.trimmed();
    bool ok = false;
    // a point in every language of the program; "1,000" is not a number either
    *value = s.contains(',') ? 0 : QLocale::c().toDouble(s, &ok);
    return ok && !std::isnan(*value);
}

// what was typed for a column of dates; without a time it means the whole day, without a date every day
struct Moment
{
    QDate date;
    QTime time;
    bool valid() const { return date.isValid() || time.isValid(); }
    // -1, 0, 1: the cell is before, in, after it
    int compare(const QDateTime &cell) const
    {
        if (date.isValid() && cell.date() != date)
            return cell.date() < date ? -1 : 1;
        if (!time.isValid() || cell.time() == time)
            return 0;
        return cell.time() < time ? -1 : 1;
    }
};

static Moment toMoment(const QString &text)
{
    const QString s = text.trimmed().replace('T', ' ');
    static const QStringList dates { "yyyy-MM-dd", "yyyy-M-d", "dd.MM.yyyy", "d.M.yyyy", "yyyy/MM/dd" };
    static const QStringList times { "hh:mm", "h:mm", "hh:mm:ss", "h:mm:ss", "hh:mm:ss.zzz" };
    Moment m;
    const QString day = s.section(' ', 0, 0), hour = s.contains(' ') ? s.section(' ', 1).trimmed() : s;
    for (const QString &f : dates)
        if (!m.date.isValid())
            m.date = QDate::fromString(day, f);
    for (const QString &f : times)
        if (!m.time.isValid())
            m.time = QTime::fromString(hour, f);
    if (s.contains(' ') && !(m.date.isValid() && m.time.isValid()))
        return Moment();
    return m;
}

static bool holds(RowFilter::Op op, int order)
{
    switch (op) {
    case RowFilter::Equal:
        return order == 0;
    case RowFilter::NotEqual:
        return order != 0;
    case RowFilter::Less:
        return order < 0;
    case RowFilter::LessOrEqual:
        return order <= 0;
    case RowFilter::Greater:
        return order > 0;
    case RowFilter::GreaterOrEqual:
        return order >= 0;
    default:
        return false;
    }
}

static int compareNumbers(double a, double b)
{
    // 0.1 + 0.2 is 0.3 for the one who typed it
    if (a == b || std::fabs(a - b) <= 1e-12 * std::max(std::fabs(a), std::fabs(b)))
        return 0;
    return a < b ? -1 : 1;
}

// the test for the rows of a column; the row has a value
static Test testOf(const RowFilter::Condition &c, const Column *col, QString *error)
{
    using F = RowFilter;
    auto wrong = [&](const QString &value) {
        *error = value.trimmed().isEmpty()
                ? RowFilterDialog::tr("Column \"%1\": a value is missing.").arg(c.column)
                : (col->columnMode() == Mode::DateTime
                           ? RowFilterDialog::tr("Column \"%1\": \"%2\" is not a date or a time.")
                           : RowFilterDialog::tr("Column \"%1\": \"%2\" is not a number.")).arg(c.column, value);
        return Test();
    };
    if (c.op == F::Contains || c.op == F::NotContains || c.op == F::StartsWith) {
        if (c.value.isEmpty())
            return wrong(c.value);
        return [=](int row) {
            const QString s = col->asStringColumn()->textAt(row);
            return c.op == F::StartsWith ? s.startsWith(c.value, Qt::CaseInsensitive)
                                         : s.contains(c.value, Qt::CaseInsensitive) == (c.op == F::Contains);
        };
    }
    if (col->columnMode() == Mode::DateTime) {
        const Moment a = toMoment(c.value), b = toMoment(c.value2);
        if (!a.valid())
            return wrong(c.value);
        if (c.op == F::Between && !b.valid())
            return wrong(c.value2);
        return [=](int row) {
            const QDateTime t = col->dateTimeAt(row);
            if (!t.isValid())
                return false;
            return c.op == F::Between ? a.compare(t) >= 0 && b.compare(t) <= 0 : holds(c.op, a.compare(t));
        };
    }
    double a = 0, b = 0;
    const bool number = toNumber(c.value, &a);
    if (col->columnMode() == Mode::Text && (c.op == F::Equal || c.op == F::NotEqual))
        return [=](int row) {
            const QString s = col->textAt(row);
            double v = 0;
            const bool same = s.trimmed() == c.value.trimmed()
                    || (number && toNumber(s, &v) && compareNumbers(v, a) == 0);
            return same == (c.op == F::Equal);
        };
    if (!number)
        return wrong(c.value);
    if (c.op == F::Between && !toNumber(c.value2, &b))
        return wrong(c.value2);
    return [=](int row) {
        double v = col->columnMode() == Mode::Text ? 0 : col->valueAt(row);
        if (col->columnMode() == Mode::Text ? !toNumber(col->textAt(row), &v) : std::isnan(v))
            return false;
        return c.op == F::Between ? compareNumbers(v, std::min(a, b)) >= 0 && compareNumbers(v, std::max(a, b)) <= 0
                                  : holds(c.op, compareNumbers(v, a));
    };
}

static bool hasValue(const Column *col, int row)
{
    return row < col->rowCount() && !col->isInvalid(row)
            && !(col->columnMode() == Mode::Text && col->textAt(row).isEmpty());
}

QBitArray RowFilter::filled(const future::Table *table)
{
    QBitArray rows(table->rowCount());
    for (int c = 0; c < table->columnCount(); ++c)
        for (int i = 0; i < rows.size(); ++i)
            if (!rows.testBit(i) && hasValue(table->column(c), i))
                rows.setBit(i);
    return rows;
}

QBitArray RowFilter::passing(const future::Table *table, QString *error) const
{
    QBitArray rows(table->rowCount(), !any || conditions.isEmpty());
    for (const Condition &c : conditions) {
        const Column *col = table->column(c.column, false);
        if (!col) {
            *error = RowFilterDialog::tr("There is no column \"%1\".").arg(c.column);
            return QBitArray();
        }
        const bool onlyEmpty = c.op == Empty || c.op == NotEmpty;
        const Test test = onlyEmpty ? Test() : testOf(c, col, error);
        if (!onlyEmpty && !test)
            return QBitArray();
        for (int i = 0; i < rows.size(); ++i) {
            if (rows.testBit(i) == any) // decided by the conditions before
                continue;
            const bool value = hasValue(col, i);
            rows.setBit(i, onlyEmpty ? value == (c.op == NotEmpty) : value && test(i));
        }
    }
    return rows & filled(table);
}

QString RowFilter::text(Op op)
{
    switch (op) {
    case Equal:
        return "=";
    case NotEqual:
        return QString::fromUtf8("≠");
    case Less:
        return "<";
    case LessOrEqual:
        return QString::fromUtf8("≤");
    case Greater:
        return ">";
    case GreaterOrEqual:
        return QString::fromUtf8("≥");
    case Between:
        return RowFilterDialog::tr("between");
    case Contains:
        return RowFilterDialog::tr("contains");
    case NotContains:
        return RowFilterDialog::tr("does not contain");
    case StartsWith:
        return RowFilterDialog::tr("starts with");
    case Empty:
        return RowFilterDialog::tr("is empty");
    case NotEmpty:
        return RowFilterDialog::tr("is not empty");
    default:
        return QString();
    }
}

// names for the file: they must not change
static const char *const opNames[RowFilter::OpCount] = { "eq", "ne", "lt", "le", "gt", "ge", "between", "contains",
                                                         "not_contains", "starts", "empty", "not_empty" };

QString RowFilter::toJson() const
{
    if (conditions.isEmpty())
        return QString();
    QJsonArray list;
    for (const Condition &c : conditions)
        list << QJsonObject { { "column", c.column }, { "op", opNames[c.op] }, { "value", c.value }, { "value2", c.value2 } };
    return QString::fromUtf8(QJsonDocument(QJsonObject { { "any", any }, { "conditions", list } })
                                     .toJson(QJsonDocument::Compact));
}

RowFilter RowFilter::fromJson(const QString &json)
{
    RowFilter f;
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    f.any = o.value("any").toBool();
    for (const QJsonValue &v : o.value("conditions").toArray()) {
        Condition c;
        c.column = v["column"].toString();
        for (int i = 0; i < OpCount; ++i)
            if (v["op"].toString() == opNames[i])
                c.op = Op(i);
        c.value = v["value"].toString();
        c.value2 = v["value2"].toString();
        f.conditions << c;
    }
    return f;
}

// ---- the dialog -----------------------------------------------------------------------------------------
RowFilterDialog::RowFilterDialog(future::Table *table, QWidget *parent) : QDialog(parent), d_table(table)
{
    setObjectName("RowFilterDialog");
    setWindowTitle(tr("Filter rows") + " - " + table->name());
    auto *info = new QLabel(tr("The other rows stay in the table, but graphs, fits and statistics leave them out."), this);
    info->setWordWrap(true);
    d_any = new QComboBox(this);
    d_any->setObjectName("any");
    d_any->addItem(tr("all conditions hold"));
    d_any->addItem(tr("at least one condition holds"));
    auto *head = new QHBoxLayout;
    head->addWidget(new QLabel(tr("Keep the rows where"), this));
    head->addWidget(d_any);
    head->addStretch();
    d_box = new QVBoxLayout;
    auto *more = new QPushButton(tr("&Add a condition"), this);
    more->setObjectName("add");
    more->setAutoDefault(false);
    auto *moreLine = new QHBoxLayout;
    moreLine->addWidget(more);
    moreLine->addStretch();
    d_keep = new QCheckBox(tr("&Keep out what is excluded now"), this);
    d_keep->setObjectName("keepExcluded");
    d_keep->setToolTip(tr("Off: rows that were excluded as a whole are judged anew. Single cells that are excluded "
                          "stay so in any case."));
    d_count = new QLabel(this);
    d_count->setObjectName("count");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    d_apply = buttons->addButton(tr("&Filter"), QDialogButtonBox::AcceptRole);
    d_apply->setObjectName("apply");
    d_apply->setDefault(true);
    d_copy = buttons->addButton(tr("&Copy to a new table"), QDialogButtonBox::ActionRole);
    d_copy->setObjectName("copy");
    auto *all = buttons->addButton(tr("&Include all"), QDialogButtonBox::ResetRole);
    all->setObjectName("includeAll");
    all->setToolTip(tr("Nothing is excluded from the table any more, neither rows nor single cells"));
    all->setAutoDefault(false);
    d_copy->setAutoDefault(false);

    auto *l = new QVBoxLayout(this);
    l->addWidget(info);
    l->addLayout(head);
    l->addLayout(d_box);
    l->addLayout(moreLine);
    l->addStretch();
    l->addWidget(d_keep);
    l->addWidget(d_count);
    l->addWidget(buttons);
    setMinimumWidth(560);

    const RowFilter f = RowFilter::fromJson(table->rowFilter());
    d_any->setCurrentIndex(f.any);
    for (const RowFilter::Condition &c : f.conditions)
        addLine(c);
    if (d_lines.isEmpty())
        addLine();
    connect(more, &QPushButton::clicked, this, [this]() {
        addLine();
        preview();
    });
    connect(d_any, &QComboBox::currentIndexChanged, this, &RowFilterDialog::preview);
    connect(d_keep, &QCheckBox::toggled, this, &RowFilterDialog::preview);
    connect(d_apply, &QPushButton::clicked, this, [this]() { choose(Apply); });
    connect(d_copy, &QPushButton::clicked, this, [this]() { choose(CopyRows); });
    connect(all, &QPushButton::clicked, this, [this]() { choose(IncludeAll); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    preview();
    d_lines.first().value->setFocus();
}

void RowFilterDialog::choose(Choice c)
{
    d_choice = c;
    accept();
}

void RowFilterDialog::addLine(const RowFilter::Condition &c)
{
    Line line;
    line.box = new QWidget(this);
    auto *l = new QHBoxLayout(line.box);
    l->setContentsMargins(0, 0, 0, 0);
    auto combo = [&](const char *name, int stretch) {
        auto *b = new QComboBox(line.box);
        b->setObjectName(name);
        l->addWidget(b, stretch);
        return b;
    };
    line.column = combo("column", 2);
    for (int i = 0; i < d_table->columnCount(); ++i)
        line.column->addItem(d_table->column(i)->name());
    line.op = combo("op", 0);
    line.value = combo("value", 2);
    line.and_ = new QLabel(tr("and", "between ... and ..."), line.box);
    l->addWidget(line.and_);
    line.value2 = combo("value2", 2);
    for (QComboBox *b : { line.value, line.value2 }) {
        b->setEditable(true);
        b->setInsertPolicy(QComboBox::NoInsert);
        b->setMinimumContentsLength(8);
        b->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    }
    line.remove = new QPushButton(QString::fromUtf8("✕"), line.box);
    line.remove->setObjectName("remove");
    line.remove->setToolTip(tr("Remove the condition"));
    line.remove->setAutoDefault(false);
    line.remove->setFixedWidth(28);
    l->addWidget(line.remove);
    d_box->addWidget(line.box);
    d_lines << line;

    if (!c.column.isEmpty()) {
        if (line.column->findText(c.column) < 0) // it is gone; the message below tells so
            line.column->addItem(c.column);
        line.column->setCurrentText(c.column);
    } else if (d_lines.size() > 1)
        line.column->setCurrentIndex(d_lines[d_lines.size() - 2].column->currentIndex());
    adjust(line, true);
    line.op->setCurrentIndex(qMax(0, line.op->findData(int(c.op))));
    adjust(line, false);
    line.value->setEditText(c.value);
    line.value2->setEditText(c.value2);

    connect(line.column, &QComboBox::currentIndexChanged, this, [this, line]() {
        adjust(line, true);
        preview();
    });
    connect(line.op, &QComboBox::currentIndexChanged, this, [this, line]() {
        adjust(line, false);
        preview();
    });
    for (QComboBox *b : { line.value, line.value2 })
        connect(b, &QComboBox::editTextChanged, this, &RowFilterDialog::preview);
    connect(line.remove, &QPushButton::clicked, this, [this, line]() {
        for (int i = 0; i < d_lines.size(); ++i)
            if (d_lines[i].box == line.box)
                d_lines.removeAt(i);
        line.box->hide();
        line.box->deleteLater();
        preview();
        adjustSize();
    });
}

void RowFilterDialog::adjust(const Line &line, bool newColumn)
{
    if (newColumn) {
        const Column *col = d_table->column(line.column->currentText(), false);
        const bool text = col && col->columnMode() == Mode::Text;
        const QSignalBlocker b1(line.op), b2(line.value), b3(line.value2);
        const QVariant op = line.op->currentData();
        line.op->clear();
        for (int i = 0; i < RowFilter::OpCount; ++i) {
            const bool words = i == RowFilter::Contains || i == RowFilter::NotContains || i == RowFilter::StartsWith;
            if (!words || text)
                line.op->addItem(RowFilter::text(RowFilter::Op(i)), i);
        }
        line.op->setCurrentIndex(qMax(0, line.op->findData(op)));
        // the values of a column of text to choose from
        QStringList values;
        for (int i = 0; text && i < col->rowCount() && i < 100000 && values.size() < 200; ++i)
            if (const QString s = col->textAt(i); !s.isEmpty() && !values.contains(s))
                values << s;
        values.sort(Qt::CaseInsensitive);
        for (QComboBox *b : { line.value, line.value2 }) {
            const QString typed = b->currentText();
            b->clear();
            b->addItems(values);
            b->setEditText(typed);
        }
        const QString hint = col && col->columnMode() == Mode::DateTime ? "2026-12-31 23:59" : QString();
        line.value->lineEdit()->setPlaceholderText(hint);
        line.value2->lineEdit()->setPlaceholderText(hint);
    }
    const int op = line.op->currentData().toInt();
    line.value->setVisible(op != RowFilter::Empty && op != RowFilter::NotEmpty);
    line.and_->setVisible(op == RowFilter::Between);
    line.value2->setVisible(op == RowFilter::Between);
}

RowFilter RowFilterDialog::filter() const
{
    RowFilter f;
    f.any = d_any->currentIndex() == 1;
    f.keepExcluded = d_keep->isChecked();
    for (const Line &l : d_lines) {
        RowFilter::Condition c;
        c.column = l.column->currentText();
        c.op = RowFilter::Op(l.op->currentData().toInt());
        if (c.op != RowFilter::Empty && c.op != RowFilter::NotEmpty)
            c.value = l.value->currentText();
        if (c.op == RowFilter::Between)
            c.value2 = l.value2->currentText();
        f.conditions << c;
    }
    return f;
}

void RowFilterDialog::preview()
{
    QString error;
    const RowFilter f = filter();
    QBitArray rows = f.passing(d_table, &error);
    if (f.keepExcluded && error.isEmpty())
        rows &= ~future::Table::rowBits(d_table->excludedRows(), rows.size());
    const qsizetype n = rows.count(true);
    d_count->setText(!error.isEmpty() ? error
                                      : tr("%1 of %2 rows stay").arg(n).arg(RowFilter::filled(d_table).count(true)));
    d_apply->setEnabled(error.isEmpty() && !d_lines.isEmpty());
    d_copy->setEnabled(error.isEmpty() && n > 0);
}

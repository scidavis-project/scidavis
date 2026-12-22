/***************************************************************************
    File                 : AsciiTableImportFilter.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2008-2009 Knut Franke
    Email (use @ for *)  : Knut.Franke*gmx.net
    Description          : Import an ASCII file as Table.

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

#include "table/AsciiTableImportFilter.h"
#include "table/future_Table.h"
#include "lib/IntervalAttribute.h"
#include "core/column/Column.h"
#include "core/datatypes/String2DoubleFilter.h"

#include <QTextStream>
#include <QTextCodec>
#include <QStringList>
#include <QLocale>

#include <vector>
#include <iostream>
using namespace std;

QStringList AsciiTableImportFilter::fileExtensions() const
{
    return QStringList() << "txt"
                         << "csv"
                         << "dat";
}

namespace {
// redirect to QIODevice's readLine so that we can override it to handle '\r' line terminators
struct SciDaVisTextStream
{
    QIODevice &input;
    bool good;
    operator bool() const { return good; }
    enum { none, simplify, trim } whiteSpaceTreatment;
    QString separator;
    bool first = true;
    SciDaVisTextStream(QIODevice &inp, const QString &sep)
        : input(inp), good(true), whiteSpaceTreatment(none), separator(sep)
    {
    }

    // comment lines (# ..., % ..., // ...) are skipped while skipComments is set; the last one seen
    // is kept: gnuplot/matlab style files often put the column names there
    bool skipComments = false;
    QString lastComment;
    bool seenData = false;
    static bool isComment(const QString &line)
    {
        const QString t = line.trimmed();
        return t.startsWith('#') || t.startsWith('%') || t.startsWith(QLatin1String("//"));
    }

    // column names from the header comment, or an empty list if it does not fit n columns
    QStringList commentNames(int n) const
    {
        QString h = lastComment.trimmed();
        while (!h.isEmpty() && (h[0] == '#' || h[0] == '%' || h[0] == '/'))
            h.remove(0, 1);
        h = h.trimmed();
        QStringList names = h.split(separator);
        if (names.size() != n)
            names = h.simplified().split(' ');
        if (names.size() != n)
            return QStringList();
        for (QString &s : names)
            s = s.trimmed();
        return names;
    }

    QStringList readRow()
    {
        for (;;) {
            bool eof = false;
            QString raw;
            QStringList row = readRawRow(raw, eof);
            if (skipComments && !eof && isComment(raw)) {
                if (!seenData)
                    lastComment = raw;
                continue;
            }
            seenData = true;
            return row;
        }
    }

    QStringList readRawRow(QString &raw, bool &eof)
    {
        char c;
        QByteArray bytes;

        while ((good = input.getChar(&c)))
            switch (c) {
            case '\r':
                if (input.getChar(&c) && c != '\n') // eat \n following \r
                    input.ungetChar(c);
                goto breakLoop;
            case '\n':
                goto breakLoop;
            default:
                bytes += c;
            };
    breakLoop:
        // UTF-8 (with or without BOM) is read as UTF-8; a file that is not valid UTF-8 falls back
        // to the system 8-bit code page (old cp1251 / latin1 data files)
        if (first) {
            first = false;
            if (bytes.startsWith("\xEF\xBB\xBF"))
                bytes.remove(0, 3);
        }
        QString r;
        {
            QTextCodec::ConverterState st;
            r = QTextCodec::codecForName("UTF-8")->toUnicode(bytes.constData(), bytes.size(), &st);
            if (st.invalidChars > 0)
                r = QString::fromLocal8Bit(bytes);
        }
        raw = r;
        eof = !good && bytes.isEmpty();
        switch (whiteSpaceTreatment) {
        case none:
            return r.split(separator);
        case simplify:
            return r.simplified().split(separator);
        case trim:
            return r.trimmed().split(separator);
        default:
            return QStringList();
        }
    }
};

// Number parsing for import. With the default "C" locale the DOT is the decimal separator no
// matter what the system locale is, and a comma is accepted as a decimal comma as well:
//   1.5 -> 1.5,  1,5 -> 1.5,  1,234.5 -> 1234.5 (comma = thousands, because a dot is present).
// An explicitly chosen locale (German, French, system) is used as is.
static double parseDotFirst(const QString &text)
{
    QString t = text.trimmed();
    t.replace(QChar(0x2212), QLatin1Char('-')); // typographic minus
    t.remove(QChar(0x00A0));                    // no-break space used as thousands separator
    if (t.contains(QLatin1Char(','))) {
        if (t.contains(QLatin1Char('.')))
            t.remove(QLatin1Char(','));
        else
            t.replace(QLatin1Char(','), QLatin1Char('.'));
    }
    return QLocale::c().toDouble(t); // 0.0 for empty / non-numeric text, like before
}

template<class C>
C conv(const QString &x, const QLocale &loc);
template<>
QString conv<QString>(const QString &x, const QLocale &)
{
    return x;
}
template<>
qreal conv<qreal>(const QString &x, const QLocale &loc)
{
    if (loc.name() == QLocale::c().name())
        return (qreal)parseDotFirst(x);
    return (qreal)(loc.toDouble(x));
}

template<class T>
struct AP : public std::unique_ptr<T>
{
    AP() : std::unique_ptr<T>(new T) { }
    AP(const AP &x) : std::unique_ptr<T>(new T(*x)) { }
};

template<class C>
void readCols(QList<Column *> &cols, SciDaVisTextStream &stream, bool readColNames,
              const QLocale &loc)
{
    QStringList row, column_names;
    int i;

    // read first row
    row = stream.readRow();

    int dataSize = row.size();
    vector<AP<C>> data(dataSize);
    vector<IntervalAttribute<bool>> invalid_cells(row.size());

    // a "# x y" header comment in front of the data names the columns, so the first row is data
    if (readColNames && !stream.lastComment.isEmpty()
        && !stream.commentNames(row.size()).isEmpty()) {
        column_names = stream.commentNames(row.size());
        readColNames = false;
        for (i = 0; i < row.size(); ++i)
            *data[i] << conv<typename C::value_type>(row[i], loc);
    } else if (readColNames)
        column_names = row;
    else
        for (i = 0; i < row.size(); ++i) {
            column_names << QString::number(i + 1);
            *data[i] << conv<typename C::value_type>(row[i], loc);
        }

    // read rest of data
    while (stream) {
        row = stream.readRow();
        if (stream || (row != QStringList(""))) {
            for (i = 0; i < row.size() && i < dataSize; ++i)
                *data[i] << conv<typename C::value_type>(row[i], loc);
            // some rows might have too few columns (re-use value of i from above loop)
            for (; i < dataSize; ++i) {
                invalid_cells[i].setValue(data[i]->size(), true);
                *data[i] << conv<typename C::value_type>("", loc);
            }
        }
    }

    for (i = 0; i < dataSize; ++i) {
        cols << new Column(std::move(column_names[i]), unique_ptr<C>(std::move(data[i])),
                           std::move(invalid_cells[i]));
        if (i == 0)
            cols.back()->setPlotDesignation(SciDAVis::X);
        else
            cols.back()->setPlotDesignation(SciDAVis::Y);
    }
}

}

AbstractAspect *AsciiTableImportFilter::importAspect(QIODevice &input)
{
    SciDaVisTextStream stream(input, d_separator);
    if (d_simplify_whitespace)
        stream.whiteSpaceTreatment = SciDaVisTextStream::simplify;
    else if (d_trim_whitespace)
        stream.whiteSpaceTreatment = SciDaVisTextStream::trim;

    // skip ignored lines
    for (int i = 0; i < d_ignored_lines; i++)
        stream.readRow();
    stream.skipComments = true;

    // build a Table from the gathered data
    QList<Column *> cols;
    if (d_convert_to_numeric)
        readCols<QVector<qreal>>(cols, stream, d_first_row_names_columns, d_numeric_locale);
    else
        readCols<QStringList>(cols, stream, d_first_row_names_columns, d_numeric_locale);

    // "# x  y  err" header comment: use it for the column names when the first row is data
    if (!d_first_row_names_columns && !stream.lastComment.isEmpty()) {
        QString h = stream.lastComment.trimmed();
        while (!h.isEmpty() && (h[0] == '#' || h[0] == '%' || h[0] == '/'))
            h.remove(0, 1);
        h = h.trimmed();
        QStringList names = h.split(d_separator);
        if (names.size() != cols.size())
            names = h.simplified().split(' ');
        if (names.size() == cols.size())
            for (int i = 0; i < cols.size(); ++i)
                if (!names[i].trimmed().isEmpty())
                    cols[i]->setName(names[i].trimmed());
    }

    // renaming will be done by the kernel
    future::Table *result = new future::Table(0, 0, tr("Table"));
    result->appendColumns(cols);
    return result;
}

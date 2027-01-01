/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#include "lib/DateNames.h"

#include <QHash>
#include <QList>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

namespace {

// English is the C locale: the names that projects, scripts and files of data had before
QLocale s_locale = QLocale::c();
QHash<QString, int> s_months, s_days; // names as normal() writes them

// "П'ятниця" is the same as "пʼятниця", "січ" as "січ."
QString normal(const QString &name)
{
    QString s = name.trimmed().toCaseFolded();
    for (const QChar c : { QChar('\''), QChar('`'), QChar(0x2018), QChar(0x2019) })
        s.replace(c, QChar(0x02BC));
    while (s.endsWith('.'))
        s.chop(1);
    return s;
}

QString nameOfMonth(const QLocale &locale, int n, QLocale::FormatType type, bool alone)
{
    return alone ? locale.standaloneMonthName(n, type) : locale.monthName(n, type);
}

QString nameOfDay(const QLocale &locale, int n, QLocale::FormatType type, bool alone)
{
    return alone ? locale.standaloneDayName(n, type) : locale.dayName(n, type);
}

QStringList allNames(bool months, int n)
{
    QStringList names;
    for (const QLocale &locale : { QLocale::c(), s_locale })
        for (const QLocale::FormatType type : { QLocale::LongFormat, QLocale::ShortFormat })
            for (const bool alone : { true, false })
                names << (months ? nameOfMonth(locale, n, type, alone) : nameOfDay(locale, n, type, alone));
    return names;
}

void fillNames()
{
    s_months.clear();
    s_days.clear();
    for (int n = 1; n <= 12; ++n)
        for (const QString &name : allNames(true, n))
            s_months.insert(normal(name), n);
    for (int n = 1; n <= 7; ++n)
        for (const QString &name : allNames(false, n))
            s_days.insert(normal(name), n);
}

bool isEnglish()
{
    return s_locale == QLocale::c();
}

bool hasNames(const QString &format)
{
    return format.contains(QLatin1String("MMM")) || format.contains(QLatin1String("ddd"));
}

struct Piece
{
    QString text; //!< "MMMM", "yyyy", or the text between them without its quotes
    bool literal;
    QString source; //!< as it stands in the format
    bool month() const { return !literal && text.startsWith(QLatin1String("MMM")); }
    bool day() const { return !literal && text.startsWith(QLatin1String("ddd")); }
    bool dayNumber() const { return !literal && (text == QLatin1String("d") || text == QLatin1String("dd")); }
    QLocale::FormatType type() const { return text.size() == 4 ? QLocale::LongFormat : QLocale::ShortFormat; }
};

QList<Piece> pieces(const QString &format)
{
    QList<Piece> list;
    for (int i = 0; i < format.size();) {
        const QChar c = format.at(i);
        const int from = i;
        if (c == '\'') { // '' is the sign itself, in quotes and outside of them
            QString text;
            if (i + 1 < format.size() && format.at(i + 1) == '\'') {
                text = c;
                i += 2;
            } else {
                for (++i; i < format.size(); ++i) {
                    if (format.at(i) == '\'') {
                        if (i + 1 >= format.size() || format.at(i + 1) != '\'')
                            break;
                        ++i;
                    }
                    text += format.at(i);
                }
                ++i;
            }
            list << Piece { text, true, format.mid(from, i - from) };
        } else if (c.isLetter() && c.unicode() < 128) {
            int n = 1;
            const int most = c == 'M' || c == 'd' ? 4 : format.size();
            while (n < most && i + n < format.size() && format.at(i + n) == c)
                ++n;
            list << Piece { format.mid(i, n), false, format.mid(i, n) };
            i += n;
        } else {
            list << Piece { QString(c), true, QString(c) };
            ++i;
        }
    }
    return list;
}

} // namespace

void DateNames::setLanguage(const QString &language)
{
    s_locale = language.isEmpty() || language == QLatin1String("en") ? QLocale::c() : QLocale(language);
    fillNames();
}

QString DateNames::month(int month, Form form)
{
    if (form == Initial) // the C locale has numbers for the narrow names
        return isEnglish() ? s_locale.monthName(month, QLocale::ShortFormat).left(1)
                           : s_locale.standaloneMonthName(month, QLocale::NarrowFormat);
    return s_locale.standaloneMonthName(month, form == Long ? QLocale::LongFormat : QLocale::ShortFormat);
}

QString DateNames::day(int day, Form form)
{
    if (form == Initial)
        return isEnglish() ? s_locale.dayName(day, QLocale::ShortFormat).left(1)
                           : s_locale.standaloneDayName(day, QLocale::NarrowFormat);
    return s_locale.standaloneDayName(day, form == Long ? QLocale::LongFormat : QLocale::ShortFormat);
}

int DateNames::monthFromName(const QString &name)
{
    if (s_months.isEmpty())
        fillNames();
    return s_months.value(normal(name));
}

int DateNames::dayFromName(const QString &name)
{
    if (s_days.isEmpty())
        fillNames();
    return s_days.value(normal(name));
}

template<typename T> // QDate or QDateTime
static QString withNames(const T &dt, const QDate &date, const QString &format)
{
    if (isEnglish() || !date.isValid() || !hasNames(format))
        return dt.toString(format);

    // Signs of the private use area stand for the names while Qt writes the rest
    const QList<Piece> list = pieces(format);
    const bool alone = std::none_of(list.cbegin(), list.cend(), [](const Piece &p) { return p.dayNumber(); });
    QString rest;
    QStringList names;
    for (const Piece &p : list) {
        if (p.month() || p.day()) {
            rest += QChar(0xE000 + int(names.size()));
            names << (p.month() ? nameOfMonth(s_locale, date.month(), p.type(), alone)
                                : nameOfDay(s_locale, date.dayOfWeek(), p.type(), alone));
        } else
            rest += p.source;
    }
    QString s = dt.toString(rest);
    for (int i = 0; i < names.size(); ++i)
        s.replace(QChar(0xE000 + i), names.at(i));
    return s;
}

QString DateNames::toString(const QDateTime &dt, const QString &format)
{
    return withNames(dt, dt.date(), format);
}

QString DateNames::toString(const QDate &date, const QString &format)
{
    return withNames(date, date, format);
}

QDateTime DateNames::fromString(const QString &text, const QString &format)
{
    const QDateTime dt = QDateTime::fromString(text, format);
    if (dt.isValid() || isEnglish() || !hasNames(format))
        return dt;

    // The names become English ones, then Qt reads the text. A column asks for thousands of cells.
    static QString s_format;
    static QLocale s_used;
    static QRegularExpression s_expression;
    static QList<Piece> s_names;
    if (s_format != format || s_used != s_locale) {
        QString expression;
        s_names.clear();
        for (const Piece &p : pieces(format)) {
            if (p.month() || p.day()) {
                QStringList names;
                for (int n = 1; n <= (p.month() ? 12 : 7); ++n)
                    for (QString name : allNames(p.month(), n)) {
                        name = QRegularExpression::escape(name);
                        name.replace(QRegularExpression(QStringLiteral("(\\\\?\\x{02BC})")),
                                     QStringLiteral("['`\\x{2018}\\x{2019}\\x{02BC}]"));
                        if (name.endsWith('.')) // "січ 2026" is good too
                            name += '?';
                        names << name;
                    }
                names.removeDuplicates();
                std::sort(names.begin(), names.end(),
                          [](const QString &a, const QString &b) { return a.size() > b.size(); });
                expression += '(' + names.join('|') + ')';
                s_names << p;
            } else if (p.literal)
                expression += QRegularExpression::escape(p.text);
            else
                expression += QStringLiteral(".+?");
        }
        s_expression = QRegularExpression('^' + expression + '$',
                                          QRegularExpression::CaseInsensitiveOption
                                                  | QRegularExpression::UseUnicodePropertiesOption);
        s_format = format;
        s_used = s_locale;
    }
    const QRegularExpressionMatch match = s_expression.match(text);
    if (!match.hasMatch())
        return dt;
    QString english = text;
    for (int i = s_names.size(); i > 0; --i) {
        const Piece &p = s_names.at(i - 1);
        const QString name = match.captured(i);
        english.replace(match.capturedStart(i), name.size(),
                        p.month() ? QLocale::c().monthName(monthFromName(name), p.type())
                                  : QLocale::c().dayName(dayFromName(name), p.type()));
    }
    return QDateTime::fromString(english, format);
}

/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#ifndef DATENAMES_H
#define DATENAMES_H

#include <QDateTime>
#include <QString>

//! Names of months and days of the week in the language of the program, for tables and axes.
/**
 * They do not depend on the locale of the numbers (the decimal separator). Everything else in a date
 * (digits, am/pm) is written as QDateTime::toString() does it.
 */
namespace DateNames {

enum Form { Short, Long, Initial }; //!< in the order of the formats of axes that are saved in projects

//! The language of the program, for example "uk" or "pt-br".
void setLanguage(const QString &language);

//! The name that stands alone, as in a list; \a month is 1 to 12.
QString month(int month, Form form);
//! \a day is 1 (Monday) to 7.
QString day(int day, Form form);

//! The number of a month from its name in the language of the program or in English; 0 if it is not a name.
int monthFromName(const QString &name);
int dayFromName(const QString &name);

//! QDateTime::toString() and fromString(), with these names. A text may have the English names too.
QString toString(const QDateTime &dt, const QString &format);
QString toString(const QDate &date, const QString &format);
QDateTime fromString(const QString &text, const QString &format);

}

#endif // DATENAMES_H

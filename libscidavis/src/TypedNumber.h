#ifndef TYPEDNUMBER_H
#define TYPEDNUMBER_H

#include <QCoreApplication>
#include <QLocale>
#include <QString>

//! A locale that writes and reads groups of three digits (1,234.5), or does neither
/**
 * Where the program does not write such groups, it must not guess them: 0,125 was read as 125.
 */
inline QLocale withGroups(QLocale locale, bool groups)
{
    const QLocale::NumberOptions none = QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator;
    const QLocale::NumberOptions options = locale.numberOptions();
    locale.setNumberOptions(groups ? options & ~none : options | none);
    return locale;
}

//! Is this a number, if only the commas had a meaning? 0,25 and 1,000 are, max(1,2) is not
inline bool isNumberWithComma(QString text)
{
    if (!text.contains(QLatin1Char(',')))
        return false;
    text.remove(QLatin1Char(','));
    text.replace(QChar(0x2212), QLatin1Char('-')); // typographic minus
    text.remove(QChar(0x00A0)); // no-break space between thousands
    bool ok = false;
    text.toDouble(&ok);
    return ok;
}

//! The message about numbers that were typed or pasted with a comma
inline QString numbersWithCommaText(int count, const QString &first)
{
    return QCoreApplication::translate("Matrix",
                                       "Numbers with a comma were not read: %1, the first is %2. The "
                                       "decimal separator is \"%3\".")
            .arg(QString::number(count), first, QLocale().decimalPoint());
}

#endif // TYPEDNUMBER_H

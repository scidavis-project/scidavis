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

//! The place of a comma outside of all brackets, or -1
/**
 * muParser takes 2,5*x for two formulas and gives the last one, 5*x. Inside of brackets it finds such a
 * mistake itself.
 */
inline int strayComma(const QString &formula)
{
    int depth = 0;
    for (int i = 0; i < formula.size(); i++) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) { // the name of a column
            for (i++; i < formula.size() && formula.at(i) != QLatin1Char('"'); i++)
                if (formula.at(i) == QLatin1Char('\\'))
                    i++;
        } else if (c == QLatin1Char('#')) { // a comment
            while (i + 1 < formula.size() && formula.at(i + 1) != QLatin1Char('\n'))
                i++;
        } else if (c == QLatin1Char('(')) {
            depth++;
        } else if (c == QLatin1Char(')')) {
            depth--;
        } else if (c == QLatin1Char(',') && depth <= 0) {
            return i;
        }
    }
    return -1;
}

//! The message about the comma that strayComma() has found
inline QString strayCommaText(const QString &formula, int comma)
{
    const auto word = [&](int i) {
        return i >= 0 && i < formula.size() && (formula.at(i).isLetterOrNumber() || formula.at(i) == QLatin1Char('.'));
    };
    int from = comma, to = comma;
    while (word(from - 1))
        from--;
    while (word(to + 1))
        to++;
    return QCoreApplication::translate("MuParserScripting",
                                       "Wrong comma: \"%1\". The decimal separator is the point; a comma separates "
                                       "the arguments of a function, as in max(3,8).")
            .arg(formula.mid(from, to - from + 1));
}

//! A formula of a project, where a stray comma was no mistake up to version 3.6.1: what was drawn stays
/** The part after the comma; for scripts all parts, because the first ones may give values to variables. */
inline QString savedFormula(QString formula, bool script = false)
{
    for (int i = strayComma(formula); i >= 0; i = strayComma(formula)) {
        if (script)
            formula[i] = QLatin1Char(';');
        else
            formula.remove(0, i + 1);
    }
    return formula;
}

#endif // TYPEDNUMBER_H

/***************************************************************************
    File                 : NumberBox.h
    Project              : SciDAVis
    Description          : Spin box for numbers of any size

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
#ifndef NUMBERBOX_H
#define NUMBERBOX_H

#include <QDoubleSpinBox>
#include <QRegularExpression>
#include <cmath>

//! A field for a number of any size
/**
 * A QDoubleSpinBox has a fixed count of decimals: 1e-7 is shown as 0.0000, and the next "Apply" writes
 * this zero back. Here the number is shown and read as it is, 1e-7 or 2460000.25.
 */
class NumberBox : public QDoubleSpinBox
{
public:
    explicit NumberBox(QWidget *parent = nullptr) : QDoubleSpinBox(parent)
    {
        setDecimals(323); // the value is rounded to so many
        setRange(-1e300, 1e300);
        setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("-0.00000e+000")) + 30);
    }

    QString textFromValue(double value) const override
    {
        return QString::number(value, 'g', 15); // 3.5, not 3.5000000000000004
    }
    double valueFromText(const QString &text) const override { return text.trimmed().toDouble(); }

    QValidator::State validate(QString &text, int &pos) const override
    {
        Q_UNUSED(pos);
        bool ok = false;
        const double v = text.trimmed().toDouble(&ok);
        if (ok && std::isfinite(v) && v >= minimum() && v <= maximum())
            return QValidator::Acceptable;
        static const QRegularExpression begun(
                QStringLiteral("^\\s*[+-]?\\d*\\.?\\d*([eE][+-]?\\d*)?\\s*$"));
        return begun.match(text).hasMatch() ? QValidator::Intermediate : QValidator::Invalid;
    }

    //! The arrows change the second digit, of 1e-7 as of 1e7
    void stepBy(int steps) override
    {
        const double v = value();
        const double step = v == 0 ? singleStep() : std::pow(10., std::floor(std::log10(std::abs(v))) - 1);
        setValue(QString::number(v + steps * step, 'g', 12).toDouble());
    }
};

#endif

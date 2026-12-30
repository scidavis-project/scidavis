/***************************************************************************
    File                 : ScaleDraw.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Extension to QwtScaleDraw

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
#include "ScaleDraw.h"
#include "MyParser.h"

#include <QDateTime>
#include <cmath>
#include <QMessageBox>

#include <qwt_painter.h>
#include <qwt_scale_map.h>
#include <qwt_text.h>
#include <QPainter>
#include <algorithm>

AxisBreakTransform::AxisBreakTransform(double lo, double hi, double breakStart, double breakEnd,
                                       double posFrac, double gapFrac)
    : d_lo(qMin(lo, hi)),
      d_hi(qMax(lo, hi)),
      d_break_start(qMin(breakStart, breakEnd)),
      d_break_end(qMax(breakStart, breakEnd)),
      d_pos_frac(qBound(0.15, posFrac, 0.85)),
      d_gap_frac(qBound(0.015, gapFrac, 0.12))
{
    const double least = 1e-6 * (d_hi - d_lo); // of this axis: the data may be 1e-9 long
    if (d_break_start <= d_lo)
        d_break_start = d_lo + least;
    if (d_break_end >= d_hi)
        d_break_end = d_hi - least;
    if (d_break_end <= d_break_start)
        d_break_end = d_break_start + least;
    d_left_span = qMax(0.05, d_pos_frac - 0.5 * d_gap_frac);
    d_right_start = qMin(0.95, d_pos_frac + 0.5 * d_gap_frac);
    d_right_span = qMax(0.05, 1.0 - d_right_start);
}

double AxisBreakTransform::transform(double value) const
{
    if (value <= d_break_start) {
        const double span = d_break_start - d_lo;
        return (span > 0.0) ? ((value - d_lo) / span) * d_left_span : 0.0;
    }
    if (value >= d_break_end) {
        const double span = d_hi - d_break_end;
        return d_right_start + ((span > 0.0) ? ((value - d_break_end) / span) * d_right_span : 0.0);
    }
    const double gap = d_break_end - d_break_start;
    return d_left_span + ((gap > 0.0) ? ((value - d_break_start) / gap) * (d_right_start - d_left_span) : 0.0);
}

double AxisBreakTransform::invTransform(double value) const
{
    if (value <= d_left_span)
        return d_lo + (value / d_left_span) * (d_break_start - d_lo);
    if (value >= d_right_start)
        return d_break_end + ((value - d_right_start) / d_right_span) * (d_hi - d_break_end);
    const double t = (value - d_left_span) / (d_right_start - d_left_span);
    return d_break_start + t * (d_break_end - d_break_start);
}

QwtTransform *AxisBreakTransform::copy() const
{
    return new AxisBreakTransform(d_lo, d_hi, d_break_start, d_break_end, d_pos_frac, d_gap_frac);
}

AxisBreakScaleEngine::AxisBreakScaleEngine(double lo, double hi, double breakStart, double breakEnd,
                                           double posFrac, double gapFrac)
    : d_lo(qMin(lo, hi)),
      d_hi(qMax(lo, hi)),
      d_break_start(qMin(breakStart, breakEnd)),
      d_break_end(qMax(breakStart, breakEnd)),
      d_pos_frac(qBound(0.15, posFrac, 0.85)),
      d_gap_frac(qBound(0.015, gapFrac, 0.12))
{
    setTransformation(new AxisBreakTransform(d_lo, d_hi, d_break_start, d_break_end,
                                             d_pos_frac, d_gap_frac));
}

QwtScaleDiv AxisBreakScaleEngine::divideScale(double x1, double x2, int maxMajorSteps,
                                              int maxMinorSteps, double stepSize) const
{
    const bool inverted = (x1 > x2);
    const double lo = qMin(x1, x2);
    const double hi = qMax(x1, x2);
    if (!(lo < d_break_start && d_break_start < d_break_end && d_break_end < hi))
        return QwtLinearScaleEngine::divideScale(x1, x2, maxMajorSteps, maxMinorSteps, stepSize);

    const int majTotal = qMax(4, maxMajorSteps);
    const int majLeft = qMax(2, qRound(majTotal * d_pos_frac));
    const int majRight = qMax(2, majTotal - majLeft);

    QwtLinearScaleEngine lin;
    const QwtScaleDiv d1 = lin.divideScale(lo, d_break_start, majLeft, maxMinorSteps, stepSize);
    const QwtScaleDiv d2 = lin.divideScale(d_break_end, hi, majRight, maxMinorSteps, stepSize);

    QList<double> ticks[QwtScaleDiv::NTickTypes];
    const double eps = 1e-9 * (hi - lo);
    for (int t = 0; t < QwtScaleDiv::NTickTypes; ++t) {
        QList<double> merged;
        for (double v : d1.ticks(t)) {
            if (v >= lo - eps && v <= d_break_start + eps)
                merged.append(v);
        }
        for (double v : d2.ticks(t)) {
            if (v >= d_break_end - eps && v <= hi + eps)
                merged.append(v);
        }
        std::sort(merged.begin(), merged.end());
        ticks[t] = merged;
    }

    QwtScaleDiv out(lo, hi, ticks);
    if (inverted)
        out.invert();
    return out;
}

ScaleDraw::ScaleDraw(const QString &s)
    : formula_string(s), d_fmt('g'), d_prec(4), d_minTicks(Out), d_majTicks(Out)
{
}

ScaleDraw::ScaleDraw(const ScaleDraw &other, const QString &s)
    : QwtScaleDraw(),
      formula_string(s),
      d_minTicks(other.minorTicksStyle()),
      d_majTicks(other.majorTicksStyle()),
      d_has_break(other.hasAxisBreak()),
      d_break_start(other.breakStart()),
      d_break_end(other.breakEnd())
{
    // QwtScaleDraw is not copyable in Qwt 6: take over what the old copy carried
    setAlignment(other.alignment());
    setLabelAlignment(other.labelAlignment());
    setLabelRotation(other.labelRotation());
    setSpacing(other.spacing());
    setPenWidthF(other.penWidthF());
    setMinimumExtent(other.minimumExtent());
    for (int t = QwtScaleDiv::MinorTick; t < QwtScaleDiv::NTickTypes; ++t)
        setTickLength(QwtScaleDiv::TickType(t), other.tickLength(QwtScaleDiv::TickType(t)));
    enableComponent(QwtAbstractScaleDraw::Backbone, other.hasComponent(QwtAbstractScaleDraw::Backbone));
    enableComponent(QwtAbstractScaleDraw::Ticks, other.hasComponent(QwtAbstractScaleDraw::Ticks));
    enableComponent(QwtAbstractScaleDraw::Labels, other.hasComponent(QwtAbstractScaleDraw::Labels));
    other.labelFormat(d_fmt, d_prec);
    invalidateCache();
}

double ScaleDraw::transformValue(double value) const
{
    if (!formula_string.isEmpty()) {
        double lbl = 0.0;
        try {
            MyParser parser;
            parser.DefineVar(_T("x"), &value); // both: there is an "x" in exp(y) too
            parser.DefineVar(_T("y"), &value);

            parser.SetExpr(formula_string.toUtf8().constData());
            lbl = parser.Eval();
        } catch (mu::ParserError &) {
            return 0;
        }

        return lbl;
    } else
        return value;
}

/*!
  \brief Set the number format for the major scale labels

  Format character and precision have the same meaning as for
  sprintf().
  \param f format character 'e', 'f', 'g'
  \param prec
    - for 'e', 'f': the number of digits after the radix character (point)
    - for 'g': the maximum number of significant digits

  \sa labelFormat()
*/
void ScaleDraw::setLabelFormat(char f, int prec)
{
    d_fmt = f;
    d_prec = prec;
    invalidateCache();
}

/*!
  \brief Return the number format for the major scale labels

  Format character and precision have the same meaning as for
  sprintf().
  \param f format character 'e', 'f' or 'g'
  \param prec
    - for 'e', 'f': the number of digits after the radix character (point)
    - for 'g': the maximum number of significant digits

  \sa setLabelFormat()
*/
void ScaleDraw::labelFormat(char &f, int &prec) const
{
    f = d_fmt;
    prec = d_prec;
}

void ScaleDraw::setAxisBreak(bool enabled, double breakStart, double breakEnd)
{
    d_has_break = enabled && (breakEnd > breakStart);
    d_break_start = breakStart;
    d_break_end = breakEnd;
    invalidateCache();
}

void ScaleDraw::drawTick(QPainter *p, double value, double len) const
{
    if (d_has_break && value > d_break_start && value < d_break_end)
        return;

    QwtScaleDiv scDiv = scaleDiv();
    QList<double> majTicks = scDiv.ticks(QwtScaleDiv::MajorTick);
    if (majTicks.contains(value) && (d_majTicks == In || d_majTicks == None))
        return;

    QList<double> medTicks = scDiv.ticks(QwtScaleDiv::MediumTick);
    if (medTicks.contains(value) && (d_minTicks == In || d_minTicks == None))
        return;

    QList<double> minTicks = scDiv.ticks(QwtScaleDiv::MinorTick);
    if (minTicks.contains(value) && (d_minTicks == In || d_minTicks == None))
        return;

    QwtScaleDraw::drawTick(p, value, len);
}

void ScaleDraw::drawBackbone(QPainter *p) const
{
    if (!d_has_break) {
        QwtScaleDraw::drawBackbone(p);
        return;
    }

    const QwtScaleMap &sm = scaleMap();
    const double p1 = sm.transform(d_break_start);
    const double p2 = sm.transform(d_break_end);
    const double a = qMin(p1, p2);
    const double b = qMax(p1, p2);
    const QPointF origin = pos();
    const double len = length();
    const double slashHalf = 5.0;
    const double slashTilt = 3.0;

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    if (orientation() == Qt::Horizontal) {
        const double y = origin.y();
        const double x0 = origin.x();
        const double x1 = origin.x() + len;
        const double ca = qBound(x0, a, x1);
        const double cb = qBound(x0, b, x1);
        if (ca > x0)
            QwtPainter::drawLine(p, x0, y, ca, y);
        if (x1 > cb)
            QwtPainter::drawLine(p, cb, y, x1, y);
        // Slanted parallel break slashes at ca and cb
        QwtPainter::drawLine(p, ca - slashTilt, y + slashHalf, ca + slashTilt, y - slashHalf);
        QwtPainter::drawLine(p, cb - slashTilt, y + slashHalf, cb + slashTilt, y - slashHalf);
    } else {
        const double x = origin.x();
        const double y0 = origin.y();
        const double y1 = origin.y() + len;
        const double ca = qBound(y0, a, y1);
        const double cb = qBound(y0, b, y1);
        if (ca > y0)
            QwtPainter::drawLine(p, x, y0, x, ca);
        if (y1 > cb)
            QwtPainter::drawLine(p, x, cb, x, y1);
        // Slanted parallel break slashes at ca and cb
        QwtPainter::drawLine(p, x - slashHalf, ca + slashTilt, x + slashHalf, ca - slashTilt);
        QwtPainter::drawLine(p, x - slashHalf, cb + slashTilt, x + slashHalf, cb - slashTilt);
    }
    p->restore();
}

/*****************************************************************************
 *
 * Class QwtTextScaleDraw
 *
 *****************************************************************************/

QwtTextScaleDraw::QwtTextScaleDraw(const QMap<int, QString> &list) : labels(list) { }

QwtText QwtTextScaleDraw::label(double value) const
{
    const QwtScaleDiv scDiv = scaleDiv();
    if (!scDiv.contains(value))
        return QwtText();

    const int int_value = qRound(value); // a tick between two rows has no text
    if (std::fabs(value - int_value) < 1e-6 && labels.contains(int_value))
        return QwtText(labels[int_value]);
    else
        return QwtText();
}

/*****************************************************************************
 *
 * Class TimeScaleDraw
 *
 *****************************************************************************/

TimeScaleDraw::TimeScaleDraw(const QTime &t, const QString &format) : t_origin(t), t_format(format)
{
}

QString TimeScaleDraw::origin()
{
    return t_origin.toString("hh:mm:ss.zzz");
}

QwtText TimeScaleDraw::label(double value) const
{
    QTime t = t_origin.addMSecs(qRound(value));
    return QwtText(t.toString(t_format));
}

/*****************************************************************************
 *
 * Class DateScaleDraw
 *
 *****************************************************************************/

DateScaleDraw::DateScaleDraw(const QDate &t, const QString &format) : t_origin(t), t_format(format)
{
}

QString DateScaleDraw::origin()
{
    return t_origin.toString();
}

QwtText DateScaleDraw::label(double value) const
{
    QDate t;
    if (t_origin.isValid())
        t = t_origin.addDays((int)floor(value + 1e-6));
    else
        t = QDate::fromJulianDay((int)floor(value + 1e-6));
    return QwtText(t.toString(t_format));
}

/*****************************************************************************
 *
 * Class DateTimeScaleDraw
 *
 *****************************************************************************/

DateTimeScaleDraw::DateTimeScaleDraw(const QDateTime &origin, const QString &format)
    : d_origin(origin), d_format(format)
{
}

QString DateTimeScaleDraw::origin()
{
    return d_origin.toString(d_format);
}

QwtText DateTimeScaleDraw::label(double value) const
{
    QDateTime dt = QDateTime::fromMSecsSinceEpoch(round((value - 2440587.5) * 86400000.));
    return QwtText(dt.toString(d_format));
}

/*****************************************************************************
 *
 * Class WeekDayScaleDraw
 *
 *****************************************************************************/

WeekDayScaleDraw::WeekDayScaleDraw(NameFormat format) : d_format(format) { }

QwtText WeekDayScaleDraw::label(double value) const
{
    int val = int(floor(transformValue(value) + 1e-6)) % 7 /* 2.9999999 is 3 */;

    if (val < 0)
        val = 7 - abs(val);
    else if (val == 0)
        val = 7;

    QString day;
    switch (d_format) {
    case ShortName:
        day = QLocale().dayName(val, QLocale::ShortFormat);
        break;

    case LongName:
        day = QLocale().dayName(val, QLocale::LongFormat);
        break;

    case Initial:
        day = (QLocale().dayName(val, QLocale::ShortFormat)).left(1);
        break;
    }
    return QwtText(day);
}

/*****************************************************************************
 *
 * Class MonthScaleDraw
 *
 *****************************************************************************/

MonthScaleDraw::MonthScaleDraw(NameFormat format) : d_format(format) { }

QwtText MonthScaleDraw::label(double value) const
{
    int val = int(floor(transformValue(value) + 1e-6)) % 12;

    if (val < 0)
        val = 12 - abs(val);
    else if (val == 0)
        val = 12;

    QString month;
    switch (d_format) {
    case ShortName:
        month = QLocale().monthName(val, QLocale::ShortFormat);
        break;

    case LongName:
        month = QLocale().monthName(val, QLocale::LongFormat);
        break;

    case Initial:
        month = (QLocale().monthName(val, QLocale::ShortFormat)).left(1);
        break;
    }
    return QwtText(month);
}

/*****************************************************************************
 *
 * Class QwtSupersciptsScaleDraw
 *
 *****************************************************************************/

QwtSupersciptsScaleDraw::QwtSupersciptsScaleDraw(const QString &s)
{
    setFormulaString(s);
}

QwtText QwtSupersciptsScaleDraw::label(double value) const
{
    char f;
    int prec;
    labelFormat(f, prec);

    QString txt = QLocale::c().toString(transformValue(value), 'e', prec);
    QStringList list = txt.split("e", Qt::SkipEmptyParts);
    if (list.size() < 2)
        return QwtText(txt);
    if (list[0].toDouble() == 0.0)
        return QString("0");
    list[0] = QLocale().toString(list[0].toDouble(), 'f', prec);

    QString s = list[1];
    int l = s.length();
    QChar sign = s[0];

    s.remove(sign);

    while (l > 1 && s.startsWith("0", Qt::CaseInsensitive)) {
        s.remove(0, 1);
        l = s.length();
    }

    if (sign == '-')
        s.prepend(sign);

    if (list[0] == "1")
        return QwtText("10<sup>" + s + "</sup>");
    else
        return QwtText(list[0] + "x10<sup>" + s + "</sup>");
}

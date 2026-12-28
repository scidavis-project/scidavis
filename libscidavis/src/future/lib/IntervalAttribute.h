/***************************************************************************
    File                 : IntervalAttribute.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Knut Franke, Tilman Benkert
    Email (use @ for *)  : knut.franke*gmx.de, thzs*gmx.net
    Description          : A class representing an interval-based attribute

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
 *   along with d_intervals program; if not, write to the Free Software    *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/

#ifndef INTERVALATTRIBUTE_H
#define INTERVALATTRIBUTE_H

#include "Interval.h"
#include <QList>

#include <algorithm>
#include <utility>

//! A class representing an interval-based attribute
template<class T>
class IntervalAttribute
{
public:
    IntervalAttribute<T>() { }
    IntervalAttribute<T>(const IntervalAttribute<T> &other)
    {
        d_intervals.clear();
        d_values.clear();
        foreach (Interval<int> iv, other.intervals())
            d_intervals.append(iv);
        foreach (T value, other.values())
            d_values.append(value);
    }
    IntervalAttribute<T> &operator=(const IntervalAttribute<T> &other)
    {
        d_intervals.clear();
        d_values.clear();
        foreach (Interval<int> iv, other.intervals())
            d_intervals.append(iv);
        foreach (T value, other.values())
            d_values.append(value);
        return *this;
    }
    void setValue(Interval<int> i, T value)
    {
        // first: subtract the new interval from all others
        QList<Interval<int>> temp_list;
        for (int c = 0; c < d_intervals.size(); c++) {
            temp_list = Interval<int>::subtract(d_intervals.at(c), i);
            if (temp_list.isEmpty()) {
                d_intervals.removeAt(c);
                d_values.removeAt(c--);
            } else {
                d_intervals.replace(c, temp_list.at(0));
                if (temp_list.size() > 1) {
                    d_intervals.insert(c, temp_list.at(1));
                    d_values.insert(c, d_values.at(c));
                }
            }
        }

        // second: try to merge the new interval with an old one
        for (int c = 0; c < d_intervals.size(); c++) {
            if (d_intervals.at(c).touches(i) && d_values.at(c) == value) {
                d_intervals.replace(c, Interval<int>::merge(d_intervals.at(c), i));
                return;
            }
        }
        // if it could not be merged, just append it
        d_intervals.append(i);
        d_values.append(value);
    }

    // overloaded for convenience
    void setValue(int row, T value) { setValue(Interval<int>(row, row), value); }

    T value(int row) const
    {
        for (int c = d_intervals.size() - 1; c >= 0; c--) {
            if (d_intervals.at(c).contains(row))
                return d_values.at(c);
        }
        return T();
    }

    void insertRows(int before, int count)
    {
        QList<Interval<int>> temp_list;
        // first: split all intervals that contain 'before'
        for (int c = 0; c < d_intervals.size(); c++) {
            if (d_intervals.at(c).contains(before)) {
                temp_list = Interval<int>::split(d_intervals.at(c), before);
                d_intervals.replace(c, temp_list.at(0));
                if (temp_list.size() > 1) {
                    d_intervals.insert(c, temp_list.at(1));
                    d_values.insert(c, d_values.at(c));
                    c++;
                }
            }
        }
        // second: translate all intervals that start at 'before' or later
        for (int c = 0; c < d_intervals.size(); c++) {
            if (d_intervals.at(c).start() >= before)
                d_intervals[c].translate(count);
        }
    }

    void removeRows(int first, int count)
    {
        QList<Interval<int>> temp_list;
        Interval<int> i(first, first + count - 1);
        // first: remove the relevant rows from all intervals
        for (int c = 0; c < d_intervals.size(); c++) {
            temp_list = Interval<int>::subtract(d_intervals.at(c), i);
            if (temp_list.isEmpty()) {
                d_intervals.removeAt(c);
                d_values.removeAt(c--);
            } else {
                d_intervals.replace(c, temp_list.at(0));
                if (temp_list.size() > 1) {
                    d_intervals.insert(c, temp_list.at(1));
                    d_values.insert(c, d_values.at(c));
                    c++;
                }
            }
        }
        // second: translate all intervals that start at 'first+count' or later
        for (int c = 0; c < d_intervals.size(); c++) {
            if (d_intervals.at(c).start() >= first + count)
                d_intervals[c].translate(-count);
        }
        // third: merge as many intervals as possible
        QList<T> values_copy = d_values;
        QList<Interval<int>> intervals_copy = d_intervals;
        d_values.clear();
        d_intervals.clear();
        for (int c = 0; c < intervals_copy.size(); c++) {
            i = intervals_copy.at(c);
            T value = values_copy.at(c);
            bool merged = false;
            for (int cc = 0; cc < d_intervals.size(); cc++) {
                if (d_intervals.at(cc).touches(i) && d_values.at(cc) == value) {
                    d_intervals.replace(cc, Interval<int>::merge(d_intervals.at(cc), i));
                    merged = true;
                    break;
                }
            }
            if (!merged) {
                d_intervals.append(i);
                d_values.append(value);
            }
        }
    }

    void clear()
    {
        d_values.clear();
        d_intervals.clear();
    }

    QList<Interval<int>> intervals() const { return d_intervals; }
    QList<T> values() const { return d_values; }

private:
    QList<T> d_values;
    QList<Interval<int>> d_intervals;
};

//! A class representing an interval-based attribute (bool version)
/**
 * The intervals are sorted, and there is a gap between any two of them, so that a row is found by
 * halving: a filter that takes every second row of a long table makes as many intervals.
 */
template<>
class IntervalAttribute<bool>
{
public:
    IntervalAttribute() { }
    IntervalAttribute(const QList<Interval<int>> &intervals) : d_intervals(intervals) { normalize(); }

    void setValue(Interval<int> i, bool value = true)
    {
        if (i.end() < i.start())
            return;
        // everything that shares rows with i; to be merged also what only touches it
        const int reach = value ? 1 : 0;
        const auto first = endingFrom(qint64(i.start()) - reach);
        auto last = first;
        int start = i.start(), end = i.end();
        while (last != d_intervals.cend() && last->start() <= qint64(i.end()) + reach) {
            start = qMin(start, last->start());
            end = qMax(end, last->end());
            ++last;
        }
        const qsizetype at = first - d_intervals.cbegin();
        d_intervals.remove(at, last - first);
        if (value)
            d_intervals.insert(at, Interval<int>(start, end));
        else {
            if (end > i.end())
                d_intervals.insert(at, Interval<int>(i.end() + 1, end));
            if (start < i.start())
                d_intervals.insert(at, Interval<int>(start, i.start() - 1));
        }
    }

    void setValue(int row, bool value) { setValue(Interval<int>(row, row), value); }

    bool isSet(int row) const
    {
        const auto it = endingFrom(row);
        return it != d_intervals.cend() && it->start() <= row;
    }

    bool isSet(Interval<int> i) const
    {
        const auto it = endingFrom(i.start());
        return it != d_intervals.cend() && it->contains(i);
    }

    void insertRows(int before, int count)
    {
        QList<Interval<int>> moved;
        for (const Interval<int> &iv : std::as_const(d_intervals)) {
            if (iv.end() < before)
                moved << iv;
            else {
                if (iv.start() < before) // the new rows are not set
                    moved << Interval<int>(iv.start(), before - 1);
                moved << Interval<int>(qMax(iv.start(), before) + count, iv.end() + count);
            }
        }
        d_intervals = moved;
        normalize();
    }

    void removeRows(int first, int count)
    {
        setValue(Interval<int>(first, first + count - 1), false);
        for (Interval<int> &iv : d_intervals)
            if (iv.start() >= first + count)
                iv.translate(-count);
        normalize();
    }

    QList<Interval<int>> intervals() const { return d_intervals; }

    void clear() { d_intervals.clear(); }

private:
    //! The first interval that ends at the row or after it
    QList<Interval<int>>::const_iterator endingFrom(qint64 row) const
    {
        return std::lower_bound(d_intervals.cbegin(), d_intervals.cend(), row,
                                [](const Interval<int> &iv, qint64 r) { return iv.end() < r; });
    }
    void normalize()
    {
        std::sort(d_intervals.begin(), d_intervals.end(),
                  [](const Interval<int> &a, const Interval<int> &b) { return a.start() < b.start(); });
        QList<Interval<int>> merged;
        for (const Interval<int> &iv : std::as_const(d_intervals)) {
            if (iv.end() < iv.start())
                continue;
            if (!merged.isEmpty() && iv.start() <= qint64(merged.last().end()) + 1)
                merged.last().setEnd(qMax(merged.last().end(), iv.end()));
            else
                merged << iv;
        }
        d_intervals = merged;
    }

    QList<Interval<int>> d_intervals;
};

#endif

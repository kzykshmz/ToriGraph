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
#include <limits>

//! A class representing an interval-based attribute
template<class T>
class IntervalAttribute
{
public:
    IntervalAttribute<T>() { }
    //! values.at(k) for the rows intervals.at(k); the intervals must not overlap
    IntervalAttribute<T>(const QList<Interval<int>> &intervals, const QList<T> &values)
        : d_values(values), d_intervals(intervals)
    {
    }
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
        if (first < 0 || count <= 0)
            return;
        const qint64 end64 = static_cast<qint64>(first) + static_cast<qint64>(count);
        const int last = static_cast<int>(
                (std::min)(end64 - 1, static_cast<qint64>((std::numeric_limits<int>::max)())));
        QList<Interval<int>> temp_list;
        Interval<int> i(first, last);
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
            if (static_cast<qint64>(d_intervals.at(c).start()) >= end64)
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
                    break; // go on with the next interval (a return here dropped all the rest)
                }
            }
            if (merged)
                continue;
            // if it could not be merged, just append it
            d_intervals.append(i);
            d_values.append(value);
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
 * The intervals are kept sorted by row and neither overlap nor touch each other, so a row is looked
 * up by bisection. Scanning them made every loop over the rows of a column with scattered empty or
 * masked cells (import, plot, formula, save) grow with the square of the rows.
 */
template<>
class IntervalAttribute<bool>
{
public:
    IntervalAttribute<bool>() { }
    IntervalAttribute<bool>(const QList<Interval<int>> &intervals) : d_intervals(intervals)
    {
        normalize();
    }

    void setValue(Interval<int> i, bool value = true)
    {
        if (i.start() > i.end())
            return;
        // [first, last): the intervals that overlap i or, when setting, touch it
        const qint64 gap = value ? 1 : 0;
        const int first = firstEndingAtOrAfter(static_cast<qint64>(i.start()) - gap);
        int last = first;
        while (last < d_intervals.size()
               && static_cast<qint64>(d_intervals.at(last).start())
                       <= static_cast<qint64>(i.end()) + gap)
            ++last;
        if (value) {
            if (first == last) {
                d_intervals.insert(first, i);
                return;
            }
            const Interval<int> merged(qMin(i.start(), d_intervals.at(first).start()),
                                       qMax(i.end(), d_intervals.at(last - 1).end()));
            d_intervals.erase(d_intervals.begin() + first + 1, d_intervals.begin() + last);
            d_intervals.replace(first, merged);
        } else if (first < last) {
            const int head = d_intervals.at(first).start();
            const int tail = d_intervals.at(last - 1).end();
            d_intervals.erase(d_intervals.begin() + first, d_intervals.begin() + last);
            if (tail > i.end())
                d_intervals.insert(first, Interval<int>(i.end() + 1, tail));
            if (head < i.start())
                d_intervals.insert(first, Interval<int>(head, i.start() - 1));
        }
    }

    void setValue(int row, bool value) { setValue(Interval<int>(row, row), value); }

    //! Set a list of runs in one step (linear instead of one copy or scan per run).
    void setValues(const QList<Interval<int>> &runs)
    {
        d_intervals += runs;
        normalize();
    }

    bool isSet(int row) const { return isSet(Interval<int>(row, row)); }

    bool isSet(Interval<int> i) const
    {
        const int c = firstEndingAtOrAfter(i.start());
        return c < d_intervals.size() && d_intervals.at(c).contains(i);
    }

    void insertRows(int before, int count)
    {
        const int c = firstEndingAtOrAfter(before);
        // split the interval that contains 'before'
        if (c < d_intervals.size() && d_intervals.at(c).start() < before) {
            const Interval<int> iv = d_intervals.at(c);
            d_intervals.replace(c, Interval<int>(before, iv.end()));
            d_intervals.insert(c, Interval<int>(iv.start(), before - 1));
        }
        // translate all intervals that start at 'before' or later
        for (int k = c; k < d_intervals.size(); ++k) {
            if (d_intervals.at(k).start() >= before)
                d_intervals[k].translate(count);
        }
    }

    void removeRows(int first, int count)
    {
        if (first < 0 || count <= 0)
            return;
        const qint64 end64 = static_cast<qint64>(first) + static_cast<qint64>(count);
        const int last = static_cast<int>(
                (std::min)(end64 - 1, static_cast<qint64>((std::numeric_limits<int>::max)())));
        setValue(Interval<int>(first, last), false);
        // translate all intervals that start at 'first+count' or later
        for (int c = 0; c < d_intervals.size(); c++) {
            if (static_cast<qint64>(d_intervals.at(c).start()) >= end64)
                d_intervals[c].translate(-count);
        }
        normalize(); // the intervals before and after the removed rows may touch now
    }

    QList<Interval<int>> intervals() const { return d_intervals; }

    void clear() { d_intervals.clear(); }

private:
    //! Index of the first interval whose end is not before \c row; size() if there is none
    int firstEndingAtOrAfter(qint64 row) const
    {
        return static_cast<int>(
                std::lower_bound(d_intervals.cbegin(), d_intervals.cend(), row,
                                 [](const Interval<int> &iv, qint64 r) { return iv.end() < r; })
                - d_intervals.cbegin());
    }

    //! Sort the intervals and merge those that overlap or touch
    void normalize()
    {
        auto byStart = [](const Interval<int> &a, const Interval<int> &b) {
            return a.start() < b.start();
        };
        if (!std::is_sorted(d_intervals.cbegin(), d_intervals.cend(), byStart))
            std::sort(d_intervals.begin(), d_intervals.end(), byStart);
        QList<Interval<int>> merged;
        merged.reserve(d_intervals.size());
        for (const Interval<int> &iv : qAsConst(d_intervals)) {
            if (iv.start() > iv.end())
                continue;
            if (!merged.isEmpty()
                && static_cast<qint64>(iv.start())
                        <= static_cast<qint64>(merged.last().end()) + 1)
                merged.last().setEnd(qMax(merged.last().end(), iv.end()));
            else
                merged.append(iv);
        }
        d_intervals = merged;
    }

    QList<Interval<int>> d_intervals;
};

#endif

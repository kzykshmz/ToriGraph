/***************************************************************************
    File                 : Interpolation.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Numerical interpolation of data sets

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
#include "Interpolation.h"
#include "ApplicationWindow.h"
#include "RecalcEngine.h"

#include <QApplication>
#include "SafeModalDialog.h"
#include <QMessageBox>

#include <gsl/gsl_sort.h>
#include <gsl/gsl_spline.h>
#include <gsl/gsl_interp.h>

#include <algorithm>
#include <cmath>
#include <limits>

Interpolation::Interpolation(ApplicationWindow *parent, Graph *g, const QString &curveTitle, int m)
    : Filter(parent, g)
{
    init(m);
    if (!d_init_err)
        setDataFromCurve(curveTitle);
}

Interpolation::Interpolation(ApplicationWindow *parent, Graph *g, const QString &curveTitle,
                             double start, double end, int m)
    : Filter(parent, g)
{
    init(m);
    if (!d_init_err)
        setDataFromCurve(curveTitle, start, end);
}

Interpolation::Interpolation(ApplicationWindow *parent, int m)
    : Filter(parent, static_cast<Table *>(nullptr))
{
    init(m);
}

void Interpolation::init(int m)
{
    if (m < 0 || m > 2) {
        if (!isSilentOrNonInteractive()
            && !(qApp && qApp->property("torigraph_noninteractive").toBool())) {
            QPointer<Interpolation> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Unknown interpolation method. Valid values are: 0 - Linear, "
                                   "1 - Cubic, 2 - Akima."));
            if (!self)
                return;
        }
        d_method = -1;
        d_init_err = true;
        return;
    }
    d_method = m;
    switch (d_method) {
    case 0:
        setObjectName(tr("Linear") + tr("Int"));
        d_explanation = tr("Linear") + " " + tr("Interpolation");
        break;
    case 1:
        setObjectName(tr("Cubic") + tr("Int"));
        d_explanation = tr("Cubic") + " " + tr("Interpolation");
        break;
    case 2:
        setObjectName(tr("Akima") + tr("Int"));
        d_explanation = tr("Akima") + " " + tr("Interpolation");
        break;
    }
    d_sort_data = true;
    d_min_points = (d_method == Linear) ? 2 : (d_method + 3);
}

void Interpolation::setDataCurve(int curve, double start, double end)
{
    if (d_method < 0 || d_method > 2) {
        d_init_err = true;
        return;
    }
    if (start > end)
        qSwap(start, end);
    d_range_clipped = false;
    d_repeated_x_left_out = false;
    // The interpolant goes through every point of the curve: building it from the points inside
    // [start, end] only would change the spline (and leave nothing to interpolate in a gap
    // between two points). Filter::setDataCurve sets d_from / d_to to the data range. A repeated
    // X is checked below, on the points the interpolant is built from.
    QPointer<Interpolation> self(this);
    d_defer_duplicate_check = true;
    Filter::setDataCurve(curve, -std::numeric_limits<double>::infinity(),
                         std::numeric_limits<double>::infinity());
    if (!self)
        return;
    d_defer_duplicate_check = false;
    if (d_init_err || d_x.empty())
        return;
    d_data_x_min = d_from;
    d_data_x_max = d_to;
    finalizeInterpolantWindow(start, end);
}

bool Interpolation::setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                                     int startRow, int endRow, double xFrom, double xTo)
{
    if (d_method < 0 || d_method > 2) {
        d_init_err = true;
        return false;
    }
    if (xFrom > xTo)
        qSwap(xFrom, xTo);
    d_init_err = false;
    d_range_clipped = false;
    d_repeated_x_left_out = false;
    d_table = t;
    d_curve = nullptr;
    QPointer<Interpolation> self(this);
    d_defer_duplicate_check = true;
    const double negInf = -std::numeric_limits<double>::infinity();
    const double posInf = std::numeric_limits<double>::infinity();
    const bool ok = RecalcManager::readTableXYData(t, xColName, yColName, startRow, endRow,
                                                   negInf, posInf, true, d_x, d_y, d_indices)
            && isDataAcceptable();
    if (!self)
        return false;
    d_defer_duplicate_check = false;
    if (!ok || d_x.empty()) {
        d_init_err = true;
        return false;
    }
    d_data_x_min = d_x.front();
    d_data_x_max = d_x.back();
    d_from = d_data_x_min;
    d_to = d_data_x_max;
    finalizeInterpolantWindow(xFrom, xTo);
    return !self.isNull() && !d_init_err;
}

void Interpolation::finalizeInterpolantWindow(double start, double end)
{
    const double from = std::max(start, d_data_x_min);
    const double to = std::min(end, d_data_x_max);
    if (!(from < to)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Interpolation> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The interpolation range from %1 to %2 does not overlap the X "
                                   "range of the data (%3 to %4).")
                                        .arg(start)
                                        .arg(end)
                                        .arg(d_data_x_min)
                                        .arg(d_data_x_max));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }
    d_range_clipped = (from > start) || (to < end);
    d_from = from;
    d_to = to;

    // d_x is sorted. When the curve repeats an X or its X are out of order (a measurement that
    // starts over, "0, 0, 1, ..."), the interpolant is built from the points in [from, to] and
    // one point on each side of it, as before the whole curve was taken: such points outside the
    // range do not stop the interpolation. A neighbour whose X is repeated is left out and the
    // range ends at the point next to it; a repeated X inside the window is still an error.
    const size_t n = d_x.size();
    bool repeated = false;
    for (size_t i = 1; i < n && !repeated; ++i)
        repeated = !(d_x[i - 1] < d_x[i]);
    bool increasing = true, decreasing = true;
    for (size_t i = 1; i < d_indices.size(); ++i) {
        if (!(d_indices[i - 1] < d_indices[i]))
            increasing = false;
        if (!(d_indices[i - 1] > d_indices[i]))
            decreasing = false;
    }
    if (repeated || !(increasing || decreasing)) {
        size_t lo = size_t(std::lower_bound(d_x.cbegin(), d_x.cend(), d_from) - d_x.cbegin());
        size_t hi = size_t(std::upper_bound(d_x.cbegin(), d_x.cend(), d_to) - d_x.cbegin());
        if (lo > 0 && (lo < 2 || d_x[lo - 2] < d_x[lo - 1]))
            --lo;
        if (hi < n && (hi + 1 >= n || d_x[hi] < d_x[hi + 1]))
            ++hi;
        d_x = std::vector<double>(d_x.begin() + lo, d_x.begin() + hi);
        d_y = std::vector<double>(d_y.begin() + lo, d_y.begin() + hi);
        d_indices = std::vector<size_t>(d_indices.begin() + lo, d_indices.begin() + hi);
        if (!d_x.empty() && (d_x.front() > d_from || d_x.back() < d_to)) {
            d_from = std::max(d_from, d_x.front());
            d_to = std::min(d_to, d_x.back());
            d_repeated_x_left_out = true;
        }
    }
    QPointer<Interpolation> self(this);
    if (!isDataAcceptable()) {
        if (self)
            d_init_err = true;
    }
}

void Interpolation::output()
{
    if (d_init_err)
        return;
    std::vector<double> X(d_points);
    std::vector<double> Y(d_points);
    calculateOutputData(X, Y);
    if (d_init_err)
        return;
    d_last_out_x = X;
    d_last_out_y = Y;
    if (d_plot_result && d_graph)
        addResultCurve(X, Y);
}

void Interpolation::setMethod(int m)
{
    const bool quiet = isSilentOrNonInteractive()
            || (qApp && qApp->property("torigraph_noninteractive").toBool());
    if (m < 0 || m > 2) {
        if (!quiet) {
            QPointer<Interpolation> self(this);
            SafeModal::critical((ApplicationWindow *)parent(), tr("Error"),
                                tr("Unknown interpolation method, valid values are: 0 - Linear, "
                                   "1 - Cubic, 2 - Akima."));
            if (!self)
                return;
        }
        d_method = -1;
        d_init_err = true;
        return;
    }
    unsigned min_points = (m == Linear) ? 2u : static_cast<unsigned>(m + 3);
    if (d_x.size() < min_points) {
        if (!quiet) {
            QPointer<Interpolation> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("You need at least %1 points in order to perform this "
                                   "operation!")
                                        .arg(min_points));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }
    d_method = m;
    d_min_points = static_cast<int>(min_points);
}

void Interpolation::calculateOutputData(std::vector<double>& x, std::vector<double>& y)
{
    if (d_method < 0 || d_method > 2 || d_points <= 0
        || d_x.size() < static_cast<size_t>(std::max(2, d_min_points))
        || d_y.size() < d_x.size()) {
        d_init_err = true;
        return;
    }
    for (size_t i = 0; i < d_x.size(); ++i) {
        if (!std::isfinite(d_x[i]) || !std::isfinite(d_y[i])
            || (i > 0 && !(d_x[i - 1] < d_x[i]))) {
            d_init_err = true;
            return;
        }
    }

    gsl_interp_accel *acc = gsl_interp_accel_alloc();
    if (!acc) {
        d_init_err = true;
        return;
    }
    const gsl_interp_type *method = nullptr;
    switch (d_method) {
    case 0:
        method = gsl_interp_linear;
        break;
    case 1:
        method = gsl_interp_cspline;
        break;
    case 2:
        method = gsl_interp_akima;
        break;
    default:
        gsl_interp_accel_free(acc);
        d_init_err = true;
        return;
    }

    gsl_spline *interp = gsl_spline_alloc(method, d_x.size());
    if (!interp || gsl_spline_init(interp, d_x.data(), d_y.data(), d_x.size()) != 0) {
        if (interp)
            gsl_spline_free(interp);
        gsl_interp_accel_free(acc);
        d_init_err = true;
        return;
    }

    const double xMin = d_x.front();
    const double xMax = d_x.back();
    for (int j = 0; j < d_points; j++) {
        double rawX;
        if (j == 0) {
            rawX = d_from;
        } else if (j == d_points - 1) {
            rawX = d_to;
        } else {
            const double t = static_cast<double>(j) / static_cast<double>(d_points - 1);
            rawX = (1.0 - t) * d_from + t * d_to;
        }
        x[j] = rawX;
        const double evalX = std::clamp(rawX, xMin, xMax);
        y[j] = gsl_spline_eval(interp, evalX, acc);
    }

    gsl_spline_free(interp);
    gsl_interp_accel_free(acc);
}

bool Interpolation::isDataAcceptable() const
{
    if (d_method < 0 || d_method > 2)
        return false;
    if (!Filter::isDataAcceptable())
        return false;

    for (size_t i = 0; i < d_x.size(); ++i) {
        if (!std::isfinite(d_x[i]) || (i < d_y.size() && !std::isfinite(d_y[i])))
            return false;
    }

    // GSL interpolation routines fail on duplicate or non-strictly-monotonic x values. While the
    // whole curve is read (setDataCurve), they are checked on the points kept for the
    // interpolant afterwards.
    if (d_defer_duplicate_check)
        return true;
    for (size_t i = 1; i < d_x.size(); i++) {
        if (!(d_x[i - 1] < d_x[i])) {
            if (!isSilentOrNonInteractive()
                && !(qApp && qApp->property("torigraph_noninteractive").toBool())) {
                QPointer<const Interpolation> self(this);
                SafeModal::critical((ApplicationWindow *)parent(),
                                    tr("ToriGraph") + " - " + tr("Error"),
                                    tr("Several data points have the same x value causing divisions "
                                       "by zero, operation aborted!"));
                if (!self)
                    return false;
            }
            return false;
        }
    }

    return true;
}

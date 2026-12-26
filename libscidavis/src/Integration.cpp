/***************************************************************************
    File                 : Integration.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Numerical integration of data sets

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
#include "Integration.h"
#include "MultiLayer.h"
#include "Legend.h"
#include "RecalcEngine.h"

#include "SafeModalDialog.h"
#include <QMessageBox>
#include <QDateTime>
#include <QLocale>

#include <gsl/gsl_spline.h>
#include <gsl/gsl_interp.h>
#include <gsl/gsl_vector.h>

#include <stdexcept>
using namespace std;

Integration::Integration(ApplicationWindow *parent, Graph *g) : Filter(parent, g)
{
    init();
}

Integration::Integration(ApplicationWindow *parent, Graph *g, const QString &curveTitle)
    : Filter(parent, g)
{
    init();
    setDataFromCurve(curveTitle);
}

Integration::Integration(ApplicationWindow *parent, Graph *g, const QString &curveTitle,
                         double start, double end)
    : Filter(parent, g)
{
    init();
    setDataFromCurve(curveTitle, start, end);
}

void Integration::init()
{
    setObjectName(tr("Integration"));
    d_method = Linear;
    d_sort_data = true;
    d_result = NAN;
}

bool Integration::setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                                   int startRow, int endRow, double xFrom, double xTo)
{
    d_init_err = false;
    d_table = t;
    d_curve = nullptr;
    QPointer<Integration> self(this);
    if (!RecalcManager::readTableXYData(t, xColName, yColName, startRow, endRow, xFrom, xTo,
                                        d_sort_data, d_x, d_y, d_indices)
        || !isDataAcceptable()) {
        if (self)
            d_init_err = true;
        return false;
    }
    if (!self)
        return false;
    d_from = d_x.front();
    d_to = d_x.back();
    return true;
}

double Integration::trapezoid()
{
    if (d_x.empty() || d_y.size() != d_x.size())
        return 0.0;

    double sum = 0.0;
    vector<double> result;
    result.reserve(d_x.size());
    int size = int(d_x.size()) - 1;
    for (int i = 0; i < size; i++) {
        int j = i + 1;
        result.push_back(sum);
        sum += 0.5 * (d_y[j] + d_y[i]) * (d_x[j] - d_x[i]);
    }

    result.push_back(sum);
    d_points = int(d_x.size());
    d_last_out_x = d_x;
    d_last_out_y = result;
    if (d_plot_result && d_graph)
        addResultCurve(d_x, result);
    return sum;
}

bool Integration::isDataAcceptable() const
{
    switch (d_method) {
    case Linear:
    case Cubic:
    case Akima:
        break;
    default:
        if (!isSilentOrNonInteractive()) {
            QPointer<const Integration> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Unknown interpolation method. Valid values are: 0 - Linear, "
                                   "1 - Cubic, 2 - Akima."));
            if (!self)
                return false;
        }
        return false;
    }
    // GSL interpolation routines fail with division by zero on duplicate / non-increasing X values
    for (unsigned i = 1; i < d_x.size(); i++) {
        if (d_x[i - 1] >= d_x[i]) {
            if (!isSilentOrNonInteractive()) {
                QPointer<const Integration> self(this);
                SafeModal::critical(
                        (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                        tr("Several data points have the same x value causing divisions "
                           "by zero, operation aborted!"));
                if (!self)
                    return false;
            }
            return false;
        }
    }

    return Filter::isDataAcceptable();
}

void Integration::output()
{
    if ((!d_graph && !d_table) || d_x.size() < 2) {
        d_init_err = true;
        return;
    }
    const gsl_interp_type *method_t = nullptr;
    switch (d_method) {
    case Linear:
        method_t = gsl_interp_linear;
        break;
    case Cubic:
        method_t = gsl_interp_cspline;
        break;
    case Akima:
        method_t = gsl_interp_akima;
        break;
    default:
        d_init_err = true;
        return;
    }

    if (d_x.size() < gsl_interp_type_min_size(method_t)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Integration> self(this);
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                    tr("You need at least %1 points in order to perform this operation!")
                            .arg(gsl_interp_type_min_size(method_t)));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    gsl_interp *interpolation = gsl_interp_alloc(method_t, d_x.size());
    if (!interpolation) {
        d_init_err = true;
        return;
    }
    gsl_interp_accel *acc = gsl_interp_accel_alloc();
    if (!acc) {
        gsl_interp_free(interpolation);
        d_init_err = true;
        return;
    }
    if (gsl_interp_init(interpolation, d_x.data(), d_y.data(), d_x.size()) != 0) {
        gsl_interp_accel_free(acc);
        gsl_interp_free(interpolation);
        d_init_err = true;
        return;
    }

    d_result = gsl_interp_eval_integ(interpolation, d_x.data(), d_y.data(), d_from, d_to, acc);

    if (d_plot_result) {
        if (d_method == Linear) {
            trapezoid();
        } else {
            vector<double> cum(d_x.size(), 0.0);
            for (size_t i = 0; i < d_x.size(); ++i) {
                cum[i] = (d_x[i] <= d_from)
                        ? 0.0
                        : gsl_interp_eval_integ(interpolation, d_x.data(), d_y.data(), d_from,
                                                d_x[i], acc);
            }
            d_points = int(d_x.size());
            d_last_out_x = d_x;
            d_last_out_y = cum;
            if (d_graph)
                addResultCurve(d_x, cum);
        }
    }

    gsl_interp_accel_free(acc);
    gsl_interp_free(interpolation);
}

QString Integration::logInfo()
{
    if ((!d_graph && !d_table) || d_init_err || d_x.empty() || d_y.size() != d_x.size())
        return QString();

    QString method_name;
    switch (d_method) {
    case Linear:
        method_name = tr("Linear");
        break;
    case Cubic:
        method_name = tr("Cubic");
        break;
    case Akima:
        method_name = tr("Akima");
        break;
    default:
        return QString();
    }

    const QString srcTitle =
            (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0) ? d_curve->title().text() : objectName();
    const QString targetName = d_graph ? d_graph->parentPlotName() : (d_table ? d_table->name() : objectName());
    QString logInfo = "[" + QLocale().toString(QDateTime::currentDateTime()) + "\t" + tr("Plot")
            + ": \"" + targetName + "\"]\n";
    logInfo += "\n" + tr("Numerical integration of") + ": " + srcTitle
            + tr(" using ") + method_name + tr("Interpolation") + "\n";

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent());
    int prec = app ? app->d_decimal_digits : 6;
    logInfo += tr("Points") + ": " + QString::number(d_x.size()) + " " + tr("from")
            + " x = " + QLocale().toString(d_from, 'g', prec) + " ";
    logInfo += tr("to") + " x = " + QLocale().toString(d_to, 'g', prec) + "\n";

    size_t maxID = 0;
    for (size_t i = 1; i < d_y.size(); ++i) {
        if (d_y[i] > d_y[maxID])
            maxID = i;
    }

    logInfo += tr("Peak at") + " x = " + QLocale().toString(d_x[maxID], 'g', prec) + "\t";
    logInfo += "y = " + QLocale().toString(d_y[maxID], 'g', prec) + "\n";

    logInfo += tr("Area") + "=";
    logInfo += QLocale().toString(d_result, 'g', prec);
    logInfo += "\n-------------------------------------------------------------\n";

    return logInfo;
}

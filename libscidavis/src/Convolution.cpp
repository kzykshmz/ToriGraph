/***************************************************************************
    File                 : Convolution.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Numerical convolution/deconvolution of data sets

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
#include "Convolution.h"
#include "core/Project.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "ColorButton.h"
#include "core/column/Column.h"

#include "SafeModalDialog.h"
#include <QMessageBox>
#include <QLocale>
#include <gsl/gsl_fft_halfcomplex.h>

#include <algorithm>
#include <cmath>
#include <vector>

Convolution::Convolution(ApplicationWindow *parent, Table *t, const QString &signalColName,
                         const QString &responseColName)
    : Filter(parent, t)
{
    setObjectName(tr("Convolution"));
    setDataFromTable(t, signalColName, responseColName);
}

void Convolution::setDataFromTable(Table *t, const QString &signalColName,
                                   const QString &responseColName)
{
    if (t && d_table != t)
        d_table = t;
    if (!d_table) {
        d_init_err = true;
        return;
    }

    int signal_col = d_table->colIndex(signalColName);
    int response_col = d_table->colIndex(responseColName);

    if (signal_col < 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Convolution> self(this);
            SafeModal::warning((ApplicationWindow *)parent(),
                               tr("ToriGraph") + " - " + tr("Error"),
                               tr("The signal data set %1 does not exist!").arg(signalColName));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    } else if (response_col < 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Convolution> self(this);
            SafeModal::warning(
                    (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                    tr("The response data set %1 does not exist!").arg(responseColName));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    std::vector<double> responseVals;
    int rows = d_table->numRows();
    for (int i = 0; i < rows; i++) {
        const double v = tableSample(d_table, i, response_col);
        if (std::isfinite(v))
            responseVals.push_back(v);
    }
    const size_t d_n_response = responseVals.size();
    if (rows <= 0 || d_n_response == 0 || d_n_response >= static_cast<size_t>(rows / 2)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Convolution> self(this);
            SafeModal::warning((ApplicationWindow *)parent(),
                               tr("ToriGraph") + " - " + tr("Error"),
                               tr("The response dataset '%1' must be less then half the size of "
                                  "the signal dataset '%2'!")
                                       .arg(responseColName)
                                       .arg(signalColName));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    } else if (d_n_response % 2 == 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Convolution> self(this);
            SafeModal::warning(
                    (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                    tr("The response dataset '%1' must contain an odd number of points!")
                            .arg(responseColName));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    size_t d_n_signal = 16; // tmp number of points
    while (d_n_signal < static_cast<size_t>(rows) + d_n_response - 1)
        d_n_signal *= 2;
    d_points = rows;

    try {
        d_x.resize(d_n_signal);
        d_y.resize(d_n_response);
    } catch (const std::bad_alloc &e) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Convolution> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Could not allocate memory, operation aborted!\n")
                                        + tr("Allocator returned: ") + e.what());
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    const std::vector<double> signal = tableSignal(d_table, signal_col);
    std::copy(signal.begin(), signal.end(), d_x.begin());
    std::fill(d_x.begin() + rows, d_x.end(), 0.0);
    for (size_t i = 0; i < d_n_response; i++)
        d_y[i] = responseVals[i];
}

void Convolution::output()
{
    convlv(d_x.data(), d_x.size(), d_y.data(), d_y.size(), 1);
    d_x.resize(d_points); // the rest is zero padding for the FFT and the wrapped negative lags
    addResultCurve();
}

void Convolution::addResultCurve()
{
    ApplicationWindow *app = (ApplicationWindow *)parent();
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    if (!app || !d_table)
        return;

    const size_t nOut = d_x.size();
    if (nOut == 0)
        return;

    int cols = d_table->numCols();
    int cols2 = cols + 1;

    d_table->addCol();
    d_table->addCol();
    std::vector<double> x_temp(nOut);
    ScopedColumnFill fill({ d_table->column(cols), d_table->column(cols2) });
    for (size_t i = 0; i < nOut; i++) {
        double x = double(i + 1);
        x_temp[i] = x;

        d_table->column(cols)->setValueAt(static_cast<int>(i), x);
        d_table->column(cols2)->setValueAt(static_cast<int>(i), d_x[i]);
    }
    fill.finish();

    QStringList l = d_table->colNames().filter(tr("Index"));
    QString id = QString::number((int)l.size() + 1);
    QString label = objectName() + id;

    d_table->setColName(cols, tr("Index") + id);
    d_table->setColName(cols2, label);
    d_table->setColPlotDesignation(cols, SciDAVis::X);

    MultiLayer *ml = app->newGraph(objectName() + tr("Plot"));
    if (!ml || !ml->activeGraph())
        return;

    DataCurve *c = new DataCurve(d_table, d_table->colName(cols), d_table->colName(cols2));
    c->setData(x_temp.data(), d_x.data(), static_cast<int>(nOut));
    c->setPen(QPen(d_curveColor, 1));
    ml->activeGraph()->insertPlotItem(c, Graph::Line);
    ml->activeGraph()->updatePlot();
}

void Convolution::convlv(double *sig, int n, double *dres, int m, int sign)
{
    double *res = new double[n];
    memset(res, 0, n * sizeof(double));
    int i, m2 = m / 2;
    for (i = 0; i < m2; i++) { // store the response in wrap around order, see Numerical Recipes doc
        res[i] = dres[m2 + i];
        res[n - m2 + i] = dres[i];
    }

    // m is odd (enforced in setDataFromTable): the last coefficient is lag +m2.
    if (m % 2 == 1)
        res[m2] = dres[m - 1];

    // calculate ffts
    gsl_fft_real_radix2_transform(res, 1, n);
    gsl_fft_real_radix2_transform(sig, 1, n);

    // GSL radix-2 halfcomplex layout: [0] = Re(0), [k] = Re(k) and [n-k] = Im(k) for
    // 1 <= k < n/2, [n/2] = Re(n/2). Only k = 0 and k = n/2 (Nyquist) are purely real.
    double re, im, size;
    const int nh = n / 2;

    // Deconvolution divides by the response spectrum. Symmetric kernels such as [1,2,1] or
    // [1,4,6,4,1] have an exact zero at the Nyquist bin, and 0/0 there would spread inf/NaN
    // over every output point after the inverse FFT. Bins whose magnitude is zero or below
    // 1e-12 of the largest bin carry no recoverable information: their output is set to 0.
    double zeroMag = 0.0; // magnitude threshold
    if (sign != 1) {
        double maxMag = 0.0;
        for (i = 0; i <= nh; i++) {
            double mag;
            if (i == 0 || i == nh)
                mag = std::fabs(res[i]);
            else
                mag = std::hypot(res[i], res[n - i]);
            if (std::isfinite(mag) && mag > maxMag)
                maxMag = mag;
        }
        const double relTol = 1e-12;
        zeroMag = maxMag * relTol;
    }

    for (i = 0; i <= nh; i++) { // multiply/divide both ffts
        if (i == 0 || i == nh) {
            if (sign == 1)
                sig[i] = res[i] * sig[i];
            else {
                const double mag = std::fabs(res[i]);
                if (!std::isfinite(mag) || !(mag > zeroMag))
                    sig[i] = 0.0;
                else {
                    const double q = sig[i] / res[i];
                    sig[i] = std::isfinite(q) ? q : 0.0;
                }
            }
        } else {
            int ni = n - i;
            if (sign == 1) {
                re = res[i] * sig[i] - res[ni] * sig[ni];
                im = res[i] * sig[ni] + res[ni] * sig[i];
            } else {
                const double r = res[i];
                const double ri = res[ni];
                const double mag = std::hypot(r, ri);
                if (!std::isfinite(mag) || !(mag > zeroMag)) {
                    sig[i] = 0.0;
                    sig[ni] = 0.0;
                    continue;
                }
                const double sr = r / mag;
                const double si = ri / mag;
                size = sr * sr + si * si;
                if (!std::isfinite(size) || !(size > 0.0)) {
                    sig[i] = 0.0;
                    sig[ni] = 0.0;
                    continue;
                }
                re = ((sr * sig[i] + si * sig[ni]) / size) / mag;
                im = ((sr * sig[ni] - si * sig[i]) / size) / mag;
                if (!std::isfinite(re) || !std::isfinite(im)) {
                    sig[i] = 0.0;
                    sig[ni] = 0.0;
                    continue;
                }
            }

            sig[i] = re;
            sig[ni] = im;
        }
    }
    delete[] res;
    gsl_fft_halfcomplex_radix2_inverse(sig, 1, n); // inverse fft
}
/**************************************************************************
 *             Class Deconvolution                                         *
 ***************************************************************************/

Deconvolution::Deconvolution(ApplicationWindow *parent, Table *t, const QString &signalColName,
                             const QString &responseColName)
    : Convolution(parent, t, signalColName, responseColName)
{
    setObjectName(tr("Deconvolution"));
}

void Deconvolution::output()
{
    convlv(d_x.data(), d_x.size(), d_y.data(), d_y.size(), -1);
    d_x.resize(d_points);
    addResultCurve();
}

/***************************************************************************
    File                 : SmoothFilter.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Numerical smoothing of data sets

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
#ifndef SMOOTHFILTER_H
#define SMOOTHFILTER_H

#include "Filter.h"
#include <gsl/gsl_matrix_double.h>

#include <limits>
#include <vector>

class Table;

class SmoothFilter : public Filter
{
    Q_OBJECT

public:
    SmoothFilter(ApplicationWindow *parent, Graph *g, const QString &curveTitle, int m = 3);
    SmoothFilter(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
                 double end, int m = 3);
    explicit SmoothFilter(ApplicationWindow *parent, int m = 3);

    enum SmoothMethod {
        SavitzkyGolay = 1,
        FFT = 2,
        Average = 3,
        LOWESS = 4,
        Whittaker = 5,
        Median = 6
    };

    int method() { return (int)d_method; };
    void setMethod(int m);
    void setMethod(SmoothMethod m) { setMethod((int)m); };

    void setSmoothPoints(int points, int left_points = 0);
    //! Sets the polynomial order in the Savitky-Golay algorithm.
    void setPolynomOrder(int order);

    //! Sets the span fraction in (0, 1] for Cleveland LOWESS smoothing (default 0.2).
    void setLowessSpan(double fraction);
    double lowessSpan() const { return d_lowess_span; }

    //! Sets the roughness penalty lambda > 0 for Eilers Whittaker smoothing (default 100.0).
    void setWhittakerLambda(double lambda);
    double whittakerLambda() const { return d_whittaker_lambda; }

    //! Notice about how X was treated (non-uniform / non-monotonic spacing); empty if none.
    QString xHandlingNotice() const { return d_notice; }

    //! The same notice for a smoother that works on the point index (e.g. the Gaussian kernel of
    //! signal.smooth): non-monotonic or unequally spaced X; empty if X is equally spaced.
    static QString indexSmoothingXNotice(const std::vector<double> &x, const QString &methodName);
    //! Notice for a window that ends before 3 sigma of the Gaussian kernel
    static QString cutGaussianNotice(int halfPoints, double sigma);

    void setPlotResult(bool on) { d_plot_result = on; }
    bool setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                          int startRow = 0, int endRow = -1,
                          double xFrom = -std::numeric_limits<double>::infinity(),
                          double xTo = std::numeric_limits<double>::infinity());
    const std::vector<double> &lastOutputX() const { return d_last_out_x; }
    const std::vector<double> &lastOutputY() const { return d_last_out_y; }

protected:
    QString logInfo() override;
    void output() override;

private:
    void init(int m);
    void calculateOutputData(std::vector<double>& x, std::vector<double>&  y) override;
    void smoothFFT(std::vector<double>& x, std::vector<double>&  y);
    void smoothAverage(std::vector<double>& x, std::vector<double>&  y);
    void smoothSavGol(std::vector<double>& x, std::vector<double>&  y);
    void smoothModifiedSavGol(std::vector<double>& x, std::vector<double>&  y);
    void smoothLowess(std::vector<double>& x, std::vector<double>&  y);
    void smoothWhittaker(std::vector<double>& x, std::vector<double>&  y);
    void smoothMedian(std::vector<double>& x, std::vector<double>&  y);
    static int savitzkyGolayCoefficients(int points, int polynom_order, gsl_matrix *h);

    //! The smooth method.
    SmoothMethod d_method = Average;

    //! The number of (right) adjacents points used to smooth the data set.
    int d_right_points;

    //! The number of left adjacents points used by the Savitzky-Golay algorithm.
    int d_left_points;

    //! Polynomial order in the Savitzky-Golay algorithm.
    int d_polynom_order;

    //! Span fraction for Cleveland LOWESS smoothing.
    double d_lowess_span;

    //! Roughness penalty parameter for Whittaker penalized least squares smoothing.
    double d_whittaker_lambda;

    //! Notice written to the results log after smoothing (X spacing handling).
    QString d_notice;
    bool d_plot_result = true;
    std::vector<double> d_last_out_x;
    std::vector<double> d_last_out_y;
};

#endif

/***************************************************************************
    File                 : Integration.h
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
#ifndef INTEGRATION_H
#define INTEGRATION_H

#include "Filter.h"

class Integration : public Filter
{
    Q_OBJECT

public:
    enum InterpolationMethod { Linear, Cubic, Akima };

    Integration(ApplicationWindow *parent, Graph *g);
    Integration(ApplicationWindow *parent, Graph *g, const QString &curveTitle);
    Integration(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
                double end);

    InterpolationMethod method() { return d_method; };
    void setMethod(InterpolationMethod method)
    {
        if (method != Linear && method != Cubic && method != Akima)
            return;
        InterpolationMethod backup = d_method;
        d_method = method;
        if (!d_x.empty() && !isDataAcceptable())
            d_method = backup;
    };

    double result() { return d_result; }
    //! false: compute the area only, without adding the integral curve (and its hidden table)
    //! to the graph, so the graph (curves, legend, axis ranges) stays as it was.
    void setPlotResult(bool on) { d_plot_result = on; }
    bool setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                          int startRow = 0, int endRow = -1,
                          double xFrom = -std::numeric_limits<double>::infinity(),
                          double xTo = std::numeric_limits<double>::infinity());
    const std::vector<double> &lastOutputX() const { return d_last_out_x; }
    const std::vector<double> &lastOutputY() const { return d_last_out_y; }

protected:
    bool isDataAcceptable() const override;
    void setDataCurve(int curve, double start, double end) override;
    bool resultHasSourceUnits() const override { return false; }

private:
    void init();
    double trapezoid();
    //! Limits between two data points: the area reaches up to the limits, not only to the first
    //! and last point inside them. \a x, \a y: all points of the data.
    void setLimits(double from, double to, const std::vector<double> &x,
                   const std::vector<double> &y);
    QString logInfo() override;
    void output() override;

    //! The method for computing the interpolation used for integrating.
    InterpolationMethod d_method;

    double d_result;
    bool d_plot_result = true;
    //! The data point before the lower / after the upper limit (at most one each).
    std::vector<QPointF> d_before;
    std::vector<QPointF> d_after;
    std::vector<double> d_last_out_x;
    std::vector<double> d_last_out_y;
};

#endif

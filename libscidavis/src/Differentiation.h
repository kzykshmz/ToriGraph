/***************************************************************************
    File                 : Differentiation.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Numerical differentiation of data sets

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
#ifndef DIFFERENTIATION_H
#define DIFFERENTIATION_H

#include "Filter.h"

#include <QPointer>

class Differentiation : public Filter
{
    Q_OBJECT

public:
    Differentiation(ApplicationWindow *parent, Graph *g);
    Differentiation(ApplicationWindow *parent, Graph *g, const QString &curveTitle);
    Differentiation(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
                    double end);

    //! Notice about how X was treated (sorted by X, or the turning points of a scan that goes
    //! back); empty when X was monotonic.
    QString xHandlingNotice() const { return d_notice; }
    //! Why the last run() refused to differentiate; empty if it did not.
    QString errorMessage() const { return d_error_message; }

    bool setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                          int startRow = 0, int endRow = -1,
                          double xFrom = -std::numeric_limits<double>::infinity(),
                          double xTo = std::numeric_limits<double>::infinity());
    void setPlotResult(bool on) { d_plot_result = on; }
    const std::vector<double> &lastOutputX() const { return d_last_out_x; }
    const std::vector<double> &lastOutputY() const { return d_last_out_y; }
    //! Hidden table behind the derivative graph that the last run() drew (nullptr if it drew
    //! none). A recalculation link rewrites it so that the derivative graph stays current.
    Table *lastPlotTable() const { return d_last_plot_table.data(); }

protected:
    QString logInfo() override;
    bool resultHasSourceUnits() const override { return false; }

private:
    void init();
    void output() override;

    QString d_notice;
    QString d_error_message;
    bool d_plot_result = true;
    std::vector<double> d_last_out_x;
    std::vector<double> d_last_out_y;
    QPointer<Table> d_last_plot_table;
};
#endif

/***************************************************************************
    File                 : FFT.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Numerical FFT of data sets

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
#ifndef FFT_H
#define FFT_H

#include "Filter.h"
#include "CurveMathTools.h"

class FFT : public Filter
{
    Q_OBJECT

public:
    FFT(ApplicationWindow *parent, Table *t, const QString &realColName,
        const QString &imagColName = QString(), const QString &xColName = QString());
    FFT(ApplicationWindow *parent, Graph *g, const QString &curveTitle);

    void setInverseFFT(bool inverse = true) { d_inverse = inverse; };
    //! Interval between neighbouring points of the source data (blank and masked ones included).
    void setSampling(double sampling);
    //! Unit of the X column of the result: that of 1 / X of the data (Hz, kHz, 1/d ...).
    QString frequencyUnit() const;
    //! Value of an X column as FFT takes it: dates in days, as on a graph.
    static double xValue(const Column *x, int row);
    //! Whether the X column of a worksheet is taken when none is named: numbers, dates, or a text
    //! column with a number in every row that has a sample. Otherwise (names) the row index is X.
    static bool isAutomaticX(Table *t, int xCol, int realCol);
    //! The grid for samples at \a x (any order; values that are no numbers are left out).
    static CurveMathTools::SamplingGrid gridOf(std::vector<double> x);
    //! Interval between neighbouring source points of a curve as setSampling() takes it: the mean
    //! one, or the usual one of data with gaps (rows of the X column whose Y is blank count as points); 0 when it is not defined.
    static double sourceInterval(const QwtPlotCurve *c);
    void normalizeAmplitudes(bool norm = true) { d_normalize = norm; };
    void shiftFrequencies(bool shift = true) { d_shift_order = shift; };

private:
    void init();
    void output();
    void output(QList<Column *> columns);

    QList<Column *> fftTable();

    void setDataFromTable(Table *t, const QString &realColName,
                          const QString &imagColName = QString(),
                          const QString &xColName = QString());

    double d_sampling;
    CurveMathTools::SamplingGrid d_grid;
    //! Step of the grid the transform works on / interval between neighbouring source points.
    //! Differs from 1 when blank or masked points between the samples were left out.
    double d_grid_ratio;
    //! Sampling interval found in the data, and the unit of X.
    double d_data_sampling;
    QString d_x_unit;
    //! Flag telling if an inverse FFT must be performed.
    bool d_inverse;
    //! Flag telling if the amplitudes in the output spectrum must be normalized.
    bool d_normalize;
    //! Flag telling if the output frequencies must be shifted in order to have a zero-centered spectrum.
    bool d_shift_order;

    int d_real_col, d_imag_col;
};

#endif

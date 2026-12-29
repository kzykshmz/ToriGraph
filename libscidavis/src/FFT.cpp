/***************************************************************************
    File                 : FFT.cpp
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
#include "FFT.h"
#include "CurveMathTools.h"
#include "core/Project.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "ColorButton.h"
#include "PlotCurve.h"
#include "core/column/Column.h"
#include "core/datatypes/NumericDateTimeBaseFilter.h"

#include <QApplication>
#include "SafeModalDialog.h"
#include <QMessageBox>
#include <QLocale>

#include <gsl/gsl_fft_complex.h>
#include <gsl/gsl_fft_halfcomplex.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

// Brings the samples onto the uniform grid FFT works on and sets the sampling interval.
// Rows whose X or Y is not finite (e.g. empty rows below the data, or invalid cells) are
// dropped; the grid of the remaining m samples is that of CurveMathTools::samplingGrid(): m points
// with dt = (xmax - xmin)/(m - 1), or more when the samples have gaps. FFTDialog's default
// sampling interval comes from the same function, so the value it hands to FFT::setSampling()
// describes this grid. x and yInterleaved get the size of the grid.
CurveMathTools::SamplingGrid ensureUniformGridAndSampling(std::vector<double> &x,
                                                          std::vector<double> &yInterleaved,
                                                          double &samplingOut)
{
    CurveMathTools::SamplingGrid grid;
    const size_t n = x.size();
    if (n < 2 || yInterleaved.size() < 2 * n)
        return grid;

    struct Sample {
        double x;
        double re;
        double im;
    };
    std::vector<Sample> pts;
    pts.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (std::isfinite(x[i]) && std::isfinite(yInterleaved[2 * i])
            && std::isfinite(yInterleaved[2 * i + 1])) {
            pts.push_back({ x[i], yInterleaved[2 * i], yInterleaved[2 * i + 1] });
        }
    }
    const size_t m = pts.size();
    if (m < 2)
        return grid;

    // Ascending X: the frequencies are listed for a positive sampling interval.
    const bool descending = pts.back().x < pts.front().x;
    if (descending)
        std::reverse(pts.begin(), pts.end());

    bool sorted = true;
    for (size_t i = 1; i < m; ++i) {
        if (pts[i].x < pts[i - 1].x) {
            sorted = false;
            break;
        }
    }
    if (!sorted) {
        std::stable_sort(pts.begin(), pts.end(),
                         [](const Sample &a, const Sample &b) { return a.x < b.x; });
    }

    const double xMin = pts.front().x;
    const double xMax = pts.back().x;
    const double span = xMax - xMin;
    if (!std::isfinite(span) || span <= 0.0)
        return grid;

    std::vector<double> xs(m);
    for (size_t i = 0; i < m; ++i)
        xs[i] = pts[i].x;
    grid = CurveMathTools::samplingGrid(xs);
    const double uniformDt = grid.step;
    if (!std::isfinite(uniformDt) || uniformDt <= 0.0)
        return grid;

    bool isUniform = sorted && grid.points == m;
    if (isUniform) {
        for (size_t i = 1; i < m; ++i) {
            const double step = pts[i].x - pts[i - 1].x;
            if (step <= 0.0 || std::fabs(step - uniformDt) > 1e-2 * uniformDt) {
                isUniform = false;
                break;
            }
        }
    }

    samplingOut = uniformDt;
    if (isUniform) {
        if (m == n && !descending)
            return grid; // nothing dropped: keep the data untouched
        std::vector<double> newX(m);
        std::vector<double> newY(2 * m);
        for (size_t i = 0; i < m; ++i) {
            newX[i] = pts[i].x;
            newY[2 * i] = pts[i].re;
            newY[2 * i + 1] = pts[i].im;
        }
        x = std::move(newX);
        yInterleaved = std::move(newY);
        return grid;
    }

    // Resample onto the uniform grid over [xMin, xMax] via linear interpolation
    std::vector<double> newX(grid.points);
    std::vector<double> newY(2 * grid.points, 0.0);
    size_t j = 0;
    for (size_t i = 0; i < grid.points; ++i) {
        const double gx = (i + 1 == grid.points) ? xMax : (xMin + static_cast<double>(i) * uniformDt);
        newX[i] = gx;
        while (j + 2 < m && pts[j + 1].x < gx)
            ++j;
        const double x0 = pts[j].x;
        const double x1 = pts[j + 1].x;
        const double dx = x1 - x0;
        double re = pts[j].re;
        double im = pts[j].im;
        if (std::isfinite(dx) && dx > 0.0) {
            const double num = gx - x0;
            const double t = std::isfinite(num) ? std::clamp(num / dx, 0.0, 1.0)
                                                : ((gx >= x0) ? 1.0 : 0.0);
            const double interpRe = (1.0 - t) * pts[j].re + t * pts[j + 1].re;
            const double interpIm = (1.0 - t) * pts[j].im + t * pts[j + 1].im;
            re = std::isfinite(interpRe) ? interpRe : pts[j + 1].re;
            im = std::isfinite(interpIm) ? interpIm : pts[j + 1].im;
        }
        newY[2 * i] = re;
        newY[2 * i + 1] = im;
    }
    x = std::move(newX);
    yInterleaved = std::move(newY);
    return grid;
}

// How much wider the grid is than the spacing of the source points it was made from.
double gridRatio(double gridStep, double sourceStep)
{
    const double r = gridStep / sourceStep;
    return (sourceStep > 0.0 && std::isfinite(r) && r > 0.0) ? r : 1.0;
}

} // namespace

FFT::FFT(ApplicationWindow *parent, Table *t, const QString &realColName,
         const QString &imagColName, const QString &xColName)
    : Filter(parent, t)
{
    init();
    setDataFromTable(t, realColName, imagColName, xColName);
}

FFT::FFT(ApplicationWindow *parent, Graph *g, const QString &curveTitle) : Filter(parent, g)
{
    init();
    setDataFromCurve(curveTitle);
    // intersperse 0 imaginary components
    std::vector<double> tmp(2 * d_x.size(), 0.0);
    for (size_t i = 0; i < d_x.size(); ++i)
        tmp[2 * i] = d_y[i];
    d_y = std::move(tmp);
    const double sourceStep = sourceInterval(d_curve); // d_x lacks the masked points
    d_grid = ensureUniformGridAndSampling(d_x, d_y, d_sampling);
    if (sourceStep > 0.0)
        d_grid_ratio = gridRatio(d_sampling, sourceStep);
    d_data_sampling = d_sampling;
    d_x_unit = CurveMathTools::xUnitOf(d_curve);
}

void FFT::setSampling(double sampling)
{
    d_sampling = sampling * d_grid_ratio;
    // An interval that is not that of the data (0.001 for points 1 ms apart) is one in seconds.
    const double ratio = std::fabs(d_sampling / d_data_sampling);
    if (!(ratio > 0.5 && ratio < 2.0))
        d_x_unit.clear();
}

QString FFT::frequencyUnit() const
{
    // The spectrum of data in seconds has always been transformed back to seconds.
    const QString unit = CurveMathTools::reciprocalUnit(d_x_unit);
    return (d_inverse && unit == QLatin1String("Hz")) ? QStringLiteral("s") : unit;
}

double FFT::xValue(const Column *x, int row)
{
    if (x->columnMode() == SciDAVis::ColumnMode::DateTime)
        return NumericDateTimeBaseFilter::axisValue(x->dateTimeAt(row));
    return x->valueAt(row);
}

bool FFT::isAutomaticX(Table *t, int xCol, int realCol)
{
    const Column *x = t ? t->column(xCol) : nullptr;
    if (!x)
        return false;
    if (x->columnMode() != SciDAVis::ColumnMode::Text)
        return x->columnMode() == SciDAVis::ColumnMode::Numeric
                || x->columnMode() == SciDAVis::ColumnMode::DateTime;
    int numbers = 0;
    for (int r = 0; r < t->numRows(); ++r) {
        if (std::isfinite(tableSample(t, r, xCol)))
            ++numbers;
        else if (!x->isMasked(r) && std::isfinite(tableSample(t, r, realCol)))
            return false;
    }
    return numbers >= 2;
}

CurveMathTools::SamplingGrid FFT::gridOf(std::vector<double> x)
{
    x.erase(std::remove_if(x.begin(), x.end(), [](double v) { return !std::isfinite(v); }), x.end());
    std::sort(x.begin(), x.end());
    return CurveMathTools::samplingGrid(x);
}

double FFT::sourceInterval(const QwtPlotCurve *c)
{
    if (!c)
        return 0.0;
    std::vector<double> xs;
    for (int i = 0; i < static_cast<int>(c->dataSize()); ++i) {
        if (std::isfinite(c->y(i))) // FFT drops points with a non-finite Y as well
            xs.push_back(PlotCurve::dataPoint(c, i).x());
    }
    const CurveMathTools::SamplingGrid grid = gridOf(xs);
    const double step = grid.step;
    if (grid.points > xs.size())
        return step; // the blank rows are among the filled gaps

    // The curve has no point for a row with a blank Y: count the rows of its X column instead.
    const DataCurve *dc = dynamic_cast<const DataCurve *>(c);
    if (!dc || !dc->table() || xs.size() < 2)
        return step;
    Column *xCol = dc->table()->column(
            dc->type() == Graph::HorizontalBars ? dc->yColumnName() : dc->xColumnName());
    const int row0 = dc->tableRow(0);
    const int row1 = dc->tableRow(static_cast<int>(dc->dataSize()) - 1);
    if (!xCol || row0 < 0 || row1 < 0)
        return step;
    int rows = 0;
    for (int r = std::min(row0, row1); r <= std::max(row0, row1); ++r) {
        if (!xCol->isInvalid(r))
            ++rows;
    }
    if (rows <= static_cast<int>(xs.size()))
        return step;
    return step * static_cast<double>(xs.size() - 1) / static_cast<double>(rows - 1);
}

void FFT::init()
{
    setObjectName(tr("FFT"));
    d_inverse = false;
    d_normalize = true;
    d_shift_order = true;
    d_real_col = -1;
    d_imag_col = -1;
    d_sampling = 1.0;
    d_grid_ratio = 1.0;
    d_data_sampling = 1.0;
}

QList<Column *> FFT::fftTable()
{
    if (d_x.empty() || d_y.size() < 2 * d_x.size()) {
        d_init_err = true;
        return QList<Column *>();
    }

    std::vector<double> amp;

    gsl_fft_complex_wavetable *wavetable = nullptr;
    gsl_fft_complex_workspace *workspace = nullptr;

    try {
        amp.resize(d_x.size());
        wavetable = gsl_fft_complex_wavetable_alloc(d_x.size());
        workspace = gsl_fft_complex_workspace_alloc(d_x.size());
        if ((nullptr == wavetable) || (nullptr == workspace))
            throw std::bad_alloc();
    } catch (const std::bad_alloc &) {
        QPointer<FFT> self(this);
        if (!isSilentOrNonInteractive()
            && !(qApp && qApp->property("torigraph_noninteractive").toBool())) {
            SafeModal::critical((ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                                tr("Could not allocate memory, operation aborted!"));
        }
        if (nullptr != wavetable)
            gsl_fft_complex_wavetable_free(wavetable);
        if (nullptr != workspace)
            gsl_fft_complex_workspace_free(workspace);
        if (self)
            d_init_err = true;
        return QList<Column *>();
    }

    // A negative interval (X in descending order) describes the same grid step.
    const double absSampling = std::fabs(d_sampling);
    const double safeSampling = (std::isfinite(absSampling) && absSampling > 0.0) ? absSampling : 1.0;
    const size_t n = d_x.size();
    const double denom = static_cast<double>(n) * safeSampling;
    const double df = (std::isfinite(denom) && denom > 0.0) ? (1.0 / denom) : 0.0; // frequency sampling
    const size_t maxFreqIndex = d_shift_order ? (n / 2) : ((n > 0) ? (n - 1) : 0);
    const double maxFreq = (maxFreqIndex > 0) ? (static_cast<double>(maxFreqIndex) * df) : df;
    if (!std::isfinite(df) || !(df > 0.0) || !std::isfinite(maxFreq)) {
        gsl_fft_complex_wavetable_free(wavetable);
        gsl_fft_complex_workspace_free(workspace);
        d_init_err = true;
        return QList<Column *>();
    }
    double aMax = 0.0; // max amplitude
    QList<Column *> columns;
    if (!d_inverse) {
        columns << new Column(tr("Frequency"), SciDAVis::ColumnMode::Numeric);
        gsl_fft_complex_forward(d_y.data(), 1, n, wavetable, workspace);
    } else {
        columns << new Column(tr("Time"), SciDAVis::ColumnMode::Numeric);
        gsl_fft_complex_inverse(d_y.data(), 1, n, wavetable, workspace);
    }

    gsl_fft_complex_wavetable_free(wavetable);
    gsl_fft_complex_workspace_free(workspace);

    if (d_shift_order) {
        const int n2 = static_cast<int>(n / 2);
        for (size_t i = 0; i < n; i++)
            d_x[i] = (static_cast<int>(i) - n2) * df;
        if (n > 1) {
            const size_t shiftPairs = (n + 1) / 2;
            std::rotate(d_y.begin(),
                        d_y.begin() + static_cast<std::ptrdiff_t>(2 * shiftPairs),
                        d_y.begin() + static_cast<std::ptrdiff_t>(2 * n));
        }
    } else {
        for (size_t i = 0; i < n; i++)
            d_x[i] = static_cast<double>(i) * df;
    }

    for (size_t i = 0; i < d_x.size(); i++) {
        size_t i2 = 2 * i;
        double a = std::hypot(d_y[i2], d_y[i2 + 1]);
        amp[i] = a;
        if (!std::isfinite(a))
            aMax = a;
        else if (std::isfinite(aMax) && a > aMax)
            aMax = a;
    }

    columns << new Column(tr("Real"), SciDAVis::ColumnMode::Numeric);
    columns << new Column(tr("Imaginary"), SciDAVis::ColumnMode::Numeric);
    columns << new Column(tr("Amplitude"), SciDAVis::ColumnMode::Numeric);
    columns << new Column(tr("Angle"), SciDAVis::ColumnMode::Numeric);
    for (int i = 0; i < static_cast<int>(d_x.size()); i++) {
        int i2 = 2 * i;
        const double re = d_y[i2];
        const double im = d_y[i2 + 1];
        columns.at(0)->setValueAt(i, d_x[i]);
        columns.at(1)->setValueAt(i, re);
        columns.at(2)->setValueAt(i, im);
        if (d_normalize)
            columns.at(3)->setValueAt(
                    i, (std::isfinite(aMax) && aMax > 0.0) ? (amp[i] / aMax) : amp[i]);
        else
            columns.at(3)->setValueAt(i, amp[i]);
        columns.at(4)->setValueAt(i, (re == 0.0 && im == 0.0) ? 0.0 : std::atan2(im, re));
    }

    const QString unit = frequencyUnit();
    if (unit != QLatin1String("Hz") && unit != QLatin1String("s"))
        columns.at(0)->setUnits(unit);
    columns.at(0)->setPlotDesignation(SciDAVis::X);
    columns.at(1)->setPlotDesignation(SciDAVis::Y);
    columns.at(2)->setPlotDesignation(SciDAVis::Y);
    columns.at(3)->setPlotDesignation(SciDAVis::Y);
    columns.at(4)->setPlotDesignation(SciDAVis::Y);
    return columns;
}

void FFT::output()
{
    QList<Column *> columns;
    if (!d_y.empty())
        columns = fftTable();

    if (!columns.isEmpty())
        output(columns);
}

void FFT::output(QList<Column *> columns)
{
    ApplicationWindow *app = (ApplicationWindow *)parent();
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    const QString source = d_curve ? d_curve->title().text()
                                   : (d_table ? d_table->colName(d_real_col) : QString());
    CurveMathTools::reportSamplingGaps(app, d_grid, source, CurveMathTools::reciprocalUnit(d_x_unit));
    QString tableName = app->generateUniqueName(objectName());
    Table *t = app->newHiddenTable(tableName, d_explanation, columns);
    MultiLayer *ml = app->multilayerPlot(t, QStringList() << tableName + "_" + tr("Amplitude"), 0);
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (g) {
        g->setCurvePen(0, QPen(d_curveColor, 1));

        Plot *plot = g->plotWidget();
        plot->setTitle(QString());
        // Through Graph, which keeps it as a given title: set on the plot, it was still marked
        // automatic and the next refresh took the column name, without the unit.
        g->setAxisTitleAuto(QwtPlot::xBottom, false);
        g->setAxisTitle(QwtPlot::xBottom,
                        (d_inverse ? tr("Time") : tr("Frequency")) + " (" + frequencyUnit() + ")");

        plot->setAxisTitle(QwtPlot::yLeft, tr("Amplitude"));
        plot->replot();
    }
    ml->showMaximized();
}

void FFT::setDataFromTable(Table *t, const QString &realColName, const QString &imagColName,
                           const QString &xColName)
{
    if (t && d_table != t)
        d_table = t;

    if (!d_table) {
        d_init_err = true;
        return;
    }

    d_real_col = d_table->colIndex(realColName);
    if (d_real_col < 0) {
        d_init_err = true;
        return;
    }

    if (!imagColName.isEmpty())
        d_imag_col = d_table->colIndex(imagColName);

    size_t rows = d_table->numRows();
    Column *xc = nullptr;
    int xcol = -1;
    if (rows >= 2) {
        xcol = xColName.isEmpty() ? d_table->colX(d_real_col) : d_table->colIndex(xColName);
        if (xcol >= 0 && xcol != d_real_col && xcol != d_imag_col) {
            if (Column *cand = d_table->column(xcol)) {
                int numbers = 0; // of a text column: names give no X
                if (!xColName.isEmpty() && cand->columnMode() == SciDAVis::ColumnMode::Text) {
                    for (int r = 0; r < static_cast<int>(rows) && numbers < 2; ++r)
                        numbers += std::isfinite(tableSample(d_table, r, xcol)) ? 1 : 0;
                }
                if (numbers >= 2 || isAutomaticX(d_table, xcol, d_real_col))
                    xc = cand;
            }
        }
    }

    size_t n2 = 2 * rows;
    try {
        d_y.assign(n2, 0.0);
        d_x.resize(rows);
    } catch (const std::bad_alloc &e) {
        QPointer<FFT> self(this);
        if (!isSilentOrNonInteractive()
            && !(qApp && qApp->property("torigraph_noninteractive").toBool())) {
            SafeModal::critical((ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                                tr("Could not allocate memory, operation aborted!\n")
                                        + tr("Allocator returned: ") + e.what());
        }
        if (self)
            d_init_err = true;
        return;
    }

    // An imaginary column without any value is that of a real signal.
    bool hasImag = false;
    for (int r = 0; d_imag_col >= 0 && r < static_cast<int>(rows) && !hasImag; ++r)
        hasImag = std::isfinite(tableSample(d_table, r, d_imag_col));

    // Rows with a blank or masked sample are left out (NaN: see ensureUniformGridAndSampling), as
    // for a plotted curve; they are not zeros, and masked values do not take part.
    for (size_t i = 0; i < d_x.size(); i++) {
        size_t i2 = 2 * i;
        bool xMasked = false;
        if (xc) {
            const int r = static_cast<int>(i);
            if (xc->columnMode() == SciDAVis::ColumnMode::Text)
                d_x[i] = tableSample(d_table, r, xcol);
            else
                d_x[i] = xc->isInvalid(r) ? std::numeric_limits<double>::quiet_NaN()
                                          : xValue(xc, r);
            xMasked = xc->isMasked(r);
        } else {
            d_x[i] = static_cast<double>(i);
        }
        d_y[i2] = xMasked ? std::numeric_limits<double>::quiet_NaN()
                          : tableSample(d_table, static_cast<int>(i), d_real_col);
        d_y[i2 + 1] = hasImag ? tableSample(d_table, static_cast<int>(i), d_imag_col) : 0.0;
    }

    const double sourceStep = gridOf(d_x).step;
    d_grid = ensureUniformGridAndSampling(d_x, d_y, d_sampling);
    if (sourceStep > 0.0)
        d_grid_ratio = gridRatio(d_sampling, sourceStep);
    d_data_sampling = d_sampling;
    d_x_unit = CurveMathTools::xUnitOf(xc);
    for (size_t i = 0; i < d_x.size(); ++i) {
        if (!std::isfinite(d_x[i]) || !std::isfinite(d_y[2 * i]) || !std::isfinite(d_y[2 * i + 1])) {
            d_init_err = true;
            d_x.clear();
            d_y.clear();
            return;
        }
    }
}

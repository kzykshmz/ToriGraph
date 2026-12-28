/***************************************************************************
    File                 : SmoothFilter.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
                           (C) 2010 by Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr
                           knut.franke*gmx.de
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
#include "SmoothFilter.h"

#include "ApplicationWindow.h"
#include "I18nJapanese.h"
#include "RecalcEngine.h"

#include <QApplication>
#include <QDateTime>
#include <QLocale>
#include "SafeModalDialog.h"
#include <QMessageBox>

#include <algorithm>
#include <cmath>
#include <numeric>

#include <gsl/gsl_fft_halfcomplex.h>
#include <gsl/gsl_linalg.h>
#include <gsl/gsl_blas.h>
#include <gsl/gsl_poly.h>

SmoothFilter::SmoothFilter(ApplicationWindow *parent, Graph *g, const QString &curveTitle, int m)
    : Filter(parent, g)
{
    setDataFromCurve(curveTitle);
    init(m);
}

SmoothFilter::SmoothFilter(ApplicationWindow *parent, Graph *g, const QString &curveTitle,
                           double start, double end, int m)
    : Filter(parent, g)
{
    setDataFromCurve(curveTitle, start, end);
    init(m);
}

SmoothFilter::SmoothFilter(ApplicationWindow *parent, int m)
    : Filter(parent, static_cast<Table *>(nullptr))
{
    init(m);
}

bool SmoothFilter::setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                                    int startRow, int endRow, double xFrom, double xTo)
{
    const int m = static_cast<int>(d_method);
    if (m < SavitzkyGolay || m > Median) {
        d_init_err = true;
        return false;
    }
    d_init_err = false;
    d_table = t;
    d_curve = nullptr;
    if (!RecalcManager::readTableXYData(t, xColName, yColName, startRow, endRow, xFrom, xTo,
                                        d_sort_data, d_x, d_y, d_indices)
        || !isDataAcceptable()) {
        d_init_err = true;
        return false;
    }
    d_points = static_cast<int>(d_x.size());
    auto mm = std::minmax_element(d_x.cbegin(), d_x.cend());
    d_from = *mm.first;
    d_to = *mm.second;
    return true;
}

void SmoothFilter::output()
{
    const int m = static_cast<int>(d_method);
    if (d_init_err || m < SavitzkyGolay || m > Median) {
        d_init_err = true;
        return;
    }
    std::vector<double> X(d_points);
    std::vector<double> Y(d_points);
    QPointer<SmoothFilter> self(this);
    calculateOutputData(X, Y);
    if (!self || d_init_err)
        return;
    d_last_out_x = X;
    d_last_out_y = Y;
    if (self && d_plot_result && d_graph)
        addResultCurve(X, Y);
}

namespace {

void registerSmoothNoticeTranslationsOnce()
{
    static bool s_done = false;
    if (s_done)
        return;
    s_done = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                  QString::fromUtf8(ja));
    };
    reg("X is not equally spaced (largest step deviation %1 %); Savitzky-Golay used a local polynomial in the real X values.",
        "X が等間隔ではありません (刻みのずれ最大 %1 %)。Savitzky-Golay 平滑化は実際の X 値で局所多項式を当てはめました。");
    reg("X is not monotonic; %1 used the point order, not the X values.",
        "X が単調ではありません。%1 は X 値ではなく点の並び順で処理しました。");
    reg("X is not equally spaced (largest step deviation %1 %); %2 uses the point index, not the X values, so the window width varies along X.",
        "X が等間隔ではありません (刻みのずれ最大 %1 %)。%2 は X 値ではなく点番号で処理するため、X 方向の窓幅が場所によって変わります。");
    reg("FFT smoothing assumes equal X spacing; the spacing of the first two points was used.",
        "FFT 平滑化は X の等間隔を前提とし、先頭 2 点の間隔を使いました。");
    reg("Gaussian smoothing", "ガウス平滑化");
    reg("The window reaches only %1 points to one side: the Gaussian with sigma = %2 is cut off and smooths less.",
        "窓が片側 %1 点しかないため、sigma = %2 のガウス関数が途中で切れ、平滑化が弱くなります。");
}

} // namespace

QString SmoothFilter::indexSmoothingXNotice(const std::vector<double> &x, const QString &methodName)
{
    registerSmoothNoticeTranslationsOnce();
    const size_t n = x.size();
    if (n < 3)
        return QString();
    const double meanStep = (x[n - 1] - x[0]) / double(n - 1);
    bool monotonic = true;
    double maxDevPct = 0.0;
    for (size_t i = 1; i < n; ++i) {
        const double dx = x[i] - x[i - 1];
        if (!(dx * meanStep > 0.0))
            monotonic = false;
        if (std::fabs(meanStep) > 0.0)
            maxDevPct = std::max(maxDevPct, 100.0 * std::fabs(dx - meanStep) / std::fabs(meanStep));
    }
    const QString name = methodName.isEmpty() ? tr("Gaussian smoothing") : methodName;
    if (!monotonic)
        return tr("X is not monotonic; %1 used the point order, not the X values.").arg(name);
    if (maxDevPct > 0.1) {
        return tr("X is not equally spaced (largest step deviation %1 %); %2 uses the point index, not the X values, so the window width varies along X.")
                .arg(QString::number(maxDevPct, 'g', 3), name);
    }
    return QString();
}

QString SmoothFilter::cutGaussianNotice(int halfPoints, double sigma)
{
    registerSmoothNoticeTranslationsOnce();
    return tr("The window reaches only %1 points to one side: the Gaussian with sigma = %2 is cut "
              "off and smooths less.")
            .arg(halfPoints)
            .arg(sigma);
}

QString SmoothFilter::logInfo()
{
    if (d_notice.isEmpty())
        return QString();
    return QStringLiteral("[%1] %2: %3\n")
            .arg(QLocale().toString(QDateTime::currentDateTime()), d_explanation, d_notice);
}

void SmoothFilter::init(int m)
{
    setObjectName(tr("Smoothed"));
    d_points = static_cast<int>(d_x.size());
    d_right_points = 2;
    d_left_points = 2;
    d_polynom_order = 2;
    d_lowess_span = 0.2;
    d_whittaker_lambda = 100.0;
    setMethod(m);
}

void SmoothFilter::setMethod(int m)
{
    if (m < 1 || m > 6) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Unknown smooth filter. Valid values are: 1 - Savitzky-Golay, "
                                   "2 - FFT, 3 - Moving Window Average, 4 - LOWESS, "
                                   "5 - Whittaker, 6 - Median."));
            if (!self)
                return;
        }
        d_method = static_cast<SmoothMethod>(0);
        d_init_err = true;
        return;
    }
    d_method = (SmoothMethod)m;
}

void SmoothFilter::calculateOutputData(std::vector<double>& x, std::vector<double>&  y)
{
    const int m = static_cast<int>(d_method);
    if (m < SavitzkyGolay || m > Median) {
        d_init_err = true;
        x.clear();
        y.clear();
        return;
    }
    const size_t n = std::min(d_x.size(), d_y.size());
    d_points = static_cast<int>(n);
    x.resize(n);
    y.resize(n);
    const int nCopy = static_cast<int>(n);
    if (nCopy <= 0)
        return;
    for (int i = 0; i < nCopy; i++) {
        x[i] = d_x[i];
        y[i] = d_y[i]; // filtering frequencies
    }

    // Inspect the X spacing: the index-based methods (SG convolution, moving average, Whittaker,
    // median, FFT) treat the points as equally spaced. Tell the user when that is not true.
    registerSmoothNoticeTranslationsOnce();
    d_notice.clear();
    bool monotonic = (nCopy >= 2);
    bool uniform = true;
    double maxDevPct = 0.0;
    if (nCopy >= 3) {
        const double last = d_x[size_t(nCopy - 1)];
        const double first = d_x[0];
        double span = last - first;
        double scale = 1.0;
        if (!std::isfinite(span)) {
            scale = 0.5;
            span = last * scale - first * scale;
        } else {
            for (int i = 1; i < nCopy; ++i) {
                if (!std::isfinite(d_x[size_t(i)] - d_x[size_t(i - 1)])) {
                    scale = 0.5;
                    span = last * scale - first * scale;
                    break;
                }
            }
        }
        const double meanStep = span / double(nCopy - 1);
        bool devNonFinite = !std::isfinite(meanStep);
        const double absMean = std::fabs(meanStep);
        for (int i = 1; i < nCopy; ++i) {
            const double xPrev = d_x[size_t(i - 1)];
            const double xCurr = d_x[size_t(i)];
            const bool sameDir = (meanStep > 0.0) ? (xCurr > xPrev)
                    : ((meanStep < 0.0) ? (xCurr < xPrev) : false);
            if (!sameDir)
                monotonic = false;
            if (!devNonFinite && absMean > 0.0) {
                const double dx = (scale == 1.0) ? (xCurr - xPrev)
                                                 : (xCurr * scale - xPrev * scale);
                const double dev = (std::fabs(dx - meanStep) / absMean) * 100.0;
                if (!std::isfinite(dx) || !std::isfinite(dev))
                    devNonFinite = true;
                else if (dev > maxDevPct)
                    maxDevPct = dev;
            }
        }
        if (devNonFinite)
            maxDevPct = std::numeric_limits<double>::infinity();
        uniform = monotonic && std::isfinite(maxDevPct) && (maxDevPct <= 0.1);
    }
    const QString devStr = QString::number(maxDevPct, 'g', 3);
    auto indexNotice = [&](const QString &methodName) {
        if (uniform)
            return;
        d_notice = monotonic
                ? tr("X is not equally spaced (largest step deviation %1 %); %2 uses the point index, not the X values, so the window width varies along X.")
                          .arg(devStr, methodName)
                : tr("X is not monotonic; %1 used the point order, not the X values.").arg(methodName);
    };

    switch ((int)d_method) {
    case SavitzkyGolay:
        d_explanation = QString::number(d_right_points) + " " + tr("points") + " "
                + tr("Savitzky-Golay smoothing");
        if (!uniform && monotonic) {
            // Real-coordinate local polynomial: identical to SG for equal spacing.
            d_notice = tr("X is not equally spaced (largest step deviation %1 %); Savitzky-Golay used a local polynomial in the real X values.")
                               .arg(devStr);
            smoothModifiedSavGol(x, y);
        } else {
            if (!monotonic && nCopy >= 3)
                d_notice = tr("X is not monotonic; %1 used the point order, not the X values.")
                                   .arg(tr("Savitzky-Golay smoothing"));
            smoothSavGol(x, y);
        }
        break;
    case FFT:
        d_explanation =
                QString::number(d_right_points) + " " + tr("points") + " " + tr("FFT smoothing");
        if (!uniform)
            d_notice = tr("FFT smoothing assumes equal X spacing; the spacing of the first two points was used.");
        smoothFFT(x, y);
        break;
    case Average:
        d_explanation = QString::number(d_right_points) + " " + tr("points") + " "
                + tr("average smoothing");
        indexNotice(tr("average smoothing"));
        smoothAverage(x, y);
        break;
    case LOWESS:
        d_explanation = tr("LOWESS smoothing") + QString(" (span=%1)").arg(d_lowess_span, 0, 'g', 4);
        smoothLowess(x, y);
        break;
    case Whittaker:
        d_explanation = tr("Whittaker smoothing")
                + QString(" (lambda=%1)").arg(d_whittaker_lambda, 0, 'g', 4);
        indexNotice(tr("Whittaker smoothing"));
        smoothWhittaker(x, y);
        break;
    case Median:
        d_explanation = QString::number(d_right_points) + " " + tr("points") + " "
                + tr("median smoothing");
        indexNotice(tr("median smoothing"));
        smoothMedian(x, y);
        break;
    default:
        d_init_err = true;
        x.clear();
        y.clear();
        return;
    }
}

void SmoothFilter::smoothFFT(std::vector<double>& x, std::vector<double>&  y)
{
    const size_t n = std::min(d_x.size(), d_y.size());
    if (n < 2 || x.size() < n || y.size() < n || d_right_points <= 0)
        return;

    // Use the magnitude of the step: with X in descending order x[1]-x[0] < 0 would flip the
    // cutoff test below and turn the low-pass into a high-pass.
    const double dx = std::fabs(x[1] - x[0]);
    if (!(dx > 0.0) || !std::isfinite(dx))
        return;

    gsl_fft_real_workspace *work = gsl_fft_real_workspace_alloc(n);
    gsl_fft_real_wavetable *real = gsl_fft_real_wavetable_alloc(n);
    if (!work || !real) {
        if (real)
            gsl_fft_real_wavetable_free(real);
        if (work)
            gsl_fft_real_workspace_free(work);
        d_init_err = true;
        return;
    }
    gsl_fft_real_transform(y.data(), 1, n, real, work); // FFT forward
    gsl_fft_real_wavetable_free(real);

    // GSL real/half-complex FFT layout: element 0 is DC (k = 0), elements (2k-1, 2k) hold
    // Re(X_k) and Im(X_k) for frequency bin k = (i + 1) / 2, and for even n element n-1 is
    // Nyquist (k = n/2). Pairing via k = (i + 1) / 2 ensures Re(X_k) and Im(X_k) are always
    // kept or zeroed together. Standard FFT smoothing cutoff: f_c = 1 / (2 * m * dx) = 0.5 * fs / m.
    const double fs = 1.0 / dx;
    const double lf = 0.5 * fs / static_cast<double>(d_right_points); // frequency cutoff
    const double binDf = fs / static_cast<double>(n);

    for (size_t i = 0; i < n; i++) {
        x[i] = d_x[i];
        const size_t k = (i + 1) / 2;
        if (static_cast<double>(k) * binDf > lf)
            y[i] = 0.0; // filtering frequencies
    }

    gsl_fft_halfcomplex_wavetable *hc = gsl_fft_halfcomplex_wavetable_alloc(n);
    if (!hc) {
        gsl_fft_real_workspace_free(work);
        d_init_err = true;
        return;
    }
    gsl_fft_halfcomplex_inverse(y.data(), 1, n, hc, work); // FFT inverse
    gsl_fft_halfcomplex_wavetable_free(hc);
    gsl_fft_real_workspace_free(work);
}

void SmoothFilter::smoothAverage(std::vector<double>&, std::vector<double>&  y)
{
    const int n = static_cast<int>(y.size());
    const int p2 = std::max(0, d_right_points / 2);
    if (n <= 1 || p2 <= 0)
        return;

    std::vector<double> s(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const int halfWin = std::min({ p2, i, n - 1 - i });
        const int lo = (halfWin == p2) ? (i - p2) : std::max(0, i - std::max(halfWin, 0));
        const int hi = (halfWin == p2) ? (i + p2) : std::min(n - 1, i + std::max(halfWin, 0));
        // When window exceeds array length (2 * p2 >= n), use clamped signed bounds [max(0, i-p2)..min(n-1, i+p2)]
        const int effLo = (2 * p2 >= n) ? std::max(0, i - p2) : lo;
        const int effHi = (2 * p2 >= n) ? std::min(n - 1, i + p2) : hi;
        double aux = 0.0;
        for (int idx = effLo; idx <= effHi; ++idx)
            aux += y[static_cast<size_t>(idx)];
        s[static_cast<size_t>(i)] = aux / static_cast<double>(effHi - effLo + 1);
    }
    y = std::move(s);
}

/**
 * \brief Compute Savitzky-Golay coefficients and store them into #h.
 *
 * This function follows GSL conventions in that it writes its result into a matrix allocated by
 * the caller and returns a non-zero result on error.
 *
 * The coefficient matrix is defined as the matrix H mapping a set of input values to the values
 * of the polynomial of order #polynom_order which minimizes squared deviations from the input
 * values. It is computed using the formula \$H=V(V^TV)^(-1)V^T\$, where \$V\$ is the Vandermonde
 * matrix of the point indices.
 *
 * For a short description of the mathematical background, see
 * http://www.statistics4u.info/fundstat_eng/cc_filter_savgol_math.html
 */
int SmoothFilter::savitzkyGolayCoefficients(int points, int polynom_order, gsl_matrix *h)
{
    if (points <= 0 || polynom_order < 0 || polynom_order >= points || !h)
        return GSL_EINVAL;

    int error = 0; // catch GSL error codes
    const size_t m = static_cast<size_t>(points);
    const size_t k = static_cast<size_t>(polynom_order + 1);

    // Build centered & scaled Vandermonde matrix on t_i in [-1, 1] to avoid ill-conditioning.
    gsl_matrix *V = gsl_matrix_alloc(m, k);
    gsl_vector *tau = gsl_vector_alloc(k);
    gsl_matrix *Q = gsl_matrix_alloc(m, m);
    gsl_matrix *R = gsl_matrix_alloc(m, k);
    if (!V || !tau || !Q || !R) {
        if (V)
            gsl_matrix_free(V);
        if (tau)
            gsl_vector_free(tau);
        if (Q)
            gsl_matrix_free(Q);
        if (R)
            gsl_matrix_free(R);
        return GSL_ENOMEM;
    }

    const double denom = (points > 1) ? double(points - 1) : 1.0;
    for (int i = 0; i < points; ++i) {
        const double t = (points > 1) ? ((2.0 * double(i) - denom) / denom) : 0.0;
        gsl_matrix_set(V, static_cast<size_t>(i), 0, 1.0);
        for (int j = 1; j <= polynom_order; ++j)
            gsl_matrix_set(V, static_cast<size_t>(i), static_cast<size_t>(j),
                           gsl_matrix_get(V, static_cast<size_t>(i), static_cast<size_t>(j - 1))
                                   * t);
    }

    error = gsl_linalg_QR_decomp(V, tau);
    if (!error)
        error = gsl_linalg_QR_unpack(V, tau, Q, R);
    if (!error) {
        gsl_matrix_const_view Q1 = gsl_matrix_const_submatrix(Q, 0, 0, m, k);
        // Exact orthogonal projector H = Q1 * Q1^T (matches V (V^T V)^-1 V^T without squaring kappa)
        error = gsl_blas_dgemm(CblasNoTrans, CblasTrans, 1.0, &Q1.matrix, &Q1.matrix, 0.0, h);
    }

    gsl_matrix_free(R);
    gsl_matrix_free(Q);
    gsl_vector_free(tau);
    gsl_matrix_free(V);

    return error;
}

/**
 * \brief Savitzky-Golay smoothing of (uniformly distributed) data.
 *
 * When the data is not uniformly distributed, Savitzky-Golay looses its interesting conservation
 * properties. On the other hand, a central point of the algorithm is that for uniform data, the
 * operation can be implemented as a convolution. This is considerably more efficient than a more
 * generic method (see smoothModifiedSavGol()) able to handle non-uniform input data.
 *
 * Edges: the left-/rightmost full window is fitted once and its polynomial is evaluated at the
 * edge points (one-sided polynomial, as in Origin). Earlier versions zero-padded the edges, which
 * pulled both ends towards 0 for signals with a non-zero baseline.
 */
void SmoothFilter::smoothSavGol(std::vector<double>&, std::vector<double>&  y_inout)
{
    // total number of points in smoothing window
    const qint64 totalPoints = qint64(d_left_points) + qint64(d_right_points) + 1;
    if (d_left_points < 0 || d_right_points < 0 || totalPoints <= 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The number of points must be positive!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    if (d_polynom_order < 0 || totalPoints < qint64(d_polynom_order) + 1) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The polynomial order must be lower than the number of left "
                                   "points plus the number of right points!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    if (totalPoints > qint64(std::numeric_limits<int>::max())
        || y_inout.size() < static_cast<size_t>(totalPoints)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                    tr("Tried to smooth over more points (left+right+1=%1) than given as input (%2).")
                            .arg(totalPoints)
                            .arg(y_inout.size()));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }
    const int points = static_cast<int>(totalPoints);

    // Savitzky-Golay coefficient matrix, y' = H y
    gsl_matrix *h = gsl_matrix_alloc(points, points);
    if (int error = savitzkyGolayCoefficients(points, d_polynom_order, h)) {
        QPointer<SmoothFilter> self(this);
        if (!isSilentOrNonInteractive())
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Internal error in Savitzky-Golay algorithm.\n")
                                        + gsl_strerror(error));
        gsl_matrix_free(h);
        if (self)
            d_init_err = true;
        return;
    }

    // allocate memory for the result (temporary; don't overwrite y_inout while we still read from
    // it)
    std::vector<double> result(y_inout.size());

    // Edges: evaluate the least-squares polynomial of the first / last full window at the edge
    // point (one-sided polynomial). The former zero padding pulled both ends towards 0, which is
    // wrong for signals with a non-zero baseline (stress, intensity, ...).
    for (int i = 0; i < d_left_points; i++) {
        double convolution = 0.0;
        for (int k = 0; k < points; k++)
            convolution += gsl_matrix_get(h, i, k) * y_inout[k];
        result[i] = convolution;
    }
    // central part: convolve with fixed row of h (as given by number of left points to use)
    for (unsigned i = d_left_points; i < y_inout.size() - d_right_points; i++) {
        double convolution = 0.0;
        for (int k = 0; k < points; k++)
            convolution += gsl_matrix_get(h, d_left_points, k) * y_inout[i - d_left_points + k];
        result[i] = convolution;
    }
    // right edge: last full window, row (i - offset) of H
    const size_t rightOffset = y_inout.size() - size_t(points);
    for (size_t i = y_inout.size() - size_t(d_right_points); i < y_inout.size(); i++) {
        double convolution = 0.0;
        for (int k = 0; k < points; k++)
            convolution += gsl_matrix_get(h, int(i - rightOffset), k) * y_inout[rightOffset + k];
        result[i] = convolution;
    }

    // deallocate memory
    gsl_matrix_free(h);

    // write result into y_inout
    y_inout = std::move(result);
}

/**
 * \brief A variant of the Savitzky-Golay algorithm able to handle non-uniformly distributed data.
 *
 * In comparison to smoothSavGol(), this method trades proper handling of the X coordinates for
 * runtime efficiency by abandoning a central idea of Savitzky-Golay algorithm, namely that
 * polynomial smoothing can be expressed as a convolution.
 *
 * TODO: integrate this option into the GUI.
 */
void SmoothFilter::smoothModifiedSavGol(std::vector<double>& x_in, std::vector<double>&  y_inout)
{
    // total number of points in smoothing window
    const qint64 totalPoints = qint64(d_left_points) + qint64(d_right_points) + 1;
    if (d_left_points < 0 || d_right_points < 0 || totalPoints <= 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The number of points must be positive!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    if (d_polynom_order < 0 || totalPoints < qint64(d_polynom_order) + 1) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The polynomial order must be lower than the number of left "
                                   "points plus the number of right points!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    if (totalPoints > qint64(std::numeric_limits<int>::max())
        || x_in.size() < static_cast<size_t>(totalPoints)
        || y_inout.size() < static_cast<size_t>(totalPoints)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                    tr("Tried to smooth over more points (left+right+1=%1) than given as input (%2).")
                            .arg(totalPoints)
                            .arg(y_inout.size()));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }
    const int points = static_cast<int>(totalPoints);

    // allocate memory for the result
    std::vector<double> result(x_in.size());

    // allocate memory for the linear algegra computations
    // Vandermonde matrix for x values of points in the current smoothing window
    gsl_matrix *vandermonde = gsl_matrix_alloc(points, d_polynom_order + 1);
    // stores part of the QR decomposition of vandermonde
    gsl_vector *tau = gsl_vector_alloc(qMin(points, d_polynom_order + 1));
    // coefficients of polynomial approximation computed for each smoothing window
    gsl_vector *poly = gsl_vector_alloc(d_polynom_order + 1);
    // residual of the (least-squares) approximation (by-product of GSL's algorithm)
    gsl_vector *residual = gsl_vector_alloc(points);
    if (!vandermonde || !tau || !poly || !residual) {
        if (residual)
            gsl_vector_free(residual);
        if (poly)
            gsl_vector_free(poly);
        if (tau)
            gsl_vector_free(tau);
        if (vandermonde)
            gsl_matrix_free(vandermonde);
        d_init_err = true;
        return;
    }

    QPointer<SmoothFilter> self(this);
    for (unsigned target_index = 0; target_index < x_in.size(); target_index++) {
        int offset = target_index - d_left_points;
        // use a fixed number of points; near left/right borders, use offset to change
        // effective number of left/right points considered
        if (target_index < unsigned(d_left_points))
            offset += d_left_points - target_index;
        else if (unsigned(target_index + d_right_points) >= y_inout.size())
            offset += y_inout.size() - 1 - (target_index + d_right_points);

        // fill Vandermonde matrix in centred, scaled coordinates t = (x - x_target) / s so that
        // the fit stays well conditioned for large X offsets (e.g. time stamps, 2 theta)
        const double xt = x_in[target_index];
        double sc = 0.0;
        bool needHalfScale = !std::isfinite(xt);
        for (int i = 0; i < points && !needHalfScale; ++i) {
            const double diff = x_in[offset + i] - xt;
            if (!std::isfinite(diff)) {
                needHalfScale = true;
                break;
            }
            if (std::fabs(diff) > sc)
                sc = std::fabs(diff);
        }
        double coordScale = 1.0;
        if (needHalfScale) {
            coordScale = 0.5;
            sc = 0.0;
            const double xtScaled = xt * coordScale;
            bool ok = std::isfinite(xtScaled);
            for (int i = 0; i < points && ok; ++i) {
                const double diff = x_in[offset + i] * coordScale - xtScaled;
                if (!std::isfinite(diff)) {
                    ok = false;
                    break;
                }
                if (std::fabs(diff) > sc)
                    sc = std::fabs(diff);
            }
            if (!ok || !std::isfinite(sc)) {
                gsl_vector_free(residual);
                gsl_vector_free(poly);
                gsl_vector_free(tau);
                gsl_matrix_free(vandermonde);
                d_init_err = true;
                return;
            }
        }
        if (!(sc > 0.0))
            sc = 1.0;
        const double xtScaled = xt * coordScale;
        for (int i = 0; i < points; ++i) {
            const double diff = (coordScale == 1.0) ? (x_in[offset + i] - xt)
                                                    : (x_in[offset + i] * coordScale - xtScaled);
            const double t = diff / sc;
            gsl_matrix_set(vandermonde, i, 0, 1.0);
            for (int j = 1; j <= d_polynom_order; ++j)
                gsl_matrix_set(vandermonde, i, j, gsl_matrix_get(vandermonde, i, j - 1) * t);
        }
        result[target_index] = y_inout[target_index];

        // Y values within current smoothing window
        gsl_vector_view y_slice = gsl_vector_view_array(y_inout.data() + offset, points);

        // compute QR decomposition of Vandermonde matrix
        if (int error = gsl_linalg_QR_decomp(vandermonde, tau)) {
            if (!isSilentOrNonInteractive()) {
                SafeModal::critical(
                        (ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                        tr("Internal error in Savitzky-Golay algorithm: QR decomposition failed.\n")
                                + gsl_strerror(error));
                if (!self) {
                    gsl_vector_free(residual);
                    gsl_vector_free(poly);
                    gsl_vector_free(tau);
                    gsl_matrix_free(vandermonde);
                    return;
                }
            }
        }
        // least-squares-solve vandermonde*poly=y_slice using the QR decomposition now stored in
        // vandermonde and tau
        else if (int error =
                         gsl_linalg_QR_lssolve(vandermonde, tau, &y_slice.vector, poly, residual)) {
            if (!isSilentOrNonInteractive()) {
                SafeModal::critical((ApplicationWindow *)parent(),
                                    tr("ToriGraph") + " - " + tr("Error"),
                                    tr("Internal error in Savitzky-Golay algorithm: least-squares "
                                       "solution failed.\n")
                                            + gsl_strerror(error));
                if (!self) {
                    gsl_vector_free(residual);
                    gsl_vector_free(poly);
                    gsl_vector_free(tau);
                    gsl_matrix_free(vandermonde);
                    return;
                }
            }
        }
        else
            result[target_index] = gsl_vector_get(poly, 0); // polynomial value at t = 0
    }

    // deallocate memory
    gsl_vector_free(residual);
    gsl_vector_free(poly);
    gsl_vector_free(tau);
    gsl_matrix_free(vandermonde);

    // write result into y_inout
    y_inout = std::move(result);
}

void SmoothFilter::smoothLowess(std::vector<double> &x, std::vector<double> &y)
{
    const int n = static_cast<int>(y.size());
    if (n < 2)
        return;

    const double span = std::clamp(d_lowess_span, 2.0 / static_cast<double>(n), 1.0);
    const int r = std::clamp(static_cast<int>(std::ceil(span * static_cast<double>(n))), 2, n);

    // Sort indices by x ascending so r-nearest neighbors can be found in O(1) amortized per point
    std::vector<int> ord(n);
    std::iota(ord.begin(), ord.end(), 0);
    std::stable_sort(ord.begin(), ord.end(),
                     [&x](int a, int b) { return x[a] < x[b]; });

    std::vector<double> xs(n), ys(n);
    for (int i = 0; i < n; ++i) {
        xs[i] = x[ord[i]];
        ys[i] = y[ord[i]];
    }

    std::vector<double> robWeights(n, 1.0);
    std::vector<double> yhat(n, 0.0);
    std::vector<double> absRes(n, 0.0);

    double yMaxAbs = 0.0;
    for (double v : ys)
        yMaxAbs = std::max(yMaxAbs, std::fabs(v));

    // Cleveland (1979): initial fit + 2 bisquare robustness iterations (3 passes total)
    for (int iter = 0; iter < 3; ++iter) {
        int left = 0;
        int right = r - 1;

        for (int i = 0; i < n; ++i) {
            const double xi = xs[i];
            while (right + 1 < n
                   && std::fabs(xs[right + 1] - xi) < std::fabs(xs[left] - xi)) {
                ++left;
                ++right;
            }

            const double dLeft = std::fabs(xi - xs[left]);
            const double dRight = std::fabs(xs[right] - xi);
            const double dr = std::max(dLeft, dRight);

            if (dr <= 0.0) {
                double wSum = 0.0, wySum = 0.0;
                for (int k = left; k <= right; ++k) {
                    wSum += robWeights[k];
                    wySum += robWeights[k] * ys[k];
                }
                yhat[i] = (wSum > 0.0) ? (wySum / wSum) : ys[i];
                continue;
            }

            double nextDist = dr * 1.001;
            if (left > 0 && right + 1 < n) {
                nextDist = std::min(std::fabs(xi - xs[left - 1]), std::fabs(xs[right + 1] - xi));
            } else if (left > 0) {
                nextDist = std::fabs(xi - xs[left - 1]);
            } else if (right + 1 < n) {
                nextDist = std::fabs(xs[right + 1] - xi);
            }
            const double h = std::max(dr * 1.0001, 0.5 * (dr + std::max(dr, nextDist)));

            auto evalLocalLinear = [&](bool useRobustness, double &outVal) -> bool {
                double s0 = 0.0, s1 = 0.0, s2 = 0.0, t0 = 0.0, t1 = 0.0;
                for (int k = left; k <= right; ++k) {
                    const double dx = xs[k] - xi;
                    const double u = std::fabs(dx) / h;
                    if (u >= 1.0)
                        continue;
                    const double oneMinusU3 = 1.0 - u * u * u;
                    const double wTri = oneMinusU3 * oneMinusU3 * oneMinusU3;
                    const double w = useRobustness ? (robWeights[k] * wTri) : wTri;
                    if (w <= 0.0)
                        continue;
                    s0 += w;
                    s1 += w * dx;
                    s2 += w * dx * dx;
                    t0 += w * ys[k];
                    t1 += w * dx * ys[k];
                }
                if (s0 <= 0.0)
                    return false;
                const double det = s0 * s2 - s1 * s1;
                if (det > 1e-18 * s0 * s0 * h * h)
                    outVal = (s2 * t0 - s1 * t1) / det;
                else
                    outVal = t0 / s0;
                return std::isfinite(outVal);
            };

            double val = ys[i];
            if (!evalLocalLinear(true, val))
                evalLocalLinear(false, val);
            yhat[i] = val;
        }

        if (iter < 2) {
            for (int i = 0; i < n; ++i)
                absRes[i] = std::fabs(ys[i] - yhat[i]);

            std::vector<double> sortedRes = absRes;
            const int mid = n / 2;
            std::nth_element(sortedRes.begin(), sortedRes.begin() + mid, sortedRes.end());
            double mad = sortedRes[mid];
            if (n % 2 == 0) {
                const double lowerMax = *std::max_element(sortedRes.begin(), sortedRes.begin() + mid);
                mad = 0.5 * (lowerMax + mad);
            }

            const double scale = 6.0 * mad;
            // Relative to the data magnitude only: the old "+ 1.0" made every pA-scale residual
            // look like zero and silently skipped the robustness iterations.
            if (!(scale > 1e-14 * yMaxAbs))
                break;

            for (int i = 0; i < n; ++i) {
                const double u = absRes[i] / scale;
                if (u >= 1.0) {
                    robWeights[i] = 0.0;
                } else {
                    const double oneMinusU2 = 1.0 - u * u;
                    robWeights[i] = oneMinusU2 * oneMinusU2;
                }
            }
        }
    }

    for (int i = 0; i < n; ++i)
        y[ord[i]] = yhat[i];
}

void SmoothFilter::smoothWhittaker(std::vector<double> &, std::vector<double> &y)
{
    const int n = static_cast<int>(y.size());
    const double lam = std::max(0.0, d_whittaker_lambda);
    if (n < 3 || lam <= 0.0)
        return;

    auto fallbackLinearFit = [&]() {
        double yMean = 0.0;
        for (int i = 0; i < n; ++i)
            yMean += y[i];
        yMean /= static_cast<double>(n);

        const double tMid = 0.5 * static_cast<double>(n - 1);
        double num = 0.0;
        double den = 0.0;
        for (int i = 0; i < n; ++i) {
            const double ti = static_cast<double>(i) - tMid;
            num += ti * (y[i] - yMean);
            den += ti * ti;
        }
        const double slope = (den > 0.0) ? (num / den) : 0.0;
        for (int i = 0; i < n; ++i)
            y[i] = yMean + slope * (static_cast<double>(i) - tMid);
    };

    // Assemble SPD pentadiagonal matrix A = I + lam * D2^T * D2 in O(N)
    std::vector<double> a(n, 1.0);
    std::vector<double> b(n - 1, 0.0);
    std::vector<double> c(n - 2, 0.0);

    for (int r = 0; r < n - 2; ++r) {
        a[r] += lam;
        a[r + 1] += 4.0 * lam;
        a[r + 2] += lam;
        b[r] -= 2.0 * lam;
        b[r + 1] -= 2.0 * lam;
        c[r] += lam;
    }

    // Banded LDL^T factorization in O(N); fall back to exact OLS line if pivots suffer
    // catastrophic cancellation at extreme lambda.
    std::vector<double> d(n, 0.0);
    std::vector<double> e(n - 1, 0.0);
    std::vector<double> f(n - 2, 0.0);

    d[0] = a[0];
    if (!std::isfinite(d[0]) || d[0] <= 1e-12 * a[0]) {
        fallbackLinearFit();
        return;
    }
    e[0] = b[0] / d[0];
    f[0] = c[0] / d[0];

    d[1] = a[1] - d[0] * e[0] * e[0];
    if (!std::isfinite(d[1]) || d[1] <= 1e-12 * a[1]) {
        fallbackLinearFit();
        return;
    }
    if (n > 2)
        e[1] = (b[1] - d[0] * f[0] * e[0]) / d[1];
    if (n > 3)
        f[1] = c[1] / d[1];

    for (int i = 2; i < n; ++i) {
        d[i] = a[i] - d[i - 2] * f[i - 2] * f[i - 2] - d[i - 1] * e[i - 1] * e[i - 1];
        if (!std::isfinite(d[i]) || d[i] <= 1e-12 * a[i]) {
            fallbackLinearFit();
            return;
        }
        if (i <= n - 2)
            e[i] = (b[i] - d[i - 1] * f[i - 1] * e[i - 1]) / d[i];
        if (i <= n - 3)
            f[i] = c[i] / d[i];
    }

    // Forward substitution L * z = y
    std::vector<double> z(n, 0.0);
    z[0] = y[0];
    z[1] = y[1] - e[0] * z[0];
    for (int i = 2; i < n; ++i)
        z[i] = y[i] - e[i - 1] * z[i - 1] - f[i - 2] * z[i - 2];

    // Diagonal scaling w = D^{-1} * z
    for (int i = 0; i < n; ++i)
        z[i] /= d[i];

    // Backward substitution L^T * yhat = w
    std::vector<double> yhat(n, 0.0);
    yhat[n - 1] = z[n - 1];
    yhat[n - 2] = z[n - 2] - e[n - 2] * yhat[n - 1];
    for (int i = n - 3; i >= 0; --i)
        yhat[i] = z[i] - e[i] * yhat[i + 1] - f[i] * yhat[i + 2];

    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(yhat[i])) {
            fallbackLinearFit();
            return;
        }
    }

    y = std::move(yhat);
}

void SmoothFilter::smoothMedian(std::vector<double> &, std::vector<double> &y)
{
    const int n = static_cast<int>(y.size());
    if (n < 2)
        return;

    int halfLeft = d_left_points;
    int halfRight = d_right_points;
    if (halfLeft <= 0) {
        const int half = (d_right_points <= 1) ? 0 : (d_right_points / 2);
        halfLeft = half;
        halfRight = half;
    }
    if (halfLeft == 0 && halfRight == 0)
        return;

    const qint64 totalPoints = qint64(halfLeft) + qint64(halfRight) + 1;
    if (halfLeft < 0 || halfRight < 0 || totalPoints <= 0
        || totalPoints > qint64(std::numeric_limits<int>::max())) {
        d_init_err = true;
        return;
    }

    std::vector<double> result(n);
    std::vector<double> win;
    win.reserve(static_cast<size_t>(std::min<qint64>(totalPoints, static_cast<qint64>(n))));

    for (int i = 0; i < n; ++i) {
        const int lo = static_cast<int>(std::max<qint64>(0, qint64(i) - qint64(halfLeft)));
        const int hi = static_cast<int>(std::min<qint64>(n - 1, qint64(i) + qint64(halfRight)));
        win.assign(y.begin() + lo, y.begin() + hi + 1);
        const int m = static_cast<int>(win.size());
        const int mid = m / 2;
        std::nth_element(win.begin(), win.begin() + mid, win.end());
        double med = win[mid];
        if (m % 2 == 0) {
            const double lowerMax = *std::max_element(win.begin(), win.begin() + mid);
            med = 0.5 * (lowerMax + med);
        }
        result[i] = med;
    }

    y = std::move(result);
}

void SmoothFilter::setLowessSpan(double fraction)
{
    if (!std::isfinite(fraction) || fraction <= 0.0 || fraction > 1.0) {
        d_lowess_span = std::clamp(std::isfinite(fraction) ? fraction : 0.2, 0.01, 1.0);
        return;
    }
    d_lowess_span = fraction;
}

void SmoothFilter::setWhittakerLambda(double lambda)
{
    if (!std::isfinite(lambda) || lambda < 0.0) {
        d_whittaker_lambda = 100.0;
        return;
    }
    d_whittaker_lambda = lambda;
}

void SmoothFilter::setSmoothPoints(int points, int left_points)
{
    const qint64 sumPoints = qint64(points) + qint64(left_points);
    if (points < 0 || left_points < 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The number of points must be positive!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    } else if (sumPoints >= qint64(std::numeric_limits<int>::max())) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The number of smoothing points is too large!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    } else if (d_method == SavitzkyGolay && qint64(d_polynom_order) > sumPoints) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The polynomial order must be lower than the number of left "
                                   "points plus the number of right points!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    d_right_points = points;
    d_left_points = left_points;
}

void SmoothFilter::setPolynomOrder(int order)
{
    if (d_method != SavitzkyGolay) {
        if (!isSilentOrNonInteractive())
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Setting polynomial order is only available for "
                                   "Savitzky-Golay smooth filters! Ignored option!"));
        return;
    }

    if (order < 0) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The polynomial order must be non-negative!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    if (order > d_right_points + d_left_points) {
        if (!isSilentOrNonInteractive()) {
            QPointer<SmoothFilter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("The polynomial order must be lower than the number of left "
                                   "points plus the number of right points!"));
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }
    d_polynom_order = order;
}

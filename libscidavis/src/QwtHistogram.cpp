/***************************************************************************
    File                 : QwtHistogram.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Histogram class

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
#include "QwtHistogram.h"
#include "Plot.h"
#include "core/column/Column.h"
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <limits>
#include <qwt_painter.h>
#include <qwt_scale_map.h>

#include <gsl/gsl_errno.h>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_histogram.h>

namespace {

bool setSafeUniformRanges(gsl_histogram *h, int n, double begin, double end, double binSize,
                          double maxVal)
{
    if (!h || n < 1 || !std::isfinite(begin) || !std::isfinite(end) || !std::isfinite(binSize)
        || binSize <= 0.0 || !(end > begin))
        return false;
    const double paddedEnd = end + 1e-9 * binSize;
    const double gslUpper =
            (maxVal >= end - 1e-12 * binSize && std::isfinite(paddedEnd)) ? paddedEnd : end;
    if (std::isfinite(gslUpper - begin))
        return gsl_histogram_set_ranges_uniform(h, begin, gslUpper) == GSL_SUCCESS;

    std::vector<double> range(static_cast<size_t>(n) + 1);
    for (int i = 0; i <= n; ++i) {
        const double t = double(i) / double(n);
        const double v = begin * (1.0 - t) + gslUpper * t;
        if (!std::isfinite(v))
            return false;
        range[static_cast<size_t>(i)] = v;
    }
    return gsl_histogram_set_ranges(h, range.data(), static_cast<size_t>(n) + 1) == GSL_SUCCESS;
}

void computeNiceHistogramBins(double minVal, double maxVal, int sampleCount, double &outBegin,
                              double &outEnd, double &outBinSize, int &outNumBins,
                              double givenStep = 0.0)
{
    if (!std::isfinite(minVal) || !std::isfinite(maxVal)) {
        outBegin = 0.0;
        outEnd = 1.0;
        outBinSize = 0.1;
        outNumBins = 10;
        return;
    }
    if (minVal > maxVal)
        qSwap(minVal, maxVal);

    const double span = maxVal - minVal;
    if ((span <= 0.0 && givenStep <= 0.0) || !std::isfinite(span)) {
        outNumBins = 5;
        if (!std::isfinite(span)) {
            const double halfDiff = 0.5 * maxVal - 0.5 * minVal;
            if (std::isfinite(halfDiff) && halfDiff > 0.0) {
                outBegin = minVal;
                outEnd = maxVal;
                outBinSize = (halfDiff / double(outNumBins)) * 2.0;
                if (!std::isfinite(outBinSize) || outBinSize <= 0.0)
                    outBinSize = halfDiff / double(outNumBins);
                return;
            }
            outBegin = 0.0;
            outEnd = 1.0;
            outBinSize = 0.2;
            return;
        }
        // Relative to the value (1e-6 made bins of 1e-6 for equal values of 1e-9); 1e-6 only for 0.
        const double pad = (minVal != 0.0) ? 0.05 * std::fabs(minVal) : 1e-6;
        const double candBegin = minVal - pad;
        const double candEnd = maxVal + pad;
        if (std::isfinite(candBegin) && std::isfinite(candEnd)
            && std::isfinite(candEnd - candBegin) && candEnd > candBegin) {
            outBegin = candBegin;
            outEnd = candEnd;
            outBinSize = (outEnd - outBegin) / double(outNumBins);
            return;
        }
        if (minVal >= 0.0) {
            outBegin = std::isfinite(candBegin) ? candBegin : (minVal - qMax(1e-6, 0.05 * minVal));
            outEnd = maxVal;
        } else {
            outBegin = minVal;
            outEnd = std::isfinite(candEnd) ? candEnd
                                            : (maxVal + qMax(1e-6, 0.05 * std::fabs(maxVal)));
        }
        const double safeSpan = outEnd - outBegin;
        if (std::isfinite(outBegin) && std::isfinite(outEnd) && std::isfinite(safeSpan)
            && safeSpan > 0.0) {
            outBinSize = safeSpan / double(outNumBins);
            return;
        }
        outBegin = 0.0;
        outEnd = 1.0;
        outBinSize = 0.2;
        return;
    }

    const int targetBins =
            qBound(8, int(std::ceil(std::log2(double(qMax(2, sampleCount))) + 1.0)), 20);
    const double rawStep = span / double(targetBins);
    const double mag = std::pow(10.0, std::floor(std::log10(rawStep)));
    const double norm = rawStep / mag;
    double niceMult = 1.0;
    if (norm <= 1.4)
        niceMult = 1.0;
    else if (norm <= 2.2)
        niceMult = 2.0;
    else if (norm <= 3.5)
        niceMult = 2.5;
    else if (norm <= 7.0)
        niceMult = 5.0;
    else
        niceMult = 10.0;

    double step = givenStep > 0.0 ? givenStep : niceMult * mag;
    if (step <= 0.0 || !std::isfinite(step))
        step = span / 10.0;

    double begin = std::floor(minVal / step) * step;
    double end = std::ceil(maxVal / step) * step;
    if (std::fabs(begin) < 1e-12 * step)
        begin = 0.0;
    if (end <= begin)
        end = begin + step;

    if (!std::isfinite(begin) || !std::isfinite(end) || !std::isfinite(end - begin)
        || !(end > begin) || !std::isfinite(step) || step <= 0.0) {
        outBegin = minVal;
        outEnd = maxVal;
        outNumBins = 5;
        outBinSize = (0.5 * maxVal - 0.5 * minVal) * (2.0 / double(outNumBins));
        if (!std::isfinite(outBinSize) || outBinSize <= 0.0) {
            outBegin = 0.0;
            outEnd = 1.0;
            outBinSize = 0.2;
        }
        return;
    }

    int nBins = qBound(1, qRound((end - begin) / step), 200);
    end = begin + double(nBins) * step;
    if (maxVal >= end && std::isfinite(end + step)) {
        end += step;
        ++nBins;
    }

    if (!std::isfinite(begin) || !std::isfinite(end) || !std::isfinite(step) || step <= 0.0
        || !(end > begin)) {
        outBegin = 0.0;
        outEnd = 1.0;
        outBinSize = 0.1;
        outNumBins = 10;
        return;
    }

    outBegin = begin;
    outEnd = end;
    outBinSize = step;
    outNumBins = nBins;
}

//! Counts \a v. A value on an edge belongs to the bin above it, also when the edge was rounded to
//! just above the value (3 * 0.1 > 0.3).
void countValue(gsl_histogram *h, double v)
{
    const auto onEdge = [v](double edge, double width) {
        return edge >= v
                && edge - v <= qMax(2e-9 * width,
                                    4.0 * std::numeric_limits<double>::epsilon() * std::fabs(edge));
    };
    size_t bin = 0;
    if (v >= h->range[0] && v < h->range[h->n] && gsl_histogram_find(h, v, &bin) == GSL_SUCCESS) {
        const double edge = h->range[bin + 1];
        if (bin + 1 < h->n && onEdge(edge, edge - h->range[bin]))
            v = edge;
    } else if (onEdge(h->range[0], h->range[1] - h->range[0])) {
        v = h->range[0];
    }
    gsl_histogram_increment(h, v);
}
} // namespace

QwtHistogram::QwtHistogram(Table *t, const QString &name, int startRow, int endRow)
    : QwtBarCurve(QwtBarCurve::Vertical, t, "dummy", name, startRow, endRow)
{
    d_autoBin = true;
    d_bin_size = 1.0;
    d_begin = 0.0;
    d_end = 10.0;
    d_auto_step = -1.0;
    d_shared_step = 0.0;
    d_mean = 0.0;
    d_standard_deviation = 0.0;
    d_min = 0.0;
    d_max = 0.0;
    setGap(0);
    // The bar base class marks itself as vertical bars; a histogram must report its own type,
    // otherwise copies (Graph::copy, clone) are built as plain bar curves that lose the binning.
    setType(Graph::Histogram);
}

void QwtHistogram::copy(const QwtHistogram *h)
{
    QwtBarCurve::copy((const QwtBarCurve *)h);

    d_autoBin = h->d_autoBin;
    d_bin_size = h->d_bin_size;
    d_begin = h->d_begin;
    d_end = h->d_end;
    d_auto_step = h->d_auto_step;
    d_shared_step = h->d_shared_step;
    d_mean = h->d_mean;
    d_standard_deviation = h->d_standard_deviation;
    d_min = h->d_min;
    d_max = h->d_max;
}

void QwtHistogram::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                        int from, int to) const
{
    if (!painter || dataSize() <= 0)
        return;

    if (from < 0)
        from = 0;
    if (to < 0 || to >= dataSize())
        to = dataSize() - 1;
    if (from > to)
        return;

    painter->save();
    // renderPenScale() adds the page zoom on screen
    const double sc = QwtPainter::metricsMap().isIdentity() ? renderPenScale()
                                                            : Plot::printDeviceScale();
    QPen hPen = QwtPlotCurve::pen();
    if (hPen.style() != Qt::NoPen) {
        hPen.setCosmetic(false);
        hPen.setWidthF(qMax(1.0, hPen.widthF()) * sc);
    }
    painter->setPen(hPen);
    painter->setBrush(QwtPlotCurve::brush());

    const bool isLogX = xMap.transformation()
            && xMap.transformation()->type() == QwtScaleTransformation::Log10;
    const bool isLogY = yMap.transformation()
            && yMap.transformation()->type() == QwtScaleTransformation::Log10;
    const double xLogFloor = isLogX ? qMax(1e-100, qMin(xMap.s1(), xMap.s2())) : 0.0;

    const double pyS1 = yMap.xTransform(yMap.s1());
    const double pyS2 = yMap.xTransform(yMap.s2());
    const double pyMin = qMin(pyS1, pyS2);
    const double pyMax = qMax(pyS1, pyS2);
    const double baseVal = isLogY ? qMax(1e-100, qMin(yMap.s1(), yMap.s2())) : baseline();
    const double ref = isLogY ? qBound(pyMin, yMap.xTransform(baseVal), pyMax)
                              : yMap.xTransform(baseVal);
    if (!std::isfinite(ref)) {
        painter->restore();
        return;
    }

    // The points are bin centres; each bar spans [centre - width/2, centre + width/2].
    const double halfBin = 0.5 * binWidthForDrawing();
    const double fallbackDx = qMax(6.0 * sc, std::fabs(xMap.pDist()) / 10.0);

    for (int i = from; i <= to; i++) {
        const double vy = y(i);
        if (!std::isfinite(vy) || (isLogY && vy <= 0.0))
            continue;
        const double rawPy1 = yMap.xTransform(vy);
        if (!std::isfinite(rawPy1))
            continue;
        const double py1 = isLogY ? qBound(pyMin, rawPy1, pyMax) : rawPy1;

        double pxLeft = 0.0;
        double binDx = 0.0;
        if (halfBin > 0.0) {
            double xLeftVal = x(i) - halfBin;
            double xRightVal = x(i) + halfBin;
            if (isLogX) {
                if (xRightVal <= 0.0)
                    continue;
                if (xLeftVal <= 0.0)
                    xLeftVal = qMax(1e-100, qMin(xLogFloor, 0.5 * xRightVal));
            }
            const double pxA = xMap.xTransform(xLeftVal);
            const double pxB = xMap.xTransform(xRightVal);
            if (!std::isfinite(pxA) || !std::isfinite(pxB))
                continue;
            pxLeft = qMin(pxA, pxB);
            binDx = std::fabs(pxB - pxA);
        } else {
            const double vx = x(i);
            if (!std::isfinite(vx) || (isLogX && vx <= 0.0))
                continue;
            const double pxC = xMap.xTransform(vx);
            if (!std::isfinite(pxC))
                continue;
            binDx = fallbackDx;
            pxLeft = pxC - 0.5 * binDx;
        }

        if (binDx <= 1e-6)
            binDx = fallbackDx;

        const double bar_width = qMax(1.0, binDx * (1.0 - gap() * 0.01));
        const double half_width = 0.5 * (binDx - bar_width);
        const double xOffset = 0.01 * offset() * bar_width;

        const double top = qMin(py1, ref);
        const double h = std::fabs(ref - py1);
        painter->drawRect(QRectF(pxLeft + half_width + xOffset, top, bar_width, qMax(0.0, h)));
    }

    painter->restore();
}

double QwtHistogram::binWidthForDrawing() const
{
    if (d_bin_size > 0.0 && std::isfinite(d_bin_size))
        return d_bin_size;
    if (dataSize() >= 2) {
        const double w = std::fabs(x(1) - x(0));
        if (w > 0.0 && std::isfinite(w))
            return w;
    }
    return 0.0;
}

QwtDoubleRect QwtHistogram::boundingRect() const
{
    QwtDoubleRect rect = QwtPlotCurve::boundingRect();
    if (dataSize() <= 0)
        return rect;
    double bw = binWidthForDrawing();
    if (bw <= 0.0 || !std::isfinite(bw))
        bw = 1.0;

    const bool xLog = plot() && Plot::isLog10ScaleEngine(plot()->axisScaleEngine(xAxis()));
    const bool yLog = plot() && Plot::isLog10ScaleEngine(plot()->axisScaleEngine(yAxis()));

    // points are bin centres: half a bin to the outer bar edges plus a 15 % bin margin
    double xLeft = rect.left() - 0.65 * bw;
    if (xLog && xLeft <= 0.0) {
        double minPosX = 0.0;
        for (int i = 0; i < dataSize(); ++i) {
            const double xi = x(i);
            if (std::isfinite(xi) && xi > 0.0) {
                const double edge = xi - 0.5 * bw;
                const double cand = (edge > 0.0) ? edge : xi;
                if (minPosX <= 0.0 || cand < minPosX)
                    minPosX = cand;
            }
        }
        if (minPosX > 0.0)
            xLeft = minPosX;
    }
    rect.setLeft(xLeft);
    rect.setRight(rect.right() + 0.65 * bw);
    if (yLog) {
        double minPosY = 0.0;
        double maxPosY = 0.0;
        for (int i = 0; i < dataSize(); ++i) {
            const double yi = y(i);
            if (std::isfinite(yi) && yi > 0.0) {
                if (minPosY <= 0.0 || yi < minPosY)
                    minPosY = yi;
                if (yi > maxPosY)
                    maxPosY = yi;
            }
        }
        if (minPosY > 0.0 && maxPosY > 0.0) {
            rect.setTop(qMax(1e-100, minPosY * 0.5));
            rect.setBottom(1.15 * maxPosY);
        }
    } else {
        rect.setTop(0.0);
        rect.setBottom(qMax(1.0, 1.15 * rect.bottom()));
    }
    return rect;
}

void QwtHistogram::setBinning(bool autoBin, double size, double begin, double end)
{
    d_autoBin = autoBin;
    d_bin_size = size;
    d_begin = begin;
    d_end = end;
}

bool QwtHistogram::loadData()
{
    const bool loaded = loadBins();
    shareAutoBins(plot());
    return loaded;
}

void QwtHistogram::shareAutoBins(QwtPlot *plot)
{
    QList<QwtHistogram *> hists;
    std::vector<double> steps;
    if (plot) {
        for (QwtPlotItem *it : plot->itemList()) {
            auto *h = dynamic_cast<QwtHistogram *>(it);
            if (!h || !h->d_autoBin || h->d_auto_step < 0.0)
                continue;
            hists << h;
            if (h->d_auto_step > 0.0)
                steps.push_back(h->d_auto_step);
        }
    }
    // The finest width that gives no histogram more than 100 bins, else the coarsest one.
    double shared = 0.0;
    if (hists.size() > 1) {
        std::sort(steps.begin(), steps.end());
        for (double step : steps) {
            shared = step;
            const bool fits = std::all_of(hists.begin(), hists.end(), [step](QwtHistogram *h) {
                return (h->d_max - h->d_min) / step <= 100.0
                        && qMax(std::fabs(h->d_min), std::fabs(h->d_max)) / step < 1e12;
            });
            if (fits)
                break;
        }
    }
    for (QwtHistogram *h : hists) {
        if (h->d_shared_step != shared) {
            h->d_shared_step = shared;
            h->loadBins();
        }
    }
}

bool QwtHistogram::loadBins()
{
    d_auto_step = -1.0;
    if (!d_table)
        return false;

    Column *x_dummy = nullptr;
    Column *y_col_ptr = nullptr;
    resolveColumns(x_dummy, y_col_ptr);
    int ycol = d_table->colIndex(title().text());
    if (!y_col_ptr && ycol >= 0 && ycol < d_table->numCols())
        y_col_ptr = d_table->column(ycol);
    if (!y_col_ptr)
        return false;

    const int startR = qMax(0, d_start_row);
    const int endR = (d_end_row < 0) ? (y_col_ptr->rowCount() - 1)
                                     : qMin(d_end_row, y_col_ptr->rowCount() - 1);
    if (startR > endR)
        return false;

    QVarLengthArray<double> Y(endR - startR + 1);
    const auto yColType = (ycol >= 0 && ycol < d_table->numCols())
            ? d_table->columnType(ycol)
            : y_col_ptr->columnMode();
    int size = 0;
    double minVal = 0.0, maxVal = 0.0;
    for (int row = startR; row <= endR; row++) {
        if (y_col_ptr->isInvalid(row) || y_col_ptr->isMasked(row))
            continue;
        double val = 0.0;
        if (yColType == SciDAVis::ColumnMode::Text) {
            if (!Table::numberInText(y_col_ptr->textAt(row), val))
                continue;
        } else if (yColType != SciDAVis::ColumnMode::Numeric) {
            continue; // a date, month or weekday is no value here
        } else {
            val = y_col_ptr->valueAt(row);
        }
        if (!std::isfinite(val))
            continue;
        if (size == 0) {
            minVal = maxVal = val;
        } else {
            if (val < minVal)
                minVal = val;
            if (val > maxVal)
                maxVal = val;
        }
        Y[size++] = val;
    }

    if (size < 1) {
        double X[2] = { 0.0, 1.0 };
        double Z[2] = { 0.0, 0.0 };
        setData(X, Z, 2);
        return false;
    }

    int n = 10;
    gsl_histogram *h = nullptr;
    if (d_autoBin || !std::isfinite(d_bin_size) || d_bin_size <= 0.0 || !std::isfinite(d_begin)
        || !std::isfinite(d_end) || d_end <= d_begin) {
        computeNiceHistogramBins(minVal, maxVal, size, d_begin, d_end, d_bin_size, n);
        const double autoStep = maxVal > minVal ? d_bin_size : 0.0;
        if (d_autoBin && d_shared_step > 0.0)
            computeNiceHistogramBins(minVal, maxVal, size, d_begin, d_end, d_bin_size, n,
                                     d_shared_step);
        if (!std::isfinite(d_begin) || !std::isfinite(d_end) || !std::isfinite(d_bin_size)
            || d_bin_size <= 0.0 || !(d_end > d_begin) || n < 1)
            return false;
        d_auto_step = autoStep;
        h = gsl_histogram_alloc(n);
        if (!h)
            return false;
        if (!setSafeUniformRanges(h, n, d_begin, d_end, d_bin_size, maxVal)) {
            gsl_histogram_free(h);
            return false;
        }
    } else {
        const double rawBins = std::ceil((d_end - d_begin) / d_bin_size - 1e-9);
        n = (!std::isfinite(rawBins) || rawBins >= 10000.0)
                ? 10000
                : qBound(1, static_cast<int>(rawBins), 10000);
        h = gsl_histogram_alloc(n);
        if (!h)
            return false;

        std::vector<double> range(static_cast<size_t>(n) + 1);
        for (int i = 0; i <= n; i++)
            range[static_cast<size_t>(i)] = d_begin + double(i) * d_bin_size;
        if (maxVal >= range.back() - 1e-12 * d_bin_size && maxVal <= range.back() + 1e-9 * d_bin_size)
            range.back() += 1e-9 * d_bin_size;

        bool strictlyIncreasing = true;
        for (int i = 1; i <= n; ++i) {
            if (!(range[static_cast<size_t>(i)] > range[static_cast<size_t>(i - 1)])) {
                strictlyIncreasing = false;
                break;
            }
        }
        int rc = strictlyIncreasing ? gsl_histogram_set_ranges(h, range.data(), n + 1) : -1;
        if (rc != 0) {
            const double upper = (d_end > d_begin) ? d_end : (d_begin + 1.0);
            if (gsl_histogram_set_ranges_uniform(h, d_begin, upper) != 0) {
                gsl_histogram_free(h);
                return false;
            }
        }
    }

    for (int i = 0; i < size; i++)
        countValue(h, Y[i]);

    std::vector<double> X(n);
    Y.resize(n);
    for (int i = 0; i < n; i++) {
        Y[i] = gsl_histogram_get(h, i);
        double lo = 0.0;
        double hi = 0.0;
        if (gsl_histogram_get_range(h, static_cast<size_t>(i), &lo, &hi) == 0
            && std::isfinite(lo) && std::isfinite(hi)) {
            const double binSpan = hi - lo;
            X[i] = std::isfinite(binSpan) ? (lo + 0.5 * binSpan) : (0.5 * lo + 0.5 * hi);
            if (i == 0 && hi > lo && std::isfinite(binSpan))
                d_bin_size = binSpan;
        } else {
            const double t = (double(i) + 0.5) / double(n);
            X[i] = d_begin * (1.0 - t) + d_end * t; // fallback bin centre
        }
    }
    setData(X.data(), Y.data(), n);

    d_mean = gsl_histogram_mean(h);
    d_standard_deviation = gsl_histogram_sigma(h);
    d_min = minVal;
    d_max = maxVal;

    gsl_histogram_free(h);

    return true;
}

void QwtHistogram::initData(const QVector<double> &Y, int size)
{
    QVector<double> finiteY;
    finiteY.reserve(qMax(0, size));
    double minVal = 0.0, maxVal = 0.0;
    for (int i = 0; i < size && i < Y.size(); ++i) {
        const double v = Y[i];
        if (!std::isfinite(v))
            continue;
        if (finiteY.isEmpty()) {
            minVal = maxVal = v;
        } else {
            if (v < minVal)
                minVal = v;
            if (v > maxVal)
                maxVal = v;
        }
        finiteY.push_back(v);
    }

    if (finiteY.isEmpty()) {
        double x[2] = { 0.0, 1.0 };
        double y[2] = { 0.0, 0.0 };
        setData(x, y, 2);
        return;
    }

    int n = 10;
    computeNiceHistogramBins(minVal, maxVal, finiteY.size(), d_begin, d_end, d_bin_size, n);
    if (!std::isfinite(d_begin) || !std::isfinite(d_end) || !std::isfinite(d_bin_size)
        || d_bin_size <= 0.0 || !(d_end > d_begin) || n < 1)
        return;
    gsl_histogram *h = gsl_histogram_alloc(n);
    if (!h)
        return;

    if (!setSafeUniformRanges(h, n, d_begin, d_end, d_bin_size, maxVal)) {
        gsl_histogram_free(h);
        return;
    }

    for (double v : finiteY)
        countValue(h, v);

    std::vector<double> x(n), y(n);
    for (int i = 0; i < n; i++) {
        y[i] = gsl_histogram_get(h, i);
        const double t = (double(i) + 0.5) / double(n);
        x[i] = d_begin * (1.0 - t) + d_end * t; // bin centre
    }

    setData(x.data(), y.data(), n);

    d_autoBin = true;
    d_mean = gsl_histogram_mean(h);
    d_standard_deviation = gsl_histogram_sigma(h);
    d_min = minVal;
    d_max = maxVal;

    gsl_histogram_free(h);
}

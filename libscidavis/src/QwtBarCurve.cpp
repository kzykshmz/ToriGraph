/***************************************************************************
    File                 : QwtBarCurve.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Bar curve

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
#include "QwtBarCurve.h"
#include "Plot.h"
#include "Table.h"
#include "core/column/Column.h"
#include <QPainter>
#include <cmath>
#include <qwt_scale_map.h>

QwtBarCurve::QwtBarCurve(BarStyle style, Table *t, const QString &xColName, const QString &name,
                         int startRow, int endRow)
    : DataCurve(t, xColName, name, startRow, endRow)
{
    bar_offset = 0;
    bar_gap = 30;
    bar_style = style;
    d_stacked = false;
    d_stack_mode = StackNone;

    QPen borderPen(Qt::black, 1, Qt::SolidLine);
    borderPen.setCosmetic(false);
    setPen(borderPen);
    setBrush(QBrush(QColor(0, 114, 178)));

    if (bar_style == Vertical)
        setType(Graph::VerticalBars);
    else
        setType(Graph::HorizontalBars);
}

void QwtBarCurve::copy(const QwtBarCurve *b)
{
    bar_gap = b->bar_gap;
    bar_offset = b->bar_offset;
    bar_style = b->bar_style;
    d_stacked = b->d_stacked;
    d_stack_mode = b->d_stack_mode;
}

void QwtBarCurve::setStacked(bool on)
{
    d_stacked = on;
    if (!on) {
        d_stack_mode = StackNone;
    } else {
        bar_offset = 0;
        if (d_stack_mode == StackNone) {
            d_stack_mode = (table() && table()->windowLabel() == QLatin1String("StackedBars"))
                    ? StackPrecomputed
                    : StackCumulative;
        }
    }
    for (DataCurve *eb : errorBarsList()) {
        if (eb)
            eb->loadData();
    }
}

void QwtBarCurve::setStackMode(StackMode mode, bool reloadErrorBars)
{
    d_stack_mode = mode;
    d_stacked = (mode != StackNone);
    if (d_stacked)
        bar_offset = 0;
    if (reloadErrorBars) {
        for (DataCurve *eb : errorBarsList()) {
            if (eb)
                eb->loadData();
        }
    }
}

bool QwtBarCurve::stackedValueRange(int idx, double &baseValOut, double &topValOut,
                                    double *scaleOut) const
{
    if (scaleOut)
        *scaleOut = 1.0;
    if (idx < 0 || idx >= dataSize())
        return false;

    const bool isVert = (bar_style == Vertical);
    const double catVal = isVert ? x(idx) : y(idx);
    const double selfVal = isVert ? y(idx) : x(idx);
    if (!std::isfinite(catVal) || !std::isfinite(selfVal))
        return false;

    if (hasAnyMaskedPoints()) {
        Column *xCol = nullptr;
        Column *yCol = nullptr;
        resolveColumns(xCol, yCol);
        if (isPointMaskedFast(idx, xCol, yCol))
            return false;
    }

    if (d_stack_mode == StackNone || d_stack_mode == StackPrecomputed) {
        baseValOut = 0.0;
        topValOut = selfVal;
        return true;
    }

    const Plot *p = dynamic_cast<const Plot *>(plot());
    if (!p) {
        if (d_stack_mode == StackPercent100) {
            baseValOut = 0.0;
            topValOut = (selfVal > 0.0) ? 100.0 : ((selfVal < 0.0) ? -100.0 : 0.0);
        } else {
            baseValOut = 0.0;
            topValOut = selfVal;
        }
        return true;
    }

    double posBefore = 0.0;
    double negBefore = 0.0;
    double absTotal = 0.0;
    double maxAbs = 0.0;
    bool seenSelf = false;
    const double tol = 1e-12 * qMax(1.0, std::fabs(catVal));
    const QList<QwtPlotItem *> items = const_cast<Plot *>(p)->curvesList();

    for (QwtPlotItem *item : items) {
        const auto *bc = dynamic_cast<const QwtBarCurve *>(item);
        if (!bc || !bc->isVisible())
            continue;
        if (bc->bar_style != bar_style || bc->xAxis() != xAxis() || bc->yAxis() != yAxis())
            continue;
        if (bc->d_stack_mode != d_stack_mode)
            continue;

        double val = 0.0;
        if (bc == this) {
            val = selfVal;
        } else {
            int matchIdx = -1;
            const int bSize = bc->dataSize();
            if (idx < bSize) {
                const double candCat = isVert ? bc->x(idx) : bc->y(idx);
                if (std::isfinite(candCat) && std::fabs(candCat - catVal) <= tol)
                    matchIdx = idx;
            }
            if (matchIdx < 0) {
                for (int j = 0; j < bSize; ++j) {
                    const double candCat = isVert ? bc->x(j) : bc->y(j);
                    if (std::isfinite(candCat) && std::fabs(candCat - catVal) <= tol) {
                        matchIdx = j;
                        break;
                    }
                }
            }
            if (matchIdx >= 0) {
                bool masked = false;
                if (bc->hasAnyMaskedPoints()) {
                    Column *ox = nullptr;
                    Column *oy = nullptr;
                    bc->resolveColumns(ox, oy);
                    masked = bc->isPointMaskedFast(matchIdx, ox, oy);
                }
                if (!masked) {
                    const double candVal = isVert ? bc->y(matchIdx) : bc->x(matchIdx);
                    if (std::isfinite(candVal))
                        val = candVal;
                }
            }
        }

        if (d_stack_mode == StackPercent100) {
            const double av = std::fabs(val);
            if (av > 0.0) {
                if (av > maxAbs) {
                    if (maxAbs > 0.0) {
                        const double ratio = maxAbs / av;
                        absTotal *= ratio;
                        posBefore *= ratio;
                        negBefore *= ratio;
                    }
                    maxAbs = av;
                }
                const double sv = val / maxAbs;
                if (sv > 0.0) {
                    absTotal += sv;
                    if (bc != this && !seenSelf)
                        posBefore += sv;
                } else if (sv < 0.0) {
                    absTotal += -sv;
                    if (bc != this && !seenSelf)
                        negBefore += sv;
                }
            }
        } else if (val > 0.0) {
            absTotal += val;
            if (bc != this && !seenSelf)
                posBefore += val;
        } else if (val < 0.0) {
            absTotal += -val;
            if (bc != this && !seenSelf)
                negBefore += val;
        }
        if (bc == this)
            seenSelf = true;
    }

    if (d_stack_mode == StackPercent100) {
        const double scale = (absTotal > 0.0 && maxAbs > 0.0) ? (100.0 / absTotal) : 0.0;
        if (scaleOut) {
            const double s = (maxAbs > 0.0) ? (scale / maxAbs) : 0.0;
            *scaleOut = std::isfinite(s) ? s : 0.0;
        }
        const double scaledSelf = (maxAbs > 0.0) ? (selfVal / maxAbs) : 0.0;
        if (selfVal >= 0.0) {
            baseValOut = posBefore * scale;
            topValOut = (posBefore + scaledSelf) * scale;
        } else {
            baseValOut = negBefore * scale;
            topValOut = (negBefore + scaledSelf) * scale;
        }
        return true;
    }

    const double scale = 1.0;
    if (scaleOut)
        *scaleOut = scale;
    if (selfVal >= 0.0) {
        baseValOut = posBefore * scale;
        topValOut = (posBefore + selfVal) * scale;
    } else {
        baseValOut = negBefore * scale;
        topValOut = (negBefore + selfVal) * scale;
    }
    return true;
}

QVector<QRectF> QwtBarCurve::collectBarRects(const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                                             int from, int to, bool applyBreaks) const
{
    QVector<QRectF> rects;
    if (dataSize() <= 0)
        return rects;

    if (from < 0)
        from = 0;
    if (to < 0 || to >= dataSize())
        to = dataSize() - 1;
    if (from > to)
        return rects;

    const double sc = renderPenScale();
    const AxisBreakBands brk =
            applyBreaks ? axisBreakBands(xMap, yMap) : AxisBreakBands();
    double dx = 0.0, dy = 0.0;
    double bar_width = 0.0;

    if (bar_style == Vertical) {
        const bool isLogY = yMap.transformation()
                && yMap.transformation()->type() == QwtScaleTransformation::Log10;
        const double pyS1 = yMap.xTransform(yMap.s1());
        const double pyS2 = yMap.xTransform(yMap.s2());
        const double pyMin = qMin(pyS1, pyS2);
        const double pyMax = qMax(pyS1, pyS2);
        const double logFloor = isLogY ? qMax(1e-100, qMin(yMap.s1(), yMap.s2())) : 0.0;

        if (dataSize() >= 2) {
            for (int i = 0; i + 1 < dataSize(); i++) {
                const double x0 = x(i);
                const double x1 = x(i + 1);
                if (brk.hasX && (brk.xValueInGap(x0) || brk.xValueInGap(x1)
                                 || brk.xValuesStraddle(x0, x1)))
                    continue;
                const double step = std::fabs(xMap.xTransform(x1) - xMap.xTransform(x0));
                if (step > 1e-6 && (dx <= 1e-6 || step < dx))
                    dx = step;
            }
        }
        if (dx <= 1e-6) {
            const double spanPx =
                    std::fabs(xMap.xTransform(xMap.s2()) - xMap.xTransform(xMap.s1()));
            dx = qMax(8.0 * sc, spanPx / 5.0);
        }
        bar_width = qMax(2.0 * sc, dx * (1.0 - bar_gap * 0.01));
        const double half_width = (0.5 - bar_offset * 0.01) * bar_width;

        for (int i = from; i <= to; i++) {
            double v0 = 0.0, v1 = 0.0;
            if (!stackedValueRange(i, v0, v1))
                continue;
            const bool isCum = (d_stack_mode == StackCumulative || d_stack_mode == StackPercent100);
            if (isCum && std::fabs(v1 - v0) <= 0.0)
                continue;
            const double vx = x(i);
            if (brk.xValueInGap(vx))
                continue;
            const double px = xMap.xTransform(vx);
            const double baseVal = (isLogY && v0 <= 0.0) ? logFloor : v0;
            const double topVal = (isLogY && v1 <= 0.0) ? logFloor : v1;
            const double rawPy0 = yMap.xTransform(baseVal);
            const double rawPy1 = yMap.xTransform(topVal);
            if (!std::isfinite(px) || !std::isfinite(rawPy0) || !std::isfinite(rawPy1))
                continue;
            if (brk.xPixelInGap(px))
                continue;
            double xL = px - half_width;
            double xR = xL + bar_width;
            if (brk.hasX) {
                if (px <= brk.xLo && xR > brk.xLo)
                    xR = brk.xLo;
                else if (px >= brk.xHi && xL < brk.xHi)
                    xL = brk.xHi;
                if (xR - xL <= 0.5)
                    continue;
            }
            const double basePy = qBound(pyMin, rawPy0, pyMax);
            const double py = qBound(pyMin, rawPy1, pyMax);
            const double top = qMin(py, basePy);
            const double bot = qMax(py, basePy);
            const double bw = xR - xL;
            if (!brk.hasY || bot <= brk.yLo || top >= brk.yHi) {
                rects.append(QRectF(xL, top, bw, qMax(0.5, bot - top)));
            } else {
                if (top < brk.yLo)
                    rects.append(QRectF(xL, top, bw, brk.yLo - top));
                if (bot > brk.yHi)
                    rects.append(QRectF(xL, brk.yHi, bw, bot - brk.yHi));
            }
        }
    } else {
        const bool isLogX = xMap.transformation()
                && xMap.transformation()->type() == QwtScaleTransformation::Log10;
        const double pxS1 = xMap.xTransform(xMap.s1());
        const double pxS2 = xMap.xTransform(xMap.s2());
        const double pxMin = qMin(pxS1, pxS2);
        const double pxMax = qMax(pxS1, pxS2);
        const double logFloor = isLogX ? qMax(1e-100, qMin(xMap.s1(), xMap.s2())) : 0.0;

        if (dataSize() >= 2) {
            for (int i = 0; i + 1 < dataSize(); i++) {
                const double y0 = y(i);
                const double y1 = y(i + 1);
                if (brk.hasY && (brk.yValueInGap(y0) || brk.yValueInGap(y1)
                                 || brk.yValuesStraddle(y0, y1)))
                    continue;
                const double step = std::fabs(yMap.xTransform(y1) - yMap.xTransform(y0));
                if (step > 1e-6 && (dy <= 1e-6 || step < dy))
                    dy = step;
            }
        }
        if (dy <= 1e-6) {
            const double spanPx =
                    std::fabs(yMap.xTransform(yMap.s2()) - yMap.xTransform(yMap.s1()));
            dy = qMax(8.0 * sc, spanPx / 5.0);
        }
        bar_width = qMax(2.0 * sc, dy * (1.0 - bar_gap * 0.01));
        const double half_width = (0.5 - bar_offset * 0.01) * bar_width;

        for (int i = from; i <= to; i++) {
            double v0 = 0.0, v1 = 0.0;
            if (!stackedValueRange(i, v0, v1))
                continue;
            const bool isCum = (d_stack_mode == StackCumulative || d_stack_mode == StackPercent100);
            if (isCum && std::fabs(v1 - v0) <= 0.0)
                continue;
            const double vy = y(i);
            if (brk.yValueInGap(vy))
                continue;
            const double baseVal = (isLogX && v0 <= 0.0) ? logFloor : v0;
            const double topVal = (isLogX && v1 <= 0.0) ? logFloor : v1;
            const double rawPx0 = xMap.xTransform(baseVal);
            const double rawPx1 = xMap.xTransform(topVal);
            const double py = yMap.xTransform(vy);
            if (!std::isfinite(rawPx0) || !std::isfinite(rawPx1) || !std::isfinite(py))
                continue;
            if (brk.yPixelInGap(py))
                continue;
            double yT = py - half_width;
            double yB = yT + bar_width;
            if (brk.hasY) {
                if (py <= brk.yLo && yB > brk.yLo)
                    yB = brk.yLo;
                else if (py >= brk.yHi && yT < brk.yHi)
                    yT = brk.yHi;
                if (yB - yT <= 0.5)
                    continue;
            }
            const double basePx = qBound(pxMin, rawPx0, pxMax);
            const double px = qBound(pxMin, rawPx1, pxMax);
            const double left = qMin(px, basePx);
            const double right = qMax(px, basePx);
            const double bh = yB - yT;
            if (!brk.hasX || right <= brk.xLo || left >= brk.xHi) {
                rects.append(QRectF(left, yT, qMax(0.5, right - left), bh));
            } else {
                if (left < brk.xLo)
                    rects.append(QRectF(left, yT, brk.xLo - left, bh));
                if (right > brk.xHi)
                    rects.append(QRectF(brk.xHi, yT, right - brk.xHi, bh));
            }
        }
    }
    return rects;
}

QVector<QRectF> QwtBarCurve::barRects(const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                                      bool applyBreaks) const
{
    return collectBarRects(xMap, yMap, 0, dataSize() - 1, applyBreaks);
}

void QwtBarCurve::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                       int from, int to) const
{
    if (!painter || dataSize() <= 0)
        return;

    const QVector<QRectF> rects = collectBarRects(xMap, yMap, from, to, true);
    if (rects.isEmpty())
        return;

    painter->save();
    const double sc = renderPenScale();
    QPen barPen = QwtPlotCurve::pen();
    if (barPen.style() != Qt::NoPen) {
        double wf = barPen.widthF();
        if (wf <= 0.0)
            wf = (barPen.width() > 0) ? double(barPen.width()) : 1.0;
        barPen.setCosmetic(false);
        barPen.setWidthF(qMax(0.1, wf) * sc);
    }
    painter->setPen(barPen);
    painter->setBrush(QwtPlotCurve::brush());

    for (const QRectF &r : rects)
        painter->drawRect(r);

    painter->restore();
}

QwtDoubleRect QwtBarCurve::boundingRect() const
{
    QwtDoubleRect rect = QwtPlotCurve::boundingRect();
    double n = (double)dataSize();
    if (n <= 0.0)
        return rect;

    if (d_stack_mode == StackCumulative || d_stack_mode == StackPercent100) {
        double xMin = 0.0, xMax = 0.0, yMin = 0.0, yMax = 0.0;
        bool hasAny = false;
        for (int i = 0; i < dataSize(); ++i) {
            double v0 = 0.0, v1 = 0.0;
            if (!stackedValueRange(i, v0, v1))
                continue;
            const double cat = (bar_style == Vertical) ? x(i) : y(i);
            const double lo = qMin(v0, v1);
            const double hi = qMax(v0, v1);
            if (!hasAny) {
                if (bar_style == Vertical) {
                    xMin = xMax = cat;
                    yMin = lo;
                    yMax = hi;
                } else {
                    yMin = yMax = cat;
                    xMin = lo;
                    xMax = hi;
                }
                hasAny = true;
            } else if (bar_style == Vertical) {
                xMin = qMin(xMin, cat);
                xMax = qMax(xMax, cat);
                yMin = qMin(yMin, lo);
                yMax = qMax(yMax, hi);
            } else {
                yMin = qMin(yMin, cat);
                yMax = qMax(yMax, cat);
                xMin = qMin(xMin, lo);
                xMax = qMax(xMax, hi);
            }
        }
        if (hasAny)
            rect = QwtDoubleRect(xMin, yMin, xMax - xMin, yMax - yMin);
    }

    if (bar_style == Vertical) {
        double dx = (n > 1.0) ? ((rect.right() - rect.left()) / (n - 1.0)) : 1.0;
        if (dx <= 0.0 || !std::isfinite(dx))
            dx = 1.0;
        rect.setLeft(rect.left() - 0.6 * dx);
        rect.setRight(rect.right() + 0.6 * dx);
        const bool yLog = plot() && Plot::isLog10ScaleEngine(plot()->axisScaleEngine(yAxis()));
        if (!yLog) {
            if (rect.top() > 0.0)
                rect.setTop(0.0);
            if (rect.bottom() < 0.0)
                rect.setBottom(0.0);
        }
    } else {
        double dy = (n > 1.0) ? ((rect.bottom() - rect.top()) / (n - 1.0)) : 1.0;
        if (dy <= 0.0 || !std::isfinite(dy))
            dy = 1.0;
        rect.setTop(rect.top() - 0.6 * dy);
        rect.setBottom(rect.bottom() + 0.6 * dy);
        const bool xLog = plot() && Plot::isLog10ScaleEngine(plot()->axisScaleEngine(xAxis()));
        if (!xLog) {
            if (rect.left() > 0.0)
                rect.setLeft(0.0);
            if (rect.right() < 0.0)
                rect.setRight(0.0);
        }
    }

    return rect;
}

void QwtBarCurve::setGap(int gap)
{
    if (bar_gap == gap)
        return;

    bar_gap = gap;
}

void QwtBarCurve::setOffset(int offset)
{
    if (isStacked()) {
        bar_offset = 0;
        return;
    }
    if (bar_offset == offset)
        return;

    bar_offset = offset;
}

double QwtBarCurve::dataOffset()
{
    if (!plot() || dataSize() < 1)
        return 0.0;

    const AxisBreakBands brk = axisBreakBands(plot()->canvasMap(xAxis()), plot()->canvasMap(yAxis()));

    if (bar_style == Vertical) {
        QwtScaleMap xMap = plot()->canvasMap(xAxis());
        if (xMap.pDist() < 2.0) {
            const_cast<QwtPlot *>(plot())->updateLayout();
            xMap = plot()->canvasMap(xAxis());
        }
        if (xMap.pDist() < 2.0)
            return 0.0;

        double dx = 0.0;
        if (dataSize() >= 2) {
            for (int i = 1; i < dataSize(); i++) {
                const double x0 = x(i - 1);
                const double x1 = x(i);
                if (brk.hasX && (brk.xValueInGap(x0) || brk.xValueInGap(x1)
                                 || brk.xValuesStraddle(x0, x1)))
                    continue;
                const double step = std::fabs(xMap.xTransform(x1) - xMap.xTransform(x0));
                if (step > 1e-6 && (dx <= 1e-6 || step < dx))
                    dx = step;
            }
        }
        if (dx <= 1e-6)
            dx = std::fabs(xMap.xTransform(xMap.s2()) - xMap.xTransform(xMap.s1())) / 5.0;

        const double bar_width = dx * (1.0 - bar_gap * 0.01);
        const double x1 = xMap.xTransform(minXValue()) + bar_offset * 0.01 * bar_width;
        const double inv = xMap.invTransform(x1) - minXValue();
        return std::isfinite(inv) ? inv : 0.0;
    } else {
        QwtScaleMap yMap = plot()->canvasMap(yAxis());
        if (yMap.pDist() < 2.0) {
            const_cast<QwtPlot *>(plot())->updateLayout();
            yMap = plot()->canvasMap(yAxis());
        }
        if (yMap.pDist() < 2.0)
            return 0.0;

        double dy = 0.0;
        if (dataSize() >= 2) {
            for (int i = 1; i < dataSize(); i++) {
                const double y0 = y(i - 1);
                const double y1 = y(i);
                if (brk.hasY && (brk.yValueInGap(y0) || brk.yValueInGap(y1)
                                 || brk.yValuesStraddle(y0, y1)))
                    continue;
                const double step = std::fabs(yMap.xTransform(y1) - yMap.xTransform(y0));
                if (step > 1e-6 && (dy <= 1e-6 || step < dy))
                    dy = step;
            }
        }
        if (dy <= 1e-6)
            dy = std::fabs(yMap.xTransform(yMap.s2()) - yMap.xTransform(yMap.s1())) / 5.0;

        const double bar_width = dy * (1.0 - bar_gap * 0.01);
        const double y1 = yMap.xTransform(minYValue()) + bar_offset * 0.01 * bar_width;
        const double inv = yMap.invTransform(y1) - minYValue();
        return std::isfinite(inv) ? inv : 0.0;
    }
}

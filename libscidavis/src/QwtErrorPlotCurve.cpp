/***************************************************************************
    File                 : QwtErrorPlotCurve.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Error bars curve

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
#include "QwtErrorPlotCurve.h"
#include "Plot.h"
#include "QwtBarCurve.h"
#include "core/column/Column.h"

#include <qwt_painter.h>
#include <qwt_symbol.h>

#include <QPainter>
#include <QLocale>
#include <cmath>
#include <limits>

namespace {

//! The number in a text cell, NaN if it is none (such as "±0.5").
double numberInText(const QString &text)
{
    for (QLocale locale : { QLocale(), QLocale::c() }) {
        locale.setNumberOptions(QLocale::RejectGroupSeparator);
        bool ok = false;
        const double v = locale.toDouble(text, &ok);
        if (ok)
            return v;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

// Fallback for StackPercent100 when scale / maxAbs overflows (tiny positive maxAbs < ~1e-306):
// compute (e / maxAbs) * (100 / absTotal) directly so error bars stay accurate and finite.
double scalePercent100Error(const QwtBarCurve *bar, int idx, double e)
{
    if (!bar || idx < 0 || idx >= bar->dataSize() || e == 0.0 || !std::isfinite(e))
        return 0.0;
    const Plot *p = dynamic_cast<const Plot *>(bar->plot());
    if (!p)
        return 0.0;

    const bool isVert = (bar->orientation() == QwtBarCurve::Vertical);
    const double catVal = isVert ? bar->x(idx) : bar->y(idx);
    const double selfVal = isVert ? bar->y(idx) : bar->x(idx);
    if (!std::isfinite(catVal) || !std::isfinite(selfVal))
        return 0.0;

    double absTotal = 0.0;
    double maxAbs = 0.0;
    const double tol = 1e-12 * std::fabs(catVal);
    const QList<QwtPlotItem *> items = const_cast<Plot *>(p)->curvesList();
    for (QwtPlotItem *item : items) {
        const auto *bc = dynamic_cast<const QwtBarCurve *>(item);
        if (!bc || !bc->isVisible())
            continue;
        if (bc->orientation() != bar->orientation() || bc->xAxis() != bar->xAxis()
            || bc->yAxis() != bar->yAxis() || bc->stackMode() != bar->stackMode())
            continue;

        double val = 0.0;
        if (bc == bar) {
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

        const double av = std::fabs(val);
        if (av > 0.0) {
            if (av > maxAbs) {
                if (maxAbs > 0.0)
                    absTotal *= (maxAbs / av);
                maxAbs = av;
            }
            absTotal += av / maxAbs;
        }
    }

    if (!(absTotal > 0.0) || !(maxAbs > 0.0))
        return 0.0;
    const double scale = 100.0 / absTotal;
    const double scaled = (e / maxAbs) * scale;
    return std::isfinite(scaled) ? scaled : 0.0;
}

} // namespace

QwtErrorPlotCurve::QwtErrorPlotCurve(int orientation, Table *t, const QString &name)
    : DataCurve(t, QString(), name), d_master_curve(NULL)
{
    cap = 10;
    type = orientation;
    plus = true;
    minus = true;
    through = false;
    setType(Graph::ErrorBars);
}

QwtErrorPlotCurve::QwtErrorPlotCurve(Table *t, const QString &name)
    : DataCurve(t, QString(), name), d_master_curve(NULL)
{
    cap = 10;
    type = Vertical;
    plus = true;
    minus = true;
    through = false;
    setType(Graph::ErrorBars);
}

void QwtErrorPlotCurve::copy(const QwtErrorPlotCurve *e)
{
    cap = e->cap;
    type = e->type;
    plus = e->plus;
    minus = e->minus;
    through = e->through;
    d_band = e->d_band;
    d_band_alpha = e->d_band_alpha;
    setPen(e->pen());
    err = e->err;
    d_raw_err = e->d_raw_err;
}

QColor QwtErrorPlotCurve::bandFillColor() const
{
    QColor c = pen().color();
    c.setAlpha(d_band_alpha);
    return c;
}

void QwtErrorPlotCurve::drawErrorBand(QPainter *painter, const QwtScaleMap &xMap,
                                      const QwtScaleMap &yMap, int from, int to) const
{
    const int n = dataSize();
    if (!d_master_curve || !painter || n <= 0)
        return;
    if (from < 0)
        from = 0;
    if (to < 0 || to >= n)
        to = n - 1;
    if (from > to)
        return;
    const bool vertical = (type != Horizontal);
    const QwtScaleMap &valMap = vertical ? yMap : xMap;
    const bool logVal = valMap.transformation()
            && valMap.transformation()->type() == QwtScaleTransformation::Log10;
    const double logFloor = qMin(valMap.s1(), valMap.s2());
    const AxisBreakBands brk = axisBreakBands(xMap, yMap);

    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QBrush(bandFillColor()));

    // One closed polygon per run of consecutive valid points: the upper edge forwards,
    // then the lower edge backwards.
    QVector<QPointF> upper, lower;
    auto flush = [&]() {
        if (upper.size() >= 2) {
            QPolygonF poly;
            poly.reserve(upper.size() * 2);
            for (const QPointF &pt : upper)
                poly << pt;
            for (int k = lower.size() - 1; k >= 0; --k)
                poly << lower[k];
            if (brk.any()) {
                const QVector<QPolygonF> pieces = clipPolygonToBreaks(poly, brk);
                for (const QPolygonF &piece : pieces)
                    painter->drawPolygon(piece);
            } else {
                painter->drawPolygon(poly);
            }
        }
        upper.clear();
        lower.clear();
    };

    Column *mXCol = nullptr;
    Column *mYCol = nullptr;
    const bool mHasMasks = d_master_curve->hasAnyMaskedPoints();
    if (mHasMasks)
        d_master_curve->resolveColumns(mXCol, mYCol);
    Column *ebXCol = nullptr;
    Column *ebYCol = nullptr;
    const bool ebHasMasks = hasAnyMaskedPoints();
    if (ebHasMasks)
        resolveColumns(ebXCol, ebYCol);

    bool hasPrev = false;
    double prevVx = 0.0, prevVy = 0.0, prevIndPx = 0.0;
    for (int i = from; i <= to && i < err.size(); i++) {
        if ((mHasMasks && d_master_curve->isPointMaskedFast(i, mXCol, mYCol))
            || (ebHasMasks && isPointMaskedFast(i, ebXCol, ebYCol))) {
            flush();
            hasPrev = false;
            continue;
        }
        const double vx = x(i);
        const double vy = y(i);
        const double v = vertical ? vy : vx;
        const double e = err[i];
        if (!std::isfinite(v) || !std::isfinite(e) || !std::isfinite(vx) || !std::isfinite(vy)
            || brk.valueInGap(vx, vy)) {
            flush();
            hasPrev = false;
            continue;
        }
        double hi = plus ? v + e : v;
        double lo = minus ? v - e : v;
        if (logVal) {
            if (hi <= 0.0) {
                flush();
                hasPrev = false;
                continue;
            }
            if (lo <= 0.0)
                lo = logFloor;
        }
        if (vertical) {
            const double px = xMap.xTransform(vx);
            const double pHi = yMap.xTransform(hi);
            const double pLo = yMap.xTransform(lo);
            if (!std::isfinite(px) || !std::isfinite(pHi) || !std::isfinite(pLo)
                || brk.xPixelInGap(px)) {
                flush();
                hasPrev = false;
                continue;
            }
            if (hasPrev && (brk.xValuesStraddle(prevVx, vx)
                            || (brk.hasX && ((prevIndPx <= brk.xLo && px >= brk.xHi)
                                             || (prevIndPx >= brk.xHi && px <= brk.xLo))))) {
                flush();
            }
            upper << QPointF(px, pHi);
            lower << QPointF(px, pLo);
            prevIndPx = px;
        } else {
            const double py = yMap.xTransform(vy);
            const double pHi = xMap.xTransform(hi);
            const double pLo = xMap.xTransform(lo);
            if (!std::isfinite(py) || !std::isfinite(pHi) || !std::isfinite(pLo)
                || brk.yPixelInGap(py)) {
                flush();
                hasPrev = false;
                continue;
            }
            if (hasPrev && (brk.yValuesStraddle(prevVy, vy)
                            || (brk.hasY && ((prevIndPx <= brk.yLo && py >= brk.yHi)
                                             || (prevIndPx >= brk.yHi && py <= brk.yLo))))) {
                flush();
            }
            upper << QPointF(pHi, py);
            lower << QPointF(pLo, py);
            prevIndPx = py;
        }
        prevVx = vx;
        prevVy = vy;
        hasPrev = true;
    }
    flush();
}

void QwtErrorPlotCurve::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                             int from, int to) const
{
    const int n = dataSize();
    if (!painter || n <= 0)
        return;

    if (from < 0)
        from = 0;
    if (to < 0 || to >= n)
        to = n - 1;
    if (from > to)
        return;

    painter->save();
    if (d_band) {
        drawErrorBand(painter, xMap, yMap, from, to);
    } else {
        painter->setPen(pen());
        drawErrorBars(painter, xMap, yMap, from, to);
    }
    painter->restore();
}

void QwtErrorPlotCurve::drawErrorBars(QPainter *painter, const QwtScaleMap &xMap,
                                      const QwtScaleMap &yMap, int from, int to) const
{
    const int n = dataSize();
    if (!d_master_curve || !painter || n <= 0)
        return;
    if (from < 0)
        from = 0;
    if (to < 0 || to >= n)
        to = n - 1;
    if (from > to)
        return;

    if (testRenderHint(QwtPlotItem::RenderAntialiased))
        painter->setRenderHint(QPainter::Antialiasing, true);

    const double sc = renderPenScale();
    QPen p = pen();
    if (p.style() != Qt::NoPen) {
        double wf = p.widthF();
        if (wf <= 0.0)
            wf = (p.width() > 0) ? double(p.width()) : 1.0;
        p.setCosmetic(false);
        p.setWidthF(qMax(0.1, wf) * sc);
    }
    painter->setPen(p);

    double sh = 0.0;
    const QwtSymbol symbol = d_master_curve->symbol();
    if (symbol.style() != QwtSymbol::NoSymbol) {
        const double baseSym = (type == Horizontal) ? double(symbol.size().width())
                                                    : double(symbol.size().height());
        sh = baseSym * sc;
    }

    double d_xOffset = 0.0;
    double d_yOffset = 0.0;
    if (d_master_curve->type() == Graph::VerticalBars)
        d_xOffset = ((QwtBarCurve *)d_master_curve)->dataOffset();
    else if (d_master_curve->type() == Graph::HorizontalBars)
        d_yOffset = ((QwtBarCurve *)d_master_curve)->dataOffset();

    const double halfCap = 0.5 * double(cap) * sc;
    const double halfSym = 0.5 * sh;
    const AxisBreakBands brk = axisBreakBands(xMap, yMap);

    Column *mXCol = nullptr;
    Column *mYCol = nullptr;
    const bool mHasMasks = d_master_curve->hasAnyMaskedPoints();
    if (mHasMasks)
        d_master_curve->resolveColumns(mXCol, mYCol);
    Column *ebXCol = nullptr;
    Column *ebYCol = nullptr;
    const bool ebHasMasks = hasAnyMaskedPoints();
    if (ebHasMasks)
        resolveColumns(ebXCol, ebYCol);

    QVector<QLineF> segs;
    segs.reserve(4);
    auto drawBreakAwareLine = [&](const QPointF &a, const QPointF &b) {
        if (!brk.any()) {
            painter->drawLine(QLineF(a, b));
            return;
        }
        segs.clear();
        appendSegmentOutsideBreaks(QLineF(a, b), brk, segs);
        if (!segs.isEmpty())
            painter->drawLines(segs);
    };

    for (int i = from; i <= to && i < err.size(); i++) {
        if ((mHasMasks && d_master_curve->isPointMaskedFast(i, mXCol, mYCol))
            || (ebHasMasks && isPointMaskedFast(i, ebXCol, ebYCol)))
            continue;
        const double vx = x(i) + d_xOffset;
        const double vy = y(i) + d_yOffset;
        if (brk.valueInGap(vx, vy))
            continue;
        const double xi = xMap.xTransform(vx);
        const double yi = yMap.xTransform(vy);
        if (!std::isfinite(xi) || !std::isfinite(yi))
            continue;
        if (brk.pixelInGap(QPointF(xi, yi)))
            continue;

        if (type == Vertical) {
            const double yPlusVal = vy + err[i];
            const double yMinusVal = vy - err[i];
            double y_plus = yMap.xTransform(yPlusVal);
            double y_minus = yMap.xTransform(yMinusVal);
            bool y_minus_is_finite = std::isfinite(y_minus);

            if (yMap.transformation()
                && yMap.transformation()->type() == QwtScaleTransformation::Log10
                && err[i] >= vy) {
                y_minus = yMap.xTransform(qMin(yMap.s1(), yMap.s2()));
                y_minus_is_finite = false;
            }
            if (!std::isfinite(y_plus) || !std::isfinite(y_minus))
                continue;

            if (plus && !brk.yValueInGap(yPlusVal))
                drawBreakAwareLine(QPointF(xi - halfCap, y_plus), QPointF(xi + halfCap, y_plus));
            if (minus && y_minus_is_finite && !brk.yValueInGap(yMinusVal))
                drawBreakAwareLine(QPointF(xi - halfCap, y_minus), QPointF(xi + halfCap, y_minus));

            if (through) {
                if (plus && minus)
                    drawBreakAwareLine(QPointF(xi, y_minus), QPointF(xi, y_plus));
                else if (plus)
                    drawBreakAwareLine(QPointF(xi, yi), QPointF(xi, y_plus));
                else if (minus)
                    drawBreakAwareLine(QPointF(xi, y_minus), QPointF(xi, yi));
            } else if (y_plus <= y_minus) {
                if (plus && y_plus < yi - halfSym)
                    drawBreakAwareLine(QPointF(xi, yi - halfSym), QPointF(xi, y_plus));
                if (minus && y_minus > yi + halfSym)
                    drawBreakAwareLine(QPointF(xi, yi + halfSym), QPointF(xi, y_minus));
            } else {
                if (plus && y_plus > yi + halfSym)
                    drawBreakAwareLine(QPointF(xi, yi + halfSym), QPointF(xi, y_plus));
                if (minus && y_minus < yi - halfSym)
                    drawBreakAwareLine(QPointF(xi, yi - halfSym), QPointF(xi, y_minus));
            }
        } else if (type == Horizontal) {
            const double xPlusVal = vx + err[i];
            const double xMinusVal = vx - err[i];
            double x_plus = xMap.xTransform(xPlusVal);
            double x_minus = xMap.xTransform(xMinusVal);
            bool x_minus_is_finite = std::isfinite(x_minus);

            if (xMap.transformation()
                && xMap.transformation()->type() == QwtScaleTransformation::Log10
                && err[i] >= vx) {
                x_minus = xMap.xTransform(qMin(xMap.s1(), xMap.s2()));
                x_minus_is_finite = false;
            }
            if (!std::isfinite(x_plus) || !std::isfinite(x_minus))
                continue;

            if (plus && !brk.xValueInGap(xPlusVal))
                drawBreakAwareLine(QPointF(x_plus, yi - halfCap), QPointF(x_plus, yi + halfCap));
            if (minus && x_minus_is_finite && !brk.xValueInGap(xMinusVal))
                drawBreakAwareLine(QPointF(x_minus, yi - halfCap), QPointF(x_minus, yi + halfCap));

            if (through) {
                if (plus && minus)
                    drawBreakAwareLine(QPointF(x_minus, yi), QPointF(x_plus, yi));
                else if (plus)
                    drawBreakAwareLine(QPointF(xi, yi), QPointF(x_plus, yi));
                else if (minus)
                    drawBreakAwareLine(QPointF(x_minus, yi), QPointF(xi, yi));
            } else if (x_plus >= x_minus) {
                if (plus && x_plus > xi + halfSym)
                    drawBreakAwareLine(QPointF(xi + halfSym, yi), QPointF(x_plus, yi));
                if (minus && x_minus < xi - halfSym)
                    drawBreakAwareLine(QPointF(xi - halfSym, yi), QPointF(x_minus, yi));
            } else {
                if (plus && x_plus < xi - halfSym)
                    drawBreakAwareLine(QPointF(xi - halfSym, yi), QPointF(x_plus, yi));
                if (minus && x_minus > xi + halfSym)
                    drawBreakAwareLine(QPointF(xi + halfSym, yi), QPointF(x_minus, yi));
            }
        }
    }
}

double QwtErrorPlotCurve::errorValue(int i) const
{
    if (i >= 0 && i < dataSize() && i < static_cast<int>(err.size()))
        return err[i];
    else
        return 0.0;
}

bool QwtErrorPlotCurve::xErrors()
{
    bool x = false;
    if (type == Horizontal)
        x = true;

    return x;
}

void QwtErrorPlotCurve::setXErrors(bool yes)
{
    if (yes)
        type = Horizontal;
    else
        type = Vertical;
}

void QwtErrorPlotCurve::setWidth(int w)
{
    QPen p = pen();
    p.setCosmetic(false);
    p.setWidthF(double(w));
    setPen(p);
}

void QwtErrorPlotCurve::setWidthF(double w)
{
    QPen p = pen();
    p.setCosmetic(false);
    p.setWidthF(qMax(0.1, w));
    setPen(p);
}

void QwtErrorPlotCurve::setColor(const QColor &c)
{
    QPen p = pen();
    p.setColor(c);
    setPen(p);
}

QwtDoubleRect QwtErrorPlotCurve::boundingRect() const
{
    // Points whose error cell is empty carry a NaN error (they stay aligned with the master
    // curve's points); they contribute only their own position.
    const int size = qMin(dataSize(), int(err.size()));
    bool any = false;
    double x0 = 0.0, x1 = 0.0, y0 = 0.0, y1 = 0.0;
    auto take = [&](double vx, double vy) {
        if (!std::isfinite(vx) || !std::isfinite(vy))
            return;
        if (!any) {
            x0 = x1 = vx;
            y0 = y1 = vy;
            any = true;
            return;
        }
        x0 = qMin(x0, vx);
        x1 = qMax(x1, vx);
        y0 = qMin(y0, vy);
        y1 = qMax(y1, vy);
    };
    Column *mXCol = nullptr;
    Column *mYCol = nullptr;
    const bool mHasMasks = d_master_curve && d_master_curve->hasAnyMaskedPoints();
    if (mHasMasks)
        d_master_curve->resolveColumns(mXCol, mYCol);
    Column *ebXCol = nullptr;
    Column *ebYCol = nullptr;
    const bool ebHasMasks = hasAnyMaskedPoints();
    if (ebHasMasks)
        resolveColumns(ebXCol, ebYCol);
    for (int i = 0; i < size; i++) {
        if (mHasMasks && d_master_curve->isPointMaskedFast(i, mXCol, mYCol))
            continue;
        const double vx = x(i);
        const double vy = y(i);
        take(vx, vy);
        if (ebHasMasks && isPointMaskedFast(i, ebXCol, ebYCol))
            continue;
        const double e = err[i];
        if (!std::isfinite(e))
            continue;
        if (type == Vertical) {
            take(vx, vy - e);
            take(vx, vy + e);
        } else {
            take(vx - e, vy);
            take(vx + e, vy);
        }
    }
    if (!any)
        return QwtDoubleRect(1.0, 1.0, -2.0, -2.0); // invalid
    return QwtDoubleRect(QPointF(x0, y0), QPointF(x1, y1));
}

void QwtErrorPlotCurve::setMasterCurve(DataCurve *c)
{
    if (!c || d_master_curve == c)
        return;

    d_master_curve = c;
    setAxis(c->xAxis(), c->yAxis());
    d_start_row = c->startRow();
    d_end_row = c->endRow();
    c->addErrorBars(this);

    loadData();
}

bool QwtErrorPlotCurve::loadData()
{
    if (!d_master_curve)
        return false;
    Table *mt = d_master_curve->table();
    if (!mt || !d_table)
        return false;
    Column *x = mt->column(d_master_curve->xColumnName());
    Column *y = mt->column(d_master_curve->title().text());

    Column *errCol = d_table->column(title().text());

    if (!x || !y || !errCol) {
        remove();
        return false;
    }

    // One error value per point of the master curve, taken from the table row that point came
    // from: the master drops rows with an invalid X or Y, so reading the error column by
    // position would shift the errors. The bar positions are the master's plotted points, i.e.
    // with its stack offset / 0-1 normalisation already applied; the error length only follows
    // the normalisation's scale factor (along the master's Y data).
    const int n = d_master_curve->dataSize();
    double normMin = 0.0;
    double normSpan = 0.0;
    double errScale = 1.0;
    if (type == Vertical && d_master_curve->stackNormalizeRange(&normMin, &normSpan))
        errScale = (normSpan > 1e-300) ? (1.0 / normSpan) : 0.0;

    const QwtBarCurve *masterBar = dynamic_cast<const QwtBarCurve *>(d_master_curve);
    const bool isStackedBar = masterBar && masterBar->isStacked()
            && masterBar->stackMode() != QwtBarCurve::StackPrecomputed;
    const bool isVertBar = masterBar && (masterBar->orientation() == QwtBarCurve::Vertical);
    const bool isPct100 = masterBar && (masterBar->stackMode() == QwtBarCurve::StackPercent100);

    QVector<double> xs(n), ys(n);
    QwtArray<double> es(n);
    QwtArray<double> rawEs(n);
    QVector<int> rows(n);
    for (int i = 0; i < n; ++i) {
        double px = d_master_curve->x(i);
        double py = d_master_curve->y(i);
        double barScale = 1.0;
        bool hasStackedRange = false;
        if (isStackedBar) {
            double baseVal = 0.0, topVal = 0.0;
            if (masterBar->stackedValueRange(i, baseVal, topVal, &barScale)) {
                hasStackedRange = true;
                if (isVertBar)
                    py = topVal;
                else
                    px = topVal;
            }
        }
        xs[i] = px;
        ys[i] = py;
        const int row = d_master_curve->tableRow(i);
        rows[i] = row;
        double e = std::numeric_limits<double>::quiet_NaN();
        if (row >= 0 && row < errCol->rowCount() && !errCol->isInvalid(row)
            && !errCol->isMasked(row)) {
            switch (errCol->columnMode()) {
            case SciDAVis::ColumnMode::Text:
                e = numberInText(errCol->textAt(row));
                break;
            case SciDAVis::ColumnMode::DateTime:
                e = errCol->dateTimeAt(row).toMSecsSinceEpoch() / 86400000. + 2440587.5;
                break;
            default:
                e = errCol->valueAt(row);
                break;
            }
        }
        if (std::isfinite(e)) {
            e *= errScale;
            rawEs[i] = e;
            if (isPct100
                && ((isVertBar && type == Vertical) || (!isVertBar && type == Horizontal))) {
                e = (hasStackedRange && barScale == 0.0 && e != 0.0)
                        ? scalePercent100Error(masterBar, i, e)
                        : (e * barScale);
            }
        } else {
            e = std::numeric_limits<double>::quiet_NaN();
            rawEs[i] = e;
        }
        es[i] = e;
    }

    // Only missing columns remove the error bars (above). A master curve without points, or
    // points whose error cells are all empty, keeps the error curve with NaN errors: reloading
    // the master (row range, stack offset, column edit) must not delete the bars for good, and
    // they show again as soon as the master's points have error values.
    setData(xs.data(), ys.data(), n);
    setErrors(es);
    d_raw_err = rawEs;
    setRowMapping(rows, d_master_curve->gapBeforeIndices());

    return true;
}

bool QwtErrorPlotCurve::syncStackedTops()
{
    const QwtBarCurve *bar = dynamic_cast<const QwtBarCurve *>(d_master_curve);
    if (!bar || !bar->isStacked() || bar->stackMode() == QwtBarCurve::StackPrecomputed)
        return false;
    const int n = dataSize();
    if (n <= 0 || n != bar->dataSize() || int(err.size()) != n || int(d_raw_err.size()) != n)
        return false;

    const bool isVert = (bar->orientation() == QwtBarCurve::Vertical);
    const bool scaleErr = (bar->stackMode() == QwtBarCurve::StackPercent100)
            && ((isVert && type == Vertical) || (!isVert && type == Horizontal));
    auto differs = [](double a, double b) {
        if (std::isnan(a) || std::isnan(b))
            return std::isnan(a) != std::isnan(b);
        return std::fabs(a - b) > 1e-12 * qMax(std::fabs(a), std::fabs(b));
    };

    // Same values as loadData() computes, but the error comes from d_raw_err instead of the
    // table, so a replot never reads the worksheet.
    QVector<double> xs(n), ys(n);
    QwtArray<double> es(n);
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        double px = bar->x(i);
        double py = bar->y(i);
        double barScale = 1.0;
        double baseVal = 0.0, topVal = 0.0;
        const bool hasStackedRange = bar->stackedValueRange(i, baseVal, topVal, &barScale);
        if (hasStackedRange) {
            if (isVert)
                py = topVal;
            else
                px = topVal;
        }
        double e = d_raw_err[i];
        if (std::isfinite(e) && scaleErr) {
            e = (hasStackedRange && barScale == 0.0 && e != 0.0)
                    ? scalePercent100Error(bar, i, e)
                    : (e * barScale);
        }
        xs[i] = px;
        ys[i] = py;
        es[i] = e;
        if (!changed && (differs(px, x(i)) || differs(py, y(i)) || differs(e, err[i])))
            changed = true;
    }
    if (!changed)
        return false;
    setData(xs.data(), ys.data(), n);
    setErrors(es);
    return true;
}

QString QwtErrorPlotCurve::plotAssociation()
{
    if (!d_master_curve)
        return QString();

    QString base = d_master_curve->xColumnName() + "(X)," + d_master_curve->title().text() + "(Y),"
            + title().text();
    if (type == Horizontal)
        return base + "(xErr)";
    else
        return base + "(yErr)";
}

bool QwtErrorPlotCurve::updateData(Table *t, const QString &colName)
{
    if (d_table != t || colName != title().text())
        return false;

    loadData();
    return true;
}

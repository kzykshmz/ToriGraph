/***************************************************************************
    File                 : Legend.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Legend marker (extension to QwtPlotMarker)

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
#include "Legend.h"
#include "QwtPieCurve.h"
#include "QwtErrorPlotCurve.h"
#include "ScaleDraw.h"
#include "VectorCurve.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPolygon>
#include <QtMath>
#include <QMessageBox>
#include <cmath>
#include <limits>

#include <qwt_plot.h>
#include <qwt_scale_widget.h>
#include <qwt_painter.h>
#include <qwt_plot_layout.h>
#include <qwt_plot_canvas.h>
#include <qwt_layout_metrics.h>
#include <qwt_symbol.h>

namespace {
static int extractLegendCurveIndex(const QString &line)
{
    if (line.contains("\\c{")) {
        const int pos = line.indexOf("\\c{");
        const int pos2 = line.indexOf('}', pos + 3);
        if (pos >= 0 && pos2 > pos + 3) {
            bool ok = false;
            const int k = line.mid(pos + 3, pos2 - (pos + 3)).toInt(&ok);
            if (ok && k >= 1)
                return k - 1;
        }
    } else if (line.contains("\\l(")) {
        const int pos = line.indexOf("\\l(");
        const int pos2 = line.indexOf(')', pos + 3);
        if (pos >= 0 && pos2 > pos + 3) {
            bool ok = false;
            const int k = line.mid(pos + 3, pos2 - (pos + 3)).toInt(&ok);
            if (ok && k >= 1)
                return k - 1;
        }
    }
    return -1;
}

static QStringList splitRawLegendLines(const QString &rawText)
{
    QString norm = rawText;
    norm.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    norm.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    while (norm.endsWith(QLatin1Char('\n')) && norm.size() > 1)
        norm.chop(1);
    if (norm == QLatin1String("\n"))
        return QStringList{ QString() };
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    return norm.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
#else
    return norm.split(QLatin1Char('\n'), QString::KeepEmptyParts);
#endif
}

static QStringList filterVisibleLegendLines(Plot *plot, const QString &rawText,
                                            QVector<int> *outRawIndices = nullptr)
{
    if (outRawIndices)
        outRawIndices->clear();

    const QString trimmed = rawText.trimmed();
    if (trimmed.isEmpty()) {
        if (outRawIndices)
            outRawIndices->append(0);
        return QStringList{ QString() };
    }

    Graph *g = plot ? qobject_cast<Graph *>(plot->parent()) : nullptr;
    const QStringList allLines = splitRawLegendLines(rawText);
    QStringList visible;
    visible.reserve(allLines.size());
    for (int i = 0; i < allLines.size(); ++i) {
        const QString &line = allLines[i];
        const int cv = extractLegendCurveIndex(line);
        if (cv >= 0 && g && cv < g->curves()) {
            QwtPlotItem *it = g->plotItem(cv);
            if (it && !it->isVisible())
                continue;
        }
        visible.append(line);
        if (outRawIndices)
            outRawIndices->append(i);
    }
    return visible;
}

static bool isCompactLegendFont(const QFont &fnt)
{
    const double pt = fnt.pointSizeF();
    if (pt > 0.0)
        return pt <= 9.5;
    return QFontMetricsF(fnt).height() <= 16.0;
}

static int effectiveSampleGap(const QwtText *txt, int defaultHspace)
{
    if (txt && isCompactLegendFont(txt->font()))
        return qMin(defaultHspace, 5);
    return defaultHspace;
}

static bool isNonScreenMetricsMap(const QwtMetricsMap &map)
{
    return !map.isIdentity() || map.screenToLayoutX(1000) != 1000
            || map.screenToLayoutY(1000) != 1000;
}

static double legendScreenZoomScale(const Plot *plot)
{
    if (isNonScreenMetricsMap(QwtPainter::metricsMap()) || !plot)
        return 1.0;
    const double s = plot->displayFontScale();
    if (!std::isfinite(s) || std::abs(s - 1.0) <= 1e-4)
        return 1.0;
    return qBound(0.25, s, 4.0);
}

static int scaledMinScatterSampleLen(bool compact, double zScale)
{
    const int base = compact ? 11 : 14;
    return (zScale != 1.0) ? qMax(4, qRound(double(base) * zScale)) : base;
}

static int scaledSampleGap(const QwtText *txt, int defaultHspace, double zScale)
{
    const int base = effectiveSampleGap(txt, defaultHspace);
    return (zScale != 1.0) ? qMax(2, qRound(double(base) * zScale)) : base;
}

//! A fixed layout distance (margins, shadow) enlarged by the screen page zoom. In print/export
//! the metrics map already converts layout units to device units, so no extra factor is applied.
static int scaledLegendPx(int base, double zScale)
{
    return (zScale != 1.0) ? qMax(1, qRound(double(base) * zScale)) : base;
}

static int scaledLegendLayoutX(int base, double zScale, const QwtMetricsMap &map)
{
    return isNonScreenMetricsMap(map) ? qMax(1, map.screenToLayoutX(base))
                                      : scaledLegendPx(base, zScale);
}

static int scaledLegendLayoutY(int base, double zScale, const QwtMetricsMap &map)
{
    return isNonScreenMetricsMap(map) ? qMax(1, map.screenToLayoutY(base))
                                      : scaledLegendPx(base, zScale);
}

static double legendDevicePenScale(double zScale, const QwtMetricsMap &map)
{
    if (isNonScreenMetricsMap(map)) {
        const double mmScale =
                (double(qMax(1, map.screenToLayoutX(1000))) / 1000.0)
                * (double(qMax(1, map.layoutToDeviceX(1000))) / 1000.0);
        return qMax(Plot::printDeviceScale(), mmScale);
    }
    return Plot::printDeviceScale() * zScale;
}

static void computeLegendSampleGeometry(bool scatterOnly, const QwtText *text, int hspace,
                                        int symbolLineLength, double zScale,
                                        const QwtMetricsMap &map, int &outSampleLen,
                                        int &outSampleOffset)
{
    const bool compact = text && isCompactLegendFont(text->font());
    const int minScatterLen = isNonScreenMetricsMap(map)
            ? qMax(1, map.screenToLayoutX(scaledMinScatterSampleLen(compact, 1.0)))
            : scaledMinScatterSampleLen(compact, zScale);
    const int sampleGap = isNonScreenMetricsMap(map)
            ? qMax(1, map.screenToLayoutX(scaledSampleGap(text, hspace, 1.0)))
            : scaledSampleGap(text, hspace, zScale);
    outSampleLen = scatterOnly ? qMax(symbolLineLength, minScatterLen) : symbolLineLength;
    outSampleOffset = outSampleLen + sampleGap;
}

static int legendTextRightPad(int layoutTextWidth, double zScale, const QwtMetricsMap &map)
{
    const bool nonScreen = isNonScreenMetricsMap(map);
    const int screenW = nonScreen ? map.layoutToScreenX(layoutTextWidth) : layoutTextWidth;
    const int minPad = nonScreen ? 6 : scaledLegendPx(6, zScale);
    const int baseOff = nonScreen ? 4 : scaledLegendPx(4, zScale);
    const int padScreen = qMax(minPad, qRound(0.03 * screenW) + baseOff);
    return nonScreen ? map.screenToLayoutX(padScreen) : padScreen;
}

//! Temporarily makes the QwtPainter metrics map the identity (screen) map, so geometry queries
//! made outside painting (selection frame, hit tests) never pick up a print/export scaling.
struct ScopedScreenMetricsMap {
    QwtMetricsMap prev;
    ScopedScreenMetricsMap() : prev(QwtPainter::metricsMap())
    {
        QwtPainter::setMetricsMap(QwtMetricsMap());
    }
    ~ScopedScreenMetricsMap() { QwtPainter::setMetricsMap(prev); }
    ScopedScreenMetricsMap(const ScopedScreenMetricsMap &) = delete;
    ScopedScreenMetricsMap &operator=(const ScopedScreenMetricsMap &) = delete;
};
} // namespace

Legend::Legend(Plot *plot) : d_plot(plot), d_frame(0), d_angle(0), d_num_columns(1)
{
    d_text = new QwtText(QString(), QwtText::RichText);
    QFont legFnt("Arial", 12, QFont::Normal, false);
    legFnt.setHintingPreference(QFont::PreferNoHinting);
    d_text->setFont(legFnt);
    d_text->setRenderFlags(Qt::AlignTop | Qt::AlignLeft);
    d_text->setBackgroundBrush(QBrush(Qt::NoBrush));
    d_text->setColor(Qt::black);
    d_text->setBackgroundPen(QPen(Qt::NoPen));
    d_text->setPaintAttribute(QwtText::PaintBackground);

    hspace = 10;
    left_margin = 9;
    top_margin = 6;
    d_shadow_size_x = 5;
    d_shadow_size_y = 5;
}

namespace {
int safeLegendTransform(const QwtScaleMap &map, double val, int fallback)
{
    if (!std::isfinite(val))
        return fallback;
    const double t = map.xTransform(val);
    if (!std::isfinite(t))
        return fallback;
    constexpr double kLimit = 1e7;
    if (t > kLimit)
        return int(kLimit);
    if (t < -kLimit)
        return -int(kLimit);
    return qRound(t);
}
} // namespace

QwtText Legend::cellLabelText(const QwtScaleMap &xMap, const QwtScaleMap &yMap) const
{
    auto makeText = [this](QString s, const QFont &f) {
        if (Qt::mightBeRichText(s))
            s.replace(QLatin1Char('\n'), QLatin1String("<br>"));
        QwtText t(s);
        t.setFont(f);
        t.setColor(d_text->color());
        t.setRenderFlags(Qt::AlignCenter);
        return t;
    };
    // The displayed font, shrunk until the text fits the cell. Every label is measured at least
    // as large as "-0.00" over "**", so that all the cells of a matrix get the same size.
    QFont f = displayFont();
    const QSize need = makeText(d_text->text(), f).textSize().expandedTo(
            makeText(QStringLiteral("-0.00\n**"), f).textSize());
    const QwtMetricsMap map = QwtPainter::metricsMap();
    const double x = xValue(), y = yValue();
    const double cellW =
            map.deviceToLayoutX(qRound(std::fabs(xMap.xTransform(x + 0.5) - xMap.xTransform(x - 0.5))));
    const double cellH =
            map.deviceToLayoutY(qRound(std::fabs(yMap.xTransform(y + 0.5) - yMap.xTransform(y - 0.5))));
    const double fit = qMin(0.86 * cellW / qMax(1, need.width()), 0.92 * cellH / qMax(1, need.height()));
    if (std::isfinite(fit) && fit < 1.0) {
        if (f.pointSizeF() > 0.0)
            f.setPointSizeF(qMax(0.5, f.pointSizeF() * fit));
        else
            f.setPixelSize(qMax(1, int(f.pixelSize() * fit)));
    }
    return makeText(d_text->text(), f);
}

QFont Legend::cellLabelFont() const
{
    QFont f = cellLabelText(d_plot->canvasMap(xAxis()), d_plot->canvasMap(yAxis())).font();
    if (f.pointSizeF() > 0.0)
        f.setPointSizeF(f.pointSizeF() / qMax(0.01, d_plot->displayFontScale()));
    return f;
}

Legend::DrawGeometry Legend::drawGeometry(const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                                          const QRect &canvasRect) const
{
    // Uses the current QwtPainter metrics map: draw() installs the painter's device map, rect()
    // and itemIndexAt() install the identity (screen) map. Every caller thus gets the very same
    // origin, clamp and size the paint code uses.
    DrawGeometry geo;
    const QwtMetricsMap map = QwtPainter::metricsMap();

    const int x = safeLegendTransform(xMap, xValue(), d_pos.x());
    const int y = safeLegendTransform(yMap, yValue(), d_pos.y());
    if (isCellLabel() && d_text && !d_text->text().trimmed().isEmpty()) {
        const QSize size = cellLabelText(xMap, yMap).textSize();
        const QPoint centre = map.deviceToLayout(QPoint(x, y));
        geo.layoutRect = QRect(centre - QPoint(size.width() / 2, size.height() / 2), size);
        geo.textRect = geo.layoutRect;
        geo.valid = !size.isEmpty() && canvasRect.contains(QPoint(x, y));
        return geo;
    }
    if (isAnchored()) {
        geo.symbolLineLength = symbolsMaxLineLength();
        int width = 0, height = 0;
        itemsHeight(0, geo.symbolLineLength, width, height);
        const QRect canvas(map.deviceToLayout(canvasRect.topLeft()),
                           map.deviceToLayout(canvasRect.bottomRight()));
        const QPoint topLeft =
                anchoredTopLeft(map.deviceToLayout(QPoint(x, y)), canvas, height);
        geo.heights = itemsHeight(topLeft.y(), geo.symbolLineLength, width, height);
        geo.layoutRect = QRect(topLeft, QSize(width, height));
        geo.textRect = geo.layoutRect; // what draw() uses
        // A label is shown together with its object.
        const QRect shown = canvasRect.adjusted(-2, -2, 2, 2);
        geo.valid = width > 0 && height > 0 && y >= shown.top() && y <= shown.bottom()
                && (d_anchor.kind == ObjectAnchor::HorizontalLine
                    || (x >= shown.left() && x <= shown.right()));
        return geo;
    }
    geo.symbolLineLength = symbolsMaxLineLength();

    int width = 0, height = 0;
    geo.heights = itemsHeight(map.deviceToLayoutY(y), geo.symbolLineLength, width, height);
    geo.layoutRect =
            QRect(map.deviceToLayout(QPoint(x, y)), QSize(qMax(0, width), qMax(0, height)));
    geo.textRect = geo.layoutRect;
    if (width <= 0 || height <= 0)
        return geo;

    const bool rotated = d_angle % 360 != 0;
    const QSize textSize(width, height);
    if (rotated) {
        const QRectF box = rotation(QPointF()).mapRect(QRectF(QPointF(), QSizeF(textSize)));
        width = qCeil(box.width() - 1e-6);
        height = qCeil(box.height() - 1e-6);
    }

    geo.intentionallyOutside = canvasRect.isValid()
            && (x >= canvasRect.right() - 2 || y >= canvasRect.bottom() - 2
                || x < canvasRect.left() - 2 || y < canvasRect.top() - 2);

    int devX = x;
    int devY = y;
    if (!geo.intentionallyOutside && canvasRect.isValid()) {
        const double zScale = legendScreenZoomScale(d_plot);
        Graph *g = d_plot ? qobject_cast<Graph *>(d_plot->parent()) : nullptr;
        auto checkSdInward = [&](int axisId) -> bool {
            if (!d_plot || !d_plot->axisEnabled(axisId))
                return false;
            const ScaleDraw *sd = dynamic_cast<const ScaleDraw *>(d_plot->axisScaleDraw(axisId));
            if (!sd)
                return false;
            return sd->majorTicksStyle() == ScaleDraw::In
                    || sd->majorTicksStyle() == ScaleDraw::Both
                    || sd->minorTicksStyle() == ScaleDraw::In
                    || sd->minorTicksStyle() == ScaleDraw::Both;
        };
        auto sideHasInwardTicks = [&](int ax, int mirrorAx) -> bool {
            if (g && g->hasColorScaleOnAxis(ax))
                return g->axesBackbones() && checkSdInward(mirrorAx);
            return checkSdInward(ax);
        };

        const int majLen = d_plot ? qMax(0, d_plot->majorTickLength()) : 8;
        const int shadowPadR = (d_frame == Shadow) ? qMax(0, d_shadow_size_x) : 0;
        const int shadowPadB = (d_frame == Shadow) ? qMax(0, d_shadow_size_y) : 0;
        const int reqInL =
                (d_frame == None) ? qMax(2, majLen + 2 - left_margin) : qMax(2, majLen + 3);
        const int reqInR = (d_frame == None && d_num_columns <= 1)
                ? qMax(2, majLen + 2)
                : ((d_frame == None) ? qMax(2, majLen + 2 - (left_margin + 4))
                                     : qMax(2, majLen + 3) + shadowPadR);
        const int reqInT =
                (d_frame == None) ? qMax(2, majLen + 2 - top_margin) : qMax(2, majLen + 3);
        const int reqInB = (d_frame == None)
                ? qMax(2, majLen + 2 - top_margin)
                : qMax(2, majLen + 3) + shadowPadB;
        const int layInL = scaledLegendLayoutX(reqInL, zScale, map);
        const int layInR = scaledLegendLayoutX(reqInR, zScale, map);
        const int layInT = scaledLegendLayoutY(reqInT, zScale, map);
        const int layInB = scaledLegendLayoutY(reqInB, zScale, map);
        const int layPlainX = scaledLegendLayoutX(2, zScale, map);
        const int layPlainY = scaledLegendLayoutY(2, zScale, map);

        const int layClearL =
                sideHasInwardTicks(QwtPlot::yLeft, QwtPlot::yRight) ? layInL : layPlainX;
        const int layClearR =
                sideHasInwardTicks(QwtPlot::yRight, QwtPlot::yLeft) ? layInR : layPlainX;
        const int layClearT =
                sideHasInwardTicks(QwtPlot::xTop, QwtPlot::xBottom) ? layInT : layPlainY;
        const int layClearB =
                sideHasInwardTicks(QwtPlot::xBottom, QwtPlot::xTop) ? layInB : layPlainY;

        int clampWidth = width;
        if (d_frame == None && d_num_columns <= 1 && !rotated) {
            const int trailLayout = scaledLegendLayoutX(left_margin + 8, zScale, map);
            const int minClampW = qMax(1, scaledLegendLayoutX(16, zScale, map));
            clampWidth = qMax(minClampW, width - trailLayout);
        }

        const QPoint devZero = map.layoutToDevice(QPoint(0, 0));
        const QPoint devSize = map.layoutToDevice(QPoint(clampWidth, height)) - devZero;
        const QPoint devClearLT = map.layoutToDevice(QPoint(layClearL, layClearT)) - devZero;
        const QPoint devClearRB = map.layoutToDevice(QPoint(layClearR, layClearB)) - devZero;

        const int devW = qMax(1, devSize.x());
        const int devH = qMax(1, devSize.y());
        const int clearL = qMax(0, devClearLT.x());
        const int clearT = qMax(0, devClearLT.y());
        const int clearR = qMax(0, devClearRB.x());
        const int clearB = qMax(0, devClearRB.y());

        // Without room for both tick clearances the box covers ticks on both sides rather than run
        // past the right or bottom side of the frame. One that is larger than the frame starts
        // behind the ticks, so that its beginning can be read.
        const auto nearClear = [](int clear, int room) {
            return room >= 0 ? qMin(clear, room / 2) : clear;
        };
        const int minX = canvasRect.left() + nearClear(clearL, canvasRect.width() - 1 - devW);
        const int maxX = qMax(minX, canvasRect.right() - devW - clearR);
        const int minY = canvasRect.top() + nearClear(clearT, canvasRect.height() - 1 - devH);
        const int maxY = qMax(minY, canvasRect.bottom() - devH - clearB);

        devX = qBound(minX, x, maxX);
        devY = qBound(minY, y, maxY);
        if (devY != y && !rotated)
            geo.heights =
                    itemsHeight(map.deviceToLayoutY(devY), geo.symbolLineLength, width, height);
    }

    geo.layoutRect = QRect(map.deviceToLayout(QPoint(devX, devY)), QSize(width, height));
    geo.textRect = geo.layoutRect;
    if (rotated) {
        geo.textRect = QRect(geo.layoutRect.topLeft()
                                     + QPoint((width - textSize.width()) / 2,
                                              (height - textSize.height()) / 2),
                             textSize);
        int w = 0, h = 0;
        geo.heights = itemsHeight(geo.textRect.y(), geo.symbolLineLength, w, h);
    }
    geo.valid = width > 0 && height > 0;
    return geo;
}

QTransform Legend::rotation(const QPointF &centre) const
{
    QTransform t;
    t.translate(centre.x(), centre.y());
    t.rotate(-d_angle); // painter angles are clockwise
    t.translate(-centre.x(), -centre.y());
    return t;
}

QRect Legend::paintedRect(const QPainter *p, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                          const QRect &canvasRect) const
{
    if (!d_text)
        return QRect();
    const QwtMetricsMap saved = QwtPainter::metricsMap();
    QwtPainter::setMetricsMap(d_angle % 360 != 0 ? p->device() : plot(), p->device());
    const DrawGeometry geo = drawGeometry(xMap, yMap, canvasRect);
    const QRect r = QwtPainter::metricsMap().layoutToDevice(geo.layoutRect);
    QwtPainter::setMetricsMap(saved);
    return geo.valid ? r : QRect();
}

void Legend::draw(QPainter *p, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                  const QRect &canvasRect) const
{
    if (!d_text)
        return;
    const QString rawText = d_text->text();
    if (!rawText.trimmed().isEmpty() && filterVisibleLegendLines(d_plot, rawText).isEmpty())
        return;

    const QwtMetricsMap savedMetricsMap = QwtPainter::metricsMap();
    struct ScopedMetricsMapRestore {
        QwtMetricsMap prev;
        ~ScopedMetricsMapRestore() { QwtPainter::setMetricsMap(prev); }
    } metricsGuard{ savedMetricsMap };
    // The layout to device mapping of QwtPainter only knows painters that are moved, not turned:
    // turned text is laid out in device units.
    const bool rotated = d_angle % 360 != 0;
    QwtPainter::setMetricsMap(rotated ? p->device() : plot(), p->device());

    const DrawGeometry geo = drawGeometry(xMap, yMap, canvasRect);
    if (!geo.valid)
        return;

    p->save();
    if (rotated)
        p->setTransform(rotation(QRectF(geo.textRect).center()), true);
    if (isCellLabel()) {
        QwtPainter::fillRect(p, geo.textRect, d_text->backgroundBrush());
        cellLabelText(xMap, yMap).draw(p, geo.textRect);
        p->restore();
        return;
    }

    if (p->hasClipping() && geo.intentionallyOutside && !PlotCurve::isRedrawing())
        p->setClipping(false);

    drawFrame(p, d_frame, geo.textRect);
    drawSymbols(p, geo.textRect, geo.heights, geo.symbolLineLength);
    drawLegends(p, geo.textRect, geo.heights, geo.symbolLineLength);
    p->restore();
}

QRect Legend::screenCanvasRect() const
{
    if (!d_plot || !d_plot->canvas())
        return QRect();
    // The canvas is painted with this rectangle (QwtPlot::drawCanvas); the outside-canvas paint
    // path in Plot uses canvas()->rect(), which is the same since the canvas has no frame.
    return d_plot->canvas()->contentsRect();
}

void Legend::setText(const QString &s)
{
    d_text->setText(s);
}

void Legend::setFrameStyle(int style)
{
    if (d_frame == style)
        return;

    d_frame = style;
}

QColor Legend::backgroundColor() const
{
    // An empty brush reports opaque black, which is a colour the user can choose.
    const QBrush brush = d_text->backgroundBrush();
    return brush.style() == Qt::NoBrush ? QColor(255, 255, 255, 0) : brush.color();
}

void Legend::setBackgroundColor(const QColor &c)
{
    if (backgroundColor() == c)
        return;

    d_text->setBackgroundBrush(QBrush(c));
}

QRect Legend::rect() const
{
    if (!d_plot)
        return QRect();

    const QwtScaleMap &xMap = d_plot->canvasMap(xAxis());
    const QwtScaleMap &yMap = d_plot->canvasMap(yAxis());

    const int x = safeLegendTransform(xMap, xValue(), d_pos.x());
    const int y = safeLegendTransform(yMap, yValue(), d_pos.y());

    if (d_text && !d_text->text().trimmed().isEmpty()
        && filterVisibleLegendLines(d_plot, d_text->text()).isEmpty()) {
        return QRect(QPoint(x, y), QSize(0, 0));
    }

    ScopedScreenMetricsMap screenMetrics;
    const DrawGeometry geo = drawGeometry(xMap, yMap, screenCanvasRect());
    const QRect r = geo.layoutRect;
    return QRect(r.topLeft(), QSize(qMax(0, r.width() - 1), qMax(0, r.height() - 1)));
}

QwtDoubleRect Legend::boundingRect() const
{
    QRect bounding_rect = rect();
    const QwtScaleMap &x_map = d_plot->canvasMap(xAxis());
    const QwtScaleMap &y_map = d_plot->canvasMap(yAxis());

    double left = x_map.invTransform(bounding_rect.left());
    double right = x_map.invTransform(bounding_rect.right());
    double top = y_map.invTransform(bounding_rect.top());
    double bottom = y_map.invTransform(bounding_rect.bottom());

    return QwtDoubleRect(left, top, qAbs(right - left), qAbs(bottom - top));
}

void Legend::setTextColor(const QColor &c)
{
    if (c == d_text->color())
        return;

    d_text->setColor(c);
}

void Legend::setOrigin(const QPoint &topLeft)
{
    QPoint p = topLeft;
    if (isCellLabel()) { // its origin is the centre of the text
        const QRect r = rect();
        if (r.topLeft() == topLeft)
            return;
        p += QPoint((r.width() + 1) / 2, (r.height() + 1) / 2);
    }
    if (isAnchored()) {
        if (rect().topLeft() == topLeft)
            return;
        d_auto_callout = AutoCalloutMark::User;
    }
    d_pos = p;

    const QwtScaleMap &xMap = d_plot->canvasMap(xAxis());
    const QwtScaleMap &yMap = d_plot->canvasMap(yAxis());

    setXValue(xMap.invTransform(p.x()));
    setYValue(yMap.invTransform(p.y()));
}

void Legend::anchorToObject(double x, double y, ObjectAnchor::Kind kind, const QPoint &home)
{
    d_anchor = ObjectAnchor();
    d_anchor.kind = kind;
    d_anchor.home = d_anchor.side = home;
    moveObjectAnchor(x, y);
}

void Legend::moveObjectAnchor(double x, double y)
{
    setOriginCoord(x, y);
    d_auto_callout = AutoCalloutMark::Anchored;
}

void Legend::releaseFromObject()
{
    const QPoint topLeft = rect().topLeft();
    d_auto_callout = AutoCalloutMark::User;
    setOrigin(topLeft);
}

QPoint Legend::anchoredTopLeft(const QPoint &object, const QRect &canvas, int height) const
{
    const QwtMetricsMap map = QwtPainter::metricsMap();
    const double zScale = legendScreenZoomScale(d_plot);
    const auto px = [&](int v) { return scaledLegendLayoutX(v, zScale, map); };
    const auto py = [&](int v) { return scaledLegendLayoutY(v, zScale, map); };
    const int lm = px(left_margin), tm = py(top_margin);
    const QSize text(textOnlyWidth(), qMax(1, height - 2 * tm));
    const int dx = d_anchor.side.x(), dy = d_anchor.side.y();
    const int lines = qMax(1, d_text->text().trimmed().count(QLatin1Char('\n')) + 1);

    int left = object.x() - text.width() / 2;
    if (d_anchor.kind == ObjectAnchor::HorizontalLine) {
        const int clear = px(qMax(0, d_plot->majorTickLength()) + 6);
        left = dx > 0 ? canvas.right() - clear - text.width()
                      : (dx < 0 ? canvas.left() + clear : canvas.center().x() - text.width() / 2);
    } else if (dx != 0) {
        left = dx > 0 ? object.x() + px(5) : object.x() - px(5) - text.width();
    }
    // The line spacing leaves some room above and below the letters already.
    const int away = py(2) + d_anchor.lift * text.height() / lines;
    const auto topOn = [&](int side) {
        const int top = side > 0 ? object.y() + away
                                 : (side < 0 ? object.y() - away - text.height()
                                             : object.y() - text.height() / 2);
        return qMax(canvas.top() + py(2), qMin(top, canvas.bottom() - py(2) - text.height()));
    };
    const auto coversObject = [&](int top) {
        return object.y() > top && object.y() < top + text.height();
    };
    int top = topOn(dy);
    // The side was chosen for the page of that time. Where the frame now pushes the text back
    // onto its own line, the other side is the right one.
    if (dy != 0 && (d_anchor.kind == ObjectAnchor::HorizontalLine
                    || (d_anchor.kind == ObjectAnchor::Point && dx == 0))
        && coversObject(top) && !coversObject(topOn(-dy)))
        top = topOn(-dy);

    left = qMax(canvas.left() + px(3), qMin(left, canvas.right() - px(3) - text.width()));
    return QPoint(left - lm, top - tm);
}

void Legend::updateOrigin()
{
    if (!d_plot || isCellLabel() || isAnchored()) // these stay on their cell or object
        return;

    const QwtScaleMap &xMap = d_plot->canvasMap(xAxis());
    const QwtScaleMap &yMap = d_plot->canvasMap(yAxis());

    // Keep the cached pixel position d_pos even when the marker sits outside the axis scale
    // range (e.g. OutsideRight legend or margin annotation), so rescaling/zooming the axes does
    // not leave the old data coordinates mapped to a wildly shifted pixel position.
    const double xVal = xMap.invTransform(d_pos.x());
    const double yVal = yMap.invTransform(d_pos.y());
    if (std::isfinite(xVal))
        setXValue(xVal);
    if (std::isfinite(yVal))
        setYValue(yVal);
}

void Legend::refreshPixelOrigin(const QwtScaleMap *xMap, const QwtScaleMap *yMap)
{
    if (!d_plot)
        return;
    const QwtScaleMap &xm = xMap ? *xMap : d_plot->canvasMap(xAxis());
    const QwtScaleMap &ym = yMap ? *yMap : d_plot->canvasMap(yAxis());
    d_pos = QPoint(safeLegendTransform(xm, xValue(), d_pos.x()),
                   safeLegendTransform(ym, yValue(), d_pos.y()));
}

void Legend::setOriginCoord(double x, double y)
{
    if (isAnchored()) // a place of its own, no longer that of the object
        d_auto_callout = AutoCalloutMark::User;
    if (xValue() == x && yValue() == y)
        return;

    setXValue(x);
    setYValue(y);

    const QwtScaleMap &xMap = d_plot->canvasMap(xAxis());
    const QwtScaleMap &yMap = d_plot->canvasMap(yAxis());

    d_pos = QPoint(safeLegendTransform(xMap, x, d_pos.x()),
                   safeLegendTransform(yMap, y, d_pos.y()));
}

void Legend::setFont(const QFont &font)
{
    QFont resolved = font;
    if (resolved.family().trimmed().isEmpty())
        resolved.setFamily("Arial");
    resolved.setHintingPreference(QFont::PreferNoHinting);
    if (resolved == d_text->font()
        && resolved.hintingPreference() == d_text->font().hintingPreference())
        return;

    d_text->setFont(resolved);
}

QFont Legend::displayFont() const
{
    // d_text keeps the stored pt (saved and shown in dialogs); the page zoom only enlarges the
    // text when it is measured and drawn. Compact-style decisions keep using the stored size.
    const QFont stored = d_text ? d_text->font() : QFont(QStringLiteral("Arial"), 12);
    return d_plot ? d_plot->displayFont(stored) : stored;
}

void Legend::setNumColumns(int cols)
{
    const int clamped = qMax(1, cols);
    if (d_num_columns == clamped)
        return;
    d_num_columns = clamped;
}

int Legend::textOnlyWidth() const
{
    int width = 0;
    for (const QString &line : filterVisibleLegendLines(d_plot, d_text->text())) {
        QwtText aux(parse(line));
        aux.setFont(displayFont());
        width = qMax(width, aux.textSize().width());
    }
    return width;
}

QRect Legend::filledRect() const
{
    const QRect box = rect();
    if (box.isEmpty() || !d_text || isCellLabel() || d_frame != None
        || backgroundColor().alpha() > 0)
        return box;
    for (const QString &line : filterVisibleLegendLines(d_plot, d_text->text())) {
        if (d_num_columns > 1 || line.contains(QLatin1String("\\c{"))
            || line.contains(QLatin1String("\\p{")) || line.contains(QLatin1String("\\l(")))
            return box; // a legend
    }
    const int width = textOnlyWidth();
    const double zScale = legendScreenZoomScale(d_plot);
    const int lm = scaledLegendPx(left_margin, zScale);
    const int tm = scaledLegendPx(top_margin, zScale);
    if (d_angle % 360 == 0)
        return QRect(box.x() + lm, box.y() + tm, width, box.height() - 2 * tm) & box;
    ScopedScreenMetricsMap screenMetrics;
    const QRect text = drawGeometry(d_plot->canvasMap(xAxis()), d_plot->canvasMap(yAxis()),
                                    screenCanvasRect())
                               .textRect;
    const QRectF letters(text.x() + lm, text.y() + tm, width, text.height() - 2 * tm);
    return rotation(QRectF(text).center()).mapRect(letters).toAlignedRect() & box;
}

void Legend::computeCellsLayout(int baseX, int baseY, int symbolLineLength, QVector<int> &cellX,
                                QVector<int> &cellCenterY, int &totalWidth, int &totalHeight) const
{
    totalWidth = 0;
    totalHeight = 0;

    const QwtMetricsMap map = QwtPainter::metricsMap();
    const double zScale = legendScreenZoomScale(d_plot);
    const int lm = scaledLegendLayoutX(left_margin, zScale, map);
    const int tm = scaledLegendLayoutY(top_margin, zScale, map);
    const bool scatterOnly = isScatterOnly();
    int sampleLen = symbolLineLength;
    int sampleOffset = symbolLineLength;
    computeLegendSampleGeometry(scatterOnly, d_text, hspace, symbolLineLength, zScale, map,
                                sampleLen, sampleOffset);

    const QString rawText = d_text ? d_text->text() : QString();
    const QStringList titles = filterVisibleLegendLines(d_plot, rawText);
    const int n = titles.count();
    cellX.resize(n);
    cellCenterY.resize(n);
    if (n <= 0) {
        if (rawText.trimmed().isEmpty()) {
            totalWidth = 2 * lm;
            totalHeight = 2 * tm;
        }
        return;
    }

    const int cols = qBound(1, d_num_columns, n);
    const int rows = (n + cols - 1) / cols;
    QVector<int> colWidths(cols, 0);
    QVector<int> rowHeights(rows, 0);

    for (int i = 0; i < n; ++i) {
        const QString &str = titles[i];
        int itemW = 0;
        if (str.contains("\\c{") || str.contains("\\p{") || str.contains("\\l("))
            itemW = sampleOffset;

        QwtText aux(parse(str));
        aux.setFont(displayFont());
        const QSize size = aux.textSize();
        const int padW = legendTextRightPad(size.width(), zScale, map);
        itemW += size.width() + padW;
        const int itemH = size.height();
        const int row = i / cols;
        const int col = i % cols;
        if (itemW > colWidths[col])
            colWidths[col] = itemW;
        if (itemH > rowHeights[row])
            rowHeights[row] = itemH;
    }

    const int colGap = (cols > 1) ? (2 * lm + scaledLegendLayoutX(6, zScale, map)) : 0;
    QVector<int> colOffsetX(cols, baseX + lm);
    for (int c = 1; c < cols; ++c)
        colOffsetX[c] = colOffsetX[c - 1] + colWidths[c - 1] + colGap;

    QVector<int> rowOffsetY(rows, baseY + tm);
    for (int r = 1; r < rows; ++r)
        rowOffsetY[r] = rowOffsetY[r - 1] + rowHeights[r - 1];

    for (int i = 0; i < n; ++i) {
        const int row = i / cols;
        const int col = i % cols;
        cellX[i] = colOffsetX[col];
        cellCenterY[i] = rowOffsetY[row] + rowHeights[row] / 2;
    }

    int sumW = 0;
    for (int c = 0; c < cols; ++c)
        sumW += colWidths[c];
    int sumH = 0;
    for (int r = 0; r < rows; ++r)
        sumH += rowHeights[r];

    const int rightSafety = scaledLegendLayoutX(4, zScale, map);
    totalWidth = 2 * lm + sumW + (cols - 1) * colGap + rightSafety;
    totalHeight = 2 * tm + sumH;
}

int Legend::itemIndexAt(const QPoint &clickPos) const
{
    if (!d_plot || !d_text)
        return -1;

    QVector<int> rawIndices;
    const QStringList titles = filterVisibleLegendLines(d_plot, d_text->text(), &rawIndices);
    const int n = titles.count();
    if (n <= 0)
        return -1;

    ScopedScreenMetricsMap screenMetrics;
    const QwtScaleMap &xMap = d_plot->canvasMap(xAxis());
    const QwtScaleMap &yMap = d_plot->canvasMap(yAxis());
    const DrawGeometry geo = drawGeometry(xMap, yMap, screenCanvasRect());
    const QPoint canvasPos =
            rotation(QRectF(geo.textRect).center()).inverted().map(QPointF(clickPos)).toPoint();
    const int baseX = geo.textRect.x();
    const int baseY = geo.textRect.y();
    const double zScale = legendScreenZoomScale(d_plot);
    const int lm = scaledLegendPx(left_margin, zScale);
    const int tm = scaledLegendPx(top_margin, zScale);
    const int symbolLineLength = geo.symbolLineLength;
    const bool scatterOnly = isScatterOnly();
    const bool compact = d_text && isCompactLegendFont(d_text->font());
    const int sampleLen = scatterOnly
            ? qMax(symbolLineLength, scaledMinScatterSampleLen(compact, zScale))
            : symbolLineLength;
    const int sampleOffset = sampleLen + scaledSampleGap(d_text, hspace, zScale);

    const int cols = qBound(1, d_num_columns, n);
    const int rows = (n + cols - 1) / cols;
    QVector<int> colWidths(cols, 0);
    QVector<int> rowHeights(rows, 0);

    for (int i = 0; i < n; ++i) {
        const QString &str = titles[i];
        int itemW = 0;
        if (str.contains("\\c{") || str.contains("\\p{") || str.contains("\\l("))
            itemW = sampleOffset;
        QwtText aux(parse(str));
        aux.setFont(displayFont());
        const QSize size = aux.textSize();
        const int padW = legendTextRightPad(size.width(), zScale, QwtPainter::metricsMap());
        itemW += size.width() + padW;
        const int itemH = qMax(1, size.height());
        const int row = i / cols;
        const int col = i % cols;
        if (itemW > colWidths[col])
            colWidths[col] = itemW;
        if (itemH > rowHeights[row])
            rowHeights[row] = itemH;
    }

    const int colGap = (cols > 1) ? (2 * lm + scaledLegendPx(6, zScale)) : 0;
    QVector<int> colOffsetX(cols, baseX + lm);
    for (int c = 1; c < cols; ++c)
        colOffsetX[c] = colOffsetX[c - 1] + colWidths[c - 1] + colGap;

    QVector<int> rowOffsetY(rows, baseY + tm);
    for (int r = 1; r < rows; ++r)
        rowOffsetY[r] = rowOffsetY[r - 1] + rowHeights[r - 1];

    int sumW = 0;
    for (int c = 0; c < cols; ++c)
        sumW += colWidths[c];
    int sumH = 0;
    for (int r = 0; r < rows; ++r)
        sumH += rowHeights[r];

    const QRect fullRect = geo.textRect.isEmpty()
            ? QRect(baseX, baseY, 2 * lm + sumW + (cols - 1) * colGap, 2 * tm + sumH)
            : geo.textRect;
    if (!fullRect.adjusted(-4, -4, 4, 4).contains(canvasPos))
        return -1;

    int bestIdx = -1;
    qint64 bestDist2 = std::numeric_limits<qint64>::max();
    for (int i = 0; i < n; ++i) {
        const int row = i / cols;
        const int col = i % cols;
        const QRect cellRect(colOffsetX[col] - lm / 2, rowOffsetY[row], colWidths[col] + lm,
                             rowHeights[row]);
        if (cellRect.contains(canvasPos))
            return rawIndices[i];
        const int dx = (canvasPos.x() < cellRect.left()) ? (cellRect.left() - canvasPos.x())
                : (canvasPos.x() > cellRect.right())     ? (canvasPos.x() - cellRect.right())
                                                         : 0;
        const int dy = (canvasPos.y() < cellRect.top()) ? (cellRect.top() - canvasPos.y())
                : (canvasPos.y() > cellRect.bottom())   ? (canvasPos.y() - cellRect.bottom())
                                                        : 0;
        const qint64 d2 = qint64(dx) * dx + qint64(dy) * dy;
        if (d2 < bestDist2) {
            bestDist2 = d2;
            bestIdx = rawIndices[i];
        }
    }
    return bestIdx;
}

void Legend::drawFrame(QPainter *p, int type, const QRect &rect) const
{
    p->save();
    QPen framePen(Qt::black, 1, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
    const QwtMetricsMap map = QwtPainter::metricsMap();
    const double zScale = legendScreenZoomScale(d_plot);
    const double penScale = legendDevicePenScale(zScale, map);
    if (penScale != 1.0) {
        framePen.setCosmetic(false);
        framePen.setWidthF(penScale);
    } else {
        framePen.setWidthF(1.0);
    }
    p->setPen(framePen);
    if (type == None)
        QwtPainter::fillRect(p, rect, d_text->backgroundBrush());

    if (type == Line) {
        // drawing/filling in one go broken for PDF export:
        // pen "inherits" alpha value of background brush
        QwtPainter::fillRect(p, rect, d_text->backgroundBrush());
        QwtPainter::drawRect(p, rect);
    } else if (type == Shadow) {
        QwtPainter::fillRect(p, rect, d_text->backgroundBrush());
        QwtPainter::drawRect(p, rect);

        const int shX = scaledLegendLayoutX(d_shadow_size_x, zScale, map);
        const int shY = scaledLegendLayoutY(d_shadow_size_y, zScale, map);
        QRect shadow_right = QRect(rect.right(), rect.y() + shY, shX, rect.height() - 1);
        QRect shadow_bottom = QRect(rect.x() + shX, rect.bottom(), rect.width() - 1, shY);
        QwtPainter::fillRect(p, shadow_right, QBrush(Qt::black));
        QwtPainter::fillRect(p, shadow_bottom, QBrush(Qt::black));
    }
    p->restore();
}

void Legend::drawVector(QPainter *p, int x, int y, int l, int curveIndex) const
{
    Graph *g = (Graph *)d_plot->parent();
    if (!g)
        return;

    VectorCurve *v = (VectorCurve *)g->curve(curveIndex);
    if (!v)
        return;

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);

    const QwtMetricsMap map = QwtPainter::metricsMap();
    const QPoint p1 = map.layoutToDevice(QPoint(x, y), p);
    const QPoint p2 = map.layoutToDevice(QPoint(x + l, y), p);
    const double dx = double(p2.x() - p1.x());
    const double dy = double(p2.y() - p1.y());
    const double devLen = std::hypot(dx, dy);

    const double zScale = legendScreenZoomScale(d_plot);
    const double sc = legendDevicePenScale(zScale, map);
    const double baseW = (v->pen().widthF() > 0.0)
            ? v->pen().widthF()
            : ((v->width() > 0) ? double(v->width()) : 1.0);
    QPen pen(v->color(), baseW * sc, Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin);
    pen.setCosmetic(false);
    p->setPen(pen);

    const double headLen =
            qMin(double(qMax(5, v->headLength())) * sc, 0.45 * qMax(8.0 * sc, devLen));
    const double effAngle = qBound(14.0, double(v->headAngle()), 55.0);
    const double d = headLen * std::tan(3.14159265358979323846 * effAngle / 180.0);
    const double retract = v->filledArrowHead() ? (0.65 * headLen) : 0.0;
    const double ux = (devLen > 1e-6) ? (dx / devLen) : 1.0;
    const double uy = (devLen > 1e-6) ? (dy / devLen) : 0.0;
    p->drawLine(QPointF(p1), QPointF(double(p2.x()) - retract * ux, double(p2.y()) - retract * uy));

    p->translate(QPointF(p2));
    if (devLen > 1e-6 && std::abs(dy) > 1e-6)
        p->rotate(std::atan2(dy, dx) * (180.0 / 3.14159265358979323846));

    QPolygonF endArray(3);
    endArray[0] = QPointF(0.0, 0.0);
    endArray[1] = QPointF(-headLen, d);
    endArray[2] = QPointF(-headLen, -d);

    p->setBrush(v->filledArrowHead() ? QBrush(pen.color(), Qt::SolidPattern) : QBrush(Qt::NoBrush));
    p->drawPolygon(endArray);
    p->restore();
}

void Legend::drawSymbols(QPainter *p, const QRect &rect, QwtArray<long> height,
                         int symbolLineLength) const
{
    Graph *g = (Graph *)d_plot->parent();
    const bool scatterOnly = isScatterOnly();
    const QwtMetricsMap map = QwtPainter::metricsMap();
    const double zScale = legendScreenZoomScale(d_plot);
    const int lm = scaledLegendLayoutX(left_margin, zScale, map);

    int l = symbolLineLength;
    int unusedSampleOffset = symbolLineLength;
    computeLegendSampleGeometry(scatterOnly, d_text, hspace, symbolLineLength, zScale, map, l,
                                unusedSampleOffset);

    QVector<int> cellX;
    QVector<int> cellCenterY;
    int dummyW = 0, dummyH = 0;
    computeCellsLayout(rect.x(), rect.y(), symbolLineLength, cellX, cellCenterY, dummyW, dummyH);

    const QStringList titles = filterVisibleLegendLines(d_plot, d_text ? d_text->text() : QString());

    for (int i = 0; i < (int)titles.count(); i++) {
        const int w = (i < cellX.size()) ? cellX[i] : (rect.x() + lm);
        const int cy = (i < cellCenterY.size()) ? cellCenterY[i] : int(height[i]);
        if (titles[i].contains("\\c{") || titles[i].contains("\\l(")) {
            QString aux;
            if (titles[i].contains("\\c{")) { // SciDAVis symbol specification
                int pos = titles[i].indexOf("{", 0);
                int pos2 = titles[i].indexOf("}", pos);
                aux = titles[i].mid(pos + 1, pos2 - pos - 1);
            } else if (titles[i].contains("\\l(")) { // Origin project legend
                int pos = titles[i].indexOf("(", 0);
                int pos2 = titles[i].indexOf(")", pos);
                aux = titles[i].mid(pos + 1, pos2 - pos - 1);
            }

            int cv = aux.toInt() - 1;
            if (cv < 0)
                continue;

            if (g && (g->curveType(cv) == Graph ::VectXYXY || g->curveType(cv) == Graph ::VectXYAM))
                drawVector(p, w, cy, l, cv);
            else {
                const QwtPlotCurve *curve = g ? g->curve(cv) : nullptr;
                if (curve && curve->rtti() != QwtPlotItem::Rtti_PlotSpectrogram) {
                    QwtSymbol symb = curve->symbol();
                    const QBrush br = curve->brush();
                    QPen pen = curve->pen();

                    p->save();
                    if (curve->testRenderHint(QwtPlotItem::RenderAntialiased))
                        p->setRenderHint(QPainter::Antialiasing, true);

                    // E11: a curve with an error band shows the band colour behind its line.
                    if (DataCurve *dcBand =
                                dynamic_cast<DataCurve *>(const_cast<QwtPlotCurve *>(curve))) {
                        for (DataCurve *ec : dcBand->errorBarsList()) {
                            auto *er = dynamic_cast<QwtErrorPlotCurve *>(ec);
                            if (!er || !er->isBand() || !er->isVisible())
                                continue;
                            p->save();
                            p->setPen(Qt::NoPen);
                            p->setBrush(QBrush(er->bandFillColor()));
                            const int bandTop = scaledLegendLayoutY(5, zScale, map);
                            const int bandH = scaledLegendLayoutY(11, zScale, map);
                            QwtPainter::drawRect(p, QRect(w, cy - bandTop, l, bandH));
                            p->restore();
                            break;
                        }
                    }

                    if (curve->style() != 0) {
                        qreal pw = pen.widthF();
                        if (pw <= 0.0)
                            pw = qMax(1, pen.width());
                        pw *= legendDevicePenScale(zScale, map);
                        pen.setWidthF(pw);
                        if (pen.style() != Qt::NoPen && pen.isCosmetic())
                            pen.setCosmetic(false);
                        p->setPen(pen);
                        if (br.style() != Qt::NoBrush || g->curveType(cv) == Graph::Box) {
                            const int boxTop = scaledLegendLayoutY(4, zScale, map);
                            const int boxH = scaledLegendLayoutY(10, zScale, map);
                            QRect lr = QRect(w, cy - boxTop, l, boxH);
                            QBrush effBr = br;
                            if (effBr.style() == Qt::NoBrush && g->curveType(cv) == Graph::Box) {
                                QColor tint = pen.color();
                                tint.setAlpha(95);
                                effBr = QBrush(tint, Qt::SolidPattern);
                            }
                            p->setBrush(effBr);
                            QwtPainter::drawRect(p, lr);
                        } else {
                            const QPoint p1 = map.layoutToDevice(QPoint(w, cy), p);
                            const QPoint p2 = map.layoutToDevice(QPoint(w + l, cy), p);
                            p->drawLine(QPointF(p1), QPointF(p2));
                        }
                    }
                    if (symb.style() != QwtSymbol::NoSymbol) {
                        int symb_size = symb.size().width();
                        if (symb_size > 15)
                            symb_size = 15;
                        else if (symb_size < 3)
                            symb_size = 3;
                        QRect symRect;
                        symRect.setSize(QSize(scaledLegendLayoutX(symb_size, zScale, map),
                                              scaledLegendLayoutY(symb_size, zScale, map)));
                        symRect.moveCenter(QPoint(w + l / 2, cy));

                        p->setBrush(symb.brush());
                        QPen symPen = symb.pen();
                        if (symPen.style() != Qt::NoPen) {
                            qreal spw = symPen.widthF();
                            if (spw <= 0.0)
                                spw = qMax(1, symPen.width());
                            symPen.setCosmetic(false);
                            symPen.setWidthF(spw * legendDevicePenScale(zScale, map));
                        }
                        p->setPen(symPen);
                        symb.draw(p, symRect);
                    }
                    p->restore();
                }
            }
        } else if (titles[i].contains("\\p{")) {
            int pos = titles[i].indexOf("{", 0);
            int pos2 = titles[i].indexOf("}", pos);
            QString aux = titles[i].mid(pos + 1, pos2 - pos - 1);

            int id = aux.toInt();

            Graph *g = (Graph *)d_plot->parent();
            if (g && g->isPiePlot()) {
                QwtPieCurve *curve = dynamic_cast<QwtPieCurve *>(g->curve(0));
                if (!curve)
                    curve = dynamic_cast<QwtPieCurve *>(d_plot->curve(1));
                if (curve) {
                    const QBrush br = QBrush(curve->color(id - 1), curve->pattern());
                    const double swW = qMax(1.0, legendDevicePenScale(zScale, map));
                    QPen swPen(QColor(80, 80, 80), swW, Qt::SolidLine);
                    swPen.setCosmetic(false);

                    p->save();
                    p->setPen(swPen);
                    const int boxTop = scaledLegendLayoutY(4, zScale, map);
                    const int boxH = scaledLegendLayoutY(10, zScale, map);
                    QRect lr = QRect(w, cy - boxTop, l, boxH);
                    p->setBrush(br);
                    QwtPainter::drawRect(p, lr);
                    p->restore();
                }
            }
        }
    }
}

void Legend::drawLegends(QPainter *p, const QRect &rect, QwtArray<long> height,
                         int symbolLineLength) const
{
    const QwtMetricsMap map = QwtPainter::metricsMap();
    const double zScale = legendScreenZoomScale(d_plot);
    const int lm = scaledLegendLayoutX(left_margin, zScale, map);
    const bool scatterOnly = isScatterOnly();
    int sampleLen = symbolLineLength;
    int sampleOffset = symbolLineLength;
    computeLegendSampleGeometry(scatterOnly, d_text, hspace, symbolLineLength, zScale, map,
                                sampleLen, sampleOffset);

    QVector<int> cellX;
    QVector<int> cellCenterY;
    int dummyW = 0, dummyH = 0;
    computeCellsLayout(rect.x(), rect.y(), symbolLineLength, cellX, cellCenterY, dummyW, dummyH);

    const QStringList titles = filterVisibleLegendLines(d_plot, d_text ? d_text->text() : QString());

    for (int i = 0; i < (int)titles.count(); i++) {
        QString str = titles[i];
        int x = (i < cellX.size()) ? cellX[i] : (rect.x() + lm);
        const int cy = (i < cellCenterY.size()) ? cellCenterY[i] : int(height[i]);
        if (str.contains("\\c{") || str.contains("\\p{") || str.contains("\\l("))
            x += sampleOffset;

        QwtText aux(parse(str));
        aux.setFont(displayFont());
        aux.setColor(d_text->color());
        aux.setRenderFlags(Qt::AlignLeft | Qt::AlignVCenter);

        const QSize size = aux.textSize();
        const int padW = legendTextRightPad(size.width(), zScale, map);

        QRect tr = QRect(QPoint(x, cy - size.height() / 2), QSize(size.width() + padW, size.height()));
        aux.draw(p, tr);
    }
}

QwtArray<long> Legend::itemsHeight(int y, int symbolLineLength, int &width, int &height) const
{
    QVector<int> cellX;
    QVector<int> cellCenterY;
    computeCellsLayout(0, y, symbolLineLength, cellX, cellCenterY, width, height);

    QwtArray<long> heights(cellCenterY.size());
    for (int i = 0; i < cellCenterY.size(); ++i)
        heights[i] = cellCenterY[i];
    return heights;
}

int Legend::symbolsMaxLineLength() const
{
    if (!d_plot)
        return 0;

    QList<int> cvs = d_plot->curveKeys();
    Graph *g = d_plot ? qobject_cast<Graph *>(d_plot->parent()) : nullptr;

    int maxL = 0;
    const QStringList titles = filterVisibleLegendLines(d_plot, d_text ? d_text->text() : QString());
    for (int i = 0; i < (int)titles.count(); i++) {
        if ((titles[i].contains("\\c{") || titles[i].contains("\\l(")) && (int)cvs.size() > 0) {
            QString aux;
            if (titles[i].contains("\\c{")) { // SciDAVis symbol specification
                int pos = titles[i].indexOf("{", 0);
                int pos2 = titles[i].indexOf("}", pos);
                aux = titles[i].mid(pos + 1, pos2 - pos - 1);
            } else if (titles[i].contains("\\l(")) { // Origin project legend
                int pos = titles[i].indexOf("(", 0);
                int pos2 = titles[i].indexOf(")", pos);
                aux = titles[i].mid(pos + 1, pos2 - pos - 1);
            }

            int cv = aux.toInt() - 1;
            if (cv < 0)
                continue;

            const QwtPlotCurve *c = g ? g->curve(cv)
                                      : ((cv < cvs.count()) ? (const QwtPlotCurve *)d_plot->curve(cvs[cv])
                                                            : nullptr);
            if (c && c->rtti() != QwtPlotItem::Rtti_PlotSpectrogram) {
                int l = c->symbol().size().width();
                if (l < 3)
                    l = 3;
                else if (l > 15)
                    l = 15;
                if (l > maxL && c->symbol().style() != QwtSymbol::NoSymbol)
                    maxL = l;
            }
        }

        if (titles[i].contains("\\p{"))
            maxL = qMax(maxL, 16);
    }
    const QFont fnt = d_text ? d_text->font() : QFont(QStringLiteral("Arial"), 12);
    const bool compact = isCompactLegendFont(fnt);
    int baseLen = 16;
    if (isScatterOnly()) {
        baseLen = qMax(maxL + (compact ? 2 : 0), compact ? 11 : 14);
    } else if (compact) {
        const int fontProportionalLen =
                qBound(14, qRound(QFontMetricsF(fnt).height() * 1.05), 34);
        baseLen = qBound(14, qMax(maxL + 6, fontProportionalLen), 34);
    } else {
        const int fontProportionalLen =
                qBound(16, qRound(QFontMetricsF(fnt).height() * 1.45), 34);
        baseLen = qBound(16, qMax(maxL + 8, fontProportionalLen), 34);
    }
    const double zScale = legendScreenZoomScale(d_plot);
    return scaledLegendLayoutX(baseLen, zScale, QwtPainter::metricsMap());
}

bool Legend::isScatterOnly() const
{
    if (!d_plot)
        return false;

    Graph *g = qobject_cast<Graph *>(d_plot->parent());
    QList<int> cvs = d_plot->curveKeys();

    const QStringList titles = filterVisibleLegendLines(d_plot, d_text ? d_text->text() : QString());

    bool hasScatter = false;
    for (int i = 0; i < (int)titles.count(); i++) {
        if (titles[i].contains("\\p{"))
            return false;

        if (titles[i].contains("\\c{") || titles[i].contains("\\l(")) {
            QString aux;
            if (titles[i].contains("\\c{")) {
                int pos = titles[i].indexOf("{", 0);
                int pos2 = titles[i].indexOf("}", pos);
                aux = titles[i].mid(pos + 1, pos2 - pos - 1);
            } else if (titles[i].contains("\\l(")) {
                int pos = titles[i].indexOf("(", 0);
                int pos2 = titles[i].indexOf(")", pos);
                aux = titles[i].mid(pos + 1, pos2 - pos - 1);
            }

            int cv = aux.toInt() - 1;
            if (cv < 0)
                continue;

            if (g
                && (g->curveType(cv) == Graph::VectXYXY || g->curveType(cv) == Graph::VectXYAM
                    || g->curveType(cv) == Graph::Box))
                return false;

            const QwtPlotCurve *c = g ? g->curve(cv)
                                      : ((cv < cvs.count()) ? (const QwtPlotCurve *)d_plot->curve(cvs[cv])
                                                            : nullptr);
            if (c && c->rtti() != QwtPlotItem::Rtti_PlotSpectrogram) {
                if (c->style() != QwtPlotCurve::NoCurve || c->brush().style() != Qt::NoBrush)
                    return false;
                if (c->symbol().style() != QwtSymbol::NoSymbol)
                    hasScatter = true;
            }
        }
    }
    return hasScatter;
}

QString Legend::parse(const QString &str) const
{
    QString s = str;
    if (s.contains("\\c{") || s.contains("\\p{") || s.contains("\\l(")) {
        int pos = s.indexOf("}", 0);
        if (s.contains("\\l("))
            pos = s.indexOf(")", 0);
        s = s.right(s.length() - pos - 1);
    }

    int searchFrom = 0;
    int pos = -1;
    while ((pos = s.indexOf("%(", searchFrom)) >= 0) { // curve name specification
        int pos2 = s.indexOf(")", pos + 2);
        if (pos2 < 0)
            break;
        bool ok = false;
        int cv = s.mid(pos + 2, pos2 - pos - 2).toInt(&ok) - 1;
        bool replaced = false;
        if (ok && cv >= 0) {
            Graph *g = d_plot ? (Graph *)d_plot->parent() : nullptr;
            if (g) {
                const QwtPlotCurve *c = (QwtPlotCurve *)g->curve(cv);
                if (c) {
                    const QString repl = c->title().text();
                    s.replace(pos, pos2 - pos + 1, repl);
                    searchFrom = pos + repl.length();
                    replaced = true;
                }
            }
        }
        if (!replaced)
            searchFrom = pos2 + 1;
    }
    return s;
}

Legend::~Legend()
{
    delete d_text;
}

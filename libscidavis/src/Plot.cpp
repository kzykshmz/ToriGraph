/***************************************************************************
    File                 : Plot.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Plot window class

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
#include "Plot.h"
#include "CanvasInlineTextEditor.h"
#include "Graph.h"
#include "Graph_Internal.h"
#include "GraphMiniToolbar.h"
#include "Grid.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "SafeLinearScaleEngine.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "SelectionMoveResizer.h"
#include "Spectrogram.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "core/datatypes/NumericDateTimeBaseFilter.h"

#include <qwt_double_interval.h>
#include <qwt_plot.h>
#include <qwt_painter.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_widget.h>
#include <qwt_scale_map.h>
#include <qwt_scale_engine.h>
#include <qwt_text_engine.h>
#include <qwt_text_label.h>
#include <qwt_symbol.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QGlyphRun>
#include <QHash>
#include <QImageWriter>
#include <QLineEdit>
#include <QPaintEngine>
#include <QPainter>
#include <QPlainTextEdit>
#include <QRawFont>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QTextEdit>
#include <QTextLayout>
#include <QTimer>
#include <QTransform>
#include <QVariant>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QKeyEvent>

#include <zlib.h>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <typeinfo>
using namespace std;

void setToriSuppressScaleBackboneInPrint(bool suppress);
namespace {
static double s_toriPrintDeviceScale = 1.0;

// Guards Qwt5's QwtLinearScaleEngine against subnormal or overflowing spans where
// QwtScaleMap::newFactor() computes (d_p2 - d_p1) / (d_s2 - d_s1) -> +/-Inf,
// producing xTransform(s) = NaN and qRound(NaN) signed int overflow UB.
class SafeLinearScaleEngine final : public QwtLinearScaleEngine
{
public:
    static constexpr double kMinSafeSpan = 1.0e-290;
    static constexpr double kMaxSafeBound = 1.0e300;

    static void sanitizeBounds(double &x1, double &x2, double &stepSize, bool inverted)
    {
        bool boundsAdjusted = false;
        if (!std::isfinite(x1) || !std::isfinite(x2)) {
            x1 = inverted ? 1.0 : 0.0;
            x2 = inverted ? 0.0 : 1.0;
            stepSize = 0.0;
            return;
        }
        const double clamped1 = qBound(-kMaxSafeBound, x1, kMaxSafeBound);
        const double clamped2 = qBound(-kMaxSafeBound, x2, kMaxSafeBound);
        if (clamped1 != x1 || clamped2 != x2) {
            x1 = clamped1;
            x2 = clamped2;
            boundsAdjusted = true;
        }
        const double span = std::abs(x2 - x1);
        if (!std::isfinite(span) || span < kMinSafeSpan) {
            boundsAdjusted = true;
            double mid = 0.5 * x1 + 0.5 * x2;
            if (!std::isfinite(mid) || std::abs(mid) < kMinSafeSpan)
                mid = 0.0;
            double half = (mid == 0.0) ? 0.5 : std::max(0.5 * std::abs(mid), kMinSafeSpan);
            if (half > 0.25 * kMaxSafeBound)
                half = 0.25 * kMaxSafeBound;
            if (mid + half > kMaxSafeBound)
                mid = kMaxSafeBound - half;
            else if (mid - half < -kMaxSafeBound)
                mid = -kMaxSafeBound + half;
            if (inverted) {
                x1 = mid + half;
                x2 = mid - half;
            } else {
                x1 = mid - half;
                x2 = mid + half;
            }
            stepSize = 0.0;
        }
        const double safeSpan = std::abs(x2 - x1);
        if (stepSize != 0.0) {
            const double absStep = std::abs(stepSize);
            if (boundsAdjusted || !std::isfinite(absStep) || absStep < kMinSafeSpan
                || absStep > 0.5 * kMaxSafeBound || !std::isfinite(safeSpan / absStep)
                || (safeSpan / absStep) > 10000.0) {
                stepSize = 0.0;
            }
        }
    }

    void autoScale(int maxNumSteps, double &x1, double &x2, double &stepSize) const override
    {
        const bool inv = testAttribute(QwtScaleEngine::Inverted);
        if (d_local_days && isDateRange(x1, x2)) {
            double d1 = toLocalDay(x1), d2 = toLocalDay(x2), step = stepSize;
            const double first = std::floor(d1 + 1e-7), last = std::ceil(d2 - 1e-7);
            const bool severalDays = hasSeveralMidnights(d1, d2);
            QwtLinearScaleEngine::autoScale(maxNumSteps, d1, d2, step);
            if (step < 1.0 && severalDays) { // the same date at several ticks says nothing
                d1 = first;
                d2 = last;
                step = 1.0;
            }
            if (step >= 1.0) {
                x1 = fromLocalDay(d1);
                x2 = fromLocalDay(d2);
                stepSize = step;
                return;
            }
        }
        if (!std::isfinite(x1) || !std::isfinite(x2)) {
            x1 = 0.0;
            x2 = 1.0;
            stepSize = 0.0;
        } else {
            x1 = qBound(-kMaxSafeBound, x1, kMaxSafeBound);
            x2 = qBound(-kMaxSafeBound, x2, kMaxSafeBound);
            if (std::abs(x2 - x1) < kMinSafeSpan) {
                const double mid = 0.5 * x1 + 0.5 * x2;
                if (!std::isfinite(mid) || std::abs(mid) < kMinSafeSpan) {
                    x1 = 0.0;
                    x2 = 0.0;
                } else {
                    x1 = mid;
                    x2 = mid;
                }
            }
        }
        QwtLinearScaleEngine::autoScale(maxNumSteps, x1, x2, stepSize);
        sanitizeBounds(x1, x2, stepSize, inv);
    }

    QwtScaleDiv divideScale(double x1, double x2, int maxMajSteps, int maxMinSteps,
                            double stepSize = 0.0) const override
    {
        if (x1 == x2 && std::isfinite(x1))
            return QwtScaleDiv();
        if (d_local_days && isDateRange(x1, x2)) {
            const QwtScaleDiv div =
                    divideLocalDays(x1, x2, maxMajSteps, maxMinSteps, stepSize);
            if (div.isValid())
                return div;
        }
        const bool inv = (std::isfinite(x1) && std::isfinite(x2))
                ? (x1 > x2)
                : (x1 > x2 || testAttribute(QwtScaleEngine::Inverted));
        sanitizeBounds(x1, x2, stepSize, inv);
        QwtScaleDiv div =
                QwtLinearScaleEngine::divideScale(x1, x2, maxMajSteps, maxMinSteps, stepSize);
        // One minor tick per step, as Graph::setScale() and the style presets draw it: Qwt draws
        // none for steps of 1, 5, 10 ... when it divides an autoscaled axis again.
        if (maxMinSteps == 1)
            GraphInternal::ensureLinearHalfStepMinorTicks(div);
        return div;
    }

    //! Date/time axis whose labels show the date only: automatic ticks of one day or longer are
    //! put on local midnight. The axis counts Julian days, whose whole numbers are 12:00 UTC
    //! (21:00 in Japan), so a tick labelled "12-26" would stand almost a day off.
    void setLocalDays(bool on) { d_local_days = on; }
    bool localDays() const { return d_local_days; }

private:
    static constexpr double kMsPerDay = 86400000.0;

    static bool isDateRange(double x1, double x2)
    {
        // years 1..9999; smaller values count the days from the origin of the axis
        return qMin(x1, x2) >= 1721425.5 && qMax(x1, x2) <= 5373484.0;
    }
    //! Julian day number of the local date + the part of the local day that has passed
    static double toLocalDay(double x)
    {
        const QDateTime t = NumericDateTimeBaseFilter::axisDateTime(x);
        return double(t.date().toJulianDay()) + t.time().msecsSinceStartOfDay() / kMsPerDay;
    }
    static double fromLocalDay(double d)
    {
        const double day = std::floor(d + 1e-7);
        const int ms = qBound(0, int(std::lround((d - day) * kMsPerDay)), 86399999);
        return NumericDateTimeBaseFilter::axisValue(QDateTime(
                QDate::fromJulianDay(qint64(day)), QTime::fromMSecsSinceStartOfDay(ms), Qt::UTC));
    }
    static bool hasSeveralMidnights(double d1, double d2)
    {
        return std::floor(qMax(d1, d2) + 1e-7) - std::ceil(qMin(d1, d2) - 1e-7) >= 1.0;
    }
    //! An invalid division if the range has no two midnights for ticks a day or more apart.
    QwtScaleDiv divideLocalDays(double x1, double x2, int maxMajSteps, int maxMinSteps,
                                double stepSize) const
    {
        const double d1 = toLocalDay(x1), d2 = toLocalDay(x2);
        QwtScaleDiv days = QwtLinearScaleEngine::divideScale(d1, d2, maxMajSteps, maxMinSteps,
                                                             stepSize);
        QwtValueList major = days.ticks(QwtScaleDiv::MajorTick);
        if (stepSize == 0.0 && hasSeveralMidnights(d1, d2)
            && (major.size() < 2 || std::fabs(major[1] - major[0]) < 1.0 - 1e-6)) {
            days = QwtLinearScaleEngine::divideScale(d1, d2, maxMajSteps, maxMinSteps, 1.0);
            major = days.ticks(QwtScaleDiv::MajorTick);
        }
        if (major.size() < 2 || std::fabs(major[1] - major[0]) < 1.0 - 1e-6)
            return QwtScaleDiv();
        QwtValueList ticks[QwtScaleDiv::NTickTypes];
        for (int type = 0; type < QwtScaleDiv::NTickTypes; ++type) {
            for (double d : days.ticks(type)) {
                const double x = fromLocalDay(d);
                // keep a tick on the bound exactly there (rounding to milliseconds)
                ticks[type] += std::fabs(x - x1) < 1e-7 ? x1 : (std::fabs(x - x2) < 1e-7 ? x2 : x);
            }
        }
        return QwtScaleDiv(x1, x2, ticks);
    }

    bool d_local_days = false;
};

class PlotAxisTitleOverlay : public QWidget
{
public:
    explicit PlotAxisTitleOverlay(Plot *plot) : QWidget(plot), d_plot(plot)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!d_plot)
            return;

        QPainter painter(this);
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            const QwtScaleWidget *sw = d_plot->axisWidget(a);
            if (!sw || !sw->isVisibleTo(d_plot)) // also for a picture of a hidden window
                continue;
            bool beyond = false;
            const QRect tr = d_plot->axisTitleScreenRect(a, &beyond);
            if (beyond)
                sw->drawTitle(&painter, sw->alignment(), tr);
        }
    }

private:
    Plot *d_plot = nullptr;
};

//! データ点を軸より手前に描くときの画面用の上掛け。キャンバスは自分の縁で描画を切るので、
//! 枠線上のシンボルのうちキャンバスの外へはみ出す部分はキャンバスでは描けない。キャンバスを
//! 少し広げた範囲に重ね、枠線・目盛りに掛かるシンボルの「キャンバスの外の部分」だけをここで
//! 描く (キャンバスの内側はキャンバス自身が描くので重ね塗りしない。マウスは下へ素通し)。
//! 印刷・書き出しはキャンバスの縁で切らないので、この上掛けは使わない。
class PlotDataEdgeOverlay : public QWidget
{
public:
    explicit PlotDataEdgeOverlay(Plot *plot) : QWidget(plot), d_plot(plot)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!d_plot)
            return;
        const bool drawData = d_plot->dataInFrontApplies();
        const bool drawBreaks = d_plot->hasAnyAxisBreak();
        if (!drawData && !drawBreaks)
            return;
        QwtPlotCanvas *cv = d_plot->canvas();
        if (!cv)
            return;
        QPainter painter(this);
        const QPoint off = cv->geometry().topLeft() - geometry().topLeft();
        painter.translate(off);
        painter.setClipRegion(QRegion(QRect(-off, size()))
                              - QRegion(QRect(QPoint(0, 0), cv->size())));
        QwtScaleMap maps[QwtPlot::axisCnt];
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            maps[a] = d_plot->canvasMap(a);
        const QRect rect = cv->contentsRect();
        if (drawBreaks)
            d_plot->drawAxisBreakSlashes(&painter, rect, maps, false);
        if (drawData) {
            d_plot->drawEdgeDataSymbols(&painter, rect, maps,
                                        d_plot->edgeSymbolInnerRect(&painter, rect), true);
        }
    }

private:
    Plot *d_plot = nullptr;
};

//! The room for the title of \a sw, given the room along its axis. A title longer than the axis
//! gets room past the ends of the axis, moved so that it stays inside \a area (the plot); the
//! painter would cut it at the ends of \a room. \a avoid: boxes a vertical title keeps clear of if
//! it can.
QRect axisTitleRoom(const QwtScaleWidget *sw, const QRect &room, const QRect &area,
                    const QVector<QRect> &avoid = QVector<QRect>())
{
    const QwtScaleDraw::Alignment align = sw->alignment();
    const bool horizontal = align == QwtScaleDraw::BottomScale || align == QwtScaleDraw::TopScale;
    const int have = horizontal ? room.width() : room.height();
    const int text = sw->title().textSize(sw->font()).width();
    int need = text + qMax(4, text / 25); // printed text may be a little wider
    if (need <= have)
        return room;
    need += (need - have) & 1; // keeps a centred title where it was

    const int flags = sw->title().renderFlags();
    const bool upwards = align == QwtScaleDraw::LeftScale;
    const int start = horizontal ? room.left() : room.top();
    int pos = start + (have - need) / 2;
    if (flags & (upwards ? Qt::AlignRight : Qt::AlignLeft))
        pos = start;
    else if (flags & (upwards ? Qt::AlignLeft : Qt::AlignRight))
        pos = start + have - need;

    const auto keepWithin = [&pos, need](int from, int to) { // [from, to)
        if (need > to - from)
            return false;
        pos = qBound(from, pos, to - need);
        return true;
    };
    if (horizontal) {
        if (!keepWithin(area.left(), area.right() + 1))
            pos = area.left() + (area.width() - need) / 2;
        return QRect(pos, room.top(), need, room.height());
    }
    const int h = sw->title().textSize(sw->font()).height();
    const QRect column(upwards ? room.left() : room.right() + 1 - h, area.top(), h, area.height());
    int top = area.top();
    int bottom = area.bottom() + 1;
    for (const QRect &other : avoid) {
        if (!other.intersects(column))
            continue;
        if (other.center().y() < room.center().y())
            top = qMax(top, other.bottom() + 1);
        else
            bottom = qMin(bottom, other.top());
    }
    if (!keepWithin(top, bottom) && !keepWithin(area.top(), area.bottom() + 1))
        pos = area.top() + (area.height() - need) / 2;
    return QRect(room.left(), pos, room.width(), need);
}

//! The box of an x axis title that is longer than its axis (null otherwise).
QRect longXTitleBox(const QwtScaleWidget *sw, const QRect &room, const QRect &area)
{
    if (!sw || room.isNull())
        return QRect();
    QRect box = axisTitleRoom(sw, room, area);
    if (box == room)
        return QRect();
    const int h = sw->title().textSize(sw->font()).height();
    if (sw->alignment() == QwtScaleDraw::TopScale)
        box.setHeight(qMin(h, box.height()));
    else
        box.setTop(qMax(box.top(), box.bottom() + 1 - h));
    return box;
}
} // namespace

double Plot::printDeviceScale()
{
    return qMax(1.0, s_toriPrintDeviceScale);
}

bool Plot::isScreenWidgetPainter(const QPainter *painter) const
{
    if (!painter || !painter->device() || painter->device()->devType() != QInternal::Widget)
        return false;
    if (!QwtPainter::metricsMap().isIdentity())
        return false;
    const Graph *g = qobject_cast<const Graph *>(parent());
    return !g || (!g->isExporting() && !g->property("isExporting").toBool());
}

double Plot::axisDecorationScale(const QPainter *painter) const
{
    double s = printDeviceScale();
    if (isScreenWidgetPainter(painter)) {
        const double z = displayFontScale();
        if (std::isfinite(z) && std::fabs(z - 1.0) > 1e-4)
            s *= qBound(0.25, z, 4.0);
    }
    return s;
}

QwtLinearScaleEngine *createSafeLinearScaleEngine()
{
    return new SafeLinearScaleEngine();
}

bool isStandardLinearScaleEngine(const QwtScaleEngine *se)
{
    return se
            && (typeid(*se) == typeid(QwtLinearScaleEngine)
                || typeid(*se) == typeid(SafeLinearScaleEngine));
}

Plot::Plot(QWidget *parent, QString) : QwtPlot(parent)
{
    setAutoReplot(false);

    marker_key = 0;
    curve_key = 0;
    d_is_panning = false;
    d_space_pressed = false;
    d_z_pressed = false;
    d_x_pressed = false;
    d_y_pressed = false;
    d_highlighted_curve_key = -1;
    d_hover_curve_key = -1;
    d_hover_point_index = -1;
    d_wheel_undo_timer = new QTimer(this);
    d_wheel_undo_timer->setSingleShot(true);
    d_wheel_undo_timer->setInterval(300);
    connect(d_wheel_undo_timer, &QTimer::timeout, this, [this]() { flushPendingWheelUndo(); });

    minTickLength = 2;
    majTickLength = 4;

    QFont defaultTickFont("Arial", 12, QFont::Normal, false);
    defaultTickFont.setHintingPreference(QFont::PreferNoHinting);
    QFont defaultTitleFont("Arial", 14, QFont::Normal, false);
    defaultTitleFont.setHintingPreference(QFont::PreferNoHinting);
    QFont defaultAxisTitleFont("Arial", 14, QFont::Normal, false);
    defaultAxisTitleFont.setHintingPreference(QFont::PreferNoHinting);
    setFont(defaultTickFont);
    if (titleLabel()) {
        titleLabel()->setFont(defaultTitleFont);
        QwtText pTitle = title();
        pTitle.setFont(defaultTitleFont);
        setTitle(pTitle);
    }

    setGeometry(QRect(0, 0, 500, 500));
    {
        QwtText yTitle(tr("Y Axis Title"));
        yTitle.setFont(defaultAxisTitleFont);
        yTitle.setColor(Qt::black);
        setAxisTitle(QwtPlot::yLeft, yTitle);

        QwtText xTitle(tr("X Axis Title"));
        xTitle.setFont(defaultAxisTitleFont);
        xTitle.setColor(Qt::black);
        setAxisTitle(QwtPlot::xBottom, xTitle);
    }

    // grid
    d_grid = new Grid;
    d_grid->enableX(false);
    d_grid->enableY(false);
    d_grid->setMajPenX(QPen(Qt::blue, 0, Qt::SolidLine));
    d_grid->setMinPenX(QPen(Qt::gray, 0, Qt::DotLine));
    d_grid->attach(this);

    // custom scale
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        setAxisScaleEngine(i, new SafeLinearScaleEngine());
        setAxisMaxMinor(i, 2);
        setAxisFont(i, defaultTickFont);
        QwtScaleWidget *scale = (QwtScaleWidget *)axisWidget(i);
        if (scale) {
            scale->setFont(defaultTickFont);
            scale->setMargin(0);
            scale->setSpacing(kDefaultAxisSpacing);
            scale->setPenWidth(1);

            // the axis title color & Arial font must be initialized...
            QwtText title = scale->title();
            title.setFont(defaultAxisTitleFont);
            title.setColor(Qt::black);
            title.setRenderFlags(title.renderFlags() & ~Qt::TextWordWrap);
            scale->setTitle(title);

            //...same for axis color
            setInkColor(scale, QPalette::WindowText, QColor(Qt::black));

            ScaleDraw *sd = new ScaleDraw();
            sd->setAxisFontHint(defaultTickFont);
            sd->setTickLength(QwtScaleDiv::MinorTick, minTickLength);
            sd->setTickLength(QwtScaleDiv::MediumTick, minTickLength);
            sd->setTickLength(QwtScaleDiv::MajorTick, majTickLength);
            if (i == QwtPlot::yRight || i == QwtPlot::xTop) {
                sd->enableComponent(QwtAbstractScaleDraw::Labels, false);
                sd->enableComponent(QwtAbstractScaleDraw::Ticks, false);
                if (i == QwtPlot::yRight)
                    sd->setMinimumExtent(20);
                else if (i == QwtPlot::xTop)
                    sd->setMinimumExtent(8);
            } else if (i == QwtPlot::xBottom) {
                scale->setMinBorderDist(10, 28);
                scale->setBorderDist(10, 28);
            }

            setAxisScaleDraw(i, sd);
        }
    }

    enableAxis(QwtPlot::yRight, true);
    enableAxis(QwtPlot::xTop, true);

    // set tick labels alignment [ScaleDraw() defaults to Qt::AlignLeft | Qt::AlignVCenter, good only for yLeft axis]
    setAxisLabelAlignment(QwtPlot::yRight, Qt::AlignRight | Qt::AlignVCenter);
    setAxisLabelAlignment(QwtPlot::xBottom, Qt::AlignHCenter | Qt::AlignBottom);
    setAxisLabelAlignment(QwtPlot::xTop, Qt::AlignHCenter | Qt::AlignTop);

    QwtPlotLayout *pLayout = plotLayout();
    pLayout->setCanvasMargin(0);
    pLayout->setAlignCanvasToScales(true);

    QwtPlotCanvas *plCanvas = canvas();
    plCanvas->setFocusPolicy(Qt::StrongFocus);
    plCanvas->setFocusIndicator(QwtPlotCanvas::ItemFocusIndicator);
    plCanvas->setFocus();
    plCanvas->setFrameStyle(QFrame::NoFrame);
    plCanvas->setFrameShadow(QwtPlot::Plain);
    plCanvas->setCursor(Qt::ArrowCursor);
    plCanvas->setLineWidth(0);
    plCanvas->setPaintAttribute(QwtPlotCanvas::PaintCached, false);
    plCanvas->setPaintAttribute(QwtPlotCanvas::PaintPacked, false);
    plCanvas->installEventFilter(this);
    this->installEventFilter(this);
    if (parent)
        parent->installEventFilter(this);
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        if (QwtScaleWidget *sw = axisWidget(a))
            sw->installEventFilter(this);
    }
    d_axis_title_overlay = new PlotAxisTitleOverlay(this);
    d_data_edge_overlay = new PlotDataEdgeOverlay(this);

    // New layers are not filled (like Origin's "None"): the layer background and the canvas
    // background are white at 0 % opacity, so the page colour shows through on screen and the
    // layer adds no box of its own to PNG/PDF/EMF output. Choosing 100 % in Plot Details gives
    // plain white. Saved projects keep their colours: the project reader starts every layer
    // white before it reads the "Background" / "CanvasBackground" lines.
    QColor background = QColor(Qt::white);
    background.setAlpha(0);

    setFillColor(this, background);

    setAutoFillBackground(false);

    setCanvasBackground(background);
    setFocusPolicy(Qt::StrongFocus);
    setFocusProxy(plCanvas);
    setFrameShape(QFrame::Box);
    setLineWidth(0);
    setMargin(14);
    updateAxes();
    updateLayout();
}

namespace {
const char kInkLineProp[] = "_toriInkLine";
const char kInkNumbersProp[] = "_toriInkNumbers";
const char kFillProp[] = "_toriFill";

void restoreInkColors(QWidget *w)
{
    QPalette pal = w->palette();
    bool changed = false;
    const auto restore = [&](const char *prop, QPalette::ColorRole role) {
        const QColor c = w->property(prop).value<QColor>();
        if (c.isValid() && pal.color(QPalette::Active, role) != c) {
            pal.setColor(role, c);
            changed = true;
        }
    };
    restore(kInkLineProp, QPalette::WindowText);
    restore(kInkNumbersProp, QPalette::Text);
    restore(kFillProp, QPalette::Window);
    if (changed)
        w->setPalette(pal);
}
} // namespace

namespace {
//! The markup in a text: a tag of HTML (group 1: "/" of an end tag, group 2: its name), a comment
//! or a declaration. Every other "<" is a character of the text: "p < 0.05", "<111>", "<c+a>",
//! and also "<a>" (a crystal direction), which means nothing in HTML without an attribute.
const QRegularExpression &markupRx()
{
    static const QRegularExpression rx(
            QStringLiteral("<(/?)(a(?!\\s*/?>)|(?<=/)a|address|b|big|blockquote|body|br|caption|center|"
                           "cite|code|dd|del|dfn|div|dl|dt|em|font|h[1-6]|head|hr|html|i|img|ins|kbd|"
                           "li|link|mark|meta|nobr|ol|p|pre|qt|s|samp|script|small|span|strike|"
                           "strong|style|sub|sup|table|tbody|td|tfoot|th|thead|title|tr|tt|u|ul|var)"
                           "(?:/|\\s(?=\\s*/?>|[^<>]*=|\\s*nowrap)"
                           "(?:[^<>\"']|\"[^\"]*\"|'[^']*')*+)?>"
                           "|<!--.*?-->|<!doctype[^>]*>|<\\?xml[^>]*>"),
            QRegularExpression::CaseInsensitiveOption
                    | QRegularExpression::DotMatchesEverythingOption);
    return rx;
}
} // namespace

bool Plot::hasRichText(const QString &text)
{
    if (text.contains(QLatin1Char('<'))) {
        QRegularExpressionMatchIterator it = markupRx().globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength(2) > 0 && m.capturedLength(1) == 0)
                return true;
        }
    }
    // "&lt;" before any "<" of its line also makes a text rich, see Qt::mightBeRichText().
    if (!text.contains(QLatin1String("&lt;")))
        return false;
    const QStringList lines = text.split(QLatin1Char('\n'));
    return std::any_of(lines.cbegin(), lines.cend(), [](const QString &line) {
        const int entity = line.indexOf(QLatin1String("&lt;"));
        return entity >= 0 && !line.leftRef(entity).contains(QLatin1Char('<'));
    });
}

QString Plot::richTextHtml(const QString &text)
{
    QString html = text;
    if (text.contains(QLatin1Char('<'))) {
        html.clear();
        const auto addText = [&](int from, int to) {
            html += text.mid(from, to - from).replace(QLatin1Char('<'), QLatin1String("&lt;"));
        };
        int pos = 0;
        QRegularExpressionMatchIterator it = markupRx().globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            addText(pos, m.capturedStart());
            html += m.captured();
            pos = m.capturedEnd();
        }
        addText(pos, text.size());
    }
    html.replace(QLatin1Char('\n'), QLatin1String("<br>"));
    return html;
}

namespace {
//! Draws a text of several lines as rich text when any of its lines has markup, and keeps its
//! line breaks. The engine of Qwt looks at the first line only, so "Stress\nT<sub>c</sub>" showed
//! the tags, and it lost the break of "T<sub>c</sub>\nStress".
class MultiLineRichTextEngine : public QwtRichTextEngine
{
public:
    int heightForWidth(const QFont &font, int flags, const QString &text, int width) const override
    {
        return QwtRichTextEngine::heightForWidth(font, flags, Plot::richTextHtml(text), width);
    }
    QSize textSize(const QFont &font, int flags, const QString &text) const override
    {
        return QwtRichTextEngine::textSize(font, flags, Plot::richTextHtml(text));
    }
    void draw(QPainter *painter, const QRect &rect, int flags, const QString &text) const override
    {
        QwtRichTextEngine::draw(painter, rect, flags, Plot::richTextHtml(text));
    }
    bool mightRender(const QString &text) const override { return Plot::hasRichText(text); }
};

// Before the first QwtText: setTextEngine() deletes the old engine, which every text points to.
const bool s_richTextEngineSet = []() {
    QwtText::setTextEngine(QwtText::RichText, new MultiLineRichTextEngine);
    return true;
}();
} // namespace

void Plot::setInkColor(QWidget *w, QPalette::ColorRole role, const QColor &c)
{
    if (!w)
        return;
    QPalette pal = w->palette();
    pal.setColor(role, c);
    w->setPalette(pal);
    w->setProperty(role == QPalette::Text ? kInkNumbersProp : kInkLineProp, c);
}

void Plot::setFillColor(QWidget *w, const QColor &c)
{
    if (!w)
        return;
    QPalette pal = w->palette();
    pal.setColor(QPalette::Window, c);
    w->setPalette(pal);
    w->setProperty(kFillProp, c);
}

void Plot::setCanvasBackground(const QColor &c)
{
    setFillColor(canvas(), c);
}

QColor Plot::frameColor()
{
    return palette().color(QPalette::Active, QPalette::WindowText);
}

void Plot::printFrame(QPainter *painter, const QRect &rect) const
{
    painter->save();

    const Graph *g = qobject_cast<const Graph *>(parent());
    const bool anyBreak = g
            && (g->axisBreak(QwtPlot::yLeft).enabled || g->axisBreak(QwtPlot::yRight).enabled
                || g->axisBreak(QwtPlot::xBottom).enabled || g->axisBreak(QwtPlot::xTop).enabled);

    int lw = lineWidth();
    if (lw && !anyBreak) {
        QColor color = palette().color(QPalette::Active, QPalette::WindowText);
        painter->setPen(QPen(color, lw, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    } else
        painter->setPen(QPen(Qt::NoPen));

    painter->setBrush(paletteBackgroundColor());

    int lw2 = lw / 2;
    if (lw % 2)
        painter->drawRect(rect.adjusted(lw2, lw2, -(lw2 + 1), -(lw2 + 1)));
    else
        painter->drawRect(rect.adjusted(lw2, lw2, -lw2, -lw2));

    painter->restore();
}

QColor Plot::selectionAccentColor()
{
    // One fixed emphasis colour (amber) for the selected curve: a halo in the curve's own
    // colour vanished on pale curves and could not be told apart from a thick line.
    return QColor(0xF5, 0x9E, 0x0B);
}

namespace {
void drawErrorBarHalo(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                      QwtErrorPlotCurve *er)
{
    if (!er || !er->isVisible())
        return;
    const double halfCap = 0.5 * double(qMax(0, er->capLength()));
    const bool isVert = (er->direction() == QwtErrorPlotCurve::Vertical);
    const int n = er->dataSize();
    for (int i = 0; i < n; ++i) {
        const double xv = er->x(i);
        const double yv = er->y(i);
        const double ev = std::fabs(er->errorValue(i));
        if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(ev) || ev <= 0.0)
            continue;
        if (isVert) {
            const double px = xMap.xTransform(xv);
            const double py1 = yMap.xTransform(er->minusSide() ? (yv - ev) : yv);
            const double py2 = yMap.xTransform(er->plusSide() ? (yv + ev) : yv);
            if (!std::isfinite(px) || !std::isfinite(py1) || !std::isfinite(py2))
                continue;
            painter->drawLine(QPointF(px, py1), QPointF(px, py2));
            if (halfCap > 0.5) {
                if (er->minusSide())
                    painter->drawLine(QPointF(px - halfCap, py1), QPointF(px + halfCap, py1));
                if (er->plusSide())
                    painter->drawLine(QPointF(px - halfCap, py2), QPointF(px + halfCap, py2));
            }
        } else {
            const double py = yMap.xTransform(yv);
            const double px1 = xMap.xTransform(er->minusSide() ? (xv - ev) : xv);
            const double px2 = xMap.xTransform(er->plusSide() ? (xv + ev) : xv);
            if (!std::isfinite(py) || !std::isfinite(px1) || !std::isfinite(px2))
                continue;
            painter->drawLine(QPointF(px1, py), QPointF(px2, py));
            if (halfCap > 0.5) {
                if (er->minusSide())
                    painter->drawLine(QPointF(px1, py - halfCap), QPointF(px1, py + halfCap));
                if (er->plusSide())
                    painter->drawLine(QPointF(px2, py - halfCap), QPointF(px2, py + halfCap));
            }
        }
    }
}

//! The bars of a (non-histogram) bar curve, laid out as QwtBarCurve::draw() does (axis breaks
//! left out: the outline only has to show which curve is selected).
QVector<QRectF> barRectsForHalo(QwtBarCurve *bc, const QwtScaleMap &xMap,
                                const QwtScaleMap &yMap)
{
    return bc ? bc->barRects(xMap, yMap, false) : QVector<QRectF>();
}

QVector<QRectF> histogramBarRects(const QwtHistogram *hc, const QwtScaleMap &xMap,
                                  const QwtScaleMap &yMap)
{
    QVector<QRectF> rects;
    const int n = hc ? hc->dataSize() : 0;
    if (n <= 0)
        return rects;

    const bool isLogX = xMap.transformation()
            && xMap.transformation()->type() == QwtScaleTransformation::Log10;
    const bool isLogY = yMap.transformation()
            && yMap.transformation()->type() == QwtScaleTransformation::Log10;
    const double xLogFloor = isLogX ? qMax(1e-100, qMin(xMap.s1(), xMap.s2())) : 0.0;
    const double pyS1 = yMap.xTransform(yMap.s1());
    const double pyS2 = yMap.xTransform(yMap.s2());
    const double pyMin = qMin(pyS1, pyS2);
    const double pyMax = qMax(pyS1, pyS2);
    const double baseVal = isLogY ? qMax(1e-100, qMin(yMap.s1(), yMap.s2())) : hc->baseline();
    const double ref = isLogY ? qBound(pyMin, yMap.xTransform(baseVal), pyMax)
                              : yMap.xTransform(baseVal);
    if (!std::isfinite(ref))
        return rects;

    const double sc = hc->renderPenScale();
    const double halfBin = 0.5 * hc->binWidthForDrawing();
    const double fallbackDx = qMax(6.0 * sc, std::fabs(xMap.pDist()) / 10.0);

    for (int i = 0; i < n; ++i) {
        const double vy = hc->y(i);
        if (!std::isfinite(vy) || (isLogY && vy <= 0.0))
            continue;
        const double rawPy1 = yMap.xTransform(vy);
        if (!std::isfinite(rawPy1))
            continue;
        const double py1 = isLogY ? qBound(pyMin, rawPy1, pyMax) : rawPy1;

        double pxLeft = 0.0;
        double binDx = 0.0;
        if (halfBin > 0.0) {
            double xLeftVal = hc->x(i) - halfBin;
            double xRightVal = hc->x(i) + halfBin;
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
            const double vx = hc->x(i);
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

        const double bar_width = qMax(1.0, binDx * (1.0 - hc->gap() * 0.01));
        const double half_width = 0.5 * (binDx - bar_width);
        const double xOffset = 0.01 * hc->offset() * bar_width;
        const double top = qMin(py1, ref);
        const double h = std::fabs(ref - py1);
        rects.append(QRectF(pxLeft + half_width + xOffset, top, bar_width, qMax(1.0, h)));
    }
    return rects;
}
} // namespace

void Plot::drawSelectionHalo(QPainter *painter, const QRect &rect, const QwtScaleMap map[axisCnt],
                             QwtPlotCurve *hc, bool specialty) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setClipRect(rect);
    QColor haloCol = selectionAccentColor();
    haloCol.setAlpha(140);
    const int haloWidth = qMax(6, hc->pen().width() + 6);
    painter->setPen(QPen(haloCol, haloWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    const QwtScaleMap &xMap = map[hc->xAxis()];
    const QwtScaleMap &yMap = map[hc->yAxis()];
    QColor edge = selectionAccentColor();
    edge.setAlpha(220);

    if (specialty) {
        auto *bc = dynamic_cast<QwtBarCurve *>(hc);
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(hc)) {
            drawErrorBarHalo(painter, xMap, yMap, er);
        } else if (bc && !dynamic_cast<QwtHistogram *>(hc)) {
            painter->setPen(QPen(edge, 3.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            for (const QRectF &r : barRectsForHalo(bc, xMap, yMap))
                painter->drawRect(r.adjusted(-1.5, -1.5, 1.5, 1.5));
        } else {
            // Box, histogram, vector and other drawn shapes: outline the area they cover.
            const QwtDoubleRect br = hc->boundingRect();
            if (br.isValid()) {
                const QRectF area =
                        QRectF(QPointF(xMap.xTransform(br.left()), yMap.xTransform(br.top())),
                               QPointF(xMap.xTransform(br.right()), yMap.xTransform(br.bottom())))
                                .normalized()
                                .adjusted(-4, -4, 4, 4);
                painter->setPen(QPen(edge, 2.0, Qt::DashLine));
                painter->drawRect(area);
            }
        }
        painter->restore();
        return;
    }

    const DataCurve *dc = dynamic_cast<const DataCurve *>(hc);
    Column *hcXCol = nullptr;
    Column *hcYCol = nullptr;
    const bool hcHasMasks = dc && dc->hasAnyMaskedPoints();
    if (hcHasMasks)
        dc->resolveColumns(hcXCol, hcYCol);
    if (hc->style() != QwtPlotCurve::NoCurve && hc->dataSize() >= 2) {
        QPolygonF poly;
        const int hcStride = qMax(1, hc->dataSize() / 4000);
        for (int i = 0; i < hc->dataSize(); i += hcStride) {
            if (hcHasMasks && dc->isPointMaskedFast(i, hcXCol, hcYCol)) {
                if (poly.size() >= 2)
                    painter->drawPolyline(poly);
                poly.clear();
                continue;
            }
            if (dc && dc->hasGapBefore(i)) {
                if (poly.size() >= 2)
                    painter->drawPolyline(poly);
                poly.clear();
            }
            const double px = xMap.xTransform(hc->x(i));
            const double py = yMap.xTransform(hc->y(i));
            if (std::isfinite(px) && std::isfinite(py))
                poly.append(QPointF(px, py));
        }
        if (poly.size() >= 2)
            painter->drawPolyline(poly);
    } else {
        painter->setBrush(haloCol);
        painter->setPen(Qt::NoPen);
        const double r = qMax(6.0, 0.5 * hc->symbol().size().width() + 4.0);
        const int hcStride = qMax(1, hc->dataSize() / 2000);
        for (int i = 0; i < hc->dataSize(); i += hcStride) {
            if (hcHasMasks && dc->isPointMaskedFast(i, hcXCol, hcYCol))
                continue;
            const double px = xMap.xTransform(hc->x(i));
            const double py = yMap.xTransform(hc->y(i));
            if (std::isfinite(px) && std::isfinite(py))
                painter->drawEllipse(QPointF(px, py), r, r);
        }
    }
    // The error bars of the selected curve belong to it.
    if (auto *master = dynamic_cast<DataCurve *>(hc)) {
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(haloCol, 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (DataCurve *ec : master->errorBarsList()) {
            auto *er = dynamic_cast<QwtErrorPlotCurve *>(ec);
            if (er && er->isVisible())
                drawErrorBarHalo(painter, map[er->xAxis()], map[er->yAxis()], er);
        }
    }
    painter->restore();
}

QVector<QPair<int, int>> Plot::curvesNearInteractive(const QPoint &pos, int tolPx) const
{
    // Every curve that passes within tolPx of pos (data points, line segments and error bars),
    // nearest first. Error bars count for their curve. Used to step through curves drawn on
    // top of each other by clicking the same place again.
    QwtScaleMap map[QwtPlot::axisCnt];
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++)
        map[axis] = canvasMap(axis);
    const double px0 = double(pos.x());
    const double py0 = double(pos.y());
    const double tol2 = double(tolPx) * double(tolPx);
    auto segDistSq = [&](double ax, double ay, double bx, double by) -> double {
        const double dx = bx - ax;
        const double dy = by - ay;
        const double len2 = dx * dx + dy * dy;
        double t = 0.0;
        if (len2 > 1e-12)
            t = qBound(0.0, ((px0 - ax) * dx + (py0 - ay) * dy) / len2, 1.0);
        const double qx = ax + t * dx - px0;
        const double qy = ay + t * dy - py0;
        return qx * qx + qy * qy;
    };

    QMap<int, QPair<double, int>> best; // key -> (distance^2, vertex)
    auto offer = [&](int key, double d2, int vertex) {
        if (key < 0 || !(d2 < tol2))
            return;
        auto it = best.find(key);
        if (it == best.end() || d2 < it.value().first)
            best[key] = qMakePair(d2, vertex);
    };

    for (auto iter = d_curves.constBegin(); iter != d_curves.constEnd(); ++iter) {
        QwtPlotItem *item = iter.value();
        if (!item || !item->isVisible() || item->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        auto *qc = dynamic_cast<QwtPlotCurve *>(item);
        if (!qc || !qc->isVisible())
            continue;
        const QwtScaleMap &xMap = map[qc->xAxis()];
        const QwtScaleMap &yMap = map[qc->yAxis()];
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(qc)) {
            DataCurve *mc = er->masterCurve();
            if (mc && !mc->isVisible())
                continue;
            const int key = mc ? d_curves.key(mc, iter.key()) : iter.key();
            const bool isVert = (er->direction() == QwtErrorPlotCurve::Vertical);
            for (int i = 0; i < er->dataSize(); ++i) {
                const double xv = er->x(i);
                const double yv = er->y(i);
                const double ev = std::fabs(er->errorValue(i));
                if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(ev) || ev <= 0.0)
                    continue;
                double d2;
                if (isVert) {
                    const double x = xMap.xTransform(xv);
                    d2 = segDistSq(x, yMap.xTransform(er->minusSide() ? yv - ev : yv), x,
                                   yMap.xTransform(er->plusSide() ? yv + ev : yv));
                } else {
                    const double y = yMap.xTransform(yv);
                    d2 = segDistSq(xMap.xTransform(er->minusSide() ? xv - ev : xv), y,
                                   xMap.xTransform(er->plusSide() ? xv + ev : xv), y);
                }
                if (std::isfinite(d2))
                    offer(key, d2, i);
            }
            continue;
        }
        const DataCurve *dc = dynamic_cast<const DataCurve *>(qc);
        Column *xCol = nullptr;
        Column *yCol = nullptr;
        const bool hasMasks = dc && dc->hasAnyMaskedPoints();
        if (hasMasks)
            dc->resolveColumns(xCol, yCol);
        const int n = qc->dataSize();
        const bool hasLine = qc->style() != QwtPlotCurve::NoCurve;
        double prevX = 0.0, prevY = 0.0;
        bool havePrev = false;
        for (int i = 0; i < n; ++i) {
            if (hasMasks && dc->isPointMaskedFast(i, xCol, yCol)) {
                havePrev = false;
                continue;
            }
            const double x = xMap.xTransform(qc->x(i));
            const double y = yMap.xTransform(qc->y(i));
            if (!std::isfinite(x) || !std::isfinite(y)) {
                havePrev = false;
                continue;
            }
            offer(iter.key(), (x - px0) * (x - px0) + (y - py0) * (y - py0), i);
            if (hasLine && havePrev && !(dc && dc->hasGapBefore(i))) {
                const double d2 = segDistSq(prevX, prevY, x, y);
                const double toPrev = (prevX - px0) * (prevX - px0) + (prevY - py0) * (prevY - py0);
                const double toCur = (x - px0) * (x - px0) + (y - py0) * (y - py0);
                offer(iter.key(), d2, toPrev <= toCur ? i - 1 : i);
            }
            prevX = x;
            prevY = y;
            havePrev = true;
        }
    }

    QVector<QPair<int, int>> out;
    QVector<QPair<double, int>> order;
    for (auto it = best.constBegin(); it != best.constEnd(); ++it)
        order.append(qMakePair(it.value().first, it.key()));
    std::stable_sort(order.begin(), order.end(),
                     [](const QPair<double, int> &a, const QPair<double, int> &b) {
                         return a.first < b.first;
                     });
    for (const auto &o : order)
        out.append(qMakePair(o.second, best.value(o.second).second));
    return out;
}

int Plot::errorBarCurveAt(const QPoint &pos, int tolPx, int *distOut) const
{
    // The error bar curve drawn under pos (within tolPx), or -1. A data point of its own curve
    // closer than the bar wins: the bar is only "hit" off the marker.
    QwtScaleMap map[QwtPlot::axisCnt];
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++)
        map[axis] = canvasMap(axis);
    int vDist = 99999;
    int vPoint = -1;
    closestDataPoint(pos, vDist, vPoint);
    double bestD2 = double(tolPx) * double(tolPx);
    if (distOut)
        *distOut = 99999;
    if (vDist < 5)
        return -1;
    int bestKey = -1;
    const double px0 = double(pos.x());
    const double py0 = double(pos.y());
    for (auto iter = d_curves.constBegin(); iter != d_curves.constEnd(); ++iter) {
        auto *er = dynamic_cast<QwtErrorPlotCurve *>(iter.value());
        if (!er || !er->isVisible())
            continue;
        if (DataCurve *mc = er->masterCurve(); mc && !mc->isVisible())
            continue;
        const QwtScaleMap &xMap = map[er->xAxis()];
        const QwtScaleMap &yMap = map[er->yAxis()];
        const bool isVert = (er->direction() == QwtErrorPlotCurve::Vertical);
        for (int i = 0; i < er->dataSize(); ++i) {
            const double xv = er->x(i);
            const double yv = er->y(i);
            const double ev = std::fabs(er->errorValue(i));
            if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(ev) || ev <= 0.0)
                continue;
            double ax, ay, bx, by;
            if (isVert) {
                ax = bx = xMap.xTransform(xv);
                ay = yMap.xTransform(er->minusSide() ? yv - ev : yv);
                by = yMap.xTransform(er->plusSide() ? yv + ev : yv);
            } else {
                ay = by = yMap.xTransform(yv);
                ax = xMap.xTransform(er->minusSide() ? xv - ev : xv);
                bx = xMap.xTransform(er->plusSide() ? xv + ev : xv);
            }
            const double dx = bx - ax;
            const double dy = by - ay;
            const double len2 = dx * dx + dy * dy;
            const double t = len2 > 1e-12
                    ? qBound(0.0, ((px0 - ax) * dx + (py0 - ay) * dy) / len2, 1.0)
                    : 0.0;
            const double qx = ax + t * dx - px0;
            const double qy = ay + t * dy - py0;
            const double d2 = qx * qx + qy * qy;
            if (std::isfinite(d2) && d2 < bestD2) {
                bestD2 = d2;
                bestKey = iter.key();
            }
        }
    }
    if (distOut && bestKey >= 0)
        *distOut = int(std::min(99999.0, std::sqrt(std::max(0.0, bestD2))));
    return bestKey;
}

void Plot::drawItems(QPainter *painter, const QRect &rect, const QwtScaleMap map[axisCnt],
                     const QwtPlotPrintFilter &pfilter) const
{
    Graph *g = qobject_cast<Graph *>(parent());
    const bool isScreenWidgetPaint = isScreenWidgetPainter(painter);
    auto isNonVertexSpecialtyCurve = [](const QwtPlotCurve *c) -> bool {
        if (!c)
            return false;
        if (c->style() == QwtPlotCurve::UserCurve)
            return true;
        if (const PlotCurve *pc = dynamic_cast<const PlotCurve *>(c)) {
            const int t = pc->type();
            if (t == Graph::VerticalBars || t == Graph::HorizontalBars || t == Graph::Histogram
                || t == Graph::Box || t == Graph::Pie || t == Graph::VectXYXY
                || t == Graph::VectXYAM || t == Graph::ErrorBars) {
                return true;
            }
        }
        return false;
    };

    if (d_highlighted_curve_key >= 0 && isScreenWidgetPaint) {
        QwtPlotItem *hitItem = d_curves.value(d_highlighted_curve_key, nullptr);
        QwtPlotCurve *hc = dynamic_cast<QwtPlotCurve *>(hitItem);
        if (hc && hc->isVisible() && hc->dataSize() > 0)
            drawSelectionHalo(painter, rect, map, hc, isNonVertexSpecialtyCurve(hc));
    }

    const bool isSvgExport = painter && painter->paintEngine()
            && painter->paintEngine()->type() == QPaintEngine::SVG
            && rect.isValid() && !rect.isEmpty();
    bool svgClipOpen = false;
    auto emitSvgClip = [&](bool on) {
        if (!isSvgExport || svgClipOpen == on)
            return;
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(on ? QColor(0x01, 0x02, 0x03, 0) : QColor(0x01, 0x02, 0x04, 0));
        painter->drawRect(on ? QRectF(rect) : QRectF(0.0, 0.0, 1.0, 1.0));
        painter->restore();
        svgClipOpen = on;
    };

    // データ点を軸より手前に: 枠線・目盛りの帯に掛かるシンボルはここでは描かず、枠と目盛りの
    // 後で描く (画面ではキャンバスの外へはみ出す部分を上掛けの PlotDataEdgeOverlay が描く)。
    const bool dataFront = dataInFrontApplies();
    const QRectF edgeInner = dataFront ? edgeSymbolInnerRect(painter, rect) : QRectF();
    {
        PlotCurve::EdgeSymbolPassScope edgeScope(dataFront ? PlotCurve::EdgeSymbolPass::SkipEdge
                                                           : PlotCurve::EdgeSymbolPass::Off,
                                                 edgeInner);
        if (!isSvgExport) {
            QwtPlot::drawItems(painter, rect, map, pfilter);
        } else {
            emitSvgClip(true);
            const QRect sc = canvas() ? canvas()->contentsRect() : QRect();
            const QwtPlotItemList &itmList = itemList();
            for (QwtPlotItem *item : itmList) {
                if (!item || !item->isVisible())
                    continue;
                if (!(pfilter.options() & QwtPlotPrintFilter::PrintGrid)
                    && item->rtti() == QwtPlotItem::Rtti_PlotGrid) {
                    continue;
                }
                bool legOutside = false;
                if (Legend *leg = dynamic_cast<Legend *>(item)) {
                    const QRect lr = leg->rect();
                    if (sc.isValid() && lr.isValid()
                        && (lr.left() >= sc.right() - 2 || lr.top() >= sc.bottom() - 2
                            || lr.left() < sc.left() - 2 || lr.top() < sc.top() - 2)) {
                        legOutside = true;
                    }
                }
                if (legOutside)
                    emitSvgClip(false);
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing,
                                       item->testRenderHint(QwtPlotItem::RenderAntialiased));
                item->draw(painter, map[item->xAxis()], map[item->yAxis()], rect);
                painter->restore();
                if (legOutside)
                    emitSvgClip(true);
            }
        }
    }

    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        if (!axisEnabled(i))
            continue;

        if (i == QwtPlot::yRight && g && g->hasColorScaleOnAxis(QwtPlot::yRight)) {
            if (g->axesBackbones() && axisEnabled(QwtPlot::yLeft)) {
                ScaleDraw *leftSd = (ScaleDraw *)axisScaleDraw(QwtPlot::yLeft);
                const int lMajType = leftSd ? leftSd->majorTicksStyle() : ScaleDraw::None;
                const int lMinType = leftSd ? leftSd->minorTicksStyle() : ScaleDraw::None;
                const bool lMin = (lMinType == ScaleDraw::In || lMinType == ScaleDraw::Both);
                const bool lMaj = (lMajType == ScaleDraw::In || lMajType == ScaleDraw::Both);
                const QwtScaleDiv *lScDiv = axisScaleDiv(QwtPlot::yLeft);
                if ((lMin || lMaj) && lScDiv) {
                    const QColor color = axisWidget(QwtPlot::yLeft)
                            ? axisWidget(QwtPlot::yLeft)
                                      ->palette()
                                      .color(QPalette::Active, QPalette::WindowText)
                            : Qt::black;
                    const double tickScale = axisDecorationScale(painter);
                    const double tickPw = qMax(1.0, double(ticksLinewidth()) * tickScale);
                    const int effMinLen = qMax(1, qRound(double(minTickLength) * tickScale));
                    const int effMajLen = qMax(1, qRound(double(majTickLength) * tickScale));
                    painter->save();
                    painter->setPen(QPen(color, tickPw, Qt::SolidLine));
                    const int x = rect.right();
                    const int low = rect.top() + (axisEnabled(QwtPlot::xTop) ? 1 : 0);
                    const int high = rect.bottom() - (axisEnabled(QwtPlot::xBottom) ? 1 : 0);
                    if (lMin) {
                        const QwtValueList minTickList = lScDiv->ticks(QwtScaleDiv::MinorTick);
                        for (int j = 0; j < (int)minTickList.count(); ++j) {
                            const int y = map[QwtPlot::yLeft].transform(minTickList[j]);
                            if (y >= low && y <= high)
                                QwtPainter::drawLine(painter, x, y, x - effMinLen, y);
                        }
                        const QwtValueList medTickList = lScDiv->ticks(QwtScaleDiv::MediumTick);
                        for (int j = 0; j < (int)medTickList.count(); ++j) {
                            const int y = map[QwtPlot::yLeft].transform(medTickList[j]);
                            if (y >= low && y <= high)
                                QwtPainter::drawLine(painter, x, y, x - effMinLen, y);
                        }
                    }
                    if (lMaj) {
                        const QwtValueList majTickList = lScDiv->ticks(QwtScaleDiv::MajorTick);
                        for (int j = 0; j < (int)majTickList.count(); ++j) {
                            const int y = map[QwtPlot::yLeft].transform(majTickList[j]);
                            if (y >= low && y <= high)
                                QwtPainter::drawLine(painter, x, y, x - effMajLen, y);
                        }
                    }
                    painter->restore();
                }
            }
            continue;
        }

        if (i == QwtPlot::xTop && g && g->hasColorScaleOnAxis(QwtPlot::xTop)) {
            if (g->axesBackbones() && axisEnabled(QwtPlot::xBottom)) {
                ScaleDraw *botSd = (ScaleDraw *)axisScaleDraw(QwtPlot::xBottom);
                const int bMajType = botSd ? botSd->majorTicksStyle() : ScaleDraw::None;
                const int bMinType = botSd ? botSd->minorTicksStyle() : ScaleDraw::None;
                const bool bMin = (bMinType == ScaleDraw::In || bMinType == ScaleDraw::Both);
                const bool bMaj = (bMajType == ScaleDraw::In || bMajType == ScaleDraw::Both);
                const QwtScaleDiv *bScDiv = axisScaleDiv(QwtPlot::xBottom);
                if ((bMin || bMaj) && bScDiv) {
                    const QColor color = axisWidget(QwtPlot::xBottom)
                            ? axisWidget(QwtPlot::xBottom)
                                      ->palette()
                                      .color(QPalette::Active, QPalette::WindowText)
                            : Qt::black;
                    const double tickScale = axisDecorationScale(painter);
                    const double tickPw = qMax(1.0, double(ticksLinewidth()) * tickScale);
                    const int effMinLen = qMax(1, qRound(double(minTickLength) * tickScale));
                    const int effMajLen = qMax(1, qRound(double(majTickLength) * tickScale));
                    painter->save();
                    painter->setPen(QPen(color, tickPw, Qt::SolidLine));
                    const int y = rect.top();
                    const int low = rect.left() + (axisEnabled(QwtPlot::yLeft) ? 1 : 0);
                    const int high = rect.right() - (axisEnabled(QwtPlot::yRight) ? 1 : 0);
                    if (bMin) {
                        const QwtValueList minTickList = bScDiv->ticks(QwtScaleDiv::MinorTick);
                        for (int j = 0; j < (int)minTickList.count(); ++j) {
                            const int x = map[QwtPlot::xBottom].transform(minTickList[j]);
                            if (x >= low && x <= high)
                                QwtPainter::drawLine(painter, x, y, x, y + effMinLen);
                        }
                        const QwtValueList medTickList = bScDiv->ticks(QwtScaleDiv::MediumTick);
                        for (int j = 0; j < (int)medTickList.count(); ++j) {
                            const int x = map[QwtPlot::xBottom].transform(medTickList[j]);
                            if (x >= low && x <= high)
                                QwtPainter::drawLine(painter, x, y, x, y + effMinLen);
                        }
                    }
                    if (bMaj) {
                        const QwtValueList majTickList = bScDiv->ticks(QwtScaleDiv::MajorTick);
                        for (int j = 0; j < (int)majTickList.count(); ++j) {
                            const int x = map[QwtPlot::xBottom].transform(majTickList[j]);
                            if (x >= low && x <= high)
                                QwtPainter::drawLine(painter, x, y, x, y + effMajLen);
                        }
                    }
                    painter->restore();
                }
            }
            continue;
        }

        ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(i);
        int majorTicksType = sd->majorTicksStyle();
        int minorTicksType = sd->minorTicksStyle();

        bool min = (minorTicksType == ScaleDraw::In || minorTicksType == ScaleDraw::Both);
        bool maj = (majorTicksType == ScaleDraw::In || majorTicksType == ScaleDraw::Both);

        if (min || maj)
            drawInwardTicks(painter, rect, map[i], i, min, maj);
    }
    if (g && !g->isTernaryPlot() && !g->isPolarPlot() && !g->isPiePlot() && g->axesBackbones()) {
        emitSvgClip(false);
        const double devScale = axisDecorationScale(painter);
        const double lw = qMax(1.0, double(axesLinewidth()) * devScale);
        bool clp = painter->hasClipping();
        painter->save();
        painter->setPen(QPen(canvas()->palette().color(QPalette::Active, QPalette::WindowText),
                             lw, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter->setBrush(Qt::NoBrush);
        painter->setClipping(false);
        // Unify screen and print on the same inset 0.5*lw centerline rectangle inside rect so
        // screen preview (including 160% zoom) and 100%/600-DPI exports align 1:1.
        const double halfLw = 0.5 * lw;
        const QRectF br(double(rect.left()) + halfLw, double(rect.top()) + halfLw,
                        qMax(1.0, double(rect.width()) - lw),
                        qMax(1.0, double(rect.height()) - lw));
        const bool forceFrame = (pfilter.options() & QwtPlotPrintFilter::PrintFrameWithScales);
        const bool showLeft = g->isAxisBackboneVisible(QwtPlot::yLeft) || forceFrame;
        const bool showRight = g->isAxisBackboneVisible(QwtPlot::yRight) || forceFrame;
        const bool showBottom = g->isAxisBackboneVisible(QwtPlot::xBottom) || forceFrame;
        const bool showTop = g->isAxisBackboneVisible(QwtPlot::xTop) || forceFrame;

        QColor gapBg = canvasBackground();
        if (!gapBg.isValid() || gapBg.alpha() == 0)
            gapBg = canvas()->palette().color(QPalette::Window);
        if (!gapBg.isValid() || gapBg.alpha() == 0)
            gapBg = Qt::white;
        const double eraseW = qMax(lw, double(canvas()->lineWidth()) * devScale) + 3.0 * devScale;
        const double gap = 4.0 * devScale;

        auto drawVEdge = [&](double xEdge, int axisId, int mirrorAxisId) {
            Graph::AxisBreakSpec brk = g->axisBreak(axisId);
            int mapAxis = axisId;
            if (!brk.enabled && !hasVisibleItemOnAxis(axisId) && g->axisBreak(mirrorAxisId).enabled) {
                brk = g->axisBreak(mirrorAxisId);
                mapAxis = mirrorAxisId;
            }
            const double y0 = br.top();
            const double y1 = br.bottom();
            if (brk.enabled) {
                const double brkPx = map[mapAxis].xTransform(brk.breakFrom);
                if (brkPx > y0 + gap + 4.0 * devScale && brkPx < y1 - gap - 4.0 * devScale) {
                    painter->save();
                    painter->setPen(QPen(gapBg, eraseW, Qt::SolidLine, Qt::FlatCap));
                    painter->drawLine(QPointF(xEdge, brkPx - gap), QPointF(xEdge, brkPx + gap));
                    painter->setPen(QPen(canvas()->palette().color(QPalette::Active,
                                                                   QPalette::WindowText),
                                         lw, Qt::SolidLine, Qt::FlatCap));
                    painter->drawLine(QPointF(xEdge, y0 - halfLw), QPointF(xEdge, brkPx - gap));
                    painter->drawLine(QPointF(xEdge, brkPx + gap), QPointF(xEdge, y1 + halfLw));
                    painter->restore();
                    return;
                }
            }
            painter->drawLine(QPointF(xEdge, y0), QPointF(xEdge, y1));
        };

        auto drawHEdge = [&](double yEdge, int axisId, int mirrorAxisId) {
            Graph::AxisBreakSpec brk = g->axisBreak(axisId);
            int mapAxis = axisId;
            if (!brk.enabled && !hasVisibleItemOnAxis(axisId) && g->axisBreak(mirrorAxisId).enabled) {
                brk = g->axisBreak(mirrorAxisId);
                mapAxis = mirrorAxisId;
            }
            const double x0 = br.left();
            const double x1 = br.right();
            if (brk.enabled) {
                const double brkPx = map[mapAxis].xTransform(brk.breakFrom);
                if (brkPx > x0 + gap + 4.0 * devScale && brkPx < x1 - gap - 4.0 * devScale) {
                    painter->save();
                    painter->setPen(QPen(gapBg, eraseW, Qt::SolidLine, Qt::FlatCap));
                    painter->drawLine(QPointF(brkPx - gap, yEdge), QPointF(brkPx + gap, yEdge));
                    painter->setPen(QPen(canvas()->palette().color(QPalette::Active,
                                                                   QPalette::WindowText),
                                         lw, Qt::SolidLine, Qt::FlatCap));
                    painter->drawLine(QPointF(x0 - halfLw, yEdge), QPointF(brkPx - gap, yEdge));
                    painter->drawLine(QPointF(brkPx + gap, yEdge), QPointF(x1 + halfLw, yEdge));
                    painter->restore();
                    return;
                }
            }
            painter->drawLine(QPointF(x0, yEdge), QPointF(x1, yEdge));
        };

        const bool anyBreak = g->axisBreak(QwtPlot::yLeft).enabled
                || g->axisBreak(QwtPlot::yRight).enabled
                || g->axisBreak(QwtPlot::xBottom).enabled
                || g->axisBreak(QwtPlot::xTop).enabled;

        if (showLeft && showRight && showBottom && showTop && !anyBreak) {
            painter->drawRect(br);
        } else {
            if (showLeft)
                drawVEdge(br.left(), QwtPlot::yLeft, QwtPlot::yRight);
            if (showRight)
                drawVEdge(br.right(), QwtPlot::yRight, QwtPlot::yLeft);
            if (showTop)
                drawHEdge(br.top(), QwtPlot::xTop, QwtPlot::xBottom);
            if (showBottom)
                drawHEdge(br.bottom(), QwtPlot::xBottom, QwtPlot::xTop);
            if (anyBreak)
                drawAxisBreakSlashes(painter, rect, map, forceFrame);
        }
        painter->restore();
        painter->setClipping(clp);
    }

    if (dataFront) {
        emitSvgClip(false); // these symbols stand out of the canvas
        drawEdgeDataSymbols(painter, rect, map, edgeInner);
    }

    if (g && !g->curveLabelSpecs().isEmpty()) {
        emitSvgClip(true);
        const double devScale = axisDecorationScale(painter);
        const QRect clipR = rect.adjusted(-2, -2, 2, 2);
        painter->save();
        painter->setClipRect(rect);

        const int nCurves = g->curves();
        const int xOffset = qMax(4, qRound(5.0 * devScale));
        const int yOffset = qMax(4, qRound(5.0 * devScale));
        const int pad = qMax(2, qRound(2.0 * devScale));
        // Share collision history across ALL curves so Curve 1 labels do not collide
        // with Curve 0 labels or with visible error bar stems/caps.
        QList<QRectF> placed;
        QList<QRectF> errorBarObstacles;
        for (int ci = 0; ci < nCurves; ++ci) {
            if (g->curveType(ci) != Graph::ErrorBars)
                continue;
            const auto *eb = dynamic_cast<const QwtErrorPlotCurve *>(g->curve(ci));
            if (!eb || !eb->isVisible() || eb->isBand())
                continue;
            const QwtScaleMap &exMap = map[eb->xAxis()];
            const QwtScaleMap &eyMap = map[eb->yAxis()];
            const bool vert = (eb->direction() == QwtErrorPlotCurve::Vertical);
            const double halfCap = qMax(2.0, 0.5 * double(eb->capLength()) * devScale);
            const QwtArray<double> &errs = eb->errors();
            const int nErr = qMin(eb->dataSize(), errs.size());
            for (int ei = 0; ei < nErr; ++ei) {
                const double exv = eb->x(ei);
                const double eyv = eb->y(ei);
                const double ev = errs.at(ei);
                if (!std::isfinite(exv) || !std::isfinite(eyv) || !std::isfinite(ev))
                    continue;
                if (vert) {
                    const double px = exMap.xTransform(exv);
                    const double yHi = eb->plusSide() ? eyv + ev : eyv;
                    const double yLo = eb->minusSide() ? eyv - ev : eyv;
                    const double py1 = eyMap.xTransform(yHi);
                    const double py2 = eyMap.xTransform(yLo);
                    if (!std::isfinite(px) || !std::isfinite(py1) || !std::isfinite(py2))
                        continue;
                    errorBarObstacles.append(QRectF(px - halfCap, qMin(py1, py2), 2.0 * halfCap,
                                                    qAbs(py2 - py1)));
                } else {
                    const double py = eyMap.xTransform(eyv);
                    const double xHi = eb->plusSide() ? exv + ev : exv;
                    const double xLo = eb->minusSide() ? exv - ev : exv;
                    const double px1 = exMap.xTransform(xHi);
                    const double px2 = exMap.xTransform(xLo);
                    if (!std::isfinite(py) || !std::isfinite(px1) || !std::isfinite(px2))
                        continue;
                    errorBarObstacles.append(QRectF(qMin(px1, px2), py - halfCap, qAbs(px2 - px1),
                                                    2.0 * halfCap));
                }
            }
        }
        for (int ci = 0; ci < nCurves; ++ci) {
            const Graph::CurveLabelSpec spec = g->curveLabelSpec(ci);
            if (!spec.enabled)
                continue;
            QwtPlotCurve *cv = g->curve(ci);
            if (!cv || !cv->isVisible() || cv->dataSize() <= 0)
                continue;
            if (g->curveType(ci) == Graph::ErrorBars)
                continue;
            DataCurve *dc = dynamic_cast<DataCurve *>(cv);

            QFont fnt = painter->font();
            if (!spec.fontFamily.trimmed().isEmpty())
                fnt.setFamily(spec.fontFamily.trimmed());
            fnt.setBold(spec.bold);
            fnt.setItalic(spec.italic);
            const double pt = double(spec.fontSize > 0 ? spec.fontSize : 9);
            fnt.setPointSizeF(qBound(4.0, pt * devScale, 96.0));
            painter->setFont(fnt);
            const QColor penCol = (spec.color.isValid() && spec.color.alpha() > 0)
                    ? spec.color
                    : cv->pen().color();
            painter->setPen(penCol.isValid() ? penCol : QColor(Qt::black));

            Table *lblTbl = (spec.format == 3 && dc) ? dc->table() : nullptr;
            int lblColIdx = -1;
            if (lblTbl) {
                if (!spec.labelColumn.trimmed().isEmpty())
                    lblColIdx = lblTbl->colIndex(spec.labelColumn.trimmed());
                if (lblColIdx < 0) {
                    for (int c = 0; c < lblTbl->numCols(); ++c) {
                        const Column *colPtr = lblTbl->column(c);
                        if (colPtr && colPtr->property("_tg_label_role").toBool()) {
                            lblColIdx = c;
                            break;
                        }
                    }
                }
            }

            const QFontMetrics fm(fnt);
            const QwtScaleMap &xMap = map[cv->xAxis()];
            const QwtScaleMap &yMap = map[cv->yAxis()];
            const int nPts = cv->dataSize();

            for (int pi = 0; pi < nPts; ++pi) {
                if (dc && dc->isPointMasked(pi))
                    continue;
                double xv = cv->x(pi);
                double yv = cv->y(pi);
                // The label shows the point's own value; on a stacked bar only its position moves
                // to the top of the stack (cumulative / 100 %), so keep the data values apart.
                const double dataXv = xv;
                const double dataYv = yv;
                // A horizontal bar's value is its X (Y is the category).
                double ownValue = dataYv;
                if (const auto *bc = dynamic_cast<const QwtBarCurve *>(cv)) {
                    if (bc->orientation() == QwtBarCurve::Horizontal)
                        ownValue = dataXv;
                    if (bc->isStacked() && bc->stackMode() != QwtBarCurve::StackPrecomputed) {
                        double baseVal = 0.0, topVal = 0.0;
                        if (bc->stackedValueRange(pi, baseVal, topVal)) {
                            if (bc->orientation() == QwtBarCurve::Vertical)
                                yv = topVal;
                            else
                                xv = topVal;
                        }
                    }
                }
                if (!std::isfinite(xv) || !std::isfinite(yv))
                    continue;
                const double px = xMap.xTransform(xv);
                const double py = yMap.xTransform(yv);
                if (!std::isfinite(px) || !std::isfinite(py))
                    continue;
                if (!clipR.contains(QPoint(qRound(px), qRound(py))))
                    continue;

                QString text;
                if (spec.format == 1) {
                    text = QStringLiteral("(%1, %2)")
                                   .arg(QString::number(dataXv, 'g', 5),
                                        QString::number(dataYv, 'g', 5));
                } else if (spec.format == 2) {
                    text = QString::number(pi + 1);
                } else if (spec.format == 3) {
                    if (lblTbl && lblColIdx >= 0) {
                        int row = dc ? dc->tableRow(pi) : pi;
                        if (row < 0 && dc)
                            row = dc->startRow() + pi;
                        if (row >= 0 && row < lblTbl->numRows())
                            text = lblTbl->text(row, lblColIdx).trimmed();
                    }
                    if (text.isEmpty())
                        continue;
                } else {
                    text = QString::number(ownValue, 'g', 5);
                }

                // Clear any attached non-band error bar extents at this point
                double anchorTopY = py;
                double anchorBotY = py;
                double anchorLeftX = px;
                double anchorRightX = px;
                if (dc) {
                    for (DataCurve *ebBase : dc->errorBarsList()) {
                        const auto *eb = dynamic_cast<const QwtErrorPlotCurve *>(ebBase);
                        if (!eb || !eb->isVisible() || eb->isBand())
                            continue;
                        const QwtArray<double> &errs = eb->errors();
                        if (pi >= eb->dataSize() || pi >= errs.size())
                            continue;
                        const double ev = errs.at(pi);
                        if (!std::isfinite(ev))
                            continue;
                        if (eb->direction() == QwtErrorPlotCurve::Vertical) {
                            const double ey = eb->y(pi);
                            if (std::isfinite(ey)) {
                                const double yHi = eb->plusSide() ? ey + ev : ey;
                                const double yLo = eb->minusSide() ? ey - ev : ey;
                                const double py1 = yMap.xTransform(yHi);
                                const double py2 = yMap.xTransform(yLo);
                                if (std::isfinite(py1) && std::isfinite(py2)) {
                                    anchorTopY = qMin(anchorTopY, qMin(py1, py2));
                                    anchorBotY = qMax(anchorBotY, qMax(py1, py2));
                                }
                            }
                        } else {
                            const double ex = eb->x(pi);
                            if (std::isfinite(ex)) {
                                const double xHi = eb->plusSide() ? ex + ev : ex;
                                const double xLo = eb->minusSide() ? ex - ev : ex;
                                const double px1 = xMap.xTransform(xHi);
                                const double px2 = xMap.xTransform(xLo);
                                if (std::isfinite(px1) && std::isfinite(px2)) {
                                    anchorLeftX = qMin(anchorLeftX, qMin(px1, px2));
                                    anchorRightX = qMax(anchorRightX, qMax(px1, px2));
                                }
                            }
                        }
                    }
                }

                const QRect br = fm.boundingRect(text);
                auto hasOverlap = [&](const QRectF &cand) -> bool {
                    const QRectF padded = cand.adjusted(-pad, -pad, pad, pad);
                    for (const QRectF &prev : placed) {
                        if (prev.intersects(padded))
                            return true;
                    }
                    for (const QRectF &er : errorBarObstacles) {
                        if (er.intersects(cand.adjusted(-1.0, -1.0, 1.0, 1.0)))
                            return true;
                    }
                    return false;
                };
                auto clampAndCheck = [&](double candX, double candY, QRectF *outRect) -> bool {
                    const double bx = qBound(
                            double(rect.left() + 2), candX + double(spec.offsetX) * devScale,
                            qMax(double(rect.left() + 2), double(rect.right() - br.width() - 2)));
                    const double by = qBound(
                            double(rect.top() + 2), candY + double(spec.offsetY) * devScale,
                            qMax(double(rect.top() + 2), double(rect.bottom() - br.height() - 2)));
                    const QRectF lr(bx, by, double(br.width()), double(br.height()));
                    if (hasOverlap(lr))
                        return false;
                    *outRect = lr;
                    return true;
                };

                const double tx = px - 0.5 * double(br.width());
                QRectF labelRect;
                bool okPlace = false;
                switch (spec.position) {
                case Graph::CurveLabelSpec::PosAbove:
                    okPlace = clampAndCheck(tx, anchorTopY - yOffset - double(br.height()),
                                            &labelRect);
                    break;
                case Graph::CurveLabelSpec::PosBelow:
                    okPlace = clampAndCheck(tx, anchorBotY + yOffset, &labelRect);
                    break;
                case Graph::CurveLabelSpec::PosLeft:
                    okPlace = clampAndCheck(anchorLeftX - xOffset - double(br.width()),
                                            py - 0.5 * double(br.height()), &labelRect);
                    break;
                case Graph::CurveLabelSpec::PosRight:
                    okPlace = clampAndCheck(anchorRightX + xOffset, py - 0.5 * double(br.height()),
                                            &labelRect);
                    break;
                case Graph::CurveLabelSpec::PosCenter:
                    okPlace = clampAndCheck(tx, py - 0.5 * double(br.height()), &labelRect);
                    break;
                case Graph::CurveLabelSpec::PosAutoAbove:
                default: {
                    const double aboveY = anchorTopY - yOffset - double(br.height());
                    if (aboveY >= double(rect.top() + 2) && clampAndCheck(tx, aboveY, &labelRect)) {
                        okPlace = true;
                    } else if (clampAndCheck(tx, anchorBotY + yOffset, &labelRect)) {
                        okPlace = true;
                    } else if (clampAndCheck(anchorRightX + xOffset, py - 0.5 * double(br.height()),
                                             &labelRect)) {
                        okPlace = true;
                    } else if (clampAndCheck(anchorLeftX - xOffset - double(br.width()),
                                             py - 0.5 * double(br.height()), &labelRect)) {
                        okPlace = true;
                    }
                    break;
                }
                }
                if (!okPlace)
                    continue;

                painter->drawText(QPointF(labelRect.left(), labelRect.top() + fm.ascent()), text);
                placed.append(labelRect);
            }
        }

        painter->restore();
    }

    if (g && isScreenWidgetPainter(painter)) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setClipRect(rect.adjusted(-6, -6, 6, 6));

        // 1. Optional subtle passive hover ring on hovered vertex
        if (d_hover_curve_key >= 0 && d_hover_point_index >= 0) {
            QwtPlotCurve *hovCurve =
                    dynamic_cast<QwtPlotCurve *>(d_curves.value(d_hover_curve_key, nullptr));
            const DataCurve *hovDc = dynamic_cast<const DataCurve *>(hovCurve);
            if (hovCurve && !isNonVertexSpecialtyCurve(hovCurve) && hovCurve->isVisible()
                && d_hover_point_index < hovCurve->dataSize()
                && !(hovDc && hovDc->isPointMasked(d_hover_point_index))) {
                const double hx = map[hovCurve->xAxis()].xTransform(hovCurve->x(d_hover_point_index));
                const double hy = map[hovCurve->yAxis()].xTransform(hovCurve->y(d_hover_point_index));
                if (std::isfinite(hx) && std::isfinite(hy)
                    && rect.adjusted(-4, -4, 4, 4).contains(QPoint(qRound(hx), qRound(hy)))) {
                    QColor c = hovCurve->pen().color();
                    if (!c.isValid() || c.alpha() == 0)
                        c = hovCurve->symbol().pen().color();
                    if (!c.isValid() || c.alpha() == 0)
                        c = QColor(30, 102, 184);
                    const double r = qMax(5.0, 0.5 * double(hovCurve->symbol().size().width()) + 3.0);
                    painter->setBrush(Qt::NoBrush);
                    painter->setPen(QPen(QColor(255, 255, 255, 220), 3.0));
                    painter->drawEllipse(QPointF(hx, hy), r, r);
                    QColor ring = c;
                    ring.setAlpha(210);
                    painter->setPen(QPen(ring, 1.5));
                    painter->drawEllipse(QPointF(hx, hy), r, r);
                }
            }
        }

        // 2. OriginPro-style curve selection square handles (~10 sampled vertices) + vertex double-ring
        const Graph::GraphSelection sel = g->currentSelection();
        if ((sel.kind == Graph::GraphSelection::Curve
             || sel.kind == Graph::GraphSelection::ErrorBars)
            && sel.primaryId >= 0 && sel.primaryId < g->curves()) {
            QwtPlotCurve *selCurve = g->curve(sel.primaryId);
            if (QwtErrorPlotCurve *errC = dynamic_cast<QwtErrorPlotCurve *>(selCurve)) {
                if (errC->masterCurve())
                    selCurve = errC->masterCurve();
            }
            const DataCurve *selDc = dynamic_cast<const DataCurve *>(selCurve);
            if (selCurve && !isNonVertexSpecialtyCurve(selCurve) && selCurve->isVisible()
                && selCurve->dataSize() > 0) {
                QColor accent = selCurve->pen().color();
                if (!accent.isValid() || accent.alpha() == 0 || accent.lightness() > 235)
                    accent = selCurve->symbol().pen().color();
                if (!accent.isValid() || accent.alpha() == 0 || accent.lightness() > 235)
                    accent = QColor(30, 102, 184);

                const QwtScaleMap &xMap = map[selCurve->xAxis()];
                const QwtScaleMap &yMap = map[selCurve->yAxis()];
                const QRect visBox = rect.adjusted(-4, -4, 4, 4);
                QVector<QPointF> visPts;
                const int nPts = selCurve->dataSize();
                visPts.reserve(qMin(nPts, 256));
                const int stride = qMax(1, nPts / 500);
                Column *selXCol = nullptr;
                Column *selYCol = nullptr;
                const bool selHasMasks = selDc && selDc->hasAnyMaskedPoints();
                if (selHasMasks)
                    selDc->resolveColumns(selXCol, selYCol);
                for (int idx = 0; idx < nPts; idx += stride) {
                    if (selHasMasks && selDc->isPointMaskedFast(idx, selXCol, selYCol))
                        continue;
                    const double px = xMap.xTransform(selCurve->x(idx));
                    const double py = yMap.xTransform(selCurve->y(idx));
                    if (std::isfinite(px) && std::isfinite(py)
                        && visBox.contains(QPoint(qRound(px), qRound(py)))) {
                        visPts.append(QPointF(px, py));
                    }
                }
                if (nPts > 1 && ((nPts - 1) % stride) != 0
                    && !(selHasMasks && selDc->isPointMaskedFast(nPts - 1, selXCol, selYCol))) {
                    const double px = xMap.xTransform(selCurve->x(nPts - 1));
                    const double py = yMap.xTransform(selCurve->y(nPts - 1));
                    if (std::isfinite(px) && std::isfinite(py)
                        && visBox.contains(QPoint(qRound(px), qRound(py)))) {
                        visPts.append(QPointF(px, py));
                    }
                }

                const int maxHandles = 10;
                const int m = visPts.size();
                if (m > 0) {
                    painter->setBrush(Qt::white);
                    painter->setPen(QPen(accent, 1.3));
                    const double hs = 2.5;
                    if (m <= maxHandles) {
                        for (const QPointF &pt : visPts)
                            painter->drawRect(QRectF(pt.x() - hs, pt.y() - hs, 2.0 * hs, 2.0 * hs));
                    } else {
                        for (int h = 0; h < maxHandles; ++h) {
                            const int k = qRound(double(h) * double(m - 1) / double(maxHandles - 1));
                            const QPointF &pt = visPts[qBound(0, k, m - 1)];
                            painter->drawRect(QRectF(pt.x() - hs, pt.y() - hs, 2.0 * hs, 2.0 * hs));
                        }
                    }
                }

                if (sel.secondaryId >= 0 && sel.secondaryId < nPts
                    && !(selDc && selDc->isPointMasked(sel.secondaryId))) {
                    const double vx = xMap.xTransform(selCurve->x(sel.secondaryId));
                    const double vy = yMap.xTransform(selCurve->y(sel.secondaryId));
                    if (std::isfinite(vx) && std::isfinite(vy)
                        && visBox.contains(QPoint(qRound(vx), qRound(vy)))) {
                        const double symR = 0.5 * double(selCurve->symbol().size().width());
                        const double rInner = qMax(4.5, symR + 2.0);
                        const double rOuter = rInner + 3.0;
                        painter->setBrush(Qt::NoBrush);
                        painter->setPen(QPen(QColor(255, 255, 255, 235), 3.0));
                        painter->drawEllipse(QPointF(vx, vy), rInner, rInner);
                        painter->setPen(QPen(accent, 1.8));
                        painter->drawEllipse(QPointF(vx, vy), rInner, rInner);
                        QColor outerCol = accent;
                        outerCol.setAlpha(185);
                        painter->setPen(QPen(outerCol, 1.2));
                        painter->drawEllipse(QPointF(vx, vy), rOuter, rOuter);
                    }
                }
            }
        } else if (sel.kind == Graph::GraphSelection::ReferenceLine) {
            const QVector<Graph::ReferenceLineSpec> refs = g->referenceLines();
            if (sel.primaryId >= 0 && sel.primaryId < refs.size()) {
                const Graph::ReferenceLineSpec &rspec = refs[sel.primaryId];
                if (rspec.visible && std::isfinite(rspec.value)) {
                    QColor accent = rspec.color.isValid() ? rspec.color : QColor(30, 102, 184);
                    QColor glow = accent;
                    glow.setAlpha(60);
                    const double hs = 3.0;
                    if (rspec.orientation == 0) {
                        const double yPx = map[QwtPlot::yLeft].xTransform(rspec.value);
                        if (std::isfinite(yPx) && yPx >= rect.top() - 2 && yPx <= rect.bottom() + 2) {
                            painter->setPen(QPen(glow, qMax(5.0, rspec.width + 4.0)));
                            painter->drawLine(QPointF(rect.left(), yPx), QPointF(rect.right(), yPx));
                            painter->setBrush(Qt::white);
                            painter->setPen(QPen(accent, 1.4));
                            const double xs[3] = { double(rect.left() + 5),
                                                   0.5 * double(rect.left() + rect.right()),
                                                   double(rect.right() - 5) };
                            for (double xh : xs)
                                painter->drawRect(QRectF(xh - hs, yPx - hs, 2.0 * hs, 2.0 * hs));
                        }
                    } else {
                        const double xPx = map[QwtPlot::xBottom].xTransform(rspec.value);
                        if (std::isfinite(xPx) && xPx >= rect.left() - 2 && xPx <= rect.right() + 2) {
                            painter->setPen(QPen(glow, qMax(5.0, rspec.width + 4.0)));
                            painter->drawLine(QPointF(xPx, rect.top()), QPointF(xPx, rect.bottom()));
                            painter->setBrush(Qt::white);
                            painter->setPen(QPen(accent, 1.4));
                            const double ys[3] = { double(rect.top() + 5),
                                                   0.5 * double(rect.top() + rect.bottom()),
                                                   double(rect.bottom() - 5) };
                            for (double yh : ys)
                                painter->drawRect(QRectF(xPx - hs, yh - hs, 2.0 * hs, 2.0 * hs));
                        }
                    }
                }
            }
        }

        painter->restore();
    }
    emitSvgClip(false);
}

void Plot::setDataInFront(bool on)
{
    if (d_data_in_front == on)
        return;
    d_data_in_front = on;
    updateDataEdgeOverlay();
    if (canvas())
        canvas()->update();
}

bool Plot::dataInFrontApplies() const
{
    if (!d_data_in_front)
        return false;
    const Graph *g = qobject_cast<const Graph *>(parent());
    return g && !g->isTernaryPlot() && !g->isPolarPlot() && !g->isPiePlot()
            && !g->isPoleFigurePlot();
}

QRectF Plot::edgeSymbolInnerRect(const QPainter *painter, const QRect &rect) const
{
    Graph *g = qobject_cast<Graph *>(parent());
    const double devScale = axisDecorationScale(painter);
    // The frame line (axes backbones) is drawn inside rect, lw wide.
    const double frameW =
            (g && g->axesBackbones()) ? qMax(1.0, double(axesLinewidth()) * devScale) : 0.0;
    const double minLen = qMax(1.0, double(minTickLength) * devScale);
    const double majLen = qMax(1.0, double(majTickLength) * devScale);
    auto inwardLen = [&](int axis) -> double {
        if (!axisEnabled(axis))
            return 0.0;
        const ScaleDraw *sd = dynamic_cast<const ScaleDraw *>(axisScaleDraw(axis));
        if (!sd)
            return 0.0;
        const int maj = sd->majorTicksStyle();
        const int mn = sd->minorTicksStyle();
        double len = 0.0;
        if (maj == ScaleDraw::In || maj == ScaleDraw::Both)
            len = majLen;
        if (mn == ScaleDraw::In || mn == ScaleDraw::Both)
            len = qMax(len, minLen);
        return len;
    };
    double left = inwardLen(QwtPlot::yLeft);
    double right = inwardLen(QwtPlot::yRight);
    double bottom = inwardLen(QwtPlot::xBottom);
    const double topLen = inwardLen(QwtPlot::xTop);
    double top = topLen;
    // A colour scale on the right / top axis gets the left / bottom ticks mirrored (drawItems).
    if (g && g->hasColorScaleOnAxis(QwtPlot::yRight))
        right = left;
    if (g && g->hasColorScaleOnAxis(QwtPlot::xTop))
        top = bottom;
    // One extra pixel for the antialiased edge of the frame line and the ticks.
    const double aa = 1.0;
    QRectF inner(QPointF(double(rect.left()) + frameW + left + aa,
                         double(rect.top()) + frameW + top + aa),
                 QPointF(double(rect.right()) - frameW - right - aa,
                         double(rect.bottom()) - frameW - bottom - aa));
    if (!inner.isValid()) {
        // Tiny canvas: every symbol counts as an edge symbol.
        inner = QRectF(QRectF(rect).center(), QSizeF(0.0, 0.0));
    }
    return inner;
}

namespace {
//! Marks for Plot::injectSvgClipPaths(): what follows is clipped to \a clip / the end of that.
void openSvgClip(QPainter *painter, const QPainterPath &clip)
{
    painter->save();
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x01, 0x02, 0x03, 0));
    painter->drawPath(clip);
    painter->restore();
}

void closeSvgClip(QPainter *painter)
{
    painter->save();
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x01, 0x02, 0x04, 0));
    painter->drawRect(QRectF(0.0, 0.0, 1.0, 1.0));
    painter->restore();
}

//! Draws \a item, which was drawn before, once more where it lies over the symbols in \a area.
void redrawInFront(QPainter *painter, const QwtPlotItem *item,
                   const QwtScaleMap map[QwtPlot::axisCnt], const QRect &rect, const QRectF &inner,
                   PlotCurve::EdgeSymbolArea *area)
{
    const QwtScaleMap &xMap = map[item->xAxis()];
    const QwtScaleMap &yMap = map[item->yAxis()];
    const PlotCurve *pc = dynamic_cast<const PlotCurve *>(item);
    QPainterPath clip;
    if (item->rtti() == QwtPlotItem::Rtti_PlotGrid)
        return;
    if (const Legend *legend = dynamic_cast<const Legend *>(item))
        clip = area->symbolsIn(legend->paintedRect(painter, xMap, yMap, rect));
    else if (pc && pc->takesPartInEdgeSymbolPass() && pc->brush().style() == Qt::NoBrush
             && (pc->style() == QwtPlotCurve::Lines || pc->style() == QwtPlotCurve::NoCurve)
             && !pc->testCurveAttribute(QwtPlotCurve::Fitted)
             && pc->dropLineFlags() == PlotCurve::DropLineNone)
        clip = area->symbolsIn(pc, xMap, yMap, inner);
    else
        clip = area->symbolsIn(rect);
    if (clip.isEmpty())
        return;

    PlotCurve::EdgeSymbolPassScope scope(PlotCurve::EdgeSymbolPass::SkipEdge, inner, true, area);
    const bool svg = painter->paintEngine() && painter->paintEngine()->type() == QPaintEngine::SVG;
    if (svg)
        openSvgClip(painter, clip); // QSvgGenerator knows no clipping
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing,
                           item->testRenderHint(QwtPlotItem::RenderAntialiased));
    painter->setClipPath(clip);
    item->draw(painter, xMap, yMap, rect);
    painter->restore();
    if (svg)
        closeSvgClip(painter);
}
} // namespace

void Plot::drawEdgeDataSymbols(QPainter *painter, const QRect &rect,
                               const QwtScaleMap map[axisCnt], const QRectF &inner,
                               bool keepPainterClip) const
{
    if (!painter)
        return;
    // What stands in front of these symbols (a fit curve, a later series, the legend ...) must stay
    // there: it is drawn again, only where the symbols are, and not over the frame line, which it
    // lies under everywhere else. The overlay has nothing to restore.
    Graph *g = qobject_cast<Graph *>(parent());
    const double frameW = g && g->axesBackbones()
            ? qMax(1.0, double(axesLinewidth()) * axisDecorationScale(painter))
            : 0.0;
    PlotCurve::EdgeSymbolArea area(QRectF(rect).adjusted(frameW, frameW, -frameW, -frameW));
    PlotCurve::EdgeSymbolPassScope edgeScope(PlotCurve::EdgeSymbolPass::OnlyEdge, inner,
                                             keepPainterClip, keepPainterClip ? nullptr : &area);
    const QwtPlotItemList &items = itemList();
    for (QwtPlotItem *item : items) {
        if (!item || !item->isVisible())
            continue;
        if (!area.isEmpty())
            redrawInFront(painter, item, map, rect, inner, &area);
        if (item->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        const PlotCurve *pc = dynamic_cast<const PlotCurve *>(item);
        if (!pc || pc->symbol().style() == QwtSymbol::NoSymbol
            || !pc->takesPartInEdgeSymbolPass())
            continue;
        // Skip curves whose symbols all lie well inside (the pass would only transform points).
        const QwtDoubleRect br = pc->boundingRect();
        if (br.isValid()) {
            const QwtScaleMap &xm = map[pc->xAxis()];
            const QwtScaleMap &ym = map[pc->yAxis()];
            const QRectF pr = QRectF(QPointF(xm.xTransform(br.left()), ym.xTransform(br.top())),
                                     QPointF(xm.xTransform(br.right()),
                                             ym.xTransform(br.bottom())))
                                      .normalized();
            const QwtSymbol &sym = pc->symbol();
            double half = 0.5 * double(qMax(sym.size().width(), sym.size().height()));
            if (const DataCurve *dc = dynamic_cast<const DataCurve *>(pc)) {
                if (dc->hasPointColorMap())
                    half = qMax(half, 0.5 * dc->pointColorMap().sizeMaxPx);
            }
            half = (half + qMax(1.0, sym.pen().widthF())) * qMax(1.0, pc->renderPenScale()) + 2.0;
            if (std::isfinite(pr.left()) && std::isfinite(pr.right()) && std::isfinite(pr.top())
                && std::isfinite(pr.bottom())
                && inner.adjusted(half, half, -half, -half).contains(pr))
                continue;
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing,
                               item->testRenderHint(QwtPlotItem::RenderAntialiased));
        pc->draw(painter, map[pc->xAxis()], map[pc->yAxis()], rect);
        painter->restore();
    }
}

bool Plot::hasAnyAxisBreak() const
{
    Graph *g = qobject_cast<Graph *>(parent());
    if (!g || g->isTernaryPlot() || g->isPolarPlot() || g->isPiePlot() || !g->axesBackbones())
        return false;
    return g->axisBreak(QwtPlot::yLeft).enabled || g->axisBreak(QwtPlot::yRight).enabled
            || g->axisBreak(QwtPlot::xBottom).enabled || g->axisBreak(QwtPlot::xTop).enabled;
}

void Plot::drawAxisBreakSlashes(QPainter *painter, const QRect &rect,
                                const QwtScaleMap map[axisCnt], bool forceFrame) const
{
    if (!painter || !canvas() || !hasAnyAxisBreak())
        return;
    Graph *g = qobject_cast<Graph *>(parent());
    const double devScale = axisDecorationScale(painter);
    const double lw = qMax(1.0, double(axesLinewidth()) * devScale);
    const double halfLw = 0.5 * lw;
    const QRectF br(double(rect.left()) + halfLw, double(rect.top()) + halfLw,
                    qMax(1.0, double(rect.width()) - lw),
                    qMax(1.0, double(rect.height()) - lw));
    const double gap = 4.0 * devScale;
    const double slashDx = 5.0 * devScale;
    const double slashDy = 3.0 * devScale;

    const bool showLeft = g->isAxisBackboneVisible(QwtPlot::yLeft) || forceFrame;
    const bool showRight = g->isAxisBackboneVisible(QwtPlot::yRight) || forceFrame;
    const bool showBottom = g->isAxisBackboneVisible(QwtPlot::xBottom) || forceFrame;
    const bool showTop = g->isAxisBackboneVisible(QwtPlot::xTop) || forceFrame;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(canvas()->palette().color(QPalette::Active, QPalette::WindowText), lw,
                         Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    painter->setBrush(Qt::NoBrush);

    auto drawVSlashes = [&](double xEdge, int axisId, int mirrorAxisId) {
        Graph::AxisBreakSpec brk = g->axisBreak(axisId);
        int mapAxis = axisId;
        if (!brk.enabled && !hasVisibleItemOnAxis(axisId) && g->axisBreak(mirrorAxisId).enabled) {
            brk = g->axisBreak(mirrorAxisId);
            mapAxis = mirrorAxisId;
        }
        if (!brk.enabled)
            return;
        const double brkPx = map[mapAxis].xTransform(brk.breakFrom);
        if (brkPx > br.top() + gap + 4.0 * devScale
            && brkPx < br.bottom() - gap - 4.0 * devScale) {
            painter->drawLine(QPointF(xEdge - slashDx, brkPx - gap + slashDy),
                              QPointF(xEdge + slashDx, brkPx - gap - slashDy));
            painter->drawLine(QPointF(xEdge - slashDx, brkPx + gap + slashDy),
                              QPointF(xEdge + slashDx, brkPx + gap - slashDy));
        }
    };

    auto drawHSlashes = [&](double yEdge, int axisId, int mirrorAxisId) {
        Graph::AxisBreakSpec brk = g->axisBreak(axisId);
        int mapAxis = axisId;
        if (!brk.enabled && !hasVisibleItemOnAxis(axisId) && g->axisBreak(mirrorAxisId).enabled) {
            brk = g->axisBreak(mirrorAxisId);
            mapAxis = mirrorAxisId;
        }
        if (!brk.enabled)
            return;
        const double brkPx = map[mapAxis].xTransform(brk.breakFrom);
        if (brkPx > br.left() + gap + 4.0 * devScale
            && brkPx < br.right() - gap - 4.0 * devScale) {
            painter->drawLine(QPointF(brkPx - gap - slashDy, yEdge + slashDx),
                              QPointF(brkPx - gap + slashDy, yEdge - slashDx));
            painter->drawLine(QPointF(brkPx + gap - slashDy, yEdge + slashDx),
                              QPointF(brkPx + gap + slashDy, yEdge - slashDx));
        }
    };

    if (showLeft)
        drawVSlashes(br.left(), QwtPlot::yLeft, QwtPlot::yRight);
    if (showRight)
        drawVSlashes(br.right(), QwtPlot::yRight, QwtPlot::yLeft);
    if (showTop)
        drawHSlashes(br.top(), QwtPlot::xTop, QwtPlot::xBottom);
    if (showBottom)
        drawHSlashes(br.bottom(), QwtPlot::xBottom, QwtPlot::xTop);

    painter->restore();
}

void Plot::updateDataEdgeOverlay()
{
    QWidget *ov = d_data_edge_overlay;
    if (!ov)
        return;
    QwtPlotCanvas *cv = canvas();
    const bool drawData = dataInFrontApplies();
    const bool drawBreaks = hasAnyAxisBreak();
    if (!cv || (!drawData && !drawBreaks)) {
        ov->hide();
        return;
    }
    // Room outside the canvas for the largest symbol (half size + outline) and/or break slashes.
    const double zoom = qBound(0.25, d_display_font_scale, 4.0);
    double halfMax = drawBreaks ? (6.0 + double(axesLinewidth())) : 0.0;
    if (drawData) {
        for (QwtPlotItem *item : itemList()) {
            if (!item || item->rtti() != QwtPlotItem::Rtti_PlotCurve)
                continue;
            const PlotCurve *pc = dynamic_cast<const PlotCurve *>(item);
            if (!pc || pc->symbol().style() == QwtSymbol::NoSymbol)
                continue;
            const QwtSymbol &sym = pc->symbol();
            const double outline = qMax(1.0, sym.pen().widthF());
            double half = 0.5 * double(qMax(sym.size().width(), sym.size().height())) + outline;
            if (const DataCurve *dc = dynamic_cast<const DataCurve *>(pc)) {
                if (dc->hasPointColorMap())
                    half = qMax(half, 0.5 * dc->pointColorMap().sizeMaxPx + outline);
            }
            halfMax = qMax(halfMax, half);
        }
    }
    const int pad = qMax(4, int(std::ceil(halfMax * zoom)) + 3);
    const QRect geom = cv->geometry().adjusted(-pad, -pad, pad, pad);
    if (ov->geometry() != geom)
        ov->setGeometry(geom);
    ov->show();
    ov->raise();
    ov->update();
}

void Plot::drawInwardTicks(QPainter *painter, const QRect &rect, const QwtScaleMap &map, int axis,
                           bool min, bool maj) const
{
    int x1 = rect.left();
    int x2 = rect.right();
    int y1 = rect.top();
    int y2 = rect.bottom();

    QPalette pal = axisWidget(axis)->palette();
    QColor color = pal.color(QPalette::Active, QPalette::WindowText);

    const double tickScale = axisDecorationScale(painter);
    const double tickPw = qMax(1.0, double(ticksLinewidth()) * tickScale);
    const int effMinTick = qMax(1, qRound(double(minTickLength) * tickScale));
    const int effMajTick = qMax(1, qRound(double(majTickLength) * tickScale));

    QVector<QRect> framedCalloutBoxes;
    if (const Graph *g = qobject_cast<const Graph *>(parent())) {
        Graph *mg = const_cast<Graph *>(g);
        const int cw = (canvas() && canvas()->width() > 0) ? canvas()->width() : qMax(1, rect.width());
        const int ch = (canvas() && canvas()->height() > 0) ? canvas()->height() : qMax(1, rect.height());
        const double sx = double(qMax(1, rect.width())) / double(qMax(1, cw));
        const double sy = double(qMax(1, rect.height())) / double(qMax(1, ch));
        const QVector<int> tKeys = mg->textMarkerKeys();
        for (int tid : tKeys) {
            Legend *tm = mg->textMarker(tid);
            if (!tm || !tm->isVisible() || tm->frameStyle() == Legend::None
                || tm->text().trimmed().isEmpty()) {
                continue;
            }
            const QRect wr = tm->rect();
            if (!wr.isEmpty()) {
                framedCalloutBoxes.append(QRect(rect.left() + qRound(wr.left() * sx) - 1,
                                                rect.top() + qRound(wr.top() * sy) - 1,
                                                qRound(wr.width() * sx) + 2,
                                                qRound(wr.height() * sy) + 2));
            }
        }
    }
    auto hitsFramedCallout = [&](int lx0, int ly0, int lx1, int ly1) -> bool {
        if (framedCalloutBoxes.isEmpty())
            return false;
        const QRect segBox(QPoint(qMin(lx0, lx1), qMin(ly0, ly1)),
                           QPoint(qMax(lx0, lx1), qMax(ly0, ly1)));
        for (const QRect &cb : framedCalloutBoxes) {
            if (cb.intersects(segBox))
                return true;
        }
        return false;
    };

    painter->save();
    painter->setPen(QPen(color, tickPw, Qt::SolidLine));

    QwtScaleDiv *scDiv = (QwtScaleDiv *)axisScaleDiv(axis);
    const QwtValueList minTickList = scDiv->ticks(QwtScaleDiv::MinorTick);
    int minTicks = (int)minTickList.count();

    const QwtValueList medTickList = scDiv->ticks(QwtScaleDiv::MediumTick);
    int medTicks = (int)medTickList.count();

    const QwtValueList majTickList = scDiv->ticks(QwtScaleDiv::MajorTick);
    int majTicks = (int)majTickList.count();

    int j, x, y, low, high;
    switch (axis) {
    case QwtPlot::yLeft:
        x = x1;
        low = y1;
        if (axisEnabled(QwtPlot::xTop))
            low += 1;
        high = y2;
        if (axisEnabled(QwtPlot::xBottom))
            high -= 1;
        if (min) {
            for (j = 0; j < minTicks; j++) {
                y = map.transform(minTickList[j]);
                if (y >= low && y <= high && !hitsFramedCallout(x, y, x + effMinTick, y))
                    QwtPainter::drawLine(painter, x, y, x + effMinTick, y);
            }
            for (j = 0; j < medTicks; j++) {
                y = map.transform(medTickList[j]);
                if (y >= low && y <= high && !hitsFramedCallout(x, y, x + effMinTick, y))
                    QwtPainter::drawLine(painter, x, y, x + effMinTick, y);
            }
        }

        if (maj) {
            for (j = 0; j < majTicks; j++) {
                y = map.transform(majTickList[j]);
                if (y >= low && y <= high && !hitsFramedCallout(x, y, x + effMajTick, y))
                    QwtPainter::drawLine(painter, x, y, x + effMajTick, y);
            }
        }
        break;

    case QwtPlot::yRight: {
        x = x2;
        low = y1;
        if (axisEnabled(QwtPlot::xTop))
            low += 1;
        high = y2;
        if (axisEnabled(QwtPlot::xBottom))
            high -= 1;
        if (min) {
            for (j = 0; j < minTicks; j++) {
                y = map.transform(minTickList[j]);
                if (y >= low && y <= high && !hitsFramedCallout(x, y, x - effMinTick, y))
                    QwtPainter::drawLine(painter, x, y, x - effMinTick, y);
            }
            for (j = 0; j < medTicks; j++) {
                y = map.transform(medTickList[j]);
                if (y >= low && y <= high && !hitsFramedCallout(x, y, x - effMinTick, y))
                    QwtPainter::drawLine(painter, x, y, x - effMinTick, y);
            }
        }

        if (maj) {
            for (j = 0; j < majTicks; j++) {
                y = map.transform(majTickList[j]);
                if (y >= low && y <= high && !hitsFramedCallout(x, y, x - effMajTick, y))
                    QwtPainter::drawLine(painter, x, y, x - effMajTick, y);
            }
        }
    } break;

    case QwtPlot::xBottom:
        y = y2;
        low = x1;
        if (axisEnabled(QwtPlot::yLeft))
            low += 1;
        high = x2;
        if (axisEnabled(QwtPlot::yRight))
            high -= 1;
        if (min) {
            for (j = 0; j < minTicks; j++) {
                x = map.transform(minTickList[j]);
                if (x >= low && x <= high && !hitsFramedCallout(x, y, x, y - effMinTick))
                    QwtPainter::drawLine(painter, x, y, x, y - effMinTick);
            }
            for (j = 0; j < medTicks; j++) {
                x = map.transform(medTickList[j]);
                if (x >= low && x <= high && !hitsFramedCallout(x, y, x, y - effMinTick))
                    QwtPainter::drawLine(painter, x, y, x, y - effMinTick);
            }
        }

        if (maj) {
            for (j = 0; j < majTicks; j++) {
                x = map.transform(majTickList[j]);
                if (x >= low && x <= high && !hitsFramedCallout(x, y, x, y - effMajTick))
                    QwtPainter::drawLine(painter, x, y, x, y - effMajTick);
            }
        }
        break;

    case QwtPlot::xTop:
        y = y1;
        low = x1;
        if (axisEnabled(QwtPlot::yLeft))
            low += 1;
        high = x2;
        if (axisEnabled(QwtPlot::yRight))
            high -= 1;

        if (min) {
            for (j = 0; j < minTicks; j++) {
                x = map.transform(minTickList[j]);
                if (x >= low && x <= high && !hitsFramedCallout(x, y, x, y + effMinTick))
                    QwtPainter::drawLine(painter, x, y, x, y + effMinTick);
            }
            for (j = 0; j < medTicks; j++) {
                x = map.transform(medTickList[j]);
                if (x >= low && x <= high && !hitsFramedCallout(x, y, x, y + effMinTick))
                    QwtPainter::drawLine(painter, x, y, x, y + effMinTick);
            }
        }

        if (maj) {
            for (j = 0; j < majTicks; j++) {
                x = map.transform(majTickList[j]);
                if (x >= low && x <= high && !hitsFramedCallout(x, y, x, y + effMajTick))
                    QwtPainter::drawLine(painter, x, y, x, y + effMajTick);
            }
        }
        break;
    }
    painter->restore();
}

void Plot::setAxesLinewidth(int width)
{
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        QwtScaleWidget *scale = (QwtScaleWidget *)this->axisWidget(i);
        if (scale) {
            scale->setPenWidth(width);
            scale->repaint();
        }
    }
    syncTickPenWidths();
}

int Plot::axesLinewidth() const
{
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        const QwtScaleWidget *scale = this->axisWidget(axis);
        if (scale)
            return scale->penWidth();
    }
    return 0;
}

int Plot::ticksLinewidth() const
{
    return d_ticks_linewidth > 0 ? d_ticks_linewidth : qMax(1, axesLinewidth());
}

void Plot::setTicksLinewidth(int width)
{
    d_ticks_linewidth = qMax(0, width);
    syncTickPenWidths();
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        if (QwtScaleWidget *scale = axisWidget(i))
            scale->update();
    }
}

void Plot::syncTickPenWidths() const
{
    // 外向き目盛りは軸ウィジェットのペン (= 枠線の太さ) で描かれるので、ScaleDraw には
    // 「目盛線 / 枠線」の倍率を渡す。ScaleDraw は書式変更などで作り直されるため、描画の
    // 直前 (eventFilter の Paint と printScale) にも毎回合わせ直す。
    const int axisW = qMax(1, axesLinewidth());
    const double scale = double(ticksLinewidth()) / double(axisW);
    for (int i = 0; i < QwtPlot::axisCnt; i++) {
        if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(
                    const_cast<QwtScaleDraw *>(axisScaleDraw(i))))
            sd->setTickPenScale(scale);
    }
}

int Plot::minorTickLength() const
{
    return minTickLength;
}

int Plot::majorTickLength() const
{
    return majTickLength;
}

void Plot::setTickLength(int minLength, int majLength)
{
    if (majTickLength == majLength && minTickLength == minLength)
        return;

    majTickLength = majLength;
    minTickLength = minLength;
}

void Plot::setAxisScaleEngine(int axis, QwtScaleEngine *engine)
{
    // QwtScaleWidget::setScaleDiv() ignores a new transformation if the ticks and the type are the
    // same, and all breaks and linked scales have the type Other. A linear one in its place makes
    // the next updateAxes() hand over the new transformation.
    QwtScaleDraw *sd = (engine && axisValid(axis)) ? axisScaleDraw(axis) : nullptr;
    const QwtScaleTransformation *before = sd ? sd->map().transformation() : nullptr;
    if (before && before->type() == QwtScaleTransformation::Other) {
        const std::unique_ptr<QwtScaleTransformation> after(engine->transformation());
        bool moved = false;
        if (after && after->type() == QwtScaleTransformation::Other) {
            const QwtScaleDiv &div = sd->scaleDiv();
            const double lo = div.lowerBound();
            const double hi = div.upperBound();
            for (int type = 0; type < QwtScaleDiv::NTickTypes; ++type) {
                for (double v : div.ticks(type)) {
                    moved = moved
                            || std::fabs(before->xForm(v, lo, hi, 0.0, 1.0)
                                         - after->xForm(v, lo, hi, 0.0, 1.0))
                                    > 1e-9;
                }
            }
        }
        if (moved)
            sd->setTransformation(new QwtScaleTransformation(QwtScaleTransformation::Linear));
    }
    QwtPlot::setAxisScaleEngine(axis, engine);
}

void Plot::updateAxes()
{
    // The bounding rectangle of a curve with symbols includes their size in pixels, converted
    // with the scale in use (PlotCurve::boundingRect). When the data have changed that is still
    // the scale of the old data (nA after A: an axis 100 times too long), so the scales are
    // computed again until they fit themselves.
    bool symbols = false;
    const QwtPlotItemList &items = itemList();
    for (const QwtPlotItem *item : items) {
        if (!item->testItemAttribute(QwtPlotItem::AutoScale)
            || !(axisAutoScale(item->xAxis()) || axisAutoScale(item->yAxis())))
            continue;
        const auto *pc = dynamic_cast<const PlotCurve *>(item);
        symbols = symbols || (pc && pc->symbol().style() != QwtSymbol::NoSymbol);
    }
    const auto bounds = [this]() {
        QVector<double> b;
        for (int a = 0; a < axisCnt; ++a)
            b << axisScaleDiv(a)->lowerBound() << axisScaleDiv(a)->upperBound();
        return b;
    };
    QVector<double> older;
    QVector<double> last = bounds();
    for (int pass = 0; pass < 64; ++pass) {
        QwtPlot::updateAxes();
        if (!symbols)
            return;
        const QVector<double> now = bounds();
        if (now == last || now == older) // settled, or two ranges that ask for each other
            return;
        older = last;
        last = now;
    }
}

Plot::TiltedLabelRoom Plot::tiltedLabelRoom() const
{
    TiltedLabelRoom room;
    Graph *g = qobject_cast<Graph *>(parent());
    const QwtScaleWidget *sw = axisWidget(QwtPlot::xBottom);
    const QwtScaleWidget *left = axisWidget(QwtPlot::yLeft);
    const QwtScaleDraw *sd = sw ? sw->scaleDraw() : nullptr;
    const QRect frame = plotLayout()->canvasRect();
    if (!sd || !left || !axisEnabled(QwtPlot::xBottom) || !axisEnabled(QwtPlot::yLeft)
        || left->isColorBarEnabled() || frame.width() < 20
        || !sd->hasComponent(QwtAbstractScaleDraw::Labels)
        || (width() > 0 && width() < 180) || (height() > 0 && height() < 150)
        || (g && g->multiLayerParent() && g->multiLayerParent()->isInsetLayer(g)))
        return room;

    const double p1 = sd->map().p1();
    const double length = sd->map().p2() - p1;
    if (length == 0.0)
        return room;
    auto *leftDraw = const_cast<QwtScaleDraw *>(left->scaleDraw());
    const QPen pen(Qt::black, left->penWidth());
    const int minimum = leftDraw->minimumExtent();
    const int extent = leftDraw->extent(pen, left->font());
    leftDraw->setMinimumExtent(0);
    const int natural = leftDraw->extent(pen, left->font());
    leftDraw->setMinimumExtent(minimum);

    // Label by label: its tick at the fraction f of the axis, and its length left of the tick.
    const bool tilted = sd->labelRotation() != 0.0;
    const double from = contentsRect().left() + margin() + (tilted ? 2 : 0);
    const double to = frame.right() + 1;
    const double leftNow = frame.left() - (extent - natural);
    QVector<QPointF> labels;
    double need = leftNow;
    for (double v : sd->scaleDiv().ticks(QwtScaleDiv::MajorTick)) {
        const double f = (sd->map().xTransform(v) - p1) / length;
        if (!sd->scaleDiv().contains(v) || !std::isfinite(f) || f < 0.0 || f > 0.9)
            continue;
        const double reach = -sd->labelRect(sw->font(), v).left();
        labels.append(QPointF(f, reach));
        need = qMax(need, (from + reach - f * to) / (1.0 - f));
    }
    need = qMin(std::ceil(need), std::floor(leftNow + (to - leftNow) / 3.0));
    room.extra = qMax(0, int(need - leftNow));
    room.minimumExtent = room.extra > 0 ? natural + room.extra : 0;
    if (!tilted) // the scale widget itself keeps the distance for straight labels
        return room;
    const double frameLeft = leftNow + room.extra;
    for (const QPointF &l : labels)
        room.border = qMax(room.border, int(std::ceil(l.y() - l.x() * (to - frameLeft))));
    room.border = qBound(0, room.border, qMax(0, int(frameLeft - from) + 2));
    return room;
}

int Plot::tiltedLabelExtra(double rotation) const
{
    auto *sd = const_cast<QwtScaleDraw *>(axisScaleDraw(QwtPlot::xBottom));
    if (!sd)
        return 0;
    const double shownRotation = sd->labelRotation();
    const auto shownAlignment = sd->labelAlignment();
    sd->setLabelRotation(rotation);
    sd->setLabelAlignment(rotation == 0.0 ? Qt::AlignHCenter | Qt::AlignBottom
                                          : (rotation > 0.0 ? Qt::AlignRight : Qt::AlignLeft)
                                                  | Qt::AlignVCenter);
    const int extra = tiltedLabelRoom().extra;
    sd->setLabelRotation(shownRotation);
    sd->setLabelAlignment(shownAlignment);
    return extra;
}

void Plot::updateLayout()
{
    for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
        if (!axisScaleDiv(axis) || !axisScaleDiv(axis)->isValid()) {
            updateAxes();
            break;
        }
    }

    Graph *g = qobject_cast<Graph *>(parent());
    const bool isCompactPlot = (width() > 0 && width() < 180) || (height() > 0 && height() < 150)
            || (g && g->multiLayerParent() && g->multiLayerParent()->isInsetLayer(g));

    bool anyColorBar = false;
    for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
        QwtScaleWidget *sw = axisWidget(axis);
        if (axisEnabled(axis) && sw && sw->isColorBarEnabled()) {
            anyColorBar = true;
            break;
        }
    }
    if (anyColorBar && plotLayout()) {
        plotLayout()->setAlignCanvasToScales(true);
        plotLayout()->setCanvasMargin(0);
    }

    for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
        QwtScaleWidget *sw = axisWidget(axis);
        if (!sw || !sw->scaleDraw())
            continue;
        if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(sw->scaleDraw()))
            sd->setAxisFontHint(sw->font());
        if (sw->scaleDraw()->hasComponent(QwtAbstractScaleDraw::Labels)) {
            if (sw->isColorBarEnabled()) {
                sw->setMinBorderDist(0, 0);
                int sDist = 0, eDist = 0;
                sw->getBorderDistHint(sDist, eDist);
                sw->setBorderDist(sDist, eDist);
            } else if (isCompactPlot) {
                if (axis == QwtPlot::xBottom)
                    sw->setMinBorderDist(2, 4);
                else
                    sw->setMinBorderDist(0, 0);
                int sDist = 0, eDist = 0;
                sw->getBorderDistHint(sDist, eDist);
                const int maxDist = (axis == QwtPlot::xBottom || axis == QwtPlot::xTop) ? 8 : 6;
                sw->setBorderDist(qMin(sDist, maxDist), qMin(eDist, maxDist));
            } else {
                // The others have no minimum: Graph::updateSecondaryAxis() may have left the one
                // of the bottom axis on the top axis, which moved the frame of a linked layer
                // that has only a top axis.
                if (axis == QwtPlot::xBottom)
                    sw->setMinBorderDist(qMax(10, d_tilted_border), 28);
                else
                    sw->setMinBorderDist(0, 0);
                int sDist = 0, eDist = 0;
                sw->getBorderDistHint(sDist, eDist);
                sw->setBorderDist(sDist, eDist);
            }
        } else {
            sw->setMinBorderDist(0, 0);
            sw->setBorderDist(0, 0);
        }
    }

    int rightOverhang = isCompactPlot ? 0 : 30;
    if (!isCompactPlot && axisEnabled(QwtPlot::xBottom) && axisWidget(QwtPlot::xBottom)) {
        int s = 0, e = 0;
        axisWidget(QwtPlot::xBottom)->getBorderDistHint(s, e);
        rightOverhang = qMax(rightOverhang, e + 6);
    }
    if (!isCompactPlot && axisEnabled(QwtPlot::xTop) && axisWidget(QwtPlot::xTop)) {
        int s = 0, e = 0;
        axisWidget(QwtPlot::xTop)->getBorderDistHint(s, e);
        rightOverhang = qMax(rightOverhang, e + 6);
    }
    if (axisWidget(QwtPlot::yRight) && axisWidget(QwtPlot::yRight)->scaleDraw()) {
        if (axisWidget(QwtPlot::yRight)->isColorBarEnabled() || isCompactPlot) {
            axisWidget(QwtPlot::yRight)->scaleDraw()->setMinimumExtent(0);
        } else {
            const int minRightDim = qMax(20, rightOverhang - margin() + 2);
            axisWidget(QwtPlot::yRight)->scaleDraw()->setMinimumExtent(minRightDim);
        }
    }

    int topOverhang = isCompactPlot ? 0 : 18;
    if (!isCompactPlot && axisEnabled(QwtPlot::yLeft) && axisWidget(QwtPlot::yLeft)) {
        int s = 0, e = 0;
        axisWidget(QwtPlot::yLeft)->getBorderDistHint(s, e);
        topOverhang = qMax(topOverhang, s + 4);
    }
    if (!isCompactPlot && axisEnabled(QwtPlot::yRight) && axisWidget(QwtPlot::yRight)) {
        int s = 0, e = 0;
        axisWidget(QwtPlot::yRight)->getBorderDistHint(s, e);
        topOverhang = qMax(topOverhang, s + 4);
    }
    if (axisWidget(QwtPlot::xTop) && axisWidget(QwtPlot::xTop)->scaleDraw()) {
        if (axisWidget(QwtPlot::xTop)->isColorBarEnabled() || isCompactPlot) {
            axisWidget(QwtPlot::xTop)->scaleDraw()->setMinimumExtent(0);
        } else {
            const int minTopDim = qMax(8, topOverhang - margin() + 2);
            axisWidget(QwtPlot::xTop)->scaleDraw()->setMinimumExtent(minTopDim);
        }
    }

    const int outsideRightMargin = property("_outsideRightMargin").toInt();
    if (outsideRightMargin > 0) {
        const int effRightMargin = (std::abs(d_display_font_scale - 1.0) > 1e-4)
                ? qMax(1, qRound(double(outsideRightMargin) * qMax(0.25, d_display_font_scale)))
                : outsideRightMargin;
        if (contentsMargins().right() != effRightMargin)
            setContentsMargins(0, 0, effRightMargin, 0);
    } else if (contentsMargins().right() != 0) {
        setContentsMargins(0, 0, 0, 0);
    }

    const auto bottomHeight = [this]() {
        const QwtScaleWidget *sw = axisWidget(QwtPlot::xBottom);
        return sw && axisEnabled(QwtPlot::xBottom) ? sw->scaleDraw()->extent(QPen(), sw->font()) : 0;
    };
    const auto layOutWidgets = [this]() {
        QwtPlot::updateLayout();
        for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
            QwtScaleWidget *sw = axisWidget(axis);
            // A hidden widget (headless, export) gets its new length only when it is shown.
            if (sw && axisEnabled(axis) && sw->testAttribute(Qt::WA_PendingResizeEvent)) {
                QResizeEvent resized(sw->size(), sw->size());
                QCoreApplication::sendEvent(sw, &resized);
            }
        }
    };
    const int heightBefore = bottomHeight();
    layOutWidgets();
    // The length of the axis decides whether date labels take one line or two.
    if (bottomHeight() != heightBefore)
        layOutWidgets();
    // Tilted and long labels reach out to the left; the first ones were cut off at the edge of the
    // layer.
    for (int pass = 0; pass < 3; ++pass) {
        const TiltedLabelRoom room = tiltedLabelRoom();
        QwtScaleDraw *leftDraw = axisScaleDraw(QwtPlot::yLeft);
        if (room.minimumExtent == leftDraw->minimumExtent() && room.border == d_tilted_border)
            break;
        leftDraw->setMinimumExtent(room.minimumExtent);
        d_tilted_border = room.border;
        QwtScaleWidget *sw = axisWidget(QwtPlot::xBottom);
        if (!isCompactPlot && sw->scaleDraw()->hasComponent(QwtAbstractScaleDraw::Labels)) {
            sw->setMinBorderDist(qMax(10, d_tilted_border), 28);
            int start = 0, end = 0;
            sw->getBorderDistHint(start, end);
            sw->setBorderDist(start, end);
        }
        layOutWidgets();
    }

    const QRect frame = plotLayout()->canvasRect();
    if (g && !g->isExporting()) {
        if (size() == d_layout_size && frame != d_layout_frame) {
            if (MultiLayer *ml = g->multiLayerParent())
                ml->noteFrameChange(g, d_layout_frame.translated(g->pos() + pos()));
        }
        d_layout_size = size();
        d_layout_frame = frame;
    }

    const double zoom = qMax(0.05, d_display_font_scale);

    // Support negative Stand-off (baseline distance < 0) and pure visual normal/parallel shifts for axis scales
    bool anyShiftedAxisTitle = false;
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        QwtScaleWidget *sw = axisWidget(a);
        if (!sw || !axisEnabled(a))
            continue;
        if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(sw->scaleDraw()))
            sd->syncLayoutMetrics(sd->length(), sw->font());
        const int neg = sw->property("_toriNegBaseline").toInt();
        const double normShift = sw->property("_toriAxisNormalShift").toDouble();
        const double parShift = sw->property("_toriAxisParallelShift").toDouble();
        const int outPx = qRound((((neg < 0) ? double(neg) : 0.0) + normShift) * zoom);
        const int parPx = qRound(parShift * zoom);
        if (outPx != 0 || parPx != 0) {
            QRect gRect = sw->geometry();
            if (a == QwtPlot::yLeft)
                gRect.translate(-outPx, parPx);
            else if (a == QwtPlot::yRight)
                gRect.translate(outPx, parPx);
            else if (a == QwtPlot::xBottom)
                gRect.translate(parPx, outPx);
            else if (a == QwtPlot::xTop)
                gRect.translate(parPx, -outPx);
            sw->setGeometry(gRect);
            sw->raise();
        }
        sw->update();
    }
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        bool beyond = false;
        axisTitleScreenRect(a, &beyond);
        anyShiftedAxisTitle = anyShiftedAxisTitle || beyond;
    }

    const QPointF titleShift = property("_toriPlotTitleShift").toPointF();
    if (titleLabel()) {
        if (std::hypot(titleShift.x(), titleShift.y()) > 1e-4) {
            QRect tr = titleLabel()->geometry();
            tr.translate(qRound(titleShift.x() * zoom), qRound(titleShift.y() * zoom));
            titleLabel()->setGeometry(tr);
            const QRect txtRect = titleLabel()->textRect();
            if (txtRect.isValid() && !txtRect.isEmpty())
                titleLabel()->setMask(QRegion(txtRect.adjusted(-6, -3, 6, 3)));
            else
                titleLabel()->clearMask();
            titleLabel()->raise();
        } else {
            titleLabel()->clearMask();
        }
    }

    if (axisWidget(QwtPlot::xBottom))
        axisWidget(QwtPlot::xBottom)->clearMask();
    if (axisWidget(QwtPlot::xTop))
        axisWidget(QwtPlot::xTop)->clearMask();

    if (d_axis_title_overlay) {
        if (anyShiftedAxisTitle) {
            d_axis_title_overlay->setGeometry(rect());
            d_axis_title_overlay->show();
            d_axis_title_overlay->raise();
            d_axis_title_overlay->update();
        } else {
            d_axis_title_overlay->hide();
        }
    }

    updateDataEdgeOverlay();

    if (g)
        g->updateSelectionOverlayGeometry();
}

QRect Plot::axisTitleScreenRect(int axis, bool *beyond) const
{
    *beyond = false;
    // the title as QwtScaleWidget::draw() places it
    const auto roomOf = [this](int a) {
        const QwtScaleWidget *sw = axisWidget(a);
        if (!axisEnabled(a) || !sw || !sw->scaleDraw() || sw->title().isEmpty())
            return QRect();
        QRect r = sw->rect();
        if (sw->scaleDraw()->orientation() == Qt::Horizontal) {
            r.setLeft(r.left() + sw->startBorderDist());
            r.setWidth(r.width() - sw->endBorderDist());
        } else {
            r.setTop(r.top() + sw->startBorderDist());
            r.setHeight(r.height() - sw->endBorderDist());
        }
        int colorBarW = 0;
        if (sw->isColorBarEnabled() && sw->colorBarInterval().isValid())
            colorBarW = sw->colorBarWidth() + sw->spacing();
        const int titleOffset = sw->margin() + sw->spacing() + colorBarW
                + sw->scaleDraw()->extent(QPen(Qt::black, sw->penWidth()), sw->font());
        switch (sw->alignment()) {
        case QwtScaleDraw::LeftScale:
            r.setRight(r.right() - titleOffset);
            break;
        case QwtScaleDraw::RightScale:
            r.setLeft(r.left() + titleOffset);
            break;
        case QwtScaleDraw::BottomScale:
            r.setTop(r.top() + titleOffset);
            break;
        case QwtScaleDraw::TopScale:
        default:
            r.setBottom(r.bottom() - titleOffset);
            break;
        }
        return r.translated(sw->pos());
    };

    const QRect room = roomOf(axis);
    if (room.isNull())
        return QRect();
    const QwtScaleWidget *sw = axisWidget(axis);
    const QRect area = contentsRect();
    QRect tr = axisTitleRoom(sw, room, area);
    if (tr != room && (axis == yLeft || axis == yRight)) {
        const QRect graphTitle = title().isEmpty() ? QRect() : titleLabel()->geometry();
        tr = axisTitleRoom(sw, room, area,
                           { graphTitle, longXTitleBox(axisWidget(xBottom), roomOf(xBottom), area),
                             longXTitleBox(axisWidget(xTop), roomOf(xTop), area) });
    }
    const QPointF shift = sw->property("_toriAxisTitleShift").toPointF();
    const bool shifted = std::hypot(shift.x(), shift.y()) > 1e-4;
    *beyond = shifted || tr != room;
    if (shifted) {
        const double zoom = qMax(0.05, d_display_font_scale);
        tr.translate(qRound(shift.x() * zoom), qRound(shift.y() * zoom));
    }
    return tr;
}

void Plot::printTitle(QPainter *painter, const QRect &rect) const
{
    QRect adjRect = rect;
    const QPointF titleShift = property("_toriPlotTitleShift").toPointF();
    if (std::hypot(titleShift.x(), titleShift.y()) > 1e-4)
        adjRect.translate(qRound(titleShift.x()), qRound(titleShift.y()));
    QwtPlot::printTitle(painter, adjRect);
}

void Plot::printScale(QPainter *painter, int axisId, int startDist, int endDist, int baseDist,
                      const QRect &rect) const
{
    if (!axisEnabled(axisId))
        return;
    syncTickPenWidths();

    QRect adjRect = rect;
    const QwtScaleWidget *sw = axisWidget(axisId);
    if (sw) {
        const int neg = sw->property("_toriNegBaseline").toInt();
        const double normShift = sw->property("_toriAxisNormalShift").toDouble();
        const double parShift = sw->property("_toriAxisParallelShift").toDouble();
        const int outPx = qRound(((neg < 0) ? double(neg) : 0.0) + normShift);
        const int parPx = qRound(parShift);
        if (outPx != 0 || parPx != 0) {
            if (axisId == QwtPlot::yLeft)
                adjRect.translate(-outPx, parPx);
            else if (axisId == QwtPlot::yRight)
                adjRect.translate(outPx, parPx);
            else if (axisId == QwtPlot::xBottom)
                adjRect.translate(parPx, outPx);
            else if (axisId == QwtPlot::xTop)
                adjRect.translate(parPx, -outPx);
        }
    }

    if (!sw)
        return;

    if (sw->isColorBarEnabled() && sw->colorBarWidth() > 0) {
        const QwtMetricsMap map = QwtPainter::metricsMap();

        QRect r = map.layoutToScreen(adjRect);
        r.setWidth(r.width() - 1);
        r.setHeight(r.height() - 1);

        sw->drawColorBar(painter, sw->colorBarRect(r));

        const int off = sw->colorBarWidth() + sw->spacing();
        if (sw->scaleDraw()->orientation() == Qt::Horizontal)
            baseDist += map.screenToLayoutY(off);
        else
            baseDist += map.screenToLayoutX(off);
    }

    QwtScaleDraw::Alignment align;
    int x = 0, y = 0, w = 0;

    switch (axisId) {
    case yLeft:
        x = adjRect.right() - baseDist;
        y = adjRect.y() + startDist;
        w = adjRect.height() - startDist - endDist;
        align = QwtScaleDraw::LeftScale;
        break;
    case yRight:
        x = adjRect.left() + baseDist;
        y = adjRect.y() + startDist;
        w = adjRect.height() - startDist - endDist;
        align = QwtScaleDraw::RightScale;
        break;
    case xTop:
        x = adjRect.left() + startDist;
        y = adjRect.bottom() - baseDist;
        w = adjRect.width() - startDist - endDist;
        align = QwtScaleDraw::TopScale;
        break;
    case xBottom:
        x = adjRect.left() + startDist;
        y = adjRect.top() + baseDist;
        w = adjRect.width() - startDist - endDist;
        align = QwtScaleDraw::BottomScale;
        break;
    default:
        return;
    }

    // Center the printed axis title over the active [startDist, endDist]-inset scale span,
    // matching QwtScaleWidget::draw() on screen instead of centering across un-inset scaleRect.
    const auto titleRoom = [](int axis, const QRect &scale, int start, int end) {
        QRect r = scale;
        if (axis == xTop || axis == xBottom) {
            r.setLeft(scale.left() + start);
            r.setWidth(qMax(1, scale.width() - start - end));
        } else {
            r.setTop(scale.top() + start);
            r.setHeight(qMax(1, scale.height() - start - end));
        }
        return r;
    };
    QRect titleRect = titleRoom(axisId, adjRect, startDist, endDist);
    if (!sw->title().isEmpty() && !d_print_rect.isNull()) {
        const QRect area = QwtPainter::metricsMap().deviceToLayout(d_print_rect);
        QVector<QRect> avoid;
        if (axisId == yLeft || axisId == yRight) {
            if (!title().isEmpty())
                avoid << plotLayout()->titleRect();
            for (int x : { xBottom, xTop }) {
                const QwtScaleWidget *xw = axisWidget(x);
                if (!axisEnabled(x) || !xw || xw->title().isEmpty())
                    continue;
                int start = 0, end = 0;
                xw->getBorderDistHint(start, end);
                avoid << longXTitleBox(
                        xw, titleRoom(x, plotLayout()->scaleRect(x), start, end), area);
            }
        }
        titleRect = axisTitleRoom(sw, titleRect, area, avoid);
    }
    const QPointF titleShift = sw->property("_toriAxisTitleShift").toPointF();
    if (std::hypot(titleShift.x(), titleShift.y()) > 1e-4)
        titleRect.translate(qRound(titleShift.x()), qRound(titleShift.y()));
    sw->drawTitle(painter, align, titleRect);

    painter->save();
    painter->setFont(sw->font());

    QPen pen = painter->pen();
    pen.setWidth(sw->penWidth());
    painter->setPen(pen);

    QwtScaleDraw *sd = const_cast<QwtScaleDraw *>(sw->scaleDraw());
    if (sd) {
        const QPoint sdPos = sd->pos();
        const int sdLength = sd->length();

        sd->move(x, y);
        sd->setLength(w);

        QPalette palette = sw->palette();
        palette.setCurrentColorGroup(QPalette::Active);
        sd->draw(painter, palette);

        sd->move(sdPos);
        sd->setLength(sdLength);
    }

    painter->restore();
}

void Plot::replot()
{
    // Error bars on stacked bars follow the live stack: another series' value, visibility,
    // axes or removal moves the tops they sit on (see QwtErrorPlotCurve::syncStackedTops).
    {
        const bool prevAutoReplot = autoReplot();
        setAutoReplot(false);
        const QList<QwtPlotItem *> items = curvesList();
        for (QwtPlotItem *item : items) {
            if (auto *eb = dynamic_cast<QwtErrorPlotCurve *>(item))
                eb->syncStackedTops();
        }
        setAutoReplot(prevAutoReplot);
    }
    auto isScaleDivSafe = [](const QwtScaleDiv *sd) -> bool {
        if (!sd || !sd->isValid())
            return true;
        const double lo = sd->lowerBound();
        const double hi = sd->upperBound();
        if (!std::isfinite(lo) || !std::isfinite(hi) || !std::isfinite(hi - lo))
            return false;
        const double span = std::abs(hi - lo);
        if (span > 0.0 && span < SafeLinearScaleEngine::kMinSafeSpan)
            return false;
        if (span == 0.0 && !sd->ticks(QwtScaleDiv::MajorTick).isEmpty())
            return false;
        return true;
    };
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        QwtScaleEngine *eng = axisScaleEngine(a);
        if (!eng)
            continue;
        const bool autoScale = axisAutoScale(a);
        const QwtScaleDiv *curDiv = axisScaleDiv(a);
        if (typeid(*eng) == typeid(QwtLinearScaleEngine)) {
            const bool hadValidDiv = !autoScale && curDiv && curDiv->isValid();
            const bool divSafe = isScaleDivSafe(curDiv);
            const QwtScaleDiv savedDiv = (hadValidDiv && divSafe) ? *curDiv : QwtScaleDiv();
            const double unsafeLo = hadValidDiv ? curDiv->lowerBound() : 0.0;
            const double unsafeHi = hadValidDiv ? curDiv->upperBound() : 0.0;
            auto *safeEng = new SafeLinearScaleEngine();
            safeEng->setAttributes(eng->attributes());
            safeEng->setMargins(eng->lowerMargin(), eng->upperMargin());
            safeEng->setReference(eng->reference());
            const bool prevAutoReplot = autoReplot();
            setAutoReplot(false);
            setAxisScaleEngine(a, safeEng);
            if (hadValidDiv) {
                if (divSafe) {
                    setAxisScaleDiv(a, savedDiv);
                } else {
                    setAxisScaleDiv(a,
                                    safeEng->divideScale(unsafeLo, unsafeHi, axisMaxMajor(a),
                                                         axisMaxMinor(a), 0.0));
                }
            }
            setAutoReplot(prevAutoReplot);
        } else if (typeid(*eng) == typeid(SafeLinearScaleEngine) && !autoScale && curDiv
                   && curDiv->isValid() && !isScaleDivSafe(curDiv)) {
            const bool prevAutoReplot = autoReplot();
            setAutoReplot(false);
            setAxisScaleDiv(a,
                            eng->divideScale(curDiv->lowerBound(), curDiv->upperBound(),
                                             axisMaxMajor(a), axisMaxMinor(a), 0.0));
            setAutoReplot(prevAutoReplot);
        }
        auto *safe = dynamic_cast<SafeLinearScaleEngine *>(axisScaleEngine(a));
        Graph *owner = qobject_cast<Graph *>(parent());
        if (safe && owner && safe->localDays() != owner->ticksOnLocalDays(a)) {
            safe->setLocalDays(!safe->localDays());
            const QwtScaleDiv *div = axisScaleDiv(a);
            if (!autoScale && div && div->isValid() && owner->hasAutomaticTicks(a)) {
                const double b1 = div->lowerBound(), b2 = div->upperBound();
                const int minor = axisMaxMinor(a);
                QwtScaleDiv newDiv = safe->divideScale(qMin(b1, b2), qMax(b1, b2), axisMaxMajor(a),
                                                       minor >= 1 ? minor + 1 : minor, 0.0);
                if (minor == 1)
                    GraphInternal::ensureLinearHalfStepMinorTicks(newDiv);
                if (b1 > b2)
                    newDiv.invert();
                const bool prevAutoReplot = autoReplot();
                setAutoReplot(false);
                setAxisScaleDiv(a, newDiv);
                setAutoReplot(prevAutoReplot);
            }
        }
    }
    updateAxes();
    static QSet<const Plot *> s_syncingPlots;
    if (!s_syncingPlots.contains(this)) {
        if (Graph *g = qobject_cast<Graph *>(parent())) {
            if (!g->isTernaryPlot() && !g->isPolarPlot() && !g->isPoleFigurePlot()
                && !g->isPiePlot()) {
                struct ScopedSyncPlot {
                    QSet<const Plot *> &set;
                    const Plot *self;
                    ScopedSyncPlot(QSet<const Plot *> &s, const Plot *p) : set(s), self(p)
                    {
                        set.insert(self);
                    }
                    ~ScopedSyncPlot() { set.remove(self); }
                } syncGuard(s_syncingPlots, this);
                if (axisEnabled(QwtPlot::xTop) && !g->isAxisUserLocked(QwtPlot::xTop))
                    g->updateSecondaryAxis(QwtPlot::xTop);
                if (axisEnabled(QwtPlot::yRight) && !g->isAxisUserLocked(QwtPlot::yRight))
                    g->updateSecondaryAxis(QwtPlot::yRight);
            }
        }
    }
    updateLayout();
    if (Graph *g = qobject_cast<Graph *>(parent())) {
        g->fitCategoryLabels();
        g->syncAutoAxisColors();
        g->syncPinnedLegendOnReplot();
        g->reinstallAxisEventFilters();
    }
    QwtPlot::replot();
    updateDataEdgeOverlay();
    if (property("_outsideRightMargin").toInt() > 0)
        update();
}

CanvasPaintPause::CanvasPaintPause(Plot *plot)
{
    QWidget *canvas = plot ? plot->canvas() : nullptr;
    if (!canvas || canvas->testAttribute(Qt::WA_ForceUpdatesDisabled))
        return; // paused already
    d_canvas = canvas;
    canvas->setUpdatesEnabled(false);
}

CanvasPaintPause::~CanvasPaintPause()
{
    if (d_canvas)
        d_canvas->setUpdatesEnabled(true);
}

void Plot::print(QPainter *painter, const QRect &plotRect, const QwtPlotPrintFilter &pfilter) const
{
    const_cast<Plot *>(this)->updateLayout();
    printFrame(painter, plotRect);
    const int m = qMax(0, margin());
    int mLeft = m;
    int mTop = m;
    int mRight = m;
    int mBottom = m;

    Graph *g = qobject_cast<Graph *>(parent());
    const bool isCompactPrint = (plotRect.width() > 0 && plotRect.width() < 180)
            || (plotRect.height() > 0 && plotRect.height() < 150)
            || (g && g->multiLayerParent() && g->multiLayerParent()->isInsetLayer(g));

    // When alignCanvasToScales() is true, QwtPlotLayout::alignScales() inside QwtPlot::print()
    // already reserves (endDist - 1) on the right when !axisEnabled(yRight) and startDist on top
    // when !axisEnabled(xTop), matching on-screen Plot::updateLayout() 1:1. Only pre-inset for
    // disabled axes when alignCanvasToScales() is false so print() does not deduct twice.
    const bool layoutAlignsToScales = (plotLayout() && plotLayout()->alignCanvasToScales());
    if (!axisEnabled(QwtPlot::yRight) && !layoutAlignsToScales) {
        int s = 0, e = 0;
        if (axisEnabled(QwtPlot::xBottom) && axisWidget(QwtPlot::xBottom))
            axisWidget(QwtPlot::xBottom)->getBorderDistHint(s, e);
        if (isCompactPrint) {
            e = qMin(e, 6);
            mRight = qMax(mRight, e + 2);
        } else {
            mRight = qMax(mRight, e + 6);
        }
    }
    const int outsideRightMargin = property("_outsideRightMargin").toInt();
    if (outsideRightMargin > 0)
        mRight += outsideRightMargin;
    if (!axisEnabled(QwtPlot::xTop) && title().isEmpty() && !layoutAlignsToScales) {
        int s = 0, e = 0;
        if (axisEnabled(QwtPlot::yLeft) && axisWidget(QwtPlot::yLeft))
            axisWidget(QwtPlot::yLeft)->getBorderDistHint(s, e);
        if (isCompactPrint) {
            s = qMin(s, 6);
            mTop = qMax(mTop, s + 2);
        } else {
            mTop = qMax(mTop, s + 6);
        }
    }

    // QwtPlot::print() already subtracts plotLayout()->margin() (== m) on all 4 sides
    // when PrintMargin is set in pfilter. Only pre-inset by extra overhang beyond m so
    // exported canvasRect matches on-screen QwtPlot::updateLayout() 1:1.
    const int baseM = (pfilter.options() & QwtPlotPrintFilter::PrintMargin) ? m : 0;
    const int adjL = qMax(0, mLeft - baseM);
    const int adjT = qMax(0, mTop - baseM);
    const int adjR = qMax(0, mRight - baseM);
    const int adjB = qMax(0, mBottom - baseM);

    const QRect innerRect =
            (plotRect.width() > (adjL + adjR + 2 * baseM)
             && plotRect.height() > (adjT + adjB + 2 * baseM))
            ? plotRect.adjusted(adjL, adjT, -adjR, -adjB)
            : plotRect;

    const bool suppressScaleBackbone =
            g && !g->isTernaryPlot() && !g->isPolarPlot() && !g->isPiePlot() && g->axesBackbones();
    const double savedScale = s_toriPrintDeviceScale;
    double devScale = 1.0;
    if (painter && painter->device() && logicalDpiX() > 0) {
        const int devDpi = painter->device()->logicalDpiX();
        if (devDpi > 0)
            devScale = qMax(1.0, double(devDpi) / double(logicalDpiX()));
    }
    struct ScopedPrintFrameState {
        bool suppress;
        double prevScale;
        ScopedPrintFrameState(bool sup, double prev, double cur) : suppress(sup), prevScale(prev)
        {
            s_toriPrintDeviceScale = cur;
            if (suppress)
                setToriSuppressScaleBackboneInPrint(true);
        }
        ~ScopedPrintFrameState()
        {
            if (suppress)
                setToriSuppressScaleBackboneInPrint(false);
            s_toriPrintDeviceScale = prevScale;
        }
    } frameGuard(suppressScaleBackbone, savedScale, devScale);

    // Work around upstream QwtPlotPrintFilter::reset() calling symbol.setPen(QColor),
    // which implicitly constructs a width-1 cosmetic QPen and destroys fractional/2.0 symbol outline widths.
    struct ScopedCurveSymbolPenRestorer {
        QVector<QPair<QwtPlotCurve *, QPen>> saved;
        explicit ScopedCurveSymbolPenRestorer(const QwtPlotItemList &items)
        {
            for (QwtPlotItem *it : items) {
                if (it && it->rtti() == QwtPlotItem::Rtti_PlotCurve) {
                    auto *c = static_cast<QwtPlotCurve *>(it);
                    saved.append(qMakePair(c, c->symbol().pen()));
                }
            }
        }
        ~ScopedCurveSymbolPenRestorer()
        {
            for (const auto &entry : saved) {
                QwtPlotCurve *c = entry.first;
                if (c && c->symbol().pen() != entry.second) {
                    QwtSymbol sym = c->symbol();
                    sym.setPen(entry.second);
                    c->setSymbol(sym);
                }
            }
        }
    } symbolPenGuard(itemList());

    d_print_rect = plotRect.width() > outsideRightMargin
            ? plotRect.adjusted(0, 0, -qMax(0, outsideRightMargin), 0)
            : plotRect;
    QwtPlot::print(painter, innerRect, pfilter);
    d_print_rect = QRect();
}

QwtPlotCurve *Plot::curve(int index)
{
    QwtPlotItem *it = d_curves.value(index);
    if (!it || it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
        return 0;
    return dynamic_cast<QwtPlotCurve *>(it);
}

bool Plot::hasVisibleItemOnAxis(int axis) const
{
    for (auto it = d_curves.constBegin(); it != d_curves.constEnd(); ++it) {
        const QwtPlotItem *item = it.value();
        if (!item || !item->isVisible())
            continue;
        if (item->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
            Spectrogram *sp = const_cast<Spectrogram *>(static_cast<const Spectrogram *>(item));
            if (sp->hasColorScale() && sp->colorScaleAxis() == axis)
                return true;
        }
        if (item->xAxis() == axis || item->yAxis() == axis)
            return true;
    }
    return false;
}

bool Plot::hasAnyItemOnAxis(int axis) const
{
    for (auto it = d_curves.constBegin(); it != d_curves.constEnd(); ++it) {
        const QwtPlotItem *item = it.value();
        if (!item)
            continue;
        if (item->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
            Spectrogram *sp = const_cast<Spectrogram *>(static_cast<const Spectrogram *>(item));
            if (sp->hasColorScale() && sp->colorScaleAxis() == axis)
                return true;
        }
        if (item->xAxis() == axis || item->yAxis() == axis)
            return true;
    }
    return false;
}

bool Plot::movesWithCanvas(int secondaryAxis) const
{
    const Graph *g = qobject_cast<const Graph *>(parent());
    return hasVisibleItemOnAxis(secondaryAxis) || (g && g->hasOwnSecondaryScale(secondaryAxis));
}

void Plot::setHighlightedCurveKey(int key)
{
    if (d_highlighted_curve_key == key)
        return;
    d_highlighted_curve_key = key;
    replot();
}

void Plot::setHoverPoint(int curveKey, int pointIndex)
{
    if (d_hover_curve_key == curveKey && d_hover_point_index == pointIndex)
        return;
    d_hover_curve_key = curveKey;
    d_hover_point_index = pointIndex;
    if (canvas())
        canvas()->update();
}

void Plot::clearHoverPoint()
{
    setHoverPoint(-1, -1);
}

int Plot::closestDataPoint(const QPoint &pos, int &distOut, int &vertexOut, bool includeMasked,
                           bool maskedOnly) const
{
    QwtScaleMap map[QwtPlot::axisCnt];
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++)
        map[axis] = canvasMap(axis);

    double bestD2 = 1.0e30;
    int bestKey = -1;
    vertexOut = -1;
    const double pxClick = double(pos.x());
    const double pyClick = double(pos.y());

    for (auto iter = d_curves.constBegin(); iter != d_curves.constEnd(); ++iter) {
        const QwtPlotItem *item = iter.value();
        if (!item || !item->isVisible() || item->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        const QwtPlotCurve *qc = dynamic_cast<const QwtPlotCurve *>(item);
        if (!qc || !qc->isVisible())
            continue;
        const PlotCurve *pc = dynamic_cast<const PlotCurve *>(item);
        if (pc && pc->type() == Graph::ErrorBars)
            continue;

        const DataCurve *dc = dynamic_cast<const DataCurve *>(item);
        Column *xCol = nullptr;
        Column *yCol = nullptr;
        const bool hasMasks = dc && dc->hasAnyMaskedPoints();
        if (hasMasks)
            dc->resolveColumns(xCol, yCol);
        const QwtScaleMap &xMap = map[qc->xAxis()];
        const QwtScaleMap &yMap = map[qc->yAxis()];
        const int n = qc->dataSize();
        for (int i = 0; i < n; ++i) {
            const bool isMasked = hasMasks && dc->isPointMaskedFast(i, xCol, yCol);
            if (maskedOnly) {
                if (!isMasked)
                    continue;
            } else if (!includeMasked && isMasked) {
                continue;
            }
            const double cx = xMap.xTransform(qc->x(i)) - pxClick;
            if (!std::isfinite(cx) || cx * cx >= bestD2)
                continue;
            const double cy = yMap.xTransform(qc->y(i)) - pyClick;
            if (!std::isfinite(cy))
                continue;
            const double d2 = qwtSqr(cx) + qwtSqr(cy);
            if (d2 < bestD2) {
                bestD2 = d2;
                bestKey = iter.key();
                vertexOut = i;
            }
        }
    }

    distOut = (bestKey >= 0) ? int(std::min(99999.0, std::sqrt(std::max(0.0, bestD2)))) : 99999;
    return bestKey;
}

int Plot::closestCurveInteractive(const QPoint &pos, int &distOut, int &nearestVertexOut) const
{
    int vDist = 99999;
    int vPoint = -1;
    const int vKey = closestDataPoint(pos, vDist, vPoint);
    if (vKey >= 0 && vDist < 10 && !dynamic_cast<const QwtBarCurve *>(d_curves.value(vKey))) {
        distOut = vDist;
        nearestVertexOut = vPoint;
        return vKey;
    }

    QwtScaleMap map[QwtPlot::axisCnt];
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++)
        map[axis] = canvasMap(axis);

    double bestD2 = (vKey >= 0 && !dynamic_cast<const QwtBarCurve *>(d_curves.value(vKey)))
            ? qwtSqr(double(vDist))
            : 1.0e30;
    int bestKey = (vKey >= 0 && !dynamic_cast<const QwtBarCurve *>(d_curves.value(vKey))) ? vKey : -1;
    nearestVertexOut = (bestKey >= 0) ? vPoint : -1;
    const double pxClick = double(pos.x());
    const double pyClick = double(pos.y());

    auto rectDistSq = [pxClick, pyClick](const QRectF &r) -> double {
        const double dxR = (pxClick < r.left()) ? (r.left() - pxClick)
                                                : ((pxClick > r.right()) ? (pxClick - r.right()) : 0.0);
        const double dyR = (pyClick < r.top()) ? (r.top() - pyClick)
                                               : ((pyClick > r.bottom()) ? (pyClick - r.bottom()) : 0.0);
        return dxR * dxR + dyR * dyR;
    };

    for (auto iter = d_curves.constBegin(); iter != d_curves.constEnd(); ++iter) {
        const QwtPlotItem *item = iter.value();
        if (!item || !item->isVisible() || item->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            continue;
        const QwtPlotCurve *qc = dynamic_cast<const QwtPlotCurve *>(item);
        if (!qc || !qc->isVisible() || qc->style() == QwtPlotCurve::NoCurve)
            continue;
        const PlotCurve *pc = dynamic_cast<const PlotCurve *>(item);
        if (pc && pc->type() == Graph::ErrorBars)
            continue;

        const DataCurve *dc = dynamic_cast<const DataCurve *>(item);
        Column *xCol = nullptr;
        Column *yCol = nullptr;
        const bool hasMasks = dc && dc->hasAnyMaskedPoints();
        if (hasMasks)
            dc->resolveColumns(xCol, yCol);
        const bool hasGaps = dc && !dc->gapBeforeIndices().isEmpty();
        const QwtScaleMap &xMap = map[qc->xAxis()];
        const QwtScaleMap &yMap = map[qc->yAxis()];
        const int n = qc->dataSize();

        if (const auto *bc = dynamic_cast<const QwtBarCurve *>(item)) {
            const auto *hc = dynamic_cast<const QwtHistogram *>(item);
            const QVector<QRectF> rects = hc ? histogramBarRects(hc, xMap, yMap)
                                             : bc->barRects(xMap, yMap, true);
            if (!rects.isEmpty()) {
                double curveBestD2 = 1.0e30;
                for (const QRectF &r : rects)
                    curveBestD2 = qMin(curveBestD2, rectDistSq(r));
                if (curveBestD2 < bestD2) {
                    int nearestIdx = 0;
                    double minPtD2 = 1.0e30;
                    for (int i = 0; i < n; ++i) {
                        if (hasMasks && dc->isPointMaskedFast(i, xCol, yCol))
                            continue;
                        const double sx = xMap.xTransform(qc->x(i));
                        const double sy = yMap.xTransform(qc->y(i));
                        if (!std::isfinite(sx) || !std::isfinite(sy))
                            continue;
                        const double pd2 = qwtSqr(pxClick - sx) + qwtSqr(pyClick - sy);
                        if (pd2 < minPtD2) {
                            minPtD2 = pd2;
                            nearestIdx = i;
                        }
                    }
                    bestD2 = curveBestD2;
                    bestKey = iter.key();
                    nearestVertexOut = nearestIdx;
                }
            }
            continue;
        }

        if (n < 2)
            continue;

        for (int i = 0; i + 1 < n; ++i) {
            if (hasMasks
                && (dc->isPointMaskedFast(i, xCol, yCol)
                    || dc->isPointMaskedFast(i + 1, xCol, yCol)))
                continue;
            if (hasGaps && dc->hasGapBefore(i + 1))
                continue;
            const double ax = xMap.xTransform(qc->x(i));
            const double bx = xMap.xTransform(qc->x(i + 1));
            if (!std::isfinite(ax) || !std::isfinite(bx))
                continue;
            const double minX = qMin(ax, bx) - pxClick;
            const double maxX = pxClick - qMax(ax, bx);
            if ((minX > 0.0 && minX * minX >= bestD2) || (maxX > 0.0 && maxX * maxX >= bestD2))
                continue;
            const double ay = yMap.xTransform(qc->y(i));
            const double by = yMap.xTransform(qc->y(i + 1));
            if (!std::isfinite(ay) || !std::isfinite(by))
                continue;
            const double dx = bx - ax;
            const double dy = by - ay;
            const double len2 = dx * dx + dy * dy;
            double segDist2 = 0.0;
            double t = 0.0;
            if (len2 > 1e-12) {
                t = qBound(0.0, ((pxClick - ax) * dx + (pyClick - ay) * dy) / len2, 1.0);
                const double projX = ax + t * dx;
                const double projY = ay + t * dy;
                segDist2 = qwtSqr(pxClick - projX) + qwtSqr(pyClick - projY);
            } else {
                segDist2 = qwtSqr(pxClick - ax) + qwtSqr(pyClick - ay);
            }
            if (segDist2 < bestD2) {
                bestD2 = segDist2;
                bestKey = iter.key();
                nearestVertexOut = (t <= 0.5) ? i : (i + 1);
            }
        }
    }

    if (bestD2 >= 100.0) {
        auto segDistSq = [&](double ax, double ay, double bx, double by) -> double {
            const double dx = bx - ax;
            const double dy = by - ay;
            const double len2 = dx * dx + dy * dy;
            if (len2 > 1e-12) {
                const double t =
                        qBound(0.0, ((pxClick - ax) * dx + (pyClick - ay) * dy) / len2, 1.0);
                const double projX = ax + t * dx;
                const double projY = ay + t * dy;
                return qwtSqr(pxClick - projX) + qwtSqr(pyClick - projY);
            }
            return qwtSqr(pxClick - ax) + qwtSqr(pyClick - ay);
        };

        for (auto iter = d_curves.constBegin(); iter != d_curves.constEnd(); ++iter) {
            QwtErrorPlotCurve *er =
                    dynamic_cast<QwtErrorPlotCurve *>(const_cast<QwtPlotItem *>(iter.value()));
            if (!er || !er->isVisible())
                continue;
            DataCurve *mc = er->masterCurve();
            if (mc && !mc->isVisible())
                continue;
            const QwtScaleMap &xMap = map[er->xAxis()];
            const QwtScaleMap &yMap = map[er->yAxis()];
            const int n = er->dataSize();
            const double halfCap = 0.5 * double(qMax(0, er->capLength()));
            const bool isVert = (er->direction() == QwtErrorPlotCurve::Vertical);
            Column *mcXCol = nullptr;
            Column *mcYCol = nullptr;
            const bool mcHasMasks = mc && mc->hasAnyMaskedPoints();
            if (mcHasMasks)
                mc->resolveColumns(mcXCol, mcYCol);
            for (int i = 0; i < n; ++i) {
                if (mcHasMasks && mc->isPointMaskedFast(i, mcXCol, mcYCol))
                    continue;
                const double xv = er->x(i);
                const double yv = er->y(i);
                const double ev = std::fabs(er->errorValue(i));
                if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(ev) || ev <= 0.0)
                    continue;
                double d2 = 1.0e30;
                if (isVert) {
                    const double px = xMap.xTransform(xv);
                    const double py1 = yMap.xTransform(er->minusSide() ? (yv - ev) : yv);
                    const double py2 = yMap.xTransform(er->plusSide() ? (yv + ev) : yv);
                    if (!std::isfinite(px) || !std::isfinite(py1) || !std::isfinite(py2))
                        continue;
                    d2 = segDistSq(px, py1, px, py2);
                    if (halfCap > 0.5) {
                        if (er->minusSide())
                            d2 = qMin(d2, segDistSq(px - halfCap, py1, px + halfCap, py1));
                        if (er->plusSide())
                            d2 = qMin(d2, segDistSq(px - halfCap, py2, px + halfCap, py2));
                    }
                } else {
                    const double py = yMap.xTransform(yv);
                    const double px1 = xMap.xTransform(er->minusSide() ? (xv - ev) : xv);
                    const double px2 = xMap.xTransform(er->plusSide() ? (xv + ev) : xv);
                    if (!std::isfinite(py) || !std::isfinite(px1) || !std::isfinite(px2))
                        continue;
                    d2 = segDistSq(px1, py, px2, py);
                    if (halfCap > 0.5) {
                        if (er->minusSide())
                            d2 = qMin(d2, segDistSq(px1, py - halfCap, px1, py + halfCap));
                        if (er->plusSide())
                            d2 = qMin(d2, segDistSq(px2, py - halfCap, px2, py + halfCap));
                    }
                }
                if (d2 < bestD2) {
                    bestD2 = d2;
                    const int mcKey = mc ? d_curves.key(mc, -1) : -1;
                    bestKey = (mcKey >= 0) ? mcKey : iter.key();
                    nearestVertexOut = i;
                }
            }
        }
    }

    distOut = (bestKey >= 0) ? int(std::min(99999.0, std::sqrt(std::max(0.0, bestD2)))) : 99999;
    return bestKey;
}

int Plot::closestCurve(int xpos, int ypos, int &dist, int &point)
{
    return closestCurveInteractive(QPoint(xpos, ypos), dist, point);
}

void Plot::removeMarker(int index)
{
    auto it = d_markers.find(index);
    if (it == d_markers.end())
        return;
    QwtPlotMarker *m = it.value();
    d_markers.erase(it);
    if (!m)
        return;
    m->detach();
    delete m;
}

int Plot::insertMarker(QwtPlotMarker *m)
{
    do {
        ++marker_key;
    } while (d_markers.contains(marker_key));
    d_markers.insert(marker_key, m);
    m->setRenderHint(QwtPlotItem::RenderAntialiased, ((Graph *)parent())->antialiasing());
    m->attach(((QwtPlot *)this));
    return marker_key;
}

int Plot::insertCurve(QwtPlotItem *c, int key)
{
    if (key > 0 && key <= curve_key && !d_curves.contains(key)) {
        d_curves.insert(key, c);
    } else {
        key = ++curve_key;
        if (!d_curves.contains(key))
            d_curves.insert(key, c);
    }
    if (c->rtti() != QwtPlotItem::Rtti_PlotSpectrogram)
        ((QwtPlotCurve *)c)->setPaintAttribute(QwtPlotCurve::PaintFiltered);

    c->setRenderHint(QwtPlotItem::RenderAntialiased, ((Graph *)parent())->antialiasing());
    c->attach(this);
    return key;
}

void Plot::rekeyCurves(const QHash<QwtPlotItem *, int> &keys, int reserved)
{
    curve_key = qMax(curve_key, reserved);
    QMap<int, QwtPlotItem *> rekeyed;
    QList<QwtPlotItem *> rest;
    for (auto it = d_curves.constBegin(); it != d_curves.constEnd(); ++it) {
        const int k = keys.value(it.value(), -1);
        if (k > 0 && !rekeyed.contains(k)) {
            rekeyed.insert(k, it.value());
            curve_key = qMax(curve_key, k);
        } else {
            rest << it.value();
        }
    }
    for (QwtPlotItem *c : rest)
        rekeyed.insert(++curve_key, c);
    d_curves = rekeyed;
    d_highlighted_curve_key = -1;
    d_hover_curve_key = -1;
}

void Plot::removeCurve(int index)
{
    delete takeCurve(index);
}

QwtPlotItem *Plot::takeCurve(int index)
{
    if (!d_curves.contains(index))
        return nullptr;
    QwtPlotItem *c = d_curves.value(index, nullptr);
    if (!c) {
        d_curves.remove(index);
        return nullptr;
    }

    if (c->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
        Spectrogram *sp = (Spectrogram *)c;
        QwtScaleWidget *colorAxis = axisWidget(sp->colorScaleAxis());
        if (colorAxis)
            colorAxis->setColorBarEnabled(false);
    }

    if (d_highlighted_curve_key == index)
        d_highlighted_curve_key = -1;
    c->detach();
    d_curves.remove(index);
    return c;
}

QList<int> Plot::getMajorTicksType()
{
    QList<int> majorTicksType;
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        if (axisEnabled(axis)) {
            ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
            majorTicksType << sd->majorTicksStyle();
        } else
            majorTicksType << ScaleDraw::In;
    }
    return majorTicksType;
}

static void syncPlotScaleDrawTicksState(ScaleDraw *sd, int minTickLen, int majTickLen)
{
    if (!sd)
        return;
    const int majStyle = sd->majorTicksStyle();
    const int minStyle = sd->minorTicksStyle();
    if (majStyle == ScaleDraw::None && minStyle == ScaleDraw::None) {
        sd->enableComponent(QwtAbstractScaleDraw::Ticks, false);
    } else if (!sd->hasComponent(QwtAbstractScaleDraw::Labels)
               && (majStyle == ScaleDraw::None || majStyle == ScaleDraw::In)
               && (minStyle == ScaleDraw::None || minStyle == ScaleDraw::In)) {
        sd->enableComponent(QwtAbstractScaleDraw::Ticks, false);
    } else {
        sd->enableComponent(QwtAbstractScaleDraw::Ticks, true);
    }
    const int majLen = (majStyle == ScaleDraw::None || majStyle == ScaleDraw::In)
            ? minTickLen
            : majTickLen;
    const int minLen = (minStyle == ScaleDraw::None) ? 0 : minTickLen;
    sd->setTickLength(QwtScaleDiv::MinorTick, minLen);
    sd->setTickLength(QwtScaleDiv::MediumTick, minLen);
    sd->setTickLength(QwtScaleDiv::MajorTick, majLen);
}

void Plot::setMajorTicksType(int axis, int type)
{
    ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
    if (type < ScaleDraw::None || type > ScaleDraw::In) // damaged project / script value
        type = ScaleDraw::Out;
    if (sd) {
        sd->setMajorTicksStyle((ScaleDraw::TicksStyle)type);
        syncPlotScaleDrawTicksState(sd, minTickLength, majTickLength);
    }
}

QList<int> Plot::getMinorTicksType()
{
    QList<int> minorTicksType;
    for (int axis = 0; axis < QwtPlot::axisCnt; axis++) {
        if (axisEnabled(axis)) {
            ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
            minorTicksType << sd->minorTicksStyle();
        } else
            minorTicksType << ScaleDraw::In;
    }
    return minorTicksType;
}

void Plot::setMinorTicksType(int axis, int type)
{
    ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
    if (type < ScaleDraw::None || type > ScaleDraw::In)
        type = ScaleDraw::Out;
    if (sd) {
        sd->setMinorTicksStyle((ScaleDraw::TicksStyle)type);
        syncPlotScaleDrawTicksState(sd, minTickLength, majTickLength);
    }
}

int Plot::axisLabelFormat(int axis)
{
    if (axisValid(axis)) {
        int prec;
        char format;

        ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
        sd->labelFormat(format, prec);

        if (format == 'g')
            return Automatic;
        else if (format == 'e')
            return Scientific;
        else if (format == 'f')
            return Decimal;
        else
            return Superscripts;
    }

    return 0;
}

int Plot::axisLabelPrecision(int axis)
{
    if (axisValid(axis)) {
        ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
        return sd->labelNumericPrecision();
    }

    // for a bad call we return the default values
    return 4;
}

/*!
  \return the number format for the major scale labels of a specified axis
  \param axis axis index
  \retval f format character
  \retval prec precision
  */
void Plot::axisLabelFormat(int axis, char &f, int &prec) const
{
    if (axisValid(axis)) {
        ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
        sd->labelFormat(f, prec);
    } else {
        // for a bad call we return the default values
        f = 'g';
        prec = 4;
    }
}

/*!
  Change the number format for the major scale of a selected axis
  \param axis axis index
  \param f format
  \param prec precision
  */
void Plot::setAxisLabelFormat(int axis, char f, int prec)
{
    if (axisValid(axis)) {
        ScaleDraw *sd = (ScaleDraw *)axisScaleDraw(axis);
        sd->setLabelFormat(f, prec);
    }
}

const QColor &Plot::paletteBackgroundColor() const
{
    return palette().color(QPalette::Window);
}

int Plot::scaleAlignmentToAxis(int alignment)
{
    switch (alignment) {
    case QwtScaleDraw::BottomScale:
        return QwtPlot::xBottom;
    case QwtScaleDraw::TopScale:
        return QwtPlot::xTop;
    case QwtScaleDraw::LeftScale:
        return QwtPlot::yLeft;
    case QwtScaleDraw::RightScale:
        return QwtPlot::yRight;
    default:
        return -1;
    }
}

bool Plot::isLog10ScaleEngine(const QwtScaleEngine *se)
{
    std::unique_ptr<QwtScaleTransformation> xf(se ? se->transformation() : nullptr);
    return xf && xf->type() == QwtScaleTransformation::Log10;
}

bool Plot::isMirrorOppositeAxis(int primaryAxis, int secondaryAxis) const
{
    if (!axisValid(primaryAxis) || !axisValid(secondaryAxis))
        return false;
    if (!axisEnabled(primaryAxis) || !axisEnabled(secondaryAxis))
        return false;
    if (hasAnyItemOnAxis(secondaryAxis))
        return false;
    const Graph *g = qobject_cast<const Graph *>(parent());
    if (g && (g->hasColorScaleOnAxis(secondaryAxis) || g->hasOwnSecondaryScale(secondaryAxis)))
        return false;
    const ScaleDraw *secSd = dynamic_cast<const ScaleDraw *>(axisScaleDraw(secondaryAxis));
    if (!secSd)
        return false;
    if (secSd->hasComponent(QwtAbstractScaleDraw::Labels))
        return false;
    return (secSd->majorTicksStyle() != ScaleDraw::None
            || secSd->minorTicksStyle() != ScaleDraw::None);
}

void Plot::syncMirrorAxisIfNeeded(int changedAxis)
{
    Graph *g = qobject_cast<Graph *>(parent());
    if (changedAxis == QwtPlot::xBottom && isMirrorOppositeAxis(QwtPlot::xBottom, QwtPlot::xTop)) {
        if (g)
            g->updateSecondaryAxis(QwtPlot::xTop);
        else if (const QwtScaleDiv *div = axisScaleDiv(QwtPlot::xBottom))
            setAxisScaleDiv(QwtPlot::xTop, *div);
    } else if (changedAxis == QwtPlot::yLeft
               && isMirrorOppositeAxis(QwtPlot::yLeft, QwtPlot::yRight)) {
        if (g)
            g->updateSecondaryAxis(QwtPlot::yRight);
        else if (const QwtScaleDiv *div = axisScaleDiv(QwtPlot::yLeft))
            setAxisScaleDiv(QwtPlot::yRight, *div);
    } else if (changedAxis == QwtPlot::xTop
               && isMirrorOppositeAxis(QwtPlot::xBottom, QwtPlot::xTop)) {
        if (const QwtScaleDiv *div = axisScaleDiv(QwtPlot::xTop))
            setAxisScaleDiv(QwtPlot::xBottom, *div);
    } else if (changedAxis == QwtPlot::yRight
               && isMirrorOppositeAxis(QwtPlot::yLeft, QwtPlot::yRight)) {
        if (const QwtScaleDiv *div = axisScaleDiv(QwtPlot::yRight))
            setAxisScaleDiv(QwtPlot::yLeft, *div);
    }
}

void Plot::applyBreakIndicator(int axis)
{
    if (!axisValid(axis))
        return;
    Graph *g = qobject_cast<Graph *>(parent());
    if (!g)
        return;
    const Graph::AxisBreakSpec brk = g->axisBreak(axis);
    if (!brk.enabled)
        return;
    ScaleDraw *sd = dynamic_cast<ScaleDraw *>(axisScaleDraw(axis));
    const QwtScaleDiv *div = axisScaleDiv(axis);
    if (!sd || !div)
        return;
    const double lo = qMin(div->lowerBound(), div->upperBound());
    const double hi = qMax(div->lowerBound(), div->upperBound());
    const double bf = qMin(brk.breakFrom, brk.breakTo);
    const double bt = qMax(brk.breakFrom, brk.breakTo);
    const bool straddles = (bf > lo && bt < hi && bt > bf);
    sd->setAxisBreakIndicator(straddles, bf, bt, brk.log10Before, brk.log10After);
}

void Plot::flushPendingWheelUndo()
{
    if (d_wheel_undo_timer && d_wheel_undo_timer->isActive())
        d_wheel_undo_timer->stop();
    if (d_pending_wheel_undo_snap.isEmpty())
        return;
    const QString snap = d_pending_wheel_undo_snap;
    d_pending_wheel_undo_snap.clear();
    if (Graph *g = qobject_cast<Graph *>(parent())) {
        if (MultiLayer *ml = g->multiLayerParent())
            ml->pushUndoSnapshot(tr("Zoom Axes"), snap);
    }
}

void Plot::zoomAxisAroundPos(int axis, int pixelPos, double factor)
{
    if (!axisValid(axis))
        return;

    QwtScaleEngine *se = axisScaleEngine(axis);
    const QwtScaleDiv *scDiv = axisScaleDiv(axis);
    if (!se || !scDiv)
        return;

    const bool inverted = se->testAttribute(QwtScaleEngine::Inverted)
            || (scDiv->lowerBound() > scDiv->upperBound());
    double minVal = std::min(scDiv->lowerBound(), scDiv->upperBound());
    double maxVal = std::max(scDiv->lowerBound(), scDiv->upperBound());
    if (maxVal <= minVal)
        return;

    const QwtScaleMap map = canvasMap(axis);
    Graph *g = qobject_cast<Graph *>(parent());
    if (g)
        g->syncLegendRelativePosBeforeScaleChange();
    const bool hasBreak = (g && g->axisBreak(axis).enabled);
    const Graph::AxisBreakSpec brk = hasBreak ? g->axisBreak(axis) : Graph::AxisBreakSpec();
    const bool isLog = hasBreak ? (brk.log10Before && brk.log10After) : isLog10ScaleEngine(se);

    double newMin = minVal;
    double newMax = maxVal;
    if (hasBreak) {
        // Break-aware zoom: scale the endpoint pixel positions around the cursor and map them back
        // through the installed piecewise (linear/log per side) transformation, which extrapolates
        // naturally beyond the current range. Interpolating min/max linearly (or in pure log) would
        // distort the log side(s) of a mixed lin/log break axis.
        const double p1 = map.p1();
        const double p2 = map.p2();
        if (std::fabs(p2 - p1) <= 1.0)
            return;
        const double pc = qBound(qMin(p1, p2), double(pixelPos), qMax(p1, p2));
        const double pMin = map.xTransform(minVal);
        const double pMax = map.xTransform(maxVal);
        if (!std::isfinite(pMin) || !std::isfinite(pMax))
            return;
        const double a = map.invTransform(pc + (pMin - pc) * factor);
        const double b = map.invTransform(pc + (pMax - pc) * factor);
        if (!std::isfinite(a) || !std::isfinite(b))
            return;
        newMin = qMin(a, b);
        newMax = qMax(a, b);
        if (isLog) {
            if (newMin <= 0.0 && minVal > 0.0) {
                // View not straddling the break (linear map) zoomed out past 0: fall back to a
                // pure log10 zoom about the cursor value so log/log axes stay usable.
                double c = map.invTransform(pc);
                if (!(c > 0.0) || !std::isfinite(c))
                    c = std::sqrt(minVal * maxVal);
                c = qBound(minVal, c, maxVal);
                const double lc = std::log10(c);
                newMin = std::pow(10.0, lc + (std::log10(minVal) - lc) * factor);
                newMax = std::pow(10.0, lc + (std::log10(maxVal) - lc) * factor);
            }
            if (newMin <= 0.0 || std::log10(newMax) - std::log10(newMin) < 1e-6
                || std::log10(newMin) < -300.0 || std::log10(newMax) > 300.0)
                return;
        } else if (newMax - newMin <= 1e-15 * qMax(qAbs(newMin), qAbs(newMax))) {
            return;
        }
    } else {
        double centerVal = map.invTransform(pixelPos);
        if (isLog) {
            if (minVal <= 0.0 || maxVal <= 0.0)
                return;
            if (centerVal <= 0.0 || !std::isfinite(centerVal))
                centerVal = std::sqrt(minVal * maxVal);
            centerVal = qBound(minVal, centerVal, maxVal);
            const double logMin = std::log10(minVal);
            const double logMax = std::log10(maxVal);
            const double logCenter = std::log10(centerVal);
            const double newLogMin = logCenter + (logMin - logCenter) * factor;
            const double newLogMax = logCenter + (logMax - logCenter) * factor;
            if (newLogMax - newLogMin < 1e-6 || newLogMin < -300.0 || newLogMax > 300.0)
                return;
            newMin = std::pow(10.0, newLogMin);
            newMax = std::pow(10.0, newLogMax);
        } else {
            if (!std::isfinite(centerVal))
                centerVal = 0.5 * (minVal + maxVal);
            centerVal = qBound(minVal, centerVal, maxVal);
            newMin = centerVal + (minVal - centerVal) * factor;
            newMax = centerVal + (maxVal - centerVal) * factor;
            if (newMax - newMin <= 1e-15 * qMax(qAbs(newMin), qAbs(newMax)))
                return;
        }
    }

    double effStep = 0.0;
    if (g && !isLog) {
        const double userStep = g->axisStep(axis);
        const double span = newMax - newMin;
        if (userStep > 0.0 && span > 0.0) {
            const double nMaj = span / userStep;
            if (nMaj >= 1.5 && nMaj <= 25.0)
                effStep = userStep;
        }
    }

    int maxMajor = qMax(axisMaxMajor(axis), 2);
    if (g && g->axisFont(axis).pointSize() >= 20 && hasBreak)
        maxMajor = qMin(maxMajor, 5);
    int minorTicks = axisMaxMinor(axis);
    int maxMinIntervals = minorTicks;
    if (minorTicks == 1)
        maxMinIntervals = hasBreak ? 2 : 3;
    else if (minorTicks > 1)
        maxMinIntervals = minorTicks + 1;

    // Never replace or destroy an installed PiecewiseBreakScaleEngine / BrokenScaleEngine!
    QwtScaleDiv div = se->divideScale(newMin, newMax, maxMajor, maxMinIntervals, effStep);
    if (inverted) {
        se->setAttribute(QwtScaleEngine::Inverted);
        if (div.lowerBound() < div.upperBound())
            div.invert();
    }
    setAxisScaleDiv(axis, div);

    if (hasBreak)
        applyBreakIndicator(axis);
    if (g) {
        g->setAxisRangeUserFixed(axis, true); // zoomed / panned by the user
        if (!g->repositionAnchoredOutsideRightLegend())
            g->repositionPinnedLegend();
    }
    syncMirrorAxisIfNeeded(axis);
}

void Plot::panAxisByPixels(int axis, int startPixel, int endPixel)
{
    if (startPixel == endPixel || !axisValid(axis))
        return;

    QwtScaleEngine *se = axisScaleEngine(axis);
    const QwtScaleDiv *scDiv = axisScaleDiv(axis);
    if (!se || !scDiv)
        return;

    const bool inverted = se->testAttribute(QwtScaleEngine::Inverted)
            || (scDiv->lowerBound() > scDiv->upperBound());
    double minVal = std::min(scDiv->lowerBound(), scDiv->upperBound());
    double maxVal = std::max(scDiv->lowerBound(), scDiv->upperBound());
    if (maxVal <= minVal)
        return;

    const QwtScaleMap map = canvasMap(axis);
    Graph *g = qobject_cast<Graph *>(parent());
    if (g)
        g->syncLegendRelativePosBeforeScaleChange();
    const bool hasBreak = (g && g->axisBreak(axis).enabled);
    const Graph::AxisBreakSpec brk = hasBreak ? g->axisBreak(axis) : Graph::AxisBreakSpec();
    const bool isLog = hasBreak ? (brk.log10Before && brk.log10After) : isLog10ScaleEngine(se);

    double newMin = minVal;
    double newMax = maxVal;
    if (hasBreak) {
        // Break-aware pan: shift the endpoint pixels and map them back through the installed
        // piecewise (linear/log per side) transformation, so log sides are not distorted.
        const double p1 = map.p1();
        const double p2 = map.p2();
        if (std::fabs(p2 - p1) <= 1.0)
            return;
        const double dp = double(startPixel - endPixel);
        const double pMin = map.xTransform(minVal);
        const double pMax = map.xTransform(maxVal);
        if (!std::isfinite(pMin) || !std::isfinite(pMax))
            return;
        const double a = map.invTransform(pMin + dp);
        const double b = map.invTransform(pMax + dp);
        if (!std::isfinite(a) || !std::isfinite(b))
            return;
        newMin = qMin(a, b);
        newMax = qMax(a, b);
        if (isLog) {
            if (newMin <= 0.0 && minVal > 0.0) {
                // View not straddling the break (linear map) panned past 0: pan in log10 space.
                const double vStart = map.invTransform(startPixel);
                const double vEnd = map.invTransform(endPixel);
                if (!(vStart > 0.0) || !(vEnd > 0.0))
                    return;
                const double logDelta = std::log10(vStart) - std::log10(vEnd);
                newMin = std::pow(10.0, std::log10(minVal) + logDelta);
                newMax = std::pow(10.0, std::log10(maxVal) + logDelta);
            }
            if (newMin <= 0.0 || std::log10(newMin) < -300.0 || std::log10(newMax) > 300.0)
                return;
        }
        if (!(newMax > newMin))
            return;
    } else {
        const double vStart = map.invTransform(startPixel);
        const double vEnd = map.invTransform(endPixel);
        if (isLog) {
            if (minVal <= 0.0 || maxVal <= 0.0 || vStart <= 0.0 || vEnd <= 0.0)
                return;
            const double logDelta = std::log10(vStart) - std::log10(vEnd);
            const double newLogMin = std::log10(minVal) + logDelta;
            const double newLogMax = std::log10(maxVal) + logDelta;
            if (newLogMin < -300.0 || newLogMax > 300.0)
                return;
            newMin = std::pow(10.0, newLogMin);
            newMax = std::pow(10.0, newLogMax);
        } else {
            const double delta = vStart - vEnd;
            if (!std::isfinite(delta))
                return;
            newMin = minVal + delta;
            newMax = maxVal + delta;
        }
    }

    double effStep = 0.0;
    if (g && !isLog) {
        const double userStep = g->axisStep(axis);
        const double span = newMax - newMin;
        if (userStep > 0.0 && span > 0.0) {
            const double nMaj = span / userStep;
            if (nMaj >= 1.5 && nMaj <= 25.0)
                effStep = userStep;
        }
    }

    int maxMajor = qMax(axisMaxMajor(axis), 2);
    if (g && g->axisFont(axis).pointSize() >= 20 && hasBreak)
        maxMajor = qMin(maxMajor, 5);
    int minorTicks = axisMaxMinor(axis);
    int maxMinIntervals = minorTicks;
    if (minorTicks == 1)
        maxMinIntervals = hasBreak ? 2 : 3;
    else if (minorTicks > 1)
        maxMinIntervals = minorTicks + 1;

    QwtScaleDiv div = se->divideScale(newMin, newMax, maxMajor, maxMinIntervals, effStep);
    if (inverted) {
        se->setAttribute(QwtScaleEngine::Inverted);
        if (div.lowerBound() < div.upperBound())
            div.invert();
    }
    setAxisScaleDiv(axis, div);

    if (hasBreak)
        applyBreakIndicator(axis);
    if (g) {
        g->setAxisRangeUserFixed(axis, true); // zoomed / panned by the user
        if (!g->repositionAnchoredOutsideRightLegend())
            g->repositionPinnedLegend();
    }
    syncMirrorAxisIfNeeded(axis);
}

bool Plot::eventFilter(QObject *object, QEvent *e)
{
    Graph *g = qobject_cast<Graph *>(parent());

    if (e->type() == QEvent::StyleChange || e->type() == QEvent::Polish) {
        QWidget *w = qobject_cast<QWidget *>(object);
        if (w && (w == this || w == canvas() || w == parent() || qobject_cast<QwtScaleWidget *>(w)))
            restoreInkColors(w);
    }

    if (e->type() == QEvent::Paint) {
        syncTickPenWidths();
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            QwtScaleWidget *sw = axisWidget(a);
            if (sw && object == sw) {
                bool beyond = false;
                axisTitleScreenRect(a, &beyond);
                if (beyond) { // PlotAxisTitleOverlay draws the title
                    QPaintEvent *pe = static_cast<QPaintEvent *>(e);
                    if (pe->rect().isValid()) {
                        QPainter painter(sw);
                        painter.save();
                        QPen scalePen = painter.pen();
                        scalePen.setWidth(sw->penWidth());
                        painter.setPen(scalePen);
                        if (sw->scaleDraw())
                            sw->scaleDraw()->draw(&painter, sw->palette());
                        painter.restore();
                        if (sw->isColorBarEnabled() && sw->colorBarWidth() > 0
                            && sw->colorBarInterval().isValid()) {
                            sw->drawColorBar(&painter, sw->colorBarRect(sw->rect()));
                        }
                    }
                    return true;
                }
                break;
            }
        }
    }

    if (object == this && e->type() == QEvent::Paint) {
        if (g && !g->isExporting() && canvas()) {
            const QRect cvRect = canvas()->rect();
            for (int key : g->textMarkerKeys()) {
                Legend *mrk = g->textMarker(key);
                if (!mrk || !mrk->isVisible())
                    continue;
                if (mrk == g->legend() && !g->isLegendVisible())
                    continue;
                const QRect mr = mrk->rect();
                if (mr.right() > cvRect.width() || mr.left() < 0 || mr.bottom() > cvRect.height()
                    || mr.top() < 0) {
                    QPainter p(this);
                    p.translate(canvas()->pos());
                    mrk->draw(&p, canvasMap(mrk->xAxis()), canvasMap(mrk->yAxis()), cvRect);
                }
            }
        }
        return false;
    }

    if ((object == canvas() || object == this)
        && (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick)) {
        if (g && g->scalePicker && !d_is_panning && !d_space_pressed && !d_z_pressed
            && !g->zoomOn() && !g->activeTool() && !g->rangeSelectorsEnabled()
            && !g->drawLineActive() && !g->drawTextActive()) {
            QMouseEvent *me = static_cast<QMouseEvent *>(e);
            QWidget *objWidget = static_cast<QWidget *>(object);
            for (int a = 0; a < QwtPlot::axisCnt; ++a) {
                if (!axisEnabled(a))
                    continue;
                QwtScaleWidget *sw = axisWidget(a);
                if (!sw || !sw->isVisible() || sw->title().text().isEmpty())
                    continue;
                const QPointF shift = sw->property("_toriAxisTitleShift").toPointF();
                if (std::hypot(shift.x(), shift.y()) <= 1e-4)
                    continue;
                const QRect trSw = g->scalePicker->titleRect(sw);
                if (!trSw.isValid() || trSw.isEmpty())
                    continue;
                const QPoint topLeftInObj = objWidget->mapFromGlobal(sw->mapToGlobal(trSw.topLeft()));
                const QRect trInObj(topLeftInObj, trSw.size());
                if (trInObj.contains(me->pos())) {
                    if (e->type() == QEvent::MouseButtonDblClick
                        && me->button() == Qt::LeftButton) {
                        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                            bar->hide();
                        sw->setFocus();
                        g->activateGraph();
                        g->scalePicker->selectTitle(sw, true);
                        const QRect globalRect(sw->mapToGlobal(trSw.topLeft()), trSw.size());
                        CanvasInlineTextEditor::openForAxisTitle(g, a, globalRect);
                        me->accept();
                        return true;
                    } else if (e->type() == QEvent::MouseButtonPress
                               && me->button() == Qt::LeftButton) {
                        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                            bar->hide();
                        sw->setFocus();
                        g->activateGraph();
                        g->scalePicker->selectTitle(sw, true);
                        me->accept();
                        return true;
                    } else if (e->type() == QEvent::MouseButtonPress
                               && me->button() == Qt::RightButton) {
                        sw->setFocus();
                        g->activateGraph();
                        g->scalePicker->selectTitle(sw, true);
                        emit g->scalePicker->axisTitleRightClicked(sw->alignment());
                        me->accept();
                        return true;
                    }
                }
            }
        }
    }

    if (e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) {
        if (QWidget *fw = QApplication::focusWidget()) {
            if (qobject_cast<QLineEdit *>(fw) || qobject_cast<QTextEdit *>(fw)
                || qobject_cast<QPlainTextEdit *>(fw) || qobject_cast<QAbstractSpinBox *>(fw)) {
                return false;
            }
        }
    }

    if (object == canvas() || object == this || object == parent()) {
        if (e->type() == QEvent::KeyPress) {
            QKeyEvent *ke = static_cast<QKeyEvent *>(e);
            const Qt::KeyboardModifiers mods = ke->modifiers();
            if (ke->key() == Qt::Key_Left || ke->key() == Qt::Key_Right || ke->key() == Qt::Key_Up
                || ke->key() == Qt::Key_Down) {
                QWidget *fw = QApplication::focusWidget();
                const auto *smr = qobject_cast<SelectionMoveResizer *>(fw);
                if ((!smr || smr->parentWidget() == canvas()) && g && !g->activeTool()
                    && !g->rangeSelectorsEnabled()) {
                    int step = 2;
                    if (mods & Qt::ShiftModifier)
                        step = 10;
                    else if (mods & (Qt::ControlModifier | Qt::AltModifier))
                        step = 1;
                    int dx = 0, dy = 0;
                    if (ke->key() == Qt::Key_Left)
                        dx = -step;
                    else if (ke->key() == Qt::Key_Right)
                        dx = step;
                    else if (ke->key() == Qt::Key_Up)
                        dy = -step;
                    else if (ke->key() == Qt::Key_Down)
                        dy = step;
                    if (g->nudgeSelectedElement(dx, dy)) {
                        ke->accept();
                        return true;
                    }
                }
            }
            if (ke->key() == Qt::Key_Z && (mods & Qt::AltModifier) && !(mods & Qt::ControlModifier)) {
                d_z_pressed = false;
                flushPendingWheelUndo();
                if (g && g->stepZoomHistory((mods & Qt::ShiftModifier) ? +1 : -1)) {
                    ke->accept();
                    return true;
                }
            } else if (ke->key() == Qt::Key_Escape && mods == Qt::NoModifier) {
                d_space_pressed = false;
                d_z_pressed = false;
                d_x_pressed = false;
                d_y_pressed = false;
                if (d_is_panning) {
                    d_is_panning = false;
                    setProperty("_panUndoSnap", QString());
                    setProperty("_panMoved", false);
                    if (canvas())
                        canvas()->setCursor(Qt::ArrowCursor);
                    ke->accept();
                    return true;
                }
                if (g && g->handleEscapeKey()) {
                    ke->accept();
                    return true;
                }
            } else if ((ke->key() == Qt::Key_BracketLeft || ke->key() == Qt::Key_BracketRight)
                       && (mods == Qt::NoModifier || mods == Qt::KeypadModifier)) {
                if (g && g->cycleSelectableCurve(ke->key() == Qt::Key_BracketRight ? +1 : -1)) {
                    ke->accept();
                    return true;
                }
            }

            if (!ke->isAutoRepeat()) {
                const bool pointerIdle = !d_is_panning && canvas()
                        && (!g
                            || (!g->zoomOn() && !g->activeTool() && !g->rangeSelectorsEnabled()
                                && !g->drawLineActive() && !g->drawTextActive()));
                if (ke->key() == Qt::Key_Space && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
                    d_space_pressed = true;
                    if (pointerIdle)
                        canvas()->setCursor(Qt::OpenHandCursor);
                } else if (ke->key() == Qt::Key_Z
                           && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
                    d_z_pressed = true;
                    if (pointerIdle)
                        canvas()->setCursor(Qt::CrossCursor);
                } else if (ke->key() == Qt::Key_X
                           && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
                    d_x_pressed = true;
                } else if (ke->key() == Qt::Key_Y
                           && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
                    d_y_pressed = true;
                }
            }
        } else if (e->type() == QEvent::KeyRelease) {
            QKeyEvent *ke = static_cast<QKeyEvent *>(e);
            if (!ke->isAutoRepeat()) {
                if (ke->key() == Qt::Key_Space) {
                    d_space_pressed = false;
                    if (!d_is_panning && canvas())
                        canvas()->setCursor(d_z_pressed ? Qt::CrossCursor : Qt::ArrowCursor);
                } else if (ke->key() == Qt::Key_Z) {
                    d_z_pressed = false;
                    if (!d_is_panning && canvas() && !d_space_pressed)
                        canvas()->setCursor(Qt::ArrowCursor);
                } else if (ke->key() == Qt::Key_X) {
                    d_x_pressed = false;
                } else if (ke->key() == Qt::Key_Y) {
                    d_y_pressed = false;
                }
            }
        } else if (e->type() == QEvent::FocusOut || e->type() == QEvent::WindowDeactivate) {
            d_space_pressed = false;
            d_z_pressed = false;
            d_x_pressed = false;
            d_y_pressed = false;
            clearHoverPoint();
            flushPendingWheelUndo();
            if (!d_is_panning && canvas())
                canvas()->setCursor(Qt::ArrowCursor);
        }
    }

    if (object == canvas()) {
        if (g && g->isPiePlot())
            return QwtPlot::eventFilter(object, e);

        switch (e->type()) {
        case QEvent::Wheel: {
            QWheelEvent *we = static_cast<QWheelEvent *>(e);
            const Qt::KeyboardModifiers mods = we->modifiers();
            MultiLayer *mlParent = g ? g->multiLayerParent() : nullptr;
            const bool originUi = (mlParent && mlParent->isOriginProStyle());
            if (!originUi && (mods & Qt::ControlModifier)) {
                we->ignore();
                return false;
            }
            if (g && (g->zoomOn() || g->activeTool()))
                return QwtPlot::eventFilter(object, e);

            // B-04: In GUI 1.0.0 (isOriginProStyle), wheel over the canvas scrolls the page
            // (Shift+Wheel horizontally); zooming axes from the canvas requires Ctrl+Wheel.
            if (originUi && !(mods & Qt::ControlModifier) && !d_x_pressed && !d_y_pressed
                && !d_z_pressed) {
                QScrollArea *cs = mlParent->findChild<QScrollArea *>(
                        QStringLiteral("MultiLayerCanvasScroll"));
                if (cs) {
                    const bool horiz = (mods & Qt::ShiftModifier)
                            || (we->angleDelta().y() == 0 && we->angleDelta().x() != 0);
                    QScrollBar *sb = horiz ? cs->horizontalScrollBar() : cs->verticalScrollBar();
                    if (sb && sb->maximum() > sb->minimum()) {
                        int d = horiz ? (we->angleDelta().x() != 0 ? we->angleDelta().x()
                                                                   : we->angleDelta().y())
                                      : we->angleDelta().y();
                        if (d == 0)
                            d = horiz ? we->pixelDelta().x() : we->pixelDelta().y();
                        if (d != 0) {
                            const int step = qRound((double(d) / 120.0)
                                                    * double(qMax(12, sb->singleStep() * 3)));
                            sb->setValue(sb->value() - (step != 0 ? step : (d > 0 ? 12 : -12)));
                            we->accept();
                            return true;
                        }
                    }
                }
                we->ignore();
                return false;
            }

            // When the page is zoomed in (> 101%) and scrollbars are active, let plain
            // unmodified wheel events scroll the page viewport instead of accidentally
            // rescaling and locking carefully formatted plot axes. Normal 100% view
            // (Suite 6) and modifier/hotkey wheel gestures keep zooming axes as before.
            if (!originUi && mods == Qt::NoModifier && !d_x_pressed && !d_y_pressed
                && !d_z_pressed && mlParent) {
                if (mlParent->pageZoom() > 1.01) {
                    QScrollArea *cs = mlParent->findChild<QScrollArea *>(
                            QStringLiteral("MultiLayerCanvasScroll"));
                    const bool vScrollActive = cs && cs->verticalScrollBar()
                            && cs->verticalScrollBar()->maximum()
                                    > cs->verticalScrollBar()->minimum();
                    const bool hScrollActive = cs && cs->horizontalScrollBar()
                            && cs->horizontalScrollBar()->maximum()
                                    > cs->horizontalScrollBar()->minimum();
                    if (!cs || vScrollActive || hScrollActive) {
                        we->ignore();
                        return false;
                    }
                }
            }

            int delta = we->angleDelta().y();
            if (delta == 0)
                delta = we->angleDelta().x();
            if (delta == 0)
                return false;

            clearHoverPoint();
            const double factor = (delta > 0) ? 0.85 : (1.0 / 0.85);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
            const QPoint pos = we->position().toPoint();
#else
            const QPoint pos = we->pos();
#endif
            bool zoomX = true;
            bool zoomY = true;
            if (d_x_pressed && !d_y_pressed && !d_z_pressed) {
                zoomX = true;
                zoomY = false;
            } else if (d_y_pressed && !d_x_pressed && !d_z_pressed) {
                zoomX = false;
                zoomY = true;
            } else if (d_z_pressed) {
                zoomX = true;
                zoomY = true;
            } else if (mods & Qt::ShiftModifier) {
                zoomX = true;
                zoomY = false;
            } else if (mods & Qt::AltModifier) {
                zoomX = false;
                zoomY = true;
            }

            if (!d_wheel_undo_timer->isActive()) {
                if (g) {
                    g->recordZoomHistorySnapshot();
                    if (MultiLayer *ml = g->multiLayerParent())
                        d_pending_wheel_undo_snap = ml->captureUndoSnapshot();
                }
            }
            d_wheel_undo_timer->start(300);

            if (zoomX) {
                zoomAxisAroundPos(QwtPlot::xBottom, pos.x(), factor);
                if (movesWithCanvas(QwtPlot::xTop))
                    zoomAxisAroundPos(QwtPlot::xTop, pos.x(), factor);
            }
            if (zoomY) {
                zoomAxisAroundPos(QwtPlot::yLeft, pos.y(), factor);
                if (movesWithCanvas(QwtPlot::yRight))
                    zoomAxisAroundPos(QwtPlot::yRight, pos.y(), factor);
            }
            if (g) {
                g->enableAutoscaling(false);
                g->syncChildLinkedLayers();
                replot();
                g->notifyChanges();
            } else {
                replot();
            }
            we->accept();
            return true;
        }

        case QEvent::MouseButtonDblClick: {
            QMouseEvent *me = static_cast<QMouseEvent *>(e);
            if (me->button() == Qt::MiddleButton) {
                flushPendingWheelUndo();
                d_is_panning = false;
                canvas()->setCursor(d_space_pressed ? Qt::OpenHandCursor : Qt::ArrowCursor);
                MultiLayer *ml = g ? g->multiLayerParent() : nullptr;
                const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
                if (g) {
                    g->setAutoScale();
                } else {
                    for (int a = 0; a < QwtPlot::axisCnt; ++a)
                        setAxisAutoScale(a);
                    replot();
                }
                if (ml && !beforeSnap.isEmpty())
                    ml->pushUndoSnapshot(tr("Autoscale Axes"), beforeSnap);
                me->accept();
                return true;
            }
            break;
        }

        case QEvent::MouseButtonPress: {
            QMouseEvent *me = static_cast<QMouseEvent *>(e);
            clearHoverPoint();
            const bool isPanTrigger = (me->button() == Qt::MiddleButton)
                    || (me->button() == Qt::LeftButton && !d_z_pressed
                        && ((me->modifiers() & Qt::AltModifier) || d_space_pressed));
            if (isPanTrigger
                && (!g
                    || (!g->zoomOn() && !g->activeTool() && !g->drawLineActive()
                        && !g->drawTextActive()))) {
                flushPendingWheelUndo();
                d_is_panning = true;
                d_pan_last_pos = me->pos();
                MultiLayer *ml = g ? g->multiLayerParent() : nullptr;
                setProperty("_panUndoSnap", ml ? ml->captureUndoSnapshot() : QString());
                setProperty("_panMoved", false);
                canvas()->setCursor(Qt::ClosedHandCursor);
                me->accept();
                return true;
            }
            break;
        }

        case QEvent::MouseMove: {
            if (d_is_panning) {
                QMouseEvent *me = static_cast<QMouseEvent *>(e);
                if (!(me->buttons() & (Qt::MiddleButton | Qt::LeftButton))) {
                    d_is_panning = false;
                    canvas()->setCursor(d_space_pressed ? Qt::OpenHandCursor : Qt::ArrowCursor);
                    const QString beforeSnap = property("_panUndoSnap").toString();
                    if (property("_panMoved").toBool() && g) {
                        if (MultiLayer *ml = g->multiLayerParent()) {
                            if (!beforeSnap.isEmpty())
                                ml->pushUndoSnapshot(tr("Pan Axes"), beforeSnap, 701);
                        }
                    }
                    setProperty("_panUndoSnap", QString());
                    setProperty("_panMoved", false);
                    return false;
                }
                const QPoint curPos = me->pos();
                if (curPos != d_pan_last_pos) {
                    if (!property("_panMoved").toBool() && g)
                        g->recordZoomHistorySnapshot();
                    setProperty("_panMoved", true);
                    panAxisByPixels(QwtPlot::xBottom, d_pan_last_pos.x(), curPos.x());
                    if (movesWithCanvas(QwtPlot::xTop))
                        panAxisByPixels(QwtPlot::xTop, d_pan_last_pos.x(), curPos.x());
                    panAxisByPixels(QwtPlot::yLeft, d_pan_last_pos.y(), curPos.y());
                    if (movesWithCanvas(QwtPlot::yRight))
                        panAxisByPixels(QwtPlot::yRight, d_pan_last_pos.y(), curPos.y());
                    d_pan_last_pos = curPos;
                    if (g) {
                        g->enableAutoscaling(false);
                        g->syncChildLinkedLayers();
                        replot();
                        g->notifyChanges();
                    } else {
                        replot();
                    }
                }
                me->accept();
                return true;
            }
            break;
        }

        case QEvent::MouseButtonRelease: {
            if (d_is_panning) {
                QMouseEvent *me = static_cast<QMouseEvent *>(e);
                if (me->button() == Qt::MiddleButton || me->button() == Qt::LeftButton) {
                    d_is_panning = false;
                    canvas()->setCursor(d_space_pressed ? Qt::OpenHandCursor : Qt::ArrowCursor);
                    const QString beforeSnap = property("_panUndoSnap").toString();
                    if (property("_panMoved").toBool() && g) {
                        if (MultiLayer *ml = g->multiLayerParent()) {
                            if (!beforeSnap.isEmpty())
                                ml->pushUndoSnapshot(tr("Pan Axes"), beforeSnap, 701);
                        }
                    }
                    setProperty("_panUndoSnap", QString());
                    setProperty("_panMoved", false);
                    me->accept();
                    return true;
                }
            }
            break;
        }

        default:
            break;
        }
    }
    return QwtPlot::eventFilter(object, e);
}

// ---- Display-only font zoom (page zoom with Ctrl+wheel) ----------------------------------------

QFont Plot::zoomFont(ZoomFontSlot &slot, const QFont &stored)
{
    slot.active = false;
    const double scale = d_display_font_scale;
    if (std::fabs(scale - 1.0) < 1e-9)
        return stored;
    const double pt = stored.pointSizeF();
    const int px = stored.pixelSize();
    if (pt <= 0.0 && px <= 0)
        return stored;

    QFont shown = stored;
    slot.pixel = (pt <= 0.0);
    if (slot.pixel) {
        slot.storedSize = px;
        shown.setPixelSize(qMax(1, qRound(px * scale)));
        slot.shownSize = shown.pixelSize();
    } else {
        slot.storedSize = pt;
        shown.setPointSizeF(qMax(0.5, pt * scale));
        slot.shownSize = shown.pointSizeF();
    }
    slot.active = true;
    return shown;
}

QFont Plot::unzoomFont(const ZoomFontSlot &slot, const QFont &shown) const
{
    if (!slot.active)
        return shown;
    const double cur = slot.pixel ? double(shown.pixelSize()) : shown.pointSizeF();
    if (cur <= 0.0 || std::fabs(cur - slot.shownSize) > 1e-3)
        return shown; // written behind our back (in stored units): take it as it is
    QFont stored = shown;
    if (slot.pixel)
        stored.setPixelSize(qRound(slot.storedSize));
    else
        stored.setPointSizeF(slot.storedSize);
    return stored;
}

QFont Plot::displayFont(const QFont &stored) const
{
    const double scale = d_display_font_scale;
    if (std::fabs(scale - 1.0) < 1e-9)
        return stored;
    QFont shown = stored;
    if (stored.pointSizeF() > 0.0)
        shown.setPointSizeF(qMax(0.5, stored.pointSizeF() * scale));
    else if (stored.pixelSize() > 0)
        shown.setPixelSize(qMax(1, qRound(stored.pixelSize() * scale)));
    return shown;
}

void Plot::setAxisFont(int axisId, const QFont &f)
{
    if (axisId < 0 || axisId >= axisCnt) {
        QwtPlot::setAxisFont(axisId, f);
        return;
    }
    const QFont shown = zoomFont(d_zoom_axis_font[axisId], f);
    QwtPlot::setAxisFont(axisId, shown);
    if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(axisScaleDraw(axisId)))
        sd->setAxisFontHint(shown);
}

QFont Plot::axisFont(int axisId) const
{
    const QFont shown = QwtPlot::axisFont(axisId);
    if (axisId < 0 || axisId >= axisCnt)
        return shown;
    return unzoomFont(d_zoom_axis_font[axisId], shown);
}

void Plot::setAxisTitle(int axisId, const QwtText &title)
{
    // Axis titles never word-wrap; a long one is broken with explicit line breaks
    // (auto_layout's wrapTitleTextBalanced) or flagged as clipped by LayoutLint. QwtScaleWidget
    // turns Qt::TextWordWrap on by default, which only the axes whose titles the constructor
    // replaces (yLeft, xBottom) used to lose. A wrapping yRight/xTop title feeds back through
    // QwtPlotLayout::expandLineBreaks(): Japanese text breaks between any two characters, so a
    // short canvas wraps the vertical title into more columns, which narrows the canvas, which
    // wraps the horizontal title into more lines, ... until the canvas rect is negative. Which
    // fonts tip it over depends on the line height (BIZ UDPGothic vs the Windows fallback).
    QwtText t = title;
    t.setRenderFlags(t.renderFlags() & ~Qt::TextWordWrap);
    if (axisId < 0 || axisId >= axisCnt
        || !t.testPaintAttribute(QwtText::PaintUsingTextFont)) {
        if (axisId >= 0 && axisId < axisCnt)
            d_zoom_axis_title_font[axisId].active = false;
        QwtPlot::setAxisTitle(axisId, t);
        return;
    }
    QwtText shown = t;
    shown.setFont(zoomFont(d_zoom_axis_title_font[axisId], t.font()));
    QwtPlot::setAxisTitle(axisId, shown);
}

QwtText Plot::axisTitle(int axisId) const
{
    QwtText t = QwtPlot::axisTitle(axisId);
    if (axisId < 0 || axisId >= axisCnt || !t.testPaintAttribute(QwtText::PaintUsingTextFont))
        return t;
    const ZoomFontSlot &slot = d_zoom_axis_title_font[axisId];
    if (slot.active)
        t.setFont(unzoomFont(slot, t.font()));
    return t;
}

void Plot::setTitle(const QwtText &t)
{
    if (!t.testPaintAttribute(QwtText::PaintUsingTextFont)) {
        d_zoom_title_font.active = false;
        QwtPlot::setTitle(t);
        return;
    }
    QwtText shown = t;
    shown.setFont(zoomFont(d_zoom_title_font, t.font()));
    QwtPlot::setTitle(shown);
}

QwtText Plot::title() const
{
    QwtText t = QwtPlot::title();
    if (d_zoom_title_font.active && t.testPaintAttribute(QwtText::PaintUsingTextFont))
        t.setFont(unzoomFont(d_zoom_title_font, t.font()));
    return t;
}

void Plot::setDisplayFontScale(double scale)
{
    if (!std::isfinite(scale) || scale <= 0.0)
        scale = 1.0;
    scale = qBound(0.05, scale, 20.0);
    if (std::fabs(scale - d_display_font_scale) < 1e-9)
        return;

    // Read every stored font at the old zoom, then write it back at the new one. The stored pt
    // is carried over as is, so zooming 2.0 -> 0.5 -> 1.0 ends on exactly the original fonts.
    QFont axisFonts[axisCnt];
    QwtText axisTitles[axisCnt];
    for (int a = 0; a < axisCnt; ++a) {
        axisFonts[a] = axisFont(a);
        axisTitles[a] = axisTitle(a);
    }
    const QwtText plotTitle = title();

    d_display_font_scale = scale;
    for (int a = 0; a < axisCnt; ++a) {
        setAxisFont(a, axisFonts[a]);
        setAxisTitle(a, axisTitles[a]);
    }
    setTitle(plotTitle);
    if (canvas())
        canvas()->update();
}

namespace {
//! QSvgGenerator names only the font that was asked for. The places of the text runs are computed
//! with the fonts Qt takes for the characters that this one does not have (kana in Arial), so a
//! text with such characters names them as well; a viewer with a wider font let the runs overlap.
void nameSvgFallbackFonts(QString &xml)
{
    static const QRegularExpression kTextRx(
            QStringLiteral("<text\\b[^>]*\\bfont-family=\"([^\"]+)\"[^>]*>([^<]*)</text>"));
    QString out;
    int lastPos = 0;
    auto it = kTextRx.globalMatch(xml);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString text = m.captured(2);
        if (std::all_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() < 0x80; }))
            continue;
        const QString family = m.captured(1);
        QTextLayout layout(text, QFont(family));
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        QStringList used { family };
        for (const QGlyphRun &run : layout.glyphRuns()) {
            const QString name = run.rawFont().familyName();
            if (!name.isEmpty() && !used.contains(name, Qt::CaseInsensitive))
                used << name;
        }
        if (used.size() < 2)
            continue;
        out += xml.midRef(lastPos, m.capturedEnd(1) - lastPos);
        for (int i = 1; i < used.size(); ++i)
            out += QStringLiteral(", '%1'").arg(used[i].toHtmlEscaped());
        lastPos = m.capturedEnd(1);
    }
    if (lastPos > 0)
        xml = out + xml.midRef(lastPos);
}
} // namespace

void Plot::injectSvgClipPaths(QByteArray &svg)
{
    if (svg.isEmpty())
        return;

    QString xml = QString::fromUtf8(svg);

    // Upgrade QSvgGenerator's SVG 1.2 Tiny header to SVG 1.1 so <clipPath> is valid.
    const int svgPos = xml.indexOf(QStringLiteral("<svg"));
    const int svgEnd = (svgPos >= 0) ? xml.indexOf(QLatin1Char('>'), svgPos) : -1;
    if (svgPos >= 0 && svgEnd > svgPos) {
        QString head = xml.mid(svgPos, svgEnd - svgPos);
        static const QRegularExpression kVerRx(QStringLiteral("\\bversion=\"1\\.2\""));
        static const QRegularExpression kProfRx(
                QStringLiteral("\\s+baseProfile=\"tiny\""));
        head.replace(kVerRx, QStringLiteral("version=\"1.1\""));
        head.remove(kProfRx);
        xml.replace(svgPos, svgEnd - svgPos, head);
    }
    nameSvgFallbackFonts(xml);

    static const QRegularExpression kSentinelRx(QStringLiteral(
            "<g\\b([^>]*)fill=\"#(010203|010204)\"([^>]*)>\\s*<(rect|path)\\b([^>]*)/>\\s*</g>"));
    static const QRegularExpression kPathRx(QStringLiteral("\\bd=\"([^\"]+)\""));
    static const QRegularExpression kXAttrRx(QStringLiteral("\\bx=\"([^\"]+)\""));
    static const QRegularExpression kYAttrRx(QStringLiteral("\\by=\"([^\"]+)\""));
    static const QRegularExpression kWAttrRx(QStringLiteral("\\bwidth=\"([^\"]+)\""));
    static const QRegularExpression kHAttrRx(QStringLiteral("\\bheight=\"([^\"]+)\""));
    static const QRegularExpression kMatrixRx(QStringLiteral(
            "transform=\"matrix\\(([^,]+),([^,]+),([^,]+),([^,]+),([^,]+),([^\\)]+)\\)\""));

    QVector<QRectF> clipRects;
    QString clipPaths; // of the other clips (see redrawInFront())
    int clipPathCount = 0;
    QString out;
    out.reserve(xml.size() + 512);
    int lastPos = 0;
    int openDepth = 0;

    auto it = kSentinelRx.globalMatch(xml);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString gAttrs = m.captured(1) + m.captured(3);
        if (!gAttrs.contains(QStringLiteral("fill-opacity=\"0\""))
            || !gAttrs.contains(QStringLiteral("stroke=\"none\""))) {
            continue;
        }
        out += xml.midRef(lastPos, m.capturedStart() - lastPos);
        lastPos = m.capturedEnd();

        if (m.captured(2) == QLatin1String("010203")) {
            const QString rectAttrs = m.captured(5);
            const auto mx = kXAttrRx.match(rectAttrs);
            const auto my = kYAttrRx.match(rectAttrs);
            const auto mw = kWAttrRx.match(rectAttrs);
            const auto mh = kHAttrRx.match(rectAttrs);
            bool okX = false, okY = false, okW = false, okH = false;
            const double rx = mx.hasMatch() ? mx.captured(1).toDouble(&okX) : 0.0;
            const double ry = my.hasMatch() ? my.captured(1).toDouble(&okY) : 0.0;
            const double rw = mw.hasMatch() ? mw.captured(1).toDouble(&okW) : 0.0;
            const double rh = mh.hasMatch() ? mh.captured(1).toDouble(&okH) : 0.0;
            QTransform xf;
            const auto mm = kMatrixRx.match(gAttrs);
            if (mm.hasMatch()) {
                bool o1 = false, o2 = false, o3 = false, o4 = false, o5 = false, o6 = false;
                const double a = mm.captured(1).toDouble(&o1);
                const double b = mm.captured(2).toDouble(&o2);
                const double c = mm.captured(3).toDouble(&o3);
                const double d = mm.captured(4).toDouble(&o4);
                const double e = mm.captured(5).toDouble(&o5);
                const double f = mm.captured(6).toDouble(&o6);
                if (o1 && o2 && o3 && o4 && o5 && o6)
                    xf = QTransform(a, b, c, d, e, f);
            }
            if (m.captured(4) == QLatin1String("path")) {
                clipPaths += QStringLiteral("<clipPath id=\"tg_plot_clip_p%1\"><path "
                                            "clip-rule=\"nonzero\" %2 d=\"%3\"/></clipPath>\n")
                                     .arg(QString::number(clipPathCount), mm.captured(0),
                                          kPathRx.match(rectAttrs).captured(1));
                out += QStringLiteral("<g clip-path=\"url(#tg_plot_clip_p%1)\">")
                               .arg(clipPathCount++);
                ++openDepth;
            } else if (okX && okY && okW && okH && rw > 0.0 && rh > 0.0) {
                const QRectF mapped = xf.mapRect(QRectF(rx, ry, rw, rh));
                int clipIdx = -1;
                for (int ci = 0; ci < clipRects.size(); ++ci) {
                    const QRectF &er = clipRects.at(ci);
                    if (std::abs(er.x() - mapped.x()) < 1e-3
                        && std::abs(er.y() - mapped.y()) < 1e-3
                        && std::abs(er.width() - mapped.width()) < 1e-3
                        && std::abs(er.height() - mapped.height()) < 1e-3) {
                        clipIdx = ci;
                        break;
                    }
                }
                if (clipIdx < 0) {
                    clipIdx = clipRects.size();
                    clipRects.append(mapped);
                }
                out += QStringLiteral("<g clip-path=\"url(#tg_plot_clip_%1)\">").arg(clipIdx);
                ++openDepth;
            }
        } else {
            if (openDepth > 0) {
                out += QStringLiteral("</g>");
                --openDepth;
            }
        }
    }
    out += xml.midRef(lastPos);

    if (clipRects.isEmpty() && clipPathCount == 0) {
        svg = out.toUtf8();
        return;
    }

    while (openDepth > 0) {
        const int endSvgIdx = out.lastIndexOf(QStringLiteral("</svg>"));
        if (endSvgIdx >= 0)
            out.insert(endSvgIdx, QStringLiteral("</g>"));
        else
            out += QStringLiteral("</g>");
        --openDepth;
    }

    QString defsBlock;
    for (int ci = 0; ci < clipRects.size(); ++ci) {
        const QRectF &r = clipRects.at(ci);
        defsBlock += QStringLiteral("<clipPath id=\"tg_plot_clip_%1\"><rect x=\"%2\" y=\"%3\" "
                                    "width=\"%4\" height=\"%5\"/></clipPath>\n")
                             .arg(ci)
                             .arg(r.x(), 0, 'f', 3)
                             .arg(r.y(), 0, 'f', 3)
                             .arg(r.width(), 0, 'f', 3)
                             .arg(r.height(), 0, 'f', 3);
    }

    defsBlock += clipPaths;

    const int defsOpen = out.indexOf(QStringLiteral("<defs>"));
    if (defsOpen >= 0) {
        out.insert(defsOpen + 6, QLatin1Char('\n') + defsBlock);
    } else {
        const int firstG = out.indexOf(QStringLiteral("<g"));
        if (firstG >= 0) {
            out.insert(firstG, QStringLiteral("<defs>\n") + defsBlock + QStringLiteral("</defs>\n"));
        }
    }

    svg = out.toUtf8();
}

namespace {

bool inflateZlibBytes(const QByteArray &in, QByteArray &out)
{
    out.clear();
    if (in.isEmpty())
        return true;
    z_stream strm {};
    strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
    strm.avail_in = static_cast<uInt>(in.size());
    if (inflateInit(&strm) != Z_OK)
        return false;
    char buf[16384];
    int ret = Z_OK;
    do {
        strm.next_out = reinterpret_cast<Bytef *>(buf);
        strm.avail_out = sizeof(buf);
        ret = inflate(&strm, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&strm);
            return false;
        }
        const int have = static_cast<int>(sizeof(buf)) - static_cast<int>(strm.avail_out);
        if (have > 0)
            out.append(buf, have);
    } while (ret != Z_STREAM_END && strm.avail_out == 0);
    inflateEnd(&strm);
    return ret == Z_STREAM_END;
}

bool deflateZlibBytes(const QByteArray &in, QByteArray &out)
{
    uLongf destLen = compressBound(static_cast<uLong>(in.size()));
    out.resize(static_cast<int>(destLen));
    const int rc = compress2(reinterpret_cast<Bytef *>(out.data()), &destLen,
                             reinterpret_cast<const Bytef *>(in.constData()),
                             static_cast<uLong>(in.size()), Z_DEFAULT_COMPRESSION);
    if (rc != Z_OK) {
        out.clear();
        return false;
    }
    out.resize(static_cast<int>(destLen));
    return true;
}

struct PdfParsedObj
{
    int id = 0;
    int gen = 0;
    QByteArray body;
};

bool isPdfCjkCodepoint(uint32_t cp)
{
    return (cp >= 0x3000 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF)
            || (cp >= 0xFF00 && cp <= 0xFFEF);
}

bool isFullWidthCjkCodepoint(uint32_t cp)
{
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3041 && cp <= 0x3096)
            || (cp >= 0x30A1 && cp <= 0x30FA) || (cp >= 0x3000 && cp <= 0x303F)
            || (cp >= 0xFF01 && cp <= 0xFF60);
}

QHash<int, uint32_t> parseToUnicodeCMap(const QByteArray &cmapBytes)
{
    QHash<int, uint32_t> map;
    const QString txt = QString::fromLatin1(cmapBytes);
    static const QRegularExpression kBfCharBlockRx(
            QStringLiteral("beginbfchar\\s*(.*?)\\s*endbfchar"),
            QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression kBfCharPairRx(
            QStringLiteral("<([0-9A-Fa-f]+)>\\s*<([0-9A-Fa-f]+)>"));
    auto itC = kBfCharBlockRx.globalMatch(txt);
    while (itC.hasNext()) {
        const QString blk = itC.next().captured(1);
        auto itP = kBfCharPairRx.globalMatch(blk);
        while (itP.hasNext()) {
            const auto m = itP.next();
            bool ok1 = false, ok2 = false;
            const int cid = m.captured(1).toInt(&ok1, 16);
            const uint32_t uni = m.captured(2).left(4).toUInt(&ok2, 16);
            if (ok1 && ok2)
                map.insert(cid, uni);
        }
    }
    static const QRegularExpression kBfRangeBlockRx(
            QStringLiteral("beginbfrange\\s*(.*?)\\s*endbfrange"),
            QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression kBfRangeRx(
            QStringLiteral("<([0-9A-Fa-f]+)>\\s*<([0-9A-Fa-f]+)>\\s*<([0-9A-Fa-f]+)>"));
    auto itR = kBfRangeBlockRx.globalMatch(txt);
    while (itR.hasNext()) {
        const QString blk = itR.next().captured(1);
        auto itP = kBfRangeRx.globalMatch(blk);
        while (itP.hasNext()) {
            const auto m = itP.next();
            bool ok1 = false, ok2 = false, ok3 = false;
            const int c1 = m.captured(1).toInt(&ok1, 16);
            const int c2 = m.captured(2).toInt(&ok2, 16);
            const uint32_t u0 = m.captured(3).left(4).toUInt(&ok3, 16);
            if (ok1 && ok2 && ok3 && c2 >= c1 && (c2 - c1) <= 4096) {
                for (int c = c1; c <= c2; ++c)
                    map.insert(c, u0 + static_cast<uint32_t>(c - c1));
            }
        }
    }
    return map;
}

QHash<int, double> parseCidWArray(const QByteArray &cidDict)
{
    QHash<int, double> widths;
    const int wPos = cidDict.indexOf("/W");
    if (wPos < 0)
        return widths;
    const int arrStart = cidDict.indexOf('[', wPos);
    if (arrStart < 0)
        return widths;
    int depth = 0;
    int arrEnd = -1;
    for (int i = arrStart; i < cidDict.size(); ++i) {
        if (cidDict[i] == '[')
            ++depth;
        else if (cidDict[i] == ']') {
            --depth;
            if (depth == 0) {
                arrEnd = i;
                break;
            }
        }
    }
    if (arrEnd <= arrStart)
        return widths;
    const QString body = QString::fromLatin1(cidDict.mid(arrStart + 1, arrEnd - arrStart - 1));
    static const QRegularExpression kTokRx(QStringLiteral("\\[|\\]|-?[0-9]+(?:\\.[0-9]+)?"));
    QStringList toks;
    auto it = kTokRx.globalMatch(body);
    while (it.hasNext())
        toks.append(it.next().captured(0));

    int idx = 0;
    while (idx < toks.size()) {
        bool okC = false;
        const int c1 = toks[idx].toInt(&okC);
        if (!okC || idx + 1 >= toks.size()) {
            ++idx;
            continue;
        }
        if (toks[idx + 1] == QLatin1String("[")) {
            idx += 2;
            int curCid = c1;
            while (idx < toks.size() && toks[idx] != QLatin1String("]")) {
                bool okW = false;
                const double w = toks[idx].toDouble(&okW);
                if (okW)
                    widths.insert(curCid++, w);
                ++idx;
            }
            if (idx < toks.size() && toks[idx] == QLatin1String("]"))
                ++idx;
        } else if (idx + 2 < toks.size()) {
            bool okC2 = false, okW = false;
            const int c2 = toks[idx + 1].toInt(&okC2);
            const double w = toks[idx + 2].toDouble(&okW);
            if (okC2 && okW && c2 >= c1 && (c2 - c1) <= 4096) {
                for (int c = c1; c <= c2; ++c)
                    widths.insert(c, w);
            }
            idx += 3;
        } else {
            break;
        }
    }
    return widths;
}

bool extractStreamData(const QByteArray &objBody, QByteArray &dictPart, QByteArray &streamData,
                       int &streamStartInBody, int &streamEndInBody)
{
    streamStartInBody = -1;
    streamEndInBody = -1;
    const int stKw = objBody.indexOf("stream");
    if (stKw < 0)
        return false;
    int dataStart = stKw + 6;
    if (dataStart < objBody.size() && objBody[dataStart] == '\r')
        ++dataStart;
    if (dataStart < objBody.size() && objBody[dataStart] == '\n')
        ++dataStart;
    else
        return false;

    int endPos = objBody.lastIndexOf("endstream");
    if (endPos < dataStart)
        return false;
    int dataEnd = endPos;
    if (dataEnd > dataStart && objBody[dataEnd - 1] == '\n')
        --dataEnd;
    if (dataEnd > dataStart && objBody[dataEnd - 1] == '\r')
        --dataEnd;

    dictPart = objBody.left(stKw);
    streamData = objBody.mid(dataStart, dataEnd - dataStart);
    streamStartInBody = dataStart;
    streamEndInBody = endPos;
    return true;
}

//! Qt 5 writes the outlines of an embedded font so that the ascent, not the em square, is 1000
//! units high, but sets the text size to that of the em square. Returns the factor that makes the
//! text as large as on the screen, or 0 when the font named \a baseFont is not found here.
double embeddedFontScale(const QString &baseFont, double ascent, double descent)
{
    // "ABCDEF+YuGothicUI-<style>-<weight>": the family without spaces, non-ASCII as "#E6"
    static const QRegularExpression kNameRx(QStringLiteral("^(?:[A-Z]{6}\\+)?(.+)-(\\d+)-(\\d+)$"));
    const auto m = kNameRx.match(baseFont);
    if (!m.hasMatch() || std::abs(ascent - 1000.0) >= 1.0)
        return 0.0;
    const QString name =
            QString::fromUtf8(QByteArray::fromPercentEncoding(m.captured(1).toLatin1(), '#'));
    const QStringList families = QFontDatabase().families();
    for (const QString &family : families) {
        if (QString(family).remove(QLatin1Char(' ')) != name)
            continue;
        QFont font(family);
        font.setHintingPreference(QFont::PreferNoHinting);
        font.setPixelSize(1000);
        font.setStyle(QFont::Style(m.captured(2).toInt()));
        font.setWeight(m.captured(3).toInt());
        const QFontMetricsF fm(font);
        // The descent, written on the same scale, tells whether this is the embedded font.
        if (fm.ascent() > 0.0 && std::abs(1000.0 * fm.descent() / fm.ascent() + descent) < 15.0)
            return fm.ascent() / 1000.0;
    }
    return 0.0;
}

} // namespace

bool Plot::isCompletePdf(const QByteArray &pdf)
{
    // The last lines give the place of the "xref" table: it is another one if bytes before it
    // are missing.
    static const QByteArray kStartXref("startxref");
    const int at = pdf.lastIndexOf(kStartXref);
    if (!pdf.startsWith("%PDF-") || at < 0)
        return false;
    const QList<QByteArray> tail = pdf.mid(at + kStartXref.size()).simplified().split(' ');
    bool ok = false;
    const int xref = tail.first().toInt(&ok);
    return ok && tail.size() == 2 && tail.last() == "%%EOF" && xref > 0
            && pdf.mid(xref, 4) == "xref";
}

bool Plot::writeImage(QImageWriter &writer, const QImage &image, const QString &fileName,
                      QString *errOut)
{
    QBuffer data;
    writer.setDevice(&data);
    writer.setFormat(QFileInfo(fileName).suffix().toLower().toLatin1());
    const bool encoded = writer.write(image);
    if (!encoded)
        *errOut = writer.errorString();
    writer.setDevice(nullptr);
    if (!encoded)
        return false;
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly) || file.write(data.data()) != data.size()
        || !file.flush()) {
        *errOut = file.errorString();
        return false;
    }
    return true;
}

bool Plot::postProcessPdfCjkFonts(const QString &pdfPath, QString *errOut)
{
    QFile f(pdfPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errOut)
            *errOut = tr("Failed to open PDF for post-processing: %1").arg(pdfPath);
        return false;
    }
    const QByteArray pdf = f.readAll();
    f.close();

    if (!isCompletePdf(pdf)) {
        if (errOut)
            *errOut = tr("The PDF file could not be written completely. The disk may be full.");
        return false;
    }

    const int xrefPos = pdf.lastIndexOf("\nxref");
    const int trailerPos = pdf.lastIndexOf("trailer");
    if (xrefPos < 0 || trailerPos < xrefPos)
        return true;

    // Parse indirect objects in file order without matching inside binary stream payloads.
    QVector<PdfParsedObj> objs;
    QHash<int, int> idToIndex;
    int firstObjOffset = -1;
    static const QRegularExpression kObjStartRx(QStringLiteral("(?:^|\\r|\\n)(\\d+)\\s+(\\d+)\\s+obj\\b"));
    int cursor = 0;
    while (cursor < xrefPos) {
        const QString slice = QString::fromLatin1(
                pdf.mid(cursor, qMin(256, xrefPos - cursor)));
        const int searchLimit = xrefPos;
        int matchOff = -1;
        int objId = 0;
        int objGen = 0;
        int bodyStart = -1;

        // Scan forward for "<digits> <digits> obj"
        while (cursor < searchLimit) {
            const int objKw = pdf.indexOf(" obj", cursor);
            if (objKw < 0 || objKw >= searchLimit)
                break;
            int lineStart = objKw;
            while (lineStart > 0 && pdf[lineStart - 1] != '\n' && pdf[lineStart - 1] != '\r')
                --lineStart;
            const QByteArray hdr = pdf.mid(lineStart, objKw - lineStart + 4);
            const auto hm = kObjStartRx.match(QString::fromLatin1(hdr));
            if (hm.hasMatch()) {
                matchOff = lineStart;
                objId = hm.captured(1).toInt();
                objGen = hm.captured(2).toInt();
                bodyStart = objKw + 4;
                break;
            }
            cursor = objKw + 4;
        }
        if (matchOff < 0)
            break;
        if (firstObjOffset < 0)
            firstObjOffset = matchOff;

        // Find matching endobj, skipping over stream ... endstream if present before endobj.
        int endObjPos = -1;
        int probe = bodyStart;
        const int nextEndObj = pdf.indexOf("endobj", probe);
        const int stPos = pdf.indexOf("stream", probe);
        if (stPos >= 0 && (nextEndObj < 0 || stPos < nextEndObj)) {
            int afterSt = stPos + 6;
            if (afterSt < searchLimit && pdf[afterSt] == '\r')
                ++afterSt;
            if (afterSt < searchLimit && pdf[afterSt] == '\n') {
                // Find "\nendstream" followed by whitespace and "endobj"
                int esProbe = afterSt;
                while (esProbe < searchLimit) {
                    const int es = pdf.indexOf("endstream", esProbe);
                    if (es < 0 || es >= searchLimit)
                        break;
                    const int eo = pdf.indexOf("endobj", es + 9);
                    if (eo >= 0 && eo < searchLimit) {
                        const QByteArray between = pdf.mid(es + 9, eo - (es + 9)).trimmed();
                        if (between.isEmpty()) {
                            endObjPos = eo;
                            break;
                        }
                    }
                    esProbe = es + 9;
                }
            }
        }
        if (endObjPos < 0)
            endObjPos = nextEndObj;
        if (endObjPos < 0 || endObjPos > xrefPos)
            return true;

        PdfParsedObj po;
        po.id = objId;
        po.gen = objGen;
        po.body = pdf.mid(bodyStart, endObjPos - bodyStart);
        idToIndex.insert(objId, objs.size());
        objs.append(po);
        cursor = endObjPos + 6;
    }

    if (objs.isEmpty() || firstObjOffset < 0)
        return true;

    auto getObjBody = [&](int id) -> QByteArray {
        const int idx = idToIndex.value(id, -1);
        return (idx >= 0) ? objs[idx].body : QByteArray();
    };

    // Determine the rescale ratio per Type0 font object ID.
    QHash<int, double> type0Scale;
    static const QRegularExpression kBaseFontRx(QStringLiteral("/BaseFont\\s+/([^\\s/<>]+)"));
    static const QRegularExpression kDescRx(QStringLiteral("/DescendantFonts\\s*\\[\\s*(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kFdRx(QStringLiteral("/FontDescriptor\\s+(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kTuRx(QStringLiteral("/ToUnicode\\s+(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kDwRx(QStringLiteral("/DW\\s+(\\d+(?:\\.\\d+)?)"));
    static const QRegularExpression kAscentRx(QStringLiteral("/Ascent\\s+(\\d+(?:\\.\\d+)?)"));
    static const QRegularExpression kDescentRx(QStringLiteral("/Descent\\s+(-?\\d+(?:\\.\\d+)?)"));

    for (const PdfParsedObj &po : objs) {
        if (!po.body.contains("/Subtype /Type0") && !po.body.contains("/Subtype/Type0"))
            continue;
        const QString t0Str = QString::fromLatin1(po.body);
        const auto mDesc = kDescRx.match(t0Str);
        if (!mDesc.hasMatch())
            continue;
        const int cidId = mDesc.captured(1).toInt();
        const QByteArray cidBody = getObjBody(cidId);
        if (cidBody.isEmpty())
            continue;

        const QString cidStr = QString::fromLatin1(cidBody);
        const auto mBf = kBaseFontRx.match(t0Str);
        const auto mFd = kFdRx.match(cidStr);
        if (mBf.hasMatch() && mFd.hasMatch()) {
            const QString fdStr = QString::fromLatin1(getObjBody(mFd.captured(1).toInt()));
            const double sc = embeddedFontScale(mBf.captured(1),
                                                kAscentRx.match(fdStr).captured(1).toDouble(),
                                                kDescentRx.match(fdStr).captured(1).toDouble());
            if (sc > 0.0) {
                if (std::abs(sc - 1.0) > 0.002)
                    type0Scale.insert(po.id, sc);
                continue;
            }
        }

        // Unknown font: a full-width character is as wide as the em square.
        QHash<int, uint32_t> gidToUni;
        bool hasCjkUni = false;
        const auto mTu = kTuRx.match(t0Str);
        if (mTu.hasMatch()) {
            const QByteArray tuBody = getObjBody(mTu.captured(1).toInt());
            QByteArray tuDict, tuStream, tuPlain;
            int ss = 0, se = 0;
            if (extractStreamData(tuBody, tuDict, tuStream, ss, se)) {
                if (tuDict.contains("/FlateDecode"))
                    (void)inflateZlibBytes(tuStream, tuPlain);
                else
                    tuPlain = tuStream;
                gidToUni = parseToUnicodeCMap(tuPlain);
                for (auto it = gidToUni.constBegin(); it != gidToUni.constEnd(); ++it) {
                    if (isPdfCjkCodepoint(it.value())) {
                        hasCjkUni = true;
                        break;
                    }
                }
            }
        }

        if (!hasCjkUni)
            continue;

        const QHash<int, double> wMap = parseCidWArray(cidBody);
        double wEm = 0.0;
        for (auto it = gidToUni.constBegin(); it != gidToUni.constEnd(); ++it) {
            if (!isFullWidthCjkCodepoint(it.value()))
                continue;
            const double w = wMap.value(it.key(), 0.0);
            if (w > 1020.0 && w < 1500.0) {
                wEm = w;
                break;
            }
        }
        if (wEm <= 0.0) {
            const auto mDw = kDwRx.match(cidStr);
            if (mDw.hasMatch()) {
                const double dw = mDw.captured(1).toDouble();
                if (dw > 1020.0 && dw < 1500.0)
                    wEm = dw;
            }
        }
        if (wEm > 1020.0 && wEm < 1500.0) {
            const double sc = 1000.0 / wEm;
            if (sc > 0.65 && sc < 0.985)
                type0Scale.insert(po.id, sc);
        }
    }

    if (type0Scale.isEmpty())
        return true;

    // Collect page content stream rewrites using each page's /Resources /Font map.
    static const QRegularExpression kResRefRx(QStringLiteral("/Resources\\s+(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kFontAliasRx(QStringLiteral("/(F\\d+)\\s+(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kContRefRx(QStringLiteral("/Contents\\s+(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kContArrRx(QStringLiteral("/Contents\\s*\\[([^\\]]+)\\]"));
    static const QRegularExpression kObjRefRx(QStringLiteral("(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kLenRefRx(QStringLiteral("/Length\\s+(\\d+)\\s+0\\s+R"));
    static const QRegularExpression kLenInlineRx(QStringLiteral("/Length\\s+\\d+"));
    static const QRegularExpression kTfRx(
            QStringLiteral("/(F\\d+)\\s+([0-9]+(?:\\.[0-9]+)?)\\s+Tf\\b"));

    QHash<int, QByteArray> indirectLenUpdates;
    bool anyModified = false;

    for (const PdfParsedObj &pageObj : objs) {
        if (!pageObj.body.contains("/Type /Page") && !pageObj.body.contains("/Type/Page"))
            continue;
        if (pageObj.body.contains("/Type /Pages") || pageObj.body.contains("/Type/Pages"))
            continue;

        const QString pageStr = QString::fromLatin1(pageObj.body);
        QString resStr = pageStr;
        const auto mRes = kResRefRx.match(pageStr);
        if (mRes.hasMatch())
            resStr = QString::fromLatin1(getObjBody(mRes.captured(1).toInt()));

        QHash<QString, double> aliasScale;
        const int fDictPos = resStr.indexOf(QStringLiteral("/Font"));
        if (fDictPos >= 0) {
            const QString sub = resStr.mid(fDictPos);
            auto itF = kFontAliasRx.globalMatch(sub);
            while (itF.hasNext()) {
                const auto mf = itF.next();
                const int fid = mf.captured(2).toInt();
                if (type0Scale.contains(fid))
                    aliasScale.insert(mf.captured(1), type0Scale.value(fid));
            }
        }
        if (aliasScale.isEmpty())
            continue;

        QVector<int> contentIds;
        const auto mContSingle = kContRefRx.match(pageStr);
        if (mContSingle.hasMatch()) {
            contentIds.append(mContSingle.captured(1).toInt());
        } else {
            const auto mContArr = kContArrRx.match(pageStr);
            if (mContArr.hasMatch()) {
                auto itC = kObjRefRx.globalMatch(mContArr.captured(1));
                while (itC.hasNext())
                    contentIds.append(itC.next().captured(1).toInt());
            }
        }

        for (int cid : contentIds) {
            const int cIdx = idToIndex.value(cid, -1);
            if (cIdx < 0)
                continue;
            QByteArray &cBody = objs[cIdx].body;
            QByteArray dictPart, rawStream;
            int ss = 0, se = 0;
            if (!extractStreamData(cBody, dictPart, rawStream, ss, se))
                continue;

            const bool isFlate = dictPart.contains("/FlateDecode");
            QByteArray plain;
            if (isFlate) {
                if (!inflateZlibBytes(rawStream, plain))
                    continue;
            } else {
                plain = rawStream;
            }

            const QString plainStr = QString::fromLatin1(plain);
            QString rewritten;
            rewritten.reserve(plainStr.size());
            int lastPos = 0;
            bool streamChanged = false;
            auto itTf = kTfRx.globalMatch(plainStr);
            while (itTf.hasNext()) {
                const auto mTf = itTf.next();
                const QString alias = mTf.captured(1);
                if (!aliasScale.contains(alias))
                    continue;
                bool okSz = false;
                const double sz = mTf.captured(2).toDouble(&okSz);
                if (!okSz || !(sz > 0.0))
                    continue;
                rewritten += plainStr.midRef(lastPos, mTf.capturedStart() - lastPos);
                rewritten += QStringLiteral("/%1 %2 Tf")
                                     .arg(alias)
                                     .arg(sz * aliasScale.value(alias), 0, 'f', 6);
                lastPos = mTf.capturedEnd();
                streamChanged = true;
            }
            if (!streamChanged)
                continue;
            rewritten += plainStr.midRef(lastPos);

            QByteArray newStream = rewritten.toLatin1();
            if (isFlate) {
                QByteArray compressed;
                if (!deflateZlibBytes(newStream, compressed))
                    continue;
                newStream = compressed;
            }

            const QString dictStr = QString::fromLatin1(dictPart);
            const auto mLenRef = kLenRefRx.match(dictStr);
            if (mLenRef.hasMatch()) {
                indirectLenUpdates.insert(mLenRef.captured(1).toInt(),
                                          QByteArray::number(newStream.size()));
            } else {
                QString newDict = dictStr;
                newDict.replace(kLenInlineRx, QStringLiteral("/Length %1").arg(newStream.size()));
                dictPart = newDict.toLatin1();
            }

            cBody = dictPart + "stream\n" + newStream + "\nendstream\n";
            anyModified = true;
        }
    }

    if (!anyModified)
        return true;

    for (auto it = indirectLenUpdates.constBegin(); it != indirectLenUpdates.constEnd(); ++it) {
        const int idx = idToIndex.value(it.key(), -1);
        if (idx >= 0)
            objs[idx].body = " " + it.value() + " ";
    }

    QByteArray out = pdf.left(firstObjOffset);
    int maxId = 0;
    QHash<int, qint64> offsets;
    for (const PdfParsedObj &po : objs) {
        maxId = qMax(maxId, po.id);
        offsets.insert(po.id, out.size());
        out += QByteArray::number(po.id) + " " + QByteArray::number(po.gen) + " obj";
        out += po.body;
        out += "endobj\n";
    }

    const qint64 newXrefPos = out.size();
    const int sizeCount = maxId + 1;
    out += "xref\n0 " + QByteArray::number(sizeCount) + "\n";
    out += "0000000000 65535 f \n";
    for (int id = 1; id < sizeCount; ++id) {
        if (offsets.contains(id)) {
            char line[32];
            std::snprintf(line, sizeof(line), "%010lld 00000 n \n",
                          static_cast<long long>(offsets.value(id)));
            out += line;
        } else {
            out += "0000000000 65535 f \n";
        }
    }

    QByteArray trailerPart = pdf.mid(trailerPos);
    const int startXrefIdx = trailerPart.indexOf("startxref");
    if (startXrefIdx > 0)
        trailerPart = trailerPart.left(startXrefIdx);
    QString trailerStr = QString::fromLatin1(trailerPart);
    static const QRegularExpression kSizeRx(QStringLiteral("/Size\\s+\\d+"));
    trailerStr.replace(kSizeRx, QStringLiteral("/Size %1").arg(sizeCount));
    out += trailerStr.toLatin1();
    out += "startxref\n" + QByteArray::number(static_cast<qint64>(newXrefPos)) + "\n%%EOF\n";

    QSaveFile sf(pdfPath);
    if (!sf.open(QIODevice::WriteOnly) || sf.write(out) != out.size()
        || !sf.flush() || !sf.commit()) {
        if (errOut)
            *errOut = tr("Failed to write post-processed PDF: %1").arg(pdfPath);
        return false;
    }
    return true;
}

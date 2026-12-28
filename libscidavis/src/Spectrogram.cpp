/***************************************************************************
        File                 : Spectrogram.cpp
        Project              : SciDAVis
--------------------------------------------------------------------
        Copyright            : (C) 2006 by Ion Vasilief
        Email (use @ for *)  : ion_vasilief*yahoo.fr
        Description          : SciDAVis's Spectrogram Class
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

#include "Spectrogram.h"
#include "ColorButton.h"
#include "Graph.h"
#include "Graph_Internal.h"
#include "Plot.h"
#include "ScaleDraw.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <math.h>
#include <qpen.h>
#include <qmessagebox.h>
#include <QFont>
#include <QPaintEngine>
#include <QPainter>
#include <QRegularExpression>

#include <qwt_painter.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_widget.h>
#include <qwt_text.h>

namespace {

constexpr const char *kSpecCbHiddenOwnersProp = "_tg_spec_cb_hidden_owners";

bool hasHiddenSpecCbOwner(const QwtScaleWidget *sw, const Spectrogram *sp)
{
    if (!sw || !sp)
        return false;
    const qulonglong id = static_cast<qulonglong>(reinterpret_cast<quintptr>(sp));
    const QVariantList owners = sw->property(kSpecCbHiddenOwnersProp).toList();
    for (const QVariant &v : owners) {
        if (v.toULongLong() == id)
            return true;
    }
    return false;
}

void removeHiddenSpecCbOwner(QwtScaleWidget *sw, const Spectrogram *sp)
{
    if (!sw || !sp)
        return;
    const qulonglong id = static_cast<qulonglong>(reinterpret_cast<quintptr>(sp));
    QVariantList owners = sw->property(kSpecCbHiddenOwnersProp).toList();
    bool changed = false;
    for (int i = owners.size() - 1; i >= 0; --i) {
        if (owners.at(i).toULongLong() == id) {
            owners.removeAt(i);
            changed = true;
        }
    }
    if (changed)
        sw->setProperty(kSpecCbHiddenOwnersProp, owners);
}

double spectrogramScreenZoomScale(const QwtPlot *qwtPlot)
{
    if (!QwtPainter::metricsMap().isIdentity())
        return 1.0;
    const Plot *pl = dynamic_cast<const Plot *>(qwtPlot);
    if (!pl)
        return 1.0;
    const double s = pl->displayFontScale();
    if (!std::isfinite(s) || std::fabs(s - 1.0) <= 1e-4)
        return 1.0;
    return qBound(0.25, s, 4.0);
}

QString wrapColorBarTitleNoWrap(const QString &raw)
{
    const QString clean = GraphInternal::unwrapNoWrapAxisTitle(raw);
    if (clean.trimmed().isEmpty() || clean.contains(QLatin1Char('\n'))
        || clean.contains(QLatin1String("<br"), Qt::CaseInsensitive)) {
        return clean;
    }
    static const QRegularExpression kRichTagRx(
            QStringLiteral("<\\s*(?:i|sub|sup|b|u|span|font)\\b[^<>]*>"),
            QRegularExpression::CaseInsensitiveOption);
    if (clean.contains(kRichTagRx)) {
        return QStringLiteral("<span style=\"white-space:nowrap;\">") + clean
                + QStringLiteral("</span>");
    }
    if (clean.contains(QLatin1Char(' '))) {
        QString esc = clean;
        esc.replace(QLatin1String("&"), QLatin1String("&amp;"));
        esc.replace(QLatin1String("<"), QLatin1String("&lt;"));
        esc.replace(QLatin1String(">"), QLatin1String("&gt;"));
        return QStringLiteral("<span style=\"white-space:nowrap;\">") + esc
                + QStringLiteral("</span>");
    }
    return clean;
}

//! E11b: colour bar map for a logarithmic colour axis. The colour bar axis has a log10 scale
//! engine, so QwtScaleWidget asks for colours of data values; the colour follows log10(value)
//! between the interval ends (the data image itself is drawn from log10 values).
class LogColorBarMap : public QwtColorMap
{
public:
    explicit LogColorBarMap(const QwtColorMap &base) : QwtColorMap(QwtColorMap::RGB), d_base(base.copy()) { }
    LogColorBarMap(const LogColorBarMap &o) : QwtColorMap(QwtColorMap::RGB), d_base(o.d_base->copy()) { }
    ~LogColorBarMap() override { delete d_base; }
    QwtColorMap *copy() const override { return new LogColorBarMap(*this); }
    QRgb rgb(const QwtDoubleInterval &iv, double v) const override
    {
        const double lo = std::log10(qMax(iv.minValue(), 1e-300));
        const double hi = std::log10(qMax(iv.maxValue(), 1e-300));
        double t = 0.0;
        if (v > 0.0 && hi > lo)
            t = (std::log10(v) - lo) / (hi - lo);
        return d_base->rgb(QwtDoubleInterval(0.0, 1.0), qBound(0.0, t, 1.0));
    }
    unsigned char colorIndex(const QwtDoubleInterval &, double) const override { return 0; }

private:
    LogColorBarMap &operator=(const LogColorBarMap &) = delete;
    QwtColorMap *d_base;
};

} // namespace

Spectrogram::Spectrogram()
    : QwtPlotSpectrogram(),
      d_matrix(0),
      color_axis(QwtPlot::yRight),
      color_map_policy(Default),
      d_preset(PresetLegacyDefault),
      color_map(defaultColorMap()),
      d_base_custom_map(defaultColorMap())
{
    setRenderHint(QwtPlotItem::RenderAntialiased, true);
}

Spectrogram::Spectrogram(Matrix *m)
    : QwtPlotSpectrogram(m ? QString(m->name()) : QString()),
      d_matrix(m),
      color_axis(QwtPlot::yRight),
      color_map_policy(Default),
      d_preset(PresetLegacyDefault),
      color_map(defaultColorMap()),
      d_base_custom_map(defaultColorMap())
{
    setRenderHint(QwtPlotItem::RenderAntialiased, true);
    // Without this the item draws with Qwt's own blue-yellow map, while the project file says
    // (and opens) the default one: a contour plot changed its colours on opening.
    setColorMap(color_map);
    if (!m)
        return;
    setData(MatrixData(m));
    const QwtDoubleInterval zRange = data().range();
    const int defaultLevels = 5;
    const double step = fabs(zRange.maxValue() - zRange.minValue()) / (double)defaultLevels;

    QwtValueList contourLevels;
    if (step > 0.0 && std::isfinite(step)) {
        const double zMin = qMin(zRange.minValue(), zRange.maxValue());
        for (int i = 1; i < defaultLevels; ++i)
            contourLevels += zMin + i * step;
    }

    setContourLevels(contourLevels);
    rememberMatrixExtent();
}

QwtDoubleInterval Spectrogram::rawDataRange() const
{
    if (const MatrixData *md = dynamic_cast<const MatrixData *>(&data())) {
        if (md->flags() & MatrixData::FlagLog10) {
            const QwtDoubleInterval lr = md->rawRange();
            return QwtDoubleInterval(std::pow(10.0, lr.minValue()), std::pow(10.0, lr.maxValue()));
        }
        return md->rawRange();
    }
    if (d_matrix) {
        double lo = 0.0, hi = 1.0;
        d_matrix->range(&lo, &hi);
        if (std::isfinite(lo) && std::isfinite(hi) && lo <= hi)
            return QwtDoubleInterval(lo, hi);
    }
    return data().range();
}

// All values equal, apart from the rounding error of the values themselves.
static bool isFlatRange(double zMin, double zMax)
{
    return std::abs(zMax - zMin) <= 1e-14 * std::max(std::abs(zMin), std::abs(zMax));
}

static QwtDoubleInterval padDegenerateColorRange(const QwtDoubleInterval &raw)
{
    double zMin = raw.minValue();
    double zMax = raw.maxValue();
    if (!std::isfinite(zMin) || !std::isfinite(zMax))
        return QwtDoubleInterval(0.0, 1.0);
    if (zMin > zMax)
        std::swap(zMin, zMax);
    if (isFlatRange(zMin, zMax)) {
        const double z = 0.5 * (zMin + zMax);
        const double pad = std::max(0.5, 0.1 * std::abs(z));
        return QwtDoubleInterval(z - pad, z + pad);
    }
    return QwtDoubleInterval(zMin, zMax);
}

QwtDoubleInterval Spectrogram::effectiveValueRange() const
{
    if (d_log_color) // log10 units; MatrixData converts a custom (data unit) range itself
        return padDegenerateColorRange(data().range());
    if (d_custom_z_range && std::isfinite(d_custom_z_min) && std::isfinite(d_custom_z_max)
        && d_custom_z_min < d_custom_z_max)
        return padDegenerateColorRange(QwtDoubleInterval(d_custom_z_min, d_custom_z_max));
    return padDegenerateColorRange(data().range());
}

QwtDoubleInterval Spectrogram::boundingInterval(Qt::Axis axis) const
{
    if (axis == Qt::ZAxis)
        return effectiveValueRange();
    const QwtDoubleRect br = boundingRect();
    if (axis == Qt::XAxis)
        return QwtDoubleInterval(br.left(), br.right());
    return QwtDoubleInterval(br.top(), br.bottom());
}

void Spectrogram::enforceColorBarArialFont()
{
    QwtPlot *plot = this->plot();
    if (!plot || color_axis < 0 || color_axis >= QwtPlot::axisCnt)
        return;

    QFont tickFont = plot->axisFont(color_axis);
    if (tickFont.family() != QLatin1String("Arial")
        || tickFont.hintingPreference() != QFont::PreferNoHinting) {
        tickFont.setFamily(QStringLiteral("Arial"));
        if (tickFont.pointSize() <= 0 && tickFont.pixelSize() <= 0)
            tickFont.setPointSize(10);
        tickFont.setHintingPreference(QFont::PreferNoHinting);
        plot->setAxisFont(color_axis, tickFont);
    }

    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    if (!colorAxis)
        return;

    QFont wf = colorAxis->font();
    if (wf.family() != QLatin1String("Arial")
        || wf.hintingPreference() != QFont::PreferNoHinting) {
        wf.setFamily(QStringLiteral("Arial"));
        wf.setHintingPreference(QFont::PreferNoHinting);
        colorAxis->setFont(wf);
    }

    QwtText t = colorAxis->title();
    const QString rawTitle = !d_colorbar_title.isEmpty()
            ? d_colorbar_title
            : GraphInternal::unwrapNoWrapAxisTitle(t.text());
    if (!rawTitle.isEmpty() && colorAxis->isColorBarEnabled())
        t.setText(wrapColorBarTitleNoWrap(rawTitle));
    QFont tf = t.font();
    tf.setFamily(QStringLiteral("Arial"));
    tf.setBold(false);
    if (tf.pointSize() <= 0 && tf.pixelSize() <= 0)
        tf.setPointSize(11);
    tf.setHintingPreference(QFont::PreferNoHinting);
    t.setFont(tf);
    colorAxis->setTitle(t);

    if (colorAxis->isColorBarEnabled())
        styleColorBarAxis(plot, color_axis, colorMap());
    else if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(plot->axisScaleDraw(color_axis)))
        sd->setColorBarBorder(false, 0, 1);
}

void Spectrogram::styleColorBarAxis(QwtPlot *plot, int axis, const QwtColorMap &cm)
{
    if (QwtScaleWidget *colorAxis = plot ? plot->axisWidget(axis) : nullptr) {
        colorAxis->setMargin(4);
        colorAxis->setSpacing(0);
        colorAxis->setMinBorderDist(0, 0);
        int sDist = 0, eDist = 0;
        colorAxis->getBorderDistHint(sDist, eDist);
        colorAxis->setBorderDist(sDist, eDist);
        if (plot->plotLayout()) {
            plot->plotLayout()->setAlignCanvasToScales(true);
            plot->plotLayout()->setCanvasMargin(0);
        }
        if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(plot->axisScaleDraw(axis))) {
            sd->enableComponent(QwtAbstractScaleDraw::Backbone, true);
            sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
            sd->enableComponent(QwtAbstractScaleDraw::Ticks, true);
            if (auto *pp = dynamic_cast<Plot *>(plot)) {
                // Give the outward ticks the plot's tick lengths as well. Only switching the
                // style kept the length the axis got while it was off (the minor length, 5 px,
                // since a disabled axis counts as having inward ticks), so a new heatmap's colour
                // bar axis was 4 px narrower, and its plot area wider, than after save -> reopen
                // or clone_window, where the saved outward style brings the major length (9 px).
                pp->setMajorTicksType(axis, ScaleDraw::Out);
                pp->setMinorTicksType(axis, ScaleDraw::None);
            } else {
                sd->setMajorTicksStyle(ScaleDraw::Out);
                sd->setMinorTicksStyle(ScaleDraw::None);
            }
            sd->setColorBarBorder(true, colorAxis->colorBarWidth(),
                                  qMax(1, colorAxis->penWidth()));
            QGradientStops stops;
            const QwtDoubleInterval unitIv(0.0, 1.0);
            constexpr int kGradSamples = 32;
            stops.reserve(kGradSamples + 1);
            for (int k = 0; k <= kGradSamples; ++k) {
                const double t = double(k) / double(kGradSamples);
                stops.append(qMakePair(qreal(t), QColor(cm.rgb(unitIv, t))));
            }
            const QwtDoubleInterval range = colorAxis->colorBarInterval();
            sd->setColorBarGradient(stops, range.minValue(), range.maxValue(),
                                    dynamic_cast<const LogColorBarMap *>(&colorAxis->colorMap())
                                            != nullptr);
        }
    }
}

void Spectrogram::syncColorScale()
{
    QwtPlot *plot = this->plot();
    if (!plot || color_axis < 0 || color_axis >= QwtPlot::axisCnt)
        return;

    const QwtDoubleInterval zRange = effectiveValueRange();
    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    if (colorAxis) {
        if (d_log_color)
            colorAxis->setColorMap(colorAxisRange(), LogColorBarMap(colorMap()));
        else
            colorAxis->setColorMap(zRange, colorMap());
    }

    if (colorAxis && colorAxis->isColorBarEnabled()) {
        syncColorAxisEngine();
        const QwtDoubleInterval axisRange = colorAxisRange();
        plot->setAxisScale(color_axis, axisRange.minValue(), axisRange.maxValue());
        enforceColorBarArialFont();
    }
}

void Spectrogram::setColorBarTitle(const QString &title)
{
    d_colorbar_title = GraphInternal::unwrapNoWrapAxisTitle(title);
    QwtPlot *plot = this->plot();
    if (!plot || plot->property("_tg_spec_title_data_only").toBool() || color_axis < 0
        || color_axis >= QwtPlot::axisCnt)
        return;
    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    if (!colorAxis || !colorAxis->isColorBarEnabled()) // written when the bar is shown
        return;
    QwtText t = colorAxis->title();
    t.setText(wrapColorBarTitleNoWrap(d_colorbar_title));
    QFont tf = t.font();
    tf.setFamily(QStringLiteral("Arial"));
    tf.setBold(false);
    if (tf.pointSize() <= 0 && tf.pixelSize() <= 0)
        tf.setPointSize(11);
    tf.setHintingPreference(QFont::PreferNoHinting);
    t.setFont(tf);
    colorAxis->setTitle(t);
    enforceColorBarArialFont();
    plot->updateLayout();
}

void Spectrogram::setCustomValueRange(bool enabled, double zMin, double zMax)
{
    if (enabled) {
        if (!std::isfinite(zMin))
            zMin = 0.0;
        if (!std::isfinite(zMax))
            zMax = zMin + 1.0;
        if (zMin > zMax)
            std::swap(zMin, zMax);
        if (std::fabs(zMax - zMin) < 1e-300)
            zMax = zMin + 1.0;
    }
    d_custom_z_range = enabled;
    d_custom_z_min = zMin;
    d_custom_z_max = zMax;

    const int prevLevels = qMax(2, levels());
    if (d_matrix)
        setData(MatrixData(d_matrix, d_custom_z_range, d_custom_z_min, d_custom_z_max,
                           dataFlags()));
    setLevelsNumber(prevLevels);
    syncColorScale();
    itemChanged();
}

void Spectrogram::updateData(Matrix *m)
{
    if (!m)
        return;

    d_matrix = m;
    const int prevLevels = qMax(2, levels());
    setData(MatrixData(m, d_custom_z_range, d_custom_z_min, d_custom_z_max, dataFlags()));
    setLevelsNumber(prevLevels);

    QwtPlot *plot = this->plot();
    if (!plot) {
        rememberMatrixExtent();
        return;
    }

    syncColorScale();
    const QwtDoubleInterval zRange = colorAxisRange();
    plot->setAxisScale(color_axis, zRange.minValue(), zRange.maxValue());
    enforceColorBarArialFont();
    followMatrixExtent();
    plot->replot();
}

void Spectrogram::rememberMatrixExtent()
{
    if (!d_matrix)
        return;
    d_matrix_extent[0] = qMin(d_matrix->xStart(), d_matrix->xEnd());
    d_matrix_extent[1] = qMax(d_matrix->xStart(), d_matrix->xEnd());
    d_matrix_extent[2] = qMin(d_matrix->yStart(), d_matrix->yEnd());
    d_matrix_extent[3] = qMax(d_matrix->yStart(), d_matrix->yEnd());
    d_matrix_extent_valid = true;
}

void Spectrogram::followMatrixExtent()
{
    const bool hadExtent = d_matrix_extent_valid;
    const double oldExtent[4] = { d_matrix_extent[0], d_matrix_extent[1], d_matrix_extent[2],
                                  d_matrix_extent[3] };
    rememberMatrixExtent();
    QwtPlot *plot = this->plot();
    Graph *g = plot ? qobject_cast<Graph *>(plot->parent()) : nullptr;
    if (!hadExtent || !g || !d_matrix_extent_valid)
        return;

    auto same = [](double a, double b, double span) {
        return std::fabs(a - b) <= 1e-9 * qMax(span, qMax(std::fabs(a), std::fabs(b)));
    };
    const int axes[2] = { xAxis(), yAxis() };
    for (int k = 0; k < 2; ++k) {
        const int axis = axes[k];
        const double oldLo = oldExtent[2 * k], oldHi = oldExtent[2 * k + 1];
        const double newLo = d_matrix_extent[2 * k], newHi = d_matrix_extent[2 * k + 1];
        const double oldSpan = std::fabs(oldHi - oldLo);
        if ((same(oldLo, newLo, oldSpan) && same(oldHi, newHi, oldSpan))
            || !std::isfinite(newLo) || !std::isfinite(newHi) || !(newHi > newLo)
            || axis == color_axis)
            continue;
        const QwtScaleDiv *div = plot->axisScaleDiv(axis);
        if (!div)
            continue;
        const double lo = qMin(div->lowerBound(), div->upperBound());
        const double hi = qMax(div->lowerBound(), div->upperBound());
        // An axis still showing the previous coordinate range follows the matrix (also after
        // reopening a project, where every restored axis counts as fixed by the user); an axis
        // the user fixed at another range keeps it, like the autoscaled axes of curves.
        const bool showsOldRange = same(lo, oldLo, oldSpan) && same(hi, oldHi, oldSpan);
        const bool locked = g->isAxisUserLocked(axis);
        if (locked && !showsOldRange)
            continue;
        const QwtScaleEngine *eng = plot->axisScaleEngine(axis);
        const bool inverted = eng && eng->testAttribute(QwtScaleEngine::Inverted);
        const bool log = eng && Plot::isLog10ScaleEngine(eng) && newLo > 0.0;
        double step = g->axisStep(axis);
        // a fixed tick step chosen for the old range is kept unless it gives too many ticks
        if (!(step > 0.0) || (newHi - newLo) / step > 50.0)
            step = 0.0;
        g->setScale(axis, newLo, newHi, step, plot->axisMaxMajor(axis), plot->axisMaxMinor(axis),
                    log ? 1 : 0, inverted);
        g->setAxisUserLocked(axis, locked);
    }
}

void Spectrogram::setLevelsNumber(int levels)
{
    if (levels < 2)
        levels = 2;
    const QwtDoubleInterval zRange = effectiveValueRange();
    const double step = fabs(zRange.maxValue() - zRange.minValue()) / (double)levels;

    QwtValueList contourLevels;
    if (step > 0.0 && std::isfinite(step)) {
        const double zMin = qMin(zRange.minValue(), zRange.maxValue());
        for (int i = 1; i < levels; ++i)
            contourLevels += zMin + i * step;
    }

    setContourLevels(contourLevels);
}

bool Spectrogram::hasColorScale()
{
    QwtPlot *plot = this->plot();
    if (!plot)
        return false;

    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    return colorAxis ? colorAxis->isColorBarEnabled() : false;
}

void Spectrogram::showColorScale(int axis, bool on)
{
    if (axis < 0 || axis >= QwtPlot::axisCnt)
        return;

    QwtPlot *plot = this->plot();
    if (!plot) {
        color_axis = axis;
        return;
    }

    const bool barRemoved = !on && color_axis == axis; // it was shown, see the next return
    if (color_axis >= 0 && color_axis < QwtPlot::axisCnt)
        removeHiddenSpecCbOwner(plot->axisWidget(color_axis), this);
    removeHiddenSpecCbOwner(plot->axisWidget(axis), this);

    if (hasColorScale() == on && color_axis == axis) {
        syncColorScale();
        enforceColorBarArialFont();
        plot->updateLayout();
        return;
    }

    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    if (colorAxis) {
        colorAxis->setColorBarEnabled(false);
        colorAxis->setMargin(0);
    }
    if (ScaleDraw *oldSd = dynamic_cast<ScaleDraw *>(plot->axisScaleDraw(color_axis)))
        oldSd->setColorBarBorder(false, 0, 1);

    color_axis = axis;

    // We must switch main and the color scale axes and their respective scales
    int xAxis = this->xAxis();
    int yAxis = this->yAxis();
    int oldMainAxis = 0;
    if (axis == QwtPlot::xBottom || axis == QwtPlot::xTop) {
        oldMainAxis = xAxis;
        xAxis = 5 - color_axis;
    } else if (axis == QwtPlot::yLeft || axis == QwtPlot::yRight) {
        oldMainAxis = yAxis;
        yAxis = 1 - color_axis;
    }

    // First we switch axes
    setAxis(xAxis, yAxis);

    // Next we switch axes scales
    QwtScaleDiv *scDiv = plot->axisScaleDiv(oldMainAxis);
    if (scDiv) {
#if QWT_VERSION >= 0x050200
        if ((axis == QwtPlot::xBottom || axis == QwtPlot::xTop) && xAxis != oldMainAxis)
            plot->setAxisScale(xAxis, scDiv->lowerBound(), scDiv->upperBound());
        else if ((axis == QwtPlot::yLeft || color_axis == QwtPlot::yRight) && yAxis != oldMainAxis)
            plot->setAxisScale(yAxis, scDiv->lowerBound(), scDiv->upperBound());
#else
        if ((axis == QwtPlot::xBottom || axis == QwtPlot::xTop) && xAxis != oldMainAxis)
            plot->setAxisScale(xAxis, scDiv->lBound(), scDiv->hBound());
        else if ((axis == QwtPlot::yLeft || color_axis == QwtPlot::yRight) && yAxis != oldMainAxis)
            plot->setAxisScale(yAxis, scDiv->lBound(), scDiv->hBound());
#endif
        // the direction moves with the scale; the colour bar runs upwards
        const int mainAxis = (axis == QwtPlot::xBottom || axis == QwtPlot::xTop) ? xAxis : yAxis;
        if (mainAxis != oldMainAxis) {
            QwtScaleEngine *oldEngine = plot->axisScaleEngine(oldMainAxis);
            plot->axisScaleEngine(mainAxis)->setAttribute(
                    QwtScaleEngine::Inverted, oldEngine->testAttribute(QwtScaleEngine::Inverted));
            oldEngine->setAttribute(QwtScaleEngine::Inverted, false);
        }
    }

    const QwtDoubleInterval zRange = effectiveValueRange();
    colorAxis = plot->axisWidget(color_axis);
    if (!colorAxis)
        return;
    syncColorAxisEngine();
    plot->setAxisScale(color_axis, colorAxisRange().minValue(), colorAxisRange().maxValue());
    colorAxis->setColorBarEnabled(on);
    if (d_log_color)
        colorAxis->setColorMap(colorAxisRange(), LogColorBarMap(colorMap()));
    else
        colorAxis->setColorMap(zRange, colorMap());
    colorAxis->setMargin(on ? 4 : 0);
    if (on) {
        colorAxis->setSpacing(0);
        colorAxis->setMinBorderDist(0, 0);
        if (plot->plotLayout()) {
            plot->plotLayout()->setAlignCanvasToScales(true);
            plot->plotLayout()->setCanvasMargin(0);
        }
    } else if (barRemoved) {
        removeColorBarAxis();
    }
    if (ScaleDraw *newSd = dynamic_cast<ScaleDraw *>(plot->axisScaleDraw(color_axis))) {
        newSd->setColorBarBorder(on, colorAxis->colorBarWidth(),
                                 qMax(1, colorAxis->penWidth()));
    }
    if (on && !plot->axisEnabled(color_axis))
        plot->enableAxis(color_axis);
    enforceColorBarArialFont();
    if (on)
        colorAxis->show();
    plot->updateLayout();
}

void Spectrogram::removeColorBarAxis()
{
    QwtPlot *plot = this->plot();
    QwtScaleWidget *widget = plot->axisWidget(color_axis);
    if (d_colorbar_title.isEmpty())
        d_colorbar_title = GraphInternal::unwrapNoWrapAxisTitle(widget->title().text());
    QwtText title = widget->title();
    title.setText(QString());
    widget->setTitle(title);

    for (QwtPlotItem *it : plot->itemList()) {
        if (it && it != this && (it->xAxis() == color_axis || it->yAxis() == color_axis))
            return; // the axis of a curve
    }
    // Closed frame: a line with the same ticks as the other line without numbers. Else no axis.
    const bool vertical = color_axis == QwtPlot::yLeft || color_axis == QwtPlot::yRight;
    const int other = vertical ? QwtPlot::xTop : QwtPlot::yRight;
    const auto *otherDraw = dynamic_cast<const ScaleDraw *>(plot->axisScaleDraw(other));
    auto *draw = dynamic_cast<ScaleDraw *>(plot->axisScaleDraw(color_axis));
    if (!plot->axisEnabled(other) || !otherDraw || !draw
        || otherDraw->hasComponent(QwtAbstractScaleDraw::Labels)) {
        plot->enableAxis(color_axis, false);
        return;
    }
    draw->enableComponent(QwtAbstractScaleDraw::Labels, false);
    if (auto *pp = dynamic_cast<Plot *>(plot)) {
        pp->setMajorTicksType(color_axis, otherDraw->majorTicksStyle());
        pp->setMinorTicksType(color_axis, otherDraw->minorTicksStyle());
    }
}

int Spectrogram::colorBarWidth()
{
    QwtPlot *plot = this->plot();
    if (!plot)
        return 16;

    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    return colorAxis ? colorAxis->colorBarWidth() : 16;
}

void Spectrogram::setColorBarWidth(int width)
{
    QwtPlot *plot = this->plot();
    if (!plot)
        return;

    QwtScaleWidget *colorAxis = plot->axisWidget(color_axis);
    if (colorAxis) {
        colorAxis->setColorBarWidth(width);
        if (ScaleDraw *sd = dynamic_cast<ScaleDraw *>(plot->axisScaleDraw(color_axis))) {
            sd->setColorBarBorder(colorAxis->isColorBarEnabled(), colorAxis->colorBarWidth(),
                                  qMax(1, colorAxis->penWidth()));
        }
        plot->updateLayout();
    }
}

Spectrogram *Spectrogram::copy()
{
    Spectrogram *new_s = new Spectrogram(matrix());
    new_s->setDisplayMode(QwtPlotSpectrogram::ImageMode,
                          testDisplayMode(QwtPlotSpectrogram::ImageMode));
    new_s->setDisplayMode(QwtPlotSpectrogram::ContourMode,
                          testDisplayMode(QwtPlotSpectrogram::ContourMode));
    new_s->d_preset = d_preset;
    new_s->d_reverse_palette = d_reverse_palette;
    new_s->d_base_custom_map = d_base_custom_map;
    new_s->color_map = color_map;
    new_s->setColorMap(colorMap());
    new_s->setAxis(xAxis(), yAxis());
    new_s->setDefaultContourPen(defaultContourPen());
    new_s->d_colorbar_title = d_colorbar_title;
    if (d_custom_z_range)
        new_s->setCustomValueRange(true, d_custom_z_min, d_custom_z_max);
    new_s->d_mask_invalid = d_mask_invalid;
    new_s->d_log_color = d_log_color;
    new_s->d_cell_blocks = d_cell_blocks;
    if (d_mask_invalid || d_log_color || d_cell_blocks)
        new_s->rebuildData();
    new_s->setLevelsNumber(levels());
    new_s->color_map_policy = color_map_policy;
    return new_s;
}

QwtLinearColorMap Spectrogram::reversedColorMap(const QwtLinearColorMap &src)
{
    QwtLinearColorMap dst(src.color2(), src.color1());
    dst.setMode(src.mode());
    const QwtArray<double> stops = src.colorStops();
    const QwtDoubleInterval unit(0.0, 1.0);
    for (int i = 1; i < (int)stops.size() - 1; ++i) {
        const double p = stops[i];
        if (p > 0.0 && p < 1.0)
            dst.addColorStop(1.0 - p, QColor(src.rgb(unit, p)));
    }
    return dst;
}

QwtLinearColorMap Spectrogram::presetColorMap(ColorMapPreset preset, bool reverse)
{
    auto fromStops = [](const std::initializer_list<std::pair<double, QRgb>> &stops) {
        auto it = stops.begin();
        const QColor c0(it->second);
        auto last = stops.end();
        --last;
        const QColor c1(last->second);
        QwtLinearColorMap m(c0, c1);
        for (const auto &kv : stops) {
            if (kv.first > 0.0 && kv.first < 1.0)
                m.addColorStop(kv.first, QColor(kv.second));
        }
        return m;
    };

    QwtLinearColorMap m;
    switch (preset) {
    case PresetGrayScale:
        m = QwtLinearColorMap(Qt::black, Qt::white);
        break;
    case PresetViridis:
        m = fromStops({
                { 0.000, qRgb(68, 1, 84) },    { 0.125, qRgb(71, 44, 122) },
                { 0.250, qRgb(59, 82, 139) },  { 0.375, qRgb(44, 114, 142) },
                { 0.500, qRgb(33, 145, 140) }, { 0.625, qRgb(39, 173, 129) },
                { 0.750, qRgb(94, 201, 98) },  { 0.875, qRgb(170, 220, 50) },
                { 1.000, qRgb(253, 231, 37) },
        });
        break;
    case PresetMagma:
        m = fromStops({
                { 0.000, qRgb(0, 0, 4) },       { 0.125, qRgb(28, 16, 68) },
                { 0.250, qRgb(79, 18, 123) },   { 0.375, qRgb(129, 37, 129) },
                { 0.500, qRgb(181, 54, 122) },  { 0.625, qRgb(229, 80, 100) },
                { 0.750, qRgb(251, 135, 97) },  { 0.875, qRgb(254, 194, 135) },
                { 1.000, qRgb(252, 253, 191) },
        });
        break;
    case PresetInferno:
        m = fromStops({
                { 0.000, qRgb(0, 0, 4) },       { 0.125, qRgb(31, 12, 72) },
                { 0.250, qRgb(85, 15, 109) },   { 0.375, qRgb(136, 34, 106) },
                { 0.500, qRgb(186, 54, 85) },   { 0.625, qRgb(227, 89, 51) },
                { 0.750, qRgb(249, 140, 10) },  { 0.875, qRgb(249, 201, 50) },
                { 1.000, qRgb(252, 255, 164) },
        });
        break;
    case PresetPlasma:
        m = fromStops({
                { 0.000, qRgb(13, 8, 135) },    { 0.125, qRgb(75, 3, 161) },
                { 0.250, qRgb(125, 3, 168) },   { 0.375, qRgb(168, 34, 150) },
                { 0.500, qRgb(203, 70, 121) },  { 0.625, qRgb(229, 107, 93) },
                { 0.750, qRgb(248, 148, 65) },  { 0.875, qRgb(253, 195, 40) },
                { 1.000, qRgb(240, 249, 33) },
        });
        break;
    case PresetCividis:
        m = fromStops({
                { 0.000, qRgb(0, 32, 76) },     { 0.125, qRgb(0, 54, 111) },
                { 0.250, qRgb(42, 75, 110) },   { 0.375, qRgb(78, 96, 110) },
                { 0.500, qRgb(118, 118, 118) }, { 0.625, qRgb(155, 143, 112) },
                { 0.750, qRgb(193, 171, 98) },  { 0.875, qRgb(231, 203, 72) },
                { 1.000, qRgb(253, 234, 69) },
        });
        break;
    case PresetJet:
        m = fromStops({
                { 0.000, qRgb(0, 0, 131) },   { 0.125, qRgb(0, 60, 170) },
                { 0.375, qRgb(5, 255, 255) }, { 0.625, qRgb(255, 255, 0) },
                { 0.875, qRgb(250, 0, 0) },   { 1.000, qRgb(128, 0, 0) },
        });
        break;
    case PresetBlueWhiteRed:
        m = fromStops({
                { 0.00, qRgb(5, 48, 97) },     { 0.25, qRgb(67, 147, 195) },
                { 0.50, qRgb(247, 247, 247) }, { 0.75, qRgb(214, 96, 77) },
                { 1.00, qRgb(103, 0, 31) },
        });
        break;
    case PresetCoolWarm:
        m = fromStops({
                { 0.00, qRgb(59, 76, 192) },   { 0.25, qRgb(141, 176, 254) },
                { 0.50, qRgb(221, 220, 220) }, { 0.75, qRgb(244, 154, 123) },
                { 1.00, qRgb(180, 4, 38) },
        });
        break;
    case PresetLegacyDefault:
    case PresetCustom:
    default:
        m = defaultColorMap();
        break;
    }

    return reverse ? reversedColorMap(m) : m;
}

void Spectrogram::setColorMapPreset(ColorMapPreset preset, bool reverse)
{
    d_preset = preset;
    d_reverse_palette = reverse;

    if (preset == PresetCustom) {
        color_map = reverse ? reversedColorMap(d_base_custom_map) : d_base_custom_map;
        color_map_policy = Custom;
    } else if (preset == PresetGrayScale && !reverse) {
        color_map = presetColorMap(PresetGrayScale, false);
        color_map_policy = GrayScale;
    } else if (preset == PresetLegacyDefault && !reverse) {
        color_map = presetColorMap(PresetLegacyDefault, false);
        color_map_policy = Default;
    } else {
        color_map = presetColorMap(preset, reverse);
        color_map_policy = Custom;
    }

    setColorMap(color_map);
    syncColorScale();
}

void Spectrogram::setReversePalette(bool reverse)
{
    setColorMapPreset(d_preset, reverse);
}

void Spectrogram::setGrayScale()
{
    d_preset = PresetGrayScale;
    color_map = presetColorMap(PresetGrayScale, d_reverse_palette);
    setColorMap(color_map);
    color_map_policy = d_reverse_palette ? Custom : GrayScale;
    syncColorScale();
}

void Spectrogram::setDefaultColorMap()
{
    d_preset = PresetLegacyDefault;
    color_map = presetColorMap(PresetLegacyDefault, d_reverse_palette);
    setColorMap(color_map);
    color_map_policy = d_reverse_palette ? Custom : Default;
    syncColorScale();
}

void Spectrogram::setCustomColorMap(const QwtLinearColorMap &map)
{
    d_preset = PresetCustom;
    d_base_custom_map = map;
    color_map = d_reverse_palette ? reversedColorMap(map) : map;
    setColorMap(color_map);
    color_map_policy = Custom;
    syncColorScale();
}

QwtLinearColorMap Spectrogram::defaultColorMap()
{
    QwtLinearColorMap colorMap(Qt::blue, Qt::red);
    colorMap.addColorStop(0.25, Qt::cyan);
    colorMap.addColorStop(0.5, Qt::green);
    colorMap.addColorStop(0.75, Qt::yellow);
    return colorMap;
}

QString Spectrogram::saveToString()
{
    if (!d_matrix)
        return QString();

    QString s = "<spectrogram>\n";
    s += "\t<matrix>" + QString(d_matrix->name()) + "</matrix>\n";

    if (color_map_policy != Custom)
        s += "\t<ColorPolicy>" + QString::number(color_map_policy) + "</ColorPolicy>\n";
    else {
        const QwtLinearColorMap &mapToSave =
                (d_preset == PresetCustom) ? d_base_custom_map : color_map;
        s += "\t<ColorMap>\n";
        s += "\t\t<Mode>" + QString::number(mapToSave.mode()) + "</Mode>\n";
        s += "\t\t<MinColor>" + COLORNAME(mapToSave.color1()) + "</MinColor>\n";
        s += "\t\t<MaxColor>" + COLORNAME(mapToSave.color2()) + "</MaxColor>\n";
        QwtArray<double> colors = mapToSave.colorStops();
        int stops = (int)colors.size();
        s += "\t\t<ColorStops>" + QString::number(stops - 2) + "</ColorStops>\n";
        for (int i = 1; i < stops - 1; i++) {
            s += "\t\t<Stop>" + QString::number(colors[i]) + "\t";
            s += COLORNAME(QColor(mapToSave.rgb(QwtDoubleInterval(0, 1), colors[i])));
            s += "</Stop>\n";
        }
        s += "\t</ColorMap>\n";
    }
    s += "\t<Image>" + QString::number(testDisplayMode(QwtPlotSpectrogram::ImageMode))
            + "</Image>\n";

    bool contourLines = testDisplayMode(QwtPlotSpectrogram::ContourMode);
    s += "\t<ContourLines>" + QString::number(contourLines) + "</ContourLines>\n";
    if (contourLines) {
        s += "\t\t<Levels>" + QString::number(levels()) + "</Levels>\n";
        bool defaultPen = defaultContourPen().style() != Qt::NoPen;
        s += "\t\t<DefaultPen>" + QString::number(defaultPen) + "</DefaultPen>\n";
        if (defaultPen) {
            s += "\t\t\t<PenColor>" + COLORNAME(defaultContourPen().color()) + "</PenColor>\n";
            s += "\t\t\t<PenWidth>" + QString::number(defaultContourPen().widthF())
                    + "</PenWidth>\n";
            s += "\t\t\t<PenStyle>" + QString::number(defaultContourPen().style() - 1)
                    + "</PenStyle>\n";
        }
    } else {
        // the number of levels for when the contour lines are shown again
        s += "\t<ToriLevels>" + QString::number(levels()) + "</ToriLevels>\n";
    }
    QwtScaleWidget *colorAxis = plot() ? plot()->axisWidget(color_axis) : nullptr;
    if (colorAxis
        && ((isVisible() && colorAxis->isColorBarEnabled())
            || hasHiddenSpecCbOwner(colorAxis, this))) {
        s += "\t<ColorBar>\n\t\t<axis>" + QString::number(color_axis) + "</axis>\n";
        s += "\t\t<width>" + QString::number(colorAxis->colorBarWidth()) + "</width>\n";
        s += "\t</ColorBar>\n";
    }
    s += "\t<ColorPreset>" + QString::number(static_cast<int>(d_preset)) + "</ColorPreset>\n";
    s += "\t<ReversePalette>" + QString::number(d_reverse_palette ? 1 : 0) + "</ReversePalette>\n";
    if (d_custom_z_range) {
        s += "\t<CustomZRange>1\t" + QString::number(d_custom_z_min, 'g', 15) + "\t"
                + QString::number(d_custom_z_max, 'g', 15) + "</CustomZRange>\n";
    }
    if (!d_colorbar_title.isEmpty()) {
        QString esc = d_colorbar_title;
        esc.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\n", "&#10;");
        s += "\t<ColorBarTitle>" + esc + "</ColorBarTitle>\n";
    }
    // E11b display options (older versions ignore these tags)
    if (d_mask_invalid)
        s += "\t<ToriMaskInvalid>1</ToriMaskInvalid>\n";
    if (d_log_color)
        s += "\t<ToriLogColor>1</ToriLogColor>\n";
    if (d_cell_blocks)
        s += "\t<ToriCellBlocks>1</ToriCellBlocks>\n";
    s += "\t<Visible>" + QString::number(isVisible()) + "</Visible>\n";
    return s + "</spectrogram>\n";
}

QPen Spectrogram::contourPen(double level) const
{
    const double sc = Plot::printDeviceScale() * spectrogramScreenZoomScale(plot());
    QPen defPen = defaultContourPen();
    if (defPen.style() != Qt::NoPen) {
        defPen.setCosmetic(false);
        double baseW = (defPen.widthF() > 0.0)
                ? defPen.widthF()
                : ((defPen.width() > 0) ? double(defPen.width()) : 1.2);
        if (d_contour_width_limit > 0.0)
            baseW = qMin(baseW, d_contour_width_limit);
        defPen.setWidthF(baseW * sc);
        return defPen;
    }

    const QwtDoubleInterval zRange = effectiveValueRange();
    QColor isoColor(colorMap().rgb(zRange, level));
    if (!isoColor.isValid())
        isoColor = Qt::black;
    const bool overImage = testDisplayMode(QwtPlotSpectrogram::ImageMode);
    if (overImage)
        isoColor = isoColor.darker(145);
    QPen levelPen(isoColor, (overImage ? 1.15 : 1.55) * sc, Qt::SolidLine, Qt::RoundCap,
                  Qt::RoundJoin);
    levelPen.setCosmetic(false);
    return levelPen;
}

void Spectrogram::drawContourLines(QPainter *painter, const QwtScaleMap &xMap,
                                   const QwtScaleMap &yMap,
                                   const QwtRasterData::ContourLines &contourLines) const
{
    if (!painter)
        return;

    const QwtValueList levelsList = contourLevels();
    if (levelsList.isEmpty())
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    for (int l = 0; l < levelsList.size(); ++l) {
        const double level = levelsList[l];
        QPen pen = contourPen(level);
        if (pen.style() == Qt::NoPen)
            continue;
        pen.setCosmetic(false);
        painter->setPen(pen);

        const QPolygonF lines = contourLines.value(level);
        for (int i = 0; i + 1 < lines.size(); i += 2) {
            const QPointF p1(xMap.xTransform(lines[i].x()), yMap.xTransform(lines[i].y()));
            const QPointF p2(xMap.xTransform(lines[i + 1].x()), yMap.xTransform(lines[i + 1].y()));
            if (std::isfinite(p1.x()) && std::isfinite(p1.y())
                && std::isfinite(p2.x()) && std::isfinite(p2.y())) {
                painter->drawLine(p1, p2);
            }
        }
    }

    painter->restore();
}

// ============================================================================
// E11b display options: transparent missing cells, log colour scale, flat cell blocks
// ============================================================================

namespace {

//! Contour helper: missing (NaN) samples become a value outside the accepted range, so the
//! CONREC pass skips every cell that touches them (QwtRasterData::IgnoreOutOfRange).
class MaskedContourData : public QwtRasterData
{
public:
    explicit MaskedContourData(const QwtRasterData &src)
        : QwtRasterData(src.boundingRect()), d_src(src.copy())
    {
    }
    MaskedContourData(const MaskedContourData &o)
        : QwtRasterData(o.boundingRect()), d_src(o.d_src->copy())
    {
    }
    ~MaskedContourData() override { delete d_src; }
    QwtRasterData *copy() const override { return new MaskedContourData(*this); }
    QwtDoubleInterval range() const override { return QwtDoubleInterval(-1e299, 1e299); }
    void initRaster(const QwtDoubleRect &r, const QSize &s) override { d_src->initRaster(r, s); }
    void discardRaster() override { d_src->discardRaster(); }
    double value(double x, double y) const override
    {
        const double v = d_src->value(x, y);
        return std::isfinite(v) ? v : -1e300;
    }

private:
    MaskedContourData &operator=(const MaskedContourData &) = delete;
    QwtRasterData *d_src;
};

} // namespace

int Spectrogram::dataFlags() const
{
    int f = 0;
    if (d_mask_invalid)
        f |= MatrixData::FlagMaskInvalid;
    if (d_log_color)
        f |= MatrixData::FlagLog10;
    if (d_cell_blocks)
        f |= MatrixData::FlagCellBlocks;
    return f;
}

bool Spectrogram::drawsMissingCellsTransparent() const
{
    if (d_mask_invalid || d_log_color)
        return true;
    const MatrixData *md = dynamic_cast<const MatrixData *>(&data());
    return md && md->hasUnfilledCells();
}

void Spectrogram::rebuildData()
{
    if (!d_matrix)
        return;
    const int prevLevels = qMax(2, levels());
    setData(MatrixData(d_matrix, d_custom_z_range, d_custom_z_min, d_custom_z_max, dataFlags()));
    setLevelsNumber(prevLevels);
    setConrecAttribute(QwtRasterData::IgnoreOutOfRange, d_mask_invalid || d_log_color);
    syncColorScale();
    itemChanged();
}

void Spectrogram::setMaskInvalidCells(bool on)
{
    if (d_mask_invalid == on)
        return;
    d_mask_invalid = on;
    rebuildData();
}

void Spectrogram::setLogColorScale(bool on)
{
    if (d_log_color == on)
        return;
    d_log_color = on;
    rebuildData();
}

void Spectrogram::setCellBlocks(bool on)
{
    if (d_cell_blocks == on)
        return;
    d_cell_blocks = on;
    rebuildData();
}

QwtDoubleInterval Spectrogram::colorAxisRange() const
{
    const QwtDoubleInterval r = effectiveValueRange();
    if (!d_log_color)
        return r;
    // 15 digits: 10^log10(64) is 63.99999999999998
    const auto dataUnits = [](double log10z) {
        return QString::number(std::pow(10.0, log10z), 'g', 15).toDouble();
    };
    return QwtDoubleInterval(dataUnits(r.minValue()), dataUnits(r.maxValue()));
}

void Spectrogram::syncColorAxisEngine()
{
    QwtPlot *plot = this->plot();
    if (!plot || color_axis < 0 || color_axis >= QwtPlot::axisCnt)
        return;
    const bool isLog = Plot::isLog10ScaleEngine(plot->axisScaleEngine(color_axis));
    if (d_log_color && !isLog) {
        plot->setAxisScaleEngine(color_axis, new QwtLog10ScaleEngine());
        d_log_engine_applied = true;
    } else if (!d_log_color && isLog && d_log_engine_applied) {
        plot->setAxisScaleEngine(color_axis, new QwtLinearScaleEngine());
        d_log_engine_applied = false;
    } else if (d_log_color && isLog) {
        d_log_engine_applied = true;
    }
}

void Spectrogram::draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                       const QRect &canvasRect) const
{
    if (!painter || !painter->device())
        return;
    // Exports lay the graph out in 96 dpi units and scale the painter, so a raster of the size
    // of the canvas rectangle would have 96 dpi whatever the export DPI.
    const QTransform t = painter->deviceTransform();
    double sx = std::hypot(t.m11(), t.m12());
    double sy = std::hypot(t.m21(), t.m22());
    const QPaintEngine *engine = painter->paintEngine();
    const QPaintEngine::Type type = engine ? engine->type() : QPaintEngine::Raster;
    d_vector_output = type == QPaintEngine::Pdf || type == QPaintEngine::SVG
            || type == QPaintEngine::Picture || type == QPaintEngine::User;
    if (d_vector_output) {
        constexpr double kVectorImageDpi = 600.0;
        sx *= kVectorImageDpi / qMax(1, painter->device()->logicalDpiX());
        sy *= kVectorImageDpi / qMax(1, painter->device()->logicalDpiY());
    }
    // An image file does not grow with the number of lines; a vector file and the time to
    // repaint the screen do.
    const int device = painter->device()->devType();
    d_max_contour_points =
            (device == QInternal::Image || (device == QInternal::Printer && !d_vector_output))
            ? 8000000
            : 200000;
    if (std::isfinite(sx) && std::isfinite(sy))
        d_output_scale = QSizeF(qMax(1.0, sx), qMax(1.0, sy));

    painter->save();
    // Qt writes images to PDF as JPEG otherwise, which mixes the colours of neighbouring cells.
    painter->setRenderHint(QPainter::LosslessImageRendering, true);
    QwtPlotSpectrogram::draw(painter, xMap, yMap, canvasRect);
    painter->restore();
    d_output_scale = QSizeF(1.0, 1.0);
    d_vector_output = false;
}

QImage Spectrogram::renderImage(const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                                const QwtDoubleRect &area) const
{
    const QwtDoubleInterval rawRange = data().range();
    const bool degenerateRange =
            rawRange.isValid() && isFlatRange(rawRange.minValue(), rawRange.maxValue());
    if (colorMap().format() != QwtColorMap::RGB)
        return QwtPlotSpectrogram::renderImage(xMap, yMap, area);
    if (area.isEmpty())
        return QImage();

    // Same raster set-up as QwtPlotSpectrogram::renderImage, but NaN pixels stay transparent and
    // each raster pixel takes the value at its centre. Qwt takes the value at the pixel's left /
    // top edge, which shifted the image by half a raster pixel (1/8 cell) against the axes.
    QRect rect = transform(xMap, yMap, area);
    QwtScaleMap xxMap = xMap;
    QwtScaleMap yyMap = yMap;
    const MatrixData *md = dynamic_cast<const MatrixData *>(&data());
    const QSize res = data().rasterHint(area);
    if (res.isValid()) {
        QSize raster(qRound(rect.width() * d_output_scale.width()),
                     qRound(rect.height() * d_output_scale.height()));
        if (d_vector_output && md)
            raster = raster.expandedTo(md->cellsIn(area).boundedTo(QSize(2048, 2048)));
        rect.setSize(raster.boundedTo(res));
        int px1 = rect.x();
        int px2 = rect.x() + rect.width();
        if (xMap.p1() > xMap.p2())
            qSwap(px1, px2);
        double sx1 = area.x();
        double sx2 = area.x() + area.width();
        if (xMap.s1() > xMap.s2())
            qSwap(sx1, sx2);
        int py1 = rect.y();
        int py2 = rect.y() + rect.height();
        if (yMap.p1() > yMap.p2())
            qSwap(py1, py2);
        double sy1 = area.y();
        double sy2 = area.y() + area.height();
        if (yMap.s1() > yMap.s2())
            qSwap(sy1, sy2);
        xxMap.setPaintInterval(px1, px2);
        xxMap.setScaleInterval(sx1, sx2);
        yyMap.setPaintInterval(py1, py2);
        yyMap.setScaleInterval(sy1, sy2);
    }
    if (rect.width() <= 0 || rect.height() <= 0)
        return QImage();

    QImage image(rect.size(), QImage::Format_ARGB32);
    if (image.isNull())
        return QImage();
    image.fill(Qt::transparent);
    if (!rawRange.isValid())
        return image;
    const QwtDoubleInterval intensityRange = degenerateRange ? effectiveValueRange() : rawRange;
    if (!intensityRange.isValid())
        return image;

    QwtRasterData &rd = const_cast<QwtRasterData &>(data());
    rd.initRaster(area, rect.size());
    const QwtColorMap &cm = colorMap();
    if (md) {
        QVector<double> xEdges(rect.width() + 1), yEdges(rect.height() + 1);
        for (int i = 0; i < xEdges.size(); ++i)
            xEdges[i] = xxMap.invTransform(rect.left() + i);
        for (int i = 0; i < yEdges.size(); ++i)
            yEdges[i] = yyMap.invTransform(rect.top() + i);
        const auto putRow = [&](int row, const QVector<double> &values) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(row));
            for (const double v : values)
                *line++ = std::isfinite(v) ? (cm.rgb(intensityRange, v) | 0xFF000000u) : 0u;
        };
        if (md->cellMeans(xEdges, yEdges, putRow)) {
            rd.discardRaster();
            return image;
        }
    }
    for (int y = rect.top(); y <= rect.bottom(); y++) {
        const double ty = yyMap.invTransform(y + 0.5);
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y - rect.top()));
        for (int x = rect.left(); x <= rect.right(); x++) {
            const double tx = xxMap.invTransform(x + 0.5);
            const double v = rd.value(tx, ty);
            *line++ = std::isfinite(v) ? (cm.rgb(intensityRange, v) | 0xFF000000u) : 0u;
        }
    }
    rd.discardRaster();
    return image;
}

QwtRasterData::ContourLines Spectrogram::renderContourLines(const QwtDoubleRect &rect,
                                                            const QSize &canvasRaster) const
{
    const auto linesOn = [&](const QSize &size) {
        // Qwt leaves out the last row and column of the raster: one more of each, with the same
        // steps, takes the lines to the edge of the data.
        const QSize raster = size + QSize(1, 1);
        const QwtDoubleRect area(rect.x(), rect.y(),
                                 rect.width() * raster.width() / qMax(1, size.width()),
                                 rect.height() * raster.height() / qMax(1, size.height()));
        if (!drawsMissingCellsTransparent())
            return QwtPlotSpectrogram::renderContourLines(area, raster);
        int flags = QwtRasterData::IgnoreOutOfRange;
        if (testConrecAttribute(QwtRasterData::IgnoreAllVerticesOnLevel))
            flags |= QwtRasterData::IgnoreAllVerticesOnLevel;
        MaskedContourData masked(data());
        return masked.contourLines(area, raster, contourLevels(), flags);
    };

    QSize raster = canvasRaster;
    QwtRasterData::ContourLines lines = linesOn(raster);
    const MatrixData *md = dynamic_cast<const MatrixData *>(&data());
    if (!md)
        return lines;
    // canvasRaster is at most half the canvas in painter units: refine it to the matrix grid as
    // far as the output resolves that, so that narrow peaks keep their contours. Noise has a
    // line in almost every cell; there the grid stays coarser instead of drawing millions.
    const QSize output(qRound(2.0 * canvasRaster.width() * d_output_scale.width()),
                       qRound(2.0 * canvasRaster.height() * d_output_scale.height()));
    const QSize finest = canvasRaster.expandedTo(md->cellsIn(rect).boundedTo(output));
    while (raster != finest) {
        raster = (2 * raster).boundedTo(finest);
        QwtRasterData::ContourLines finer = linesOn(raster);
        int points = 0;
        for (const QPolygonF &level : qAsConst(finer))
            points += level.size();
        if (points > d_max_contour_points)
            break;
        lines = std::move(finer);
    }
    return lines;
}

QSize MatrixData::cellsIn(const QwtDoubleRect &area) const
{
    const QwtDoubleRect br = boundingRect();
    const auto count = [](double part, double whole, int n) {
        const double f = whole > 0.0 ? part / whole : 1.0;
        return qBound(1, std::isfinite(f) ? int(std::ceil(qBound(0.0, f, 1.0) * n)) : n, qMax(1, n));
    };
    return QSize(count(area.width(), br.width(), n_cols), count(area.height(), br.height(), n_rows));
}

namespace {

//! The cells that make up one raster pixel along one axis
struct AxisSample
{
    int first = 0;
    std::vector<double> weights;
    bool interpolate = false; //!< a position between two cells instead of a mean

    template <typename Cell>
    double combine(const Cell &cell) const
    {
        if (interpolate) {
            const double a = cell(first), b = cell(first + 1);
            // next to a missing cell the nearest cell decides, as in MatrixData::value()
            if (!std::isfinite(a) || !std::isfinite(b))
                return weights[1] < 0.5 ? a : b;
            return a * weights[0] + b * weights[1];
        }
        double sum = 0.0, total = 0.0;
        for (size_t k = 0; k < weights.size(); ++k) {
            const double v = cell(first + int(k));
            if (std::isfinite(v)) {
                sum += weights[k] * v;
                total += weights[k];
            }
        }
        return total > 0.0 ? sum / total : std::numeric_limits<double>::quiet_NaN();
    }
};

//! One sample per pixel between \a edges; \a skips is set when a pixel holds more than one cell.
std::vector<AxisSample> axisSamples(const QVector<double> &edges, double start, double end,
                                    int count, bool blocks, bool &skips)
{
    std::vector<AxisSample> samples(size_t(qMax(0, edges.size() - 1)));
    const double cellsPerUnit = count > 1 ? double(count - 1) / (end - start) : 0.0;
    for (size_t i = 0; i < samples.size(); ++i) {
        const double a = (edges[int(i)] - start) * cellsPerUnit;
        const double b = (edges[int(i) + 1] - start) * cellsPerUnit;
        if (!std::isfinite(a) || !std::isfinite(b))
            return {};
        AxisSample &s = samples[i];
        // cell k reaches from k - 0.5 to k + 0.5
        const double lo = qBound(-0.5, qMin(a, b), count - 0.5);
        const double hi = qBound(-0.5, qMax(a, b), count - 0.5);
        if (hi - lo > 1.0 + 1e-6) {
            skips = true;
            s.first = qBound(0, int(std::floor(lo + 0.5)), count - 1);
            const int last = qBound(s.first, int(std::ceil(hi - 0.5)), count - 1);
            for (int k = s.first; k <= last; ++k)
                s.weights.push_back(qMax(0.0, qMin(hi, k + 0.5) - qMax(lo, k - 0.5)));
            continue;
        }
        const double c = qBound(0.0, 0.5 * a + 0.5 * b, double(count - 1));
        s.first = int(std::floor(blocks ? c + 0.5 : c));
        const double t = blocks ? 0.0 : c - s.first;
        s.interpolate = t > 0.0;
        s.weights = s.interpolate ? std::vector<double>{ 1.0 - t, t } : std::vector<double>{ 1.0 };
    }
    return samples;
}

} // namespace

bool MatrixData::cellMeans(const QVector<double> &xEdges, const QVector<double> &yEdges,
                           const std::function<void(int, const QVector<double> &)> &rowDone) const
{
    if (d_data.isEmpty() || n_rows <= 0 || n_cols <= 0)
        return false;
    const bool blocks = (d_flags & FlagCellBlocks) != 0;
    bool skips = false;
    const std::vector<AxisSample> cols = axisSamples(xEdges, x_start, x_end, n_cols, blocks, skips);
    const std::vector<AxisSample> rows = axisSamples(yEdges, y_start, y_end, n_rows, blocks, skips);
    if (!skips || cols.empty() || rows.empty())
        return false;

    // Matrix rows already reduced to the raster columns; only those of the current pixel row stay.
    std::vector<std::vector<double>> reduced(static_cast<size_t>(n_rows));
    int keptFirst = 0, keptEnd = 0;
    QVector<double> out(int(cols.size()));
    for (size_t y = 0; y < rows.size(); ++y) {
        const AxisSample &rs = rows[y];
        const int end = rs.first + int(rs.weights.size());
        for (int r = keptFirst; r < keptEnd; ++r) {
            if (r < rs.first || r >= end)
                std::vector<double>().swap(reduced[size_t(r)]);
        }
        keptFirst = rs.first;
        keptEnd = end;
        for (int r = rs.first; r < end; ++r) {
            std::vector<double> &line = reduced[size_t(r)];
            if (!line.empty())
                continue;
            const double *cells = d_data.constData() + qint64(r) * n_cols;
            line.reserve(cols.size());
            for (const AxisSample &cs : cols)
                line.push_back(cs.combine([cells](int c) { return cells[c]; }));
        }
        for (int x = 0; x < out.size(); ++x)
            out[x] = rs.combine([&](int r) { return reduced[size_t(r)][size_t(x)]; });
        rowDone(int(y), out);
    }
    return true;
}

double MatrixData::value(double x, double y) const
{
    if (d_data.isEmpty() || n_rows <= 0 || n_cols <= 0 || !std::isfinite(x) || !std::isfinite(y))
        return 0.0;

    auto mapCoord = [](double val, double start, double end, int count) -> double {
        if (count <= 1 || !std::isfinite(start) || !std::isfinite(end))
            return 0.0;
        const double maxIdx = double(count - 1);
        const double span = end - start;
        double frac = 0.0;
        if (std::isfinite(span)) {
            if (std::fabs(span) <= 1e-300)
                return 0.0;
            const double num = val - start;
            frac = std::isfinite(num)
                    ? (num / span)
                    : ((val * 0.5 - start * 0.5) / (end * 0.5 - start * 0.5));
        } else {
            const double halfSpan = end * 0.5 - start * 0.5;
            if (!std::isfinite(halfSpan) || std::fabs(halfSpan) <= 1e-300)
                return 0.0;
            frac = (val * 0.5 - start * 0.5) / halfSpan;
        }
        if (!std::isfinite(frac)) {
            const bool towardEnd = (end >= start) ? (val >= end) : (val <= end);
            return towardEnd ? maxIdx : 0.0;
        }
        return qBound(0.0, frac, 1.0) * maxIdx;
    };

    const double u = mapCoord(x, x_start, x_end, n_cols);
    const double v = mapCoord(y, y_start, y_end, n_rows);

    auto cellAt = [&](int r, int c) -> double {
        const size_t idx =
                static_cast<size_t>(r) * static_cast<size_t>(n_cols) + static_cast<size_t>(c);
        return (idx < static_cast<size_t>(d_data.size())) ? d_data[static_cast<int>(idx)] : 0.0;
    };

    // E11b: flat blocks (nearest cell) for binned data such as 2D histograms
    if (d_flags & FlagCellBlocks) {
        const int cn = qBound(0, int(std::floor(u + 0.5)), n_cols - 1);
        const int rn = qBound(0, int(std::floor(v + 0.5)), n_rows - 1);
        return cellAt(rn, cn);
    }

    const int c0 = qBound(0, int(std::floor(u)), n_cols - 1);
    const int c1 = qMin(c0 + 1, n_cols - 1);
    const double tx = u - double(c0);

    const int r0 = qBound(0, int(std::floor(v)), n_rows - 1);
    const int r1 = qMin(r0 + 1, n_rows - 1);
    const double ty = v - double(r0);

    const double z00 = cellAt(r0, c0);
    const double z01 = cellAt(r0, c1);
    const double z10 = cellAt(r1, c0);
    const double z11 = cellAt(r1, c1);

    if (((d_flags & (FlagMaskInvalid | FlagLog10)) || d_has_unfilled)
        && !(std::isfinite(z00) && std::isfinite(z01) && std::isfinite(z10)
             && std::isfinite(z11))) {
        // next to a missing cell: the nearest cell decides (keeps the measured edge sharp)
        const int cn = (tx < 0.5) ? c0 : c1;
        const int rn = (ty < 0.5) ? r0 : r1;
        return cellAt(rn, cn);
    }

    const double top = z00 + tx * (z01 - z00);
    const double bot = z10 + tx * (z11 - z10);
    return top + ty * (bot - top);
}

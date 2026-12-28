/***************************************************************************
    File                 : MultiPeakFitTool.cpp
    Project              : SciDAVis / ToriGraph
    --------------------------------------------------------------------
    Copyright            : (C) 2006,2007 by Ion Vasilief,
                           Tilman Benkert, Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net,
                           knut.franke*gmx.de
    Description          : Plot tool for doing multi-peak fitting.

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
#include "MultiPeakFitTool.h"
#include "ApplicationWindow.h"
#include "DataPickerTool.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "ScaleDraw.h"
#include <qwt_plot_curve.h>
#include <qwt_symbol.h>
#include <qwt_text.h>
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>

MultiPeakFitTool::MultiPeakFitTool(Graph *graph, ApplicationWindow *app,
                                   MultiPeakFit::PeakProfile profile, int num_peaks,
                                   const QObject *status_target, const char *status_slot)
    : PlotToolInterface(graph), d_profile(profile), d_num_peaks(num_peaks)
{
    d_selected_peaks = 0;
    d_curve = 0;

    d_fit = new MultiPeakFit(app, d_graph, d_profile, d_num_peaks);
    d_fit->enablePeakCurves(app->generatePeakCurves);
    d_fit->setPeakCurvesColor(app->peakCurvesColor);
    d_fit->generateFunction(app->generateUniformFitPoints, app->fitPoints);
    d_fit->scaleErrors(app->fit_scale_errors);

    if (status_target)
        connect(this, SIGNAL(statusText(const QString &)), status_target, status_slot);
    d_picker_tool = new DataPickerTool(d_graph, app, DataPickerTool::Display, this,
                                       SIGNAL(statusText(const QString &)));
    connect(d_picker_tool, SIGNAL(selected(QwtPlotCurve *, int)), this,
            SLOT(selectPeak(QwtPlotCurve *, int)));
    if (d_graph && d_graph->plotWidget() && d_graph->plotWidget()->canvas()) {
        d_graph->plotWidget()->canvas()->installEventFilter(this);
        d_graph->plotWidget()->installEventFilter(this);
        d_graph->plotWidget()->canvas()->grabMouse();
    }
    emit statusText(
            tr("Peak 0/%1: click a peak on the curve to select it, or press 'Space' to "
               "auto-detect remaining peaks (Esc to cancel).")
                    .arg(QString::number(d_num_peaks)));
}

MultiPeakFitTool::~MultiPeakFitTool()
{
    if (d_graph && d_graph->plotWidget()) {
        if (d_graph->plotWidget()->canvas()) {
            if (QWidget::mouseGrabber() == d_graph->plotWidget()->canvas())
                d_graph->plotWidget()->canvas()->releaseMouse();
            d_graph->plotWidget()->canvas()->removeEventFilter(this);
        }
        d_graph->plotWidget()->removeEventFilter(this);
    }
    removePeakMarkers();
    if (d_picker_tool)
        delete d_picker_tool;
    if (d_fit)
        delete d_fit;
    if (d_graph && d_graph->plotWidget() && d_graph->plotWidget()->canvas())
        d_graph->plotWidget()->canvas()->unsetCursor();
}

void MultiPeakFitTool::removePeakMarkers()
{
    if (!d_graph || !d_graph->plotWidget())
        return;
    for (int key : d_marker_keys)
        d_graph->plotWidget()->removeMarker(key);
    d_marker_keys.clear();
}

bool MultiPeakFitTool::eventFilter(QObject *obj, QEvent *event)
{
    QWidget *canvas = (d_graph && d_graph->plotWidget()) ? d_graph->plotWidget()->canvas() : nullptr;
    if (event->type() == QEvent::MouseButtonPress && obj == canvas) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && d_picker_tool)
            d_picker_tool->setProperty("_tg_suppress_next_release", false);
    } else if (event->type() == QEvent::MouseButtonRelease && obj == canvas) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && d_picker_tool) {
            if (d_picker_tool->property("_tg_suppress_next_release").toBool()) {
                d_picker_tool->setProperty("_tg_suppress_next_release", false);
                return true;
            }
            if (d_picker_tool->selectedCurve() && d_picker_tool->selectedPoint() >= 0) {
                QwtPlotCurve *selCurve = d_picker_tool->selectedCurve();
                const int selPt = d_picker_tool->selectedPoint();
                d_picker_tool->setProperty("_tg_last_click_pt", selPt);
                d_picker_tool->setProperty("_tg_last_click_curve",
                                           QVariant::fromValue(static_cast<void *>(selCurve)));
                QPointer<MultiPeakFitTool> self(this);
                selectPeak(selCurve, selPt);
                if (!self)
                    return true;
                return false;
            }
        }
    } else if (event->type() == QEvent::MouseButtonDblClick && obj == canvas) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && d_picker_tool && d_picker_tool->selectedCurve()) {
            const int lastPt = d_picker_tool->property("_tg_last_click_pt").toInt();
            void *lastCurve =
                    d_picker_tool->property("_tg_last_click_curve").value<void *>();
            if (lastCurve == static_cast<void *>(d_picker_tool->selectedCurve())
                && lastPt == d_picker_tool->selectedPoint()) {
                d_picker_tool->setProperty("_tg_suppress_next_release", true);
            }
        }
        return true;
    } else if (event->type() == QEvent::KeyPress) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Space) {
            finalize();
            return true;
        }
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && (!d_picker_tool || !d_picker_tool->selectedCurve())) {
            finalize();
            return true;
        }
        if (ke->key() == Qt::Key_Escape) {
            if (d_graph && d_graph->plotWidget() && d_graph->plotWidget()->canvas())
                d_graph->plotWidget()->canvas()->releaseMouse();
            removePeakMarkers();
            if (d_graph && d_graph->plotWidget())
                d_graph->plotWidget()->replot();
            if (d_graph)
                d_graph->setActiveTool(NULL);
            return true;
        }
    }
    return QObject::eventFilter(obj, event);
}

void MultiPeakFitTool::selectPeak(QwtPlotCurve *curve, int point_index)
{
    if (!curve || !d_graph || d_graph->curveIndex(curve) < 0 || point_index < 0
        || point_index >= curve->dataSize())
        return;
    if (d_curve && d_graph->curveIndex(d_curve) < 0)
        d_curve = nullptr;
    if (d_curve && d_curve != curve)
        return;
    d_curve = curve;

    const QPointF data = PlotCurve::dataPoint(curve, point_index);
    const double xc = data.x();
    const double yc = data.y();
    d_picked_centers.push_back(xc);

    d_fit->setInitialGuess(3 * d_selected_peaks, yc);
    d_fit->setInitialGuess(3 * d_selected_peaks + 1, xc);

    QwtPlotMarker *m = new QwtPlotMarker();
    m->setTitle(QStringLiteral("__tg_transient_ui_marker__")); // not exported
    m->setLineStyle(QwtPlotMarker::VLine);
    m->setLinePen(QPen(Qt::darkGreen, 2, Qt::DashLine));
    m->setSymbol(QwtSymbol(QwtSymbol::DTriangle, QBrush(QColor(0, 180, 0, 180)),
                           QPen(Qt::darkGreen, 1), QSize(10, 10)));
    m->setValue(curve->x(point_index), curve->y(point_index));
    QwtText lbl(tr("Peak %1").arg(d_selected_peaks + 1));
    lbl.setColor(Qt::darkGreen);
    m->setLabel(lbl);
    m->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    int key = d_graph->plotWidget()->insertMarker(m);
    d_marker_keys.append(key);
    d_graph->plotWidget()->replot();

    d_selected_peaks++;
    if (d_selected_peaks == d_num_peaks)
        finalize();
    else
        emit statusText(
                tr("Peak %1/%2 selected (x=%3, y=%4). Click next peak or press 'Space' to "
                   "auto-detect remaining peaks!")
                        .arg(QString::number(d_selected_peaks))
                        .arg(QString::number(d_num_peaks))
                        .arg(axisReadoutText(d_graph->plotWidget(), curve->xAxis(), xc))
                        .arg(axisReadoutText(d_graph->plotWidget(), curve->yAxis(), yc)));
}

void MultiPeakFitTool::finalize()
{
    QPointer<MultiPeakFitTool> self(this);
    QPointer<Graph> graphGuard(d_graph);
    QPointer<MultiPeakFit> fitGuard(d_fit);

    if (d_picker_tool) {
        delete d_picker_tool;
        d_picker_tool = NULL;
    }
    if (!self)
        return;
    if (graphGuard && graphGuard->plotWidget() && graphGuard->plotWidget()->canvas())
        graphGuard->plotWidget()->canvas()->releaseMouse();

    if (d_curve && (!graphGuard || graphGuard->curveIndex(d_curve) < 0))
        d_curve = nullptr;
    if (!d_curve && graphGuard) {
        QString selectedTitle = graphGuard->selectedCurveTitle();
        if (!selectedTitle.isEmpty())
            d_curve = graphGuard->curve(selectedTitle);
        if (!d_curve && graphGuard->curves() > 0)
            d_curve = graphGuard->curve(0);
    }

    if (graphGuard && d_curve && graphGuard->curveIndex(d_curve) >= 0 && fitGuard) {
        const QString curveTitle = graphGuard->curveName(graphGuard->curveIndex(d_curve));
        const bool dataOk = fitGuard->setDataFromCurve(curveTitle);
        if (!self)
            return;
        if (!fitGuard) {
            d_fit = NULL;
        } else if (dataOk && graphGuard) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            fitGuard->seedPeaksFromCenters(d_picked_centers);
            if (!self) {
                QApplication::restoreOverrideCursor();
                return;
            }
            if (fitGuard)
                fitGuard->fit();
            QApplication::restoreOverrideCursor();
            if (!self)
                return;
            if (fitGuard) {
                MultiPeakFit *fitToDelete = fitGuard.data();
                d_fit = NULL;
                delete fitToDelete;
            } else {
                d_fit = NULL;
            }
            if (!self)
                return;
        }
    }

    if (!self || !graphGuard)
        return;
    removePeakMarkers();
    if (graphGuard->plotWidget())
        graphGuard->plotWidget()->replot();

    graphGuard->setActiveTool(NULL);
}

/***************************************************************************
    File                 : MultiLayer_Layout.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Multi layer widget (layout, page setup, zoom, linked/inset layers, status pill)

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
#include <algorithm>
#include <functional>
#include <QVector>
#include <QWidgetList>
#include <QPrinter>
#include <QPrintDialog>
#include <QDateTime>
#include <QApplication>
#include <QMessageBox>
#include "SafeModalDialog.h"
#include <QBitmap>
#include <QImageWriter>
#include <QPainter>
#include <QPicture>
#include <QClipboard>
#include <QMouseEvent>
#include <QAbstractEventDispatcher>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>
#include <QVBoxLayout>
#include <limits>

#if QT_VERSION >= 0x040300
#include <QSvgGenerator>
#endif

#include <qwt_plot.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_widget.h>
#include <qwt_text_label.h>

#include "MultiLayer.h"
#include "ApplicationWindow.h"
#include "UxNavigation.h"
#ifdef Q_OS_WIN
#include "OleServer.h"
#include "EmfPaintDevice.h"
#endif
#include "Plot.h"
#include "IconLoader.h"
#include "Legend.h"
#include "ArrowMarker.h"
#include "ImageMarker.h"
#include "SelectionMoveResizer.h"
#include "LayerDialog.h"
#include "PlotCurve.h"
#include "FunctionCurve.h"
#include "ColorButton.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "Spectrogram.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "CanvasInlineTextEditor.h"
#include "ModernRibbonAndHud.h"
#include "ModernUiTheme.h"
#include "I18nJapanese.h"
#include <cmath>
#include "ExtraPlotTypes.h"
#include "OriginGadgets.h"

#include "QwtErrorPlotCurve.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "BoxCurve.h"
#include "QwtPieCurve.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "globals.h"

#include <qwt_symbol.h>
#include <QFile>
#include <QFrame>
#include <QRegularExpression>
#include <QToolButton>
#include <QMenu>
#include <QDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QUndoStack>
#include <QTimer>
#include <QSignalBlocker>
#include <QPointer>
#include <QSettings>
#include <QStatusBar>
#include <QFileInfo>
#include <QUndoCommand>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QTreeWidget>
#include <QHeaderView>
#include <QScrollBar>
#include <QScrollArea>
#include <QMdiArea>
#include <QSet>
#include <QSignalBlocker>
#include <QPainterPath>
#include <cmath>

#include <gsl/gsl_vector.h>

#include <iostream>
using namespace std;
#include "MultiLayer_Internal.h"
using namespace MultiLayerInternal;
namespace LayoutLint {
void pruneCrowdedLinkedHorizontalTicks(MultiLayer *ml);
}

namespace {
int computeOutsidePanelTopExtra(const QList<Graph *> &primaryGraphs, bool panelLabelsEnabled,
                                MultiLayer::PanelLabelPlacement placement, int panelLabelFontPt)
{
    if (!panelLabelsEnabled || placement != MultiLayer::PanelOutsideTopLeft
        || primaryGraphs.isEmpty()) {
        return 0;
    }
    double maxLabelPt = (panelLabelFontPt > 0) ? double(panelLabelFontPt) : 12.0;
    if (panelLabelFontPt <= 0) {
        for (Graph *gr : primaryGraphs) {
            if (!gr)
                continue;
            const QFont tf = gr->axisTitleFont(QwtPlot::yLeft);
            const double titlePt =
                    (tf.pointSizeF() > 0.0) ? tf.pointSizeF() : double(tf.pointSize());
            const double pt = (titlePt > 0.0)
                    ? qBound(9.0, titlePt >= 24.0 ? titlePt : titlePt + 1.0, 40.0)
                    : 12.0;
            maxLabelPt = qMax(maxLabelPt, pt);
        }
    }
    QFont lblFont(QStringLiteral("Arial"));
    lblFont.setPointSizeF(maxLabelPt);
    lblFont.setWeight(QFont::Normal);
    lblFont.setItalic(false);
    lblFont.setHintingPreference(QFont::PreferNoHinting);
    if (Plot *firstPlot = primaryGraphs.first() ? primaryGraphs.first()->plotWidget() : nullptr)
        lblFont = firstPlot->displayFont(lblFont);
    const QFontMetrics lfm(lblFont);
    return qMax(22, lfm.height() + 12);
}

int measureLinkedChildTopAboveCanvas(const QList<Graph *> &layers, const Graph *pg)
{
    int childTopAboveCanvas = 0;
    for (Graph *ch : layers) {
        if (!ch || ch == pg || ch->isHidden() || ch->linkedParentLayer() != pg)
            continue;
        Plot *cPlot = ch->plotWidget();
        if (!cPlot || !cPlot->plotLayout() || !cPlot->axisEnabled(QwtPlot::xTop))
            continue;
        QwtScaleWidget *cSw = cPlot->axisWidget(QwtPlot::xTop);
        if (!cSw || cSw->isHidden())
            continue;
        const bool hasTopLabels = cSw->scaleDraw()
                && cSw->scaleDraw()->hasComponent(QwtAbstractScaleDraw::Labels);
        const bool hasTopTitle = !ch->axisTitle(QwtPlot::xTop).trimmed().isEmpty();
        if (!hasTopLabels && !hasTopTitle)
            continue;
        cPlot->updateLayout();
        QResizeEvent re(cSw->size(), cSw->size());
        QCoreApplication::sendEvent(cSw, &re);
        const QRect cCanvas = cPlot->plotLayout()->canvasRect();
        if (cCanvas.isValid() && !cSw->geometry().isEmpty()) {
            childTopAboveCanvas =
                    qMax(childTopAboveCanvas, cCanvas.top() - cSw->geometry().top());
        }
    }
    return childTopAboveCanvas;
}

void syncLinkedTopTitleSpacingForLayer(MultiLayer *ml, Graph *pg, const QList<Graph *> &layers,
                                       bool preserveFrame, bool onlyIfColliding)
{
    if (!ml || !pg || pg->isHidden() || pg->linkedParentLayer() || ml->isInsetLayer(pg))
        return;
    Plot *pPlot = pg->plotWidget();
    if (!pPlot || !pPlot->plotLayout())
        return;
    const bool hasProp = pPlot->property("_toriLinkedTopTitleSpacing").isValid();
    if (!onlyIfColliding && !hasProp)
        return;

    const bool hasTitle = !pPlot->title().text().trimmed().isEmpty();
    const int childTopAboveCanvas =
            hasTitle ? measureLinkedChildTopAboveCanvas(layers, pg) : 0;
    if (!hasTitle || childTopAboveCanvas <= 0) {
        if (!onlyIfColliding && hasProp) {
            const QRect savedFrame = preserveFrame ? MultiLayer::layerFrameRect(pg) : QRect();
            if (pPlot->plotLayout()->spacing() != 5)
                pPlot->plotLayout()->setSpacing(5);
            pPlot->setProperty("_toriLinkedTopTitleSpacing", QVariant());
            if (preserveFrame && savedFrame.isValid())
                MultiLayer::setLayerFrameRect(pg, savedFrame);
            else
                pPlot->updateLayout();
        }
        return;
    }

    const int reqClear = qMax(8, qRound(8.0 * qMax(0.25, ml->pageZoom())));
    pPlot->updateLayout();
    const QRect pCanvas = pPlot->plotLayout()->canvasRect();
    const int curSpacing = pPlot->plotLayout()->spacing();
    const QwtTextLabel *tl = pPlot->titleLabel();
    const int pTitleBottom =
            (tl && !tl->isHidden()) ? (tl->y() + tl->height()) : pCanvas.top();
    const int pNonSpacingTop = qMax(0, (pCanvas.top() - pTitleBottom) - curSpacing);
    const int neededSpacing = qMax(5, childTopAboveCanvas - pNonSpacingTop + reqClear + 4);

    if (onlyIfColliding) {
        const int actualClear = (pCanvas.top() - childTopAboveCanvas) - pTitleBottom;
        if (curSpacing >= neededSpacing || actualClear >= reqClear
            || pCanvas.height() - (neededSpacing - curSpacing) < 40)
            return;
    }
    if (curSpacing != neededSpacing || !hasProp) {
        const QRect savedFrame = preserveFrame ? MultiLayer::layerFrameRect(pg) : QRect();
        pPlot->plotLayout()->setSpacing(neededSpacing);
        pPlot->setProperty("_toriLinkedTopTitleSpacing", true);
        if (preserveFrame && savedFrame.isValid())
            MultiLayer::setLayerFrameRect(pg, savedFrame);
        else
            pPlot->updateLayout();
    }
}
} // namespace

namespace MultiLayerInternal {

void syncMultiLayerPageHost(MultiLayer *ml, QWidget *mainWidget, QWidget *canvas,
                            MultiLayer::PageUnit pageUnit, bool pageViewMode,
                            const QSize &basePagePx, double pageZoom, const QColor &pageBgColor)
{
    const QColor pageFill = (pageBgColor.isValid() && pageBgColor.alpha() > 0)
            ? pageBgColor
            : QColor(Qt::white);
    if (canvas) {
        QPalette cpal = canvas->palette();
        cpal.setColor(QPalette::Window, pageFill);
        canvas->setPalette(cpal);
        canvas->setAutoFillBackground(true);
    }

    if (!mainWidget)
        return;

    QScrollArea *canvasScroll =
            mainWidget->findChild<QScrollArea *>(QStringLiteral("MultiLayerCanvasScroll"));
    QWidget *pageHost =
            mainWidget->findChild<QWidget *>(QStringLiteral("MultiLayerPageHost"));
    const bool freePixelMode =
            (pageUnit == MultiLayer::UnitPx && !pageViewMode && qAbs(pageZoom - 1.0) <= 1e-4);

    if (!canvasScroll || !pageHost) {
        QPalette wpal = mainWidget->palette();
        wpal.setColor(QPalette::Window,
                      freePixelMode ? pageFill : QColor(QStringLiteral("#EAEEF3")));
        mainWidget->setPalette(wpal);
        return;
    }

    if (freePixelMode) {
        canvasScroll->setWidgetResizable(true);
        canvasScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        canvasScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        QPalette hpal = pageHost->palette();
        hpal.setColor(QPalette::Window, pageFill);
        pageHost->setPalette(hpal);
        pageHost->setAutoFillBackground(true);

        if (QWidget *vp = canvasScroll->viewport()) {
            QPalette vpal = vp->palette();
            vpal.setColor(QPalette::Window, pageFill);
            vp->setPalette(vpal);
            vp->setAutoFillBackground(true);
        }
        QPalette wpal = mainWidget->palette();
        wpal.setColor(QPalette::Window, pageFill);
        mainWidget->setPalette(wpal);

        const bool wasFixed = pageHost->minimumSize() == pageHost->maximumSize();
        pageHost->setMinimumSize(0, 0);
        pageHost->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);

        if (QWidget *vp = canvasScroll->viewport()) {
            // A window that is not shown is not laid out: coming from a fixed (zoomed or
            // physical) page, the host would keep that size.
            if (wasFixed && !canvasScroll->isVisible() && basePagePx.width() >= 80
                && basePagePx.height() >= 80) {
                pageHost->resize(basePagePx);
            }
            if (canvasScroll->isVisible() && vp->width() >= 80 && vp->height() >= 80
                && pageHost->size() != vp->size()) {
                pageHost->resize(vp->size());
            }
        }
        if ((pageHost->width() < 80 || pageHost->height() < 80) && basePagePx.width() >= 80
            && basePagePx.height() >= 80) {
            pageHost->resize(basePagePx);
        }
        if (canvas && !pageHost->rect().isEmpty())
            canvas->setGeometry(ml ? ml->freeCanvasRect(pageHost->rect()) : pageHost->rect());
        pageHost->update();
    } else {
        const QSize effBase =
                (basePagePx.isValid() && basePagePx.width() >= 50 && basePagePx.height() >= 50)
                ? basePagePx
                : QSize(640, 640);
        const QSize targetCanvasSize(qMax(80, qRound(effBase.width() * pageZoom)),
                                     qMax(80, qRound(effBase.height() * pageZoom)));
        const int pad = 8;
        const QColor deskBg(QStringLiteral("#EAEEF3"));

        canvasScroll->setWidgetResizable(false);
        canvasScroll->setAlignment(Qt::AlignCenter);
        canvasScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        canvasScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        QPalette hpal = pageHost->palette();
        hpal.setColor(QPalette::Window, deskBg);
        pageHost->setPalette(hpal);
        pageHost->setAutoFillBackground(true);

        if (QWidget *vp = canvasScroll->viewport()) {
            QPalette vpal = vp->palette();
            vpal.setColor(QPalette::Window, deskBg);
            vp->setPalette(vpal);
            vp->setAutoFillBackground(true);
        }
        QPalette wpal = mainWidget->palette();
        wpal.setColor(QPalette::Window, deskBg);
        mainWidget->setPalette(wpal);

        pageHost->setFixedSize(targetCanvasSize.width() + 2 * pad,
                               targetCanvasSize.height() + 2 * pad);
        if (canvas)
            canvas->setGeometry(pad, pad, targetCanvasSize.width(), targetCanvasSize.height());
        pageHost->update();
    }

    if (canvas) {
        if (QWidget *ov = pageHost->findChild<QWidget *>(
                    QStringLiteral("MultiLayerPanelLabelOverlay"))) {
            ov->setGeometry(canvas->geometry());
        }
        if (QWidget *dz = pageHost->findChild<QWidget *>(
                    QStringLiteral("MultiLayerDropZoneOverlay"))) {
            dz->setGeometry(canvas->geometry());
        }
    }
}

void resizeMultiLayerSubWindowForCanvas(MultiLayer *ml, QWidget *mainW, QFrame *pillFrame, int cw,
                                        int ch, bool freePixelMode)
{
    if (!ml || ml->isMaximized() || ml->isMinimized())
        return;
    ApplicationWindow *app = findMultiLayerApp(ml);
    const bool isSplit = app && app->modernRibbonBar()
            && app->modernRibbonBar()->workspaceLayoutMode()
                    == ModernRibbonBar::LayoutSplitTableGraph;
    const bool isTabbed = (ml->mdiArea() && ml->mdiArea()->viewMode() == QMdiArea::TabbedView);
    const bool isOriginMode = (app && app->isOriginProUiStyle());
    if (isSplit || isTabbed)
        return;
    const int hostPad = freePixelMode ? (isOriginMode ? 24 : 0) : (isOriginMode ? 36 : 16);
    // The bar's own margins are 3 + 2 px. A page that follows its window takes every pixel of it,
    // so one too many would make the page a pixel higher each time.
    const int barMargins = freePixelMode ? 5 : 6;
    const int topBarH = (pillFrame && !pillFrame->isHidden())
            ? qMax(LayerButton::btnSize() + 4, pillFrame->sizeHint().height() + barMargins)
            : (LayerButton::btnSize() + 4);
    const int styleFrameW = ml->mdiArea()
            ? qMax(4, ml->style()->pixelMetric(QStyle::PM_MdiSubWindowFrameWidth, nullptr, ml))
            : 0;
    const int styleTitleH = ml->mdiArea()
            ? qMax(24, ml->style()->pixelMetric(QStyle::PM_TitleBarHeight, nullptr, ml))
            : 0;
    const int frameDW = (mainW && ml->width() > mainW->width() && mainW->width() >= 60)
            ? qBound(0, ml->width() - mainW->width(), 32)
            : (ml->mdiArea() ? qBound(8, 2 * styleFrameW + 4, 32) : 0);
    const int frameDH = (mainW && ml->height() > mainW->height() && mainW->height() >= 60)
            ? qBound(0, ml->height() - mainW->height(), 56)
            : (ml->mdiArea() ? qBound(28, styleTitleH + 2 * styleFrameW + 4, 56) : 0);
    int wantW = cw + hostPad + frameDW;
    int wantH = ch + hostPad + topBarH + frameDH;
    if (ml->mdiArea() && ml->mdiArea()->viewport() && ml->mdiArea()->viewport()->isVisible()
        && ml->mdiArea()->viewport()->width() >= 160
        && ml->mdiArea()->viewport()->height() >= 160) {
        const int vpW = ml->mdiArea()->viewport()->width();
        const int vpH = ml->mdiArea()->viewport()->height();
        wantW = qMin(wantW, isOriginMode ? qMax(260, vpW - 24) : vpW);
        wantH = qMin(wantH, isOriginMode ? qMax(220, vpH - 20) : vpH);
        const int nx = qMax(0, qMin(ml->x(), vpW - wantW));
        const int ny = qMax(0, qMin(ml->y(), vpH - wantH));
        if (nx != ml->x() || ny != ml->y())
            ml->move(nx, ny);
    }
    ml->resize(wantW, wantH);
    if (isOriginMode && wantW >= 120 && wantH >= 120)
        ml->setProperty("_tg_normal_geo", ml->geometry());
}

void clampGraphCalloutMarkersInCanvas(Graph *gr)
{
    if (!gr || gr->isPiePlot() || gr->isTernaryPlot())
        return;
    Plot *plot = gr->plotWidget();
    if (!plot || !plot->canvas())
        return;

    plot->updateAxes();
    plot->updateLayout();
    const QRect layoutCRect = plot->plotLayout()->canvasRect();
    const int cw = (plot->canvas()->width() > 20) ? plot->canvas()->width() : layoutCRect.width();
    const int ch = (plot->canvas()->height() > 20) ? plot->canvas()->height() : layoutCRect.height();
    if (cw < 40 || ch < 40)
        return;

    const QRect cRect(0, 0, cw, ch);
    const QRect baseSafe = cRect.adjusted(6, 6, -6, -6);
    if (baseSafe.width() < 20 || baseSafe.height() < 20)
        return;

    Legend *mainLeg = gr->legend();
    const QVector<int> txtKeys = gr->textMarkerKeys();
    bool changedAny = false;

    for (int key : txtKeys) {
        Legend *mrk = gr->textMarker(key);
        if (!mrk || !mrk->isVisible() || mrk == mainLeg || mrk->isCellLabel() || mrk->isAnchored()
            || ExtraPlotTypes::isPoleFigureSummary(gr, mrk))
            continue;
        const QString rawTxt = mrk->text();
        if (rawTxt.trimmed().isEmpty()
            || rawTxt.contains(QLatin1String("\\c{"))
            || rawTxt.contains(QLatin1String("\\p{"))
            || rawTxt.contains(QLatin1String("\\l("))) {
            continue;
        }

        QRect mr = mrk->rect();
        if (mr.isEmpty())
            continue;
        const double zoomScale = qMax(1.0, plot->displayFontScale());
        const int edgeTol = qRound(30.0 * zoomScale);
        const int intersectTol = qRound(12.0 * zoomScale);
        if (!cRect.adjusted(-edgeTol, -edgeTol, edgeTol, edgeTol).contains(mr.topLeft())
            && !mr.intersects(
                    cRect.adjusted(-intersectTol, -intersectTol, intersectTol, intersectTol))) {
            continue;
        }

        QFont fnt = mrk->font();
        double pt = (fnt.pointSizeF() > 0.0) ? fnt.pointSizeF() : double(qMax(8, fnt.pointSize()));
        const double minPt = (cw < 240) ? 6.5 : 8.0;
        const int maxAllowedW = qMax(30, qRound(0.88 * double(cRect.width())));
        const int maxAllowedH = qMax(24, qRound(0.85 * double(cRect.height())));
        int guard = 0;
        while ((mr.width() > maxAllowedW || mr.height() > maxAllowedH) && pt > minPt && guard < 24) {
            pt = qMax(minPt, pt - (pt > 14.0 ? 1.5 : 0.5));
            fnt.setPointSizeF(pt);
            fnt.setFamily(QStringLiteral("Arial"));
            fnt.setBold(false);
            fnt.setHintingPreference(QFont::PreferNoHinting);
            mrk->setFont(fnt);
            mr = mrk->rect();
            changedAny = true;
            ++guard;
        }

        const double zoomScaleFrame = qMax(1.0, plot->displayFontScale());
        const int desiredFramePad = qMax(
                qRound(12.0 * zoomScaleFrame),
                qRound((double(plot->majorTickLength()) + 5.0) * zoomScaleFrame));
        const int fallbackPad = qRound(6.0 * zoomScaleFrame);
        const int framePad = (mrk->frameStyle() != Legend::None
                              && mr.width() + 2 * desiredFramePad <= cRect.width()
                              && mr.height() + 2 * desiredFramePad <= cRect.height())
                ? desiredFramePad
                : fallbackPad;
        const QRect safeRect = cRect.adjusted(framePad, framePad, -framePad, -framePad);
        const int minX = safeRect.left();
        const int minY = safeRect.top();
        const int maxX = qMax(minX, safeRect.right() - mr.width());
        const int maxY = qMax(minY, safeRect.bottom() - mr.height());
        const int clampedX = qBound(minX, mr.left(), maxX);
        const int clampedY = qBound(minY, mr.top(), maxY);
        if (clampedX != mr.left() || clampedY != mr.top()) {
            const QwtScaleMap &xMap = plot->canvasMap(mrk->xAxis());
            const QwtScaleMap &yMap = plot->canvasMap(mrk->yAxis());
            mrk->setOriginCoord(xMap.invTransform(clampedX), yMap.invTransform(clampedY));
            changedAny = true;
        }
    }

    if (changedAny) {
        plot->updateLayout();
        plot->replot();
    }
}

} // namespace MultiLayerInternal

QSize MultiLayer::preferredSubWindowSizeForPage(const QSize &viewportSize) const
{
    const QSize effBase =
            (d_base_page_px.isValid() && d_base_page_px.width() >= 50
             && d_base_page_px.height() >= 50)
            ? d_base_page_px
            : QSize(520, 420);
    const int cw = qMax(80, qRound(effBase.width() * d_page_zoom));
    const int ch = qMax(80, qRound(effBase.height() * d_page_zoom));
    const bool freePixelMode =
            (d_page_unit == UnitPx && !d_page_view_mode && qAbs(d_page_zoom - 1.0) <= 1e-4);
    ApplicationWindow *app = findMultiLayerApp(const_cast<MultiLayer *>(this));
    const bool isOriginMode = (app && app->isOriginProUiStyle()) || d_origin_pro_style;
    const int hostPad = freePixelMode ? (isOriginMode ? 24 : 0) : (isOriginMode ? 36 : 16);
    const int topBarH = (d_layer_pill_frame && !d_layer_pill_frame->isHidden())
            ? qMax(LayerButton::btnSize() + 4, d_layer_pill_frame->sizeHint().height() + 6)
            : (LayerButton::btnSize() + 4);
    const int styleFrameW = mdiArea()
            ? qMax(4, style()->pixelMetric(QStyle::PM_MdiSubWindowFrameWidth, nullptr, this))
            : 4;
    const int styleTitleH = mdiArea()
            ? qMax(24, style()->pixelMetric(QStyle::PM_TitleBarHeight, nullptr, this))
            : 26;
    const QWidget *mainW = widget();
    const int frameDW = (mainW && width() > mainW->width() && mainW->width() >= 60)
            ? qBound(0, width() - mainW->width(), 32)
            : qBound(8, 2 * styleFrameW + 4, 32);
    const int frameDH = (mainW && height() > mainW->height() && mainW->height() >= 60)
            ? qBound(0, height() - mainW->height(), 56)
            : qBound(28, styleTitleH + 2 * styleFrameW + 4, 56);
    int wantW = cw + hostPad + frameDW;
    int wantH = ch + hostPad + topBarH + frameDH;
    if (viewportSize.isValid() && viewportSize.width() >= 240 && viewportSize.height() >= 200) {
        const int maxW = qMax(300, viewportSize.width() - 36);
        const int maxH = qMax(260, viewportSize.height() - 24);
        wantW = qBound(qMin(300, maxW), wantW, maxW);
        wantH = qBound(qMin(260, maxH), wantH, maxH);
    }
    return QSize(wantW, wantH);
}

QSize MultiLayer::arrangeLayers(bool userSize)
{
    static thread_local QSet<const MultiLayer *> s_activeArrange;
    if (s_activeArrange.contains(this))
        return QSize(l_canvas_width, l_canvas_height);
    struct ScopedArrangeGuard {
        QSet<const MultiLayer *> &activeSet;
        const MultiLayer *self;
        ScopedArrangeGuard(QSet<const MultiLayer *> &s, const MultiLayer *m) : activeSet(s), self(m)
        {
            activeSet.insert(self);
        }
        ~ScopedArrangeGuard() { activeSet.remove(self); }
    } arrangeGuard(s_activeArrange, this);

    if (isVisible() && widget() && widget()->layout())
        widget()->layout()->activate();
    if (!d_layout_at_100
        && (d_page_unit != UnitPx || d_page_view_mode || qAbs(d_page_zoom - 1.0) > 1e-4)) {
        syncMultiLayerPageHost(this, widget(), canvas, d_page_unit, d_page_view_mode,
                               d_base_page_px, d_page_zoom, d_page_bg_color);
    }
    QRect rect = canvas ? canvas->rect() : QRect();
    if (rect.width() < 100 || rect.height() < 100) {
        rect = QRect(0, 0, qMax(200, width() - 16),
                     qMax(200, height() - LayerButton::btnSize() - 36));
    }

    const int nGraphs = qMin(graphs, graphsList.size());
    QList<Graph *> primaryGraphs;
    primaryGraphs.reserve(nGraphs);
    for (int k = 0; k < nGraphs; ++k) {
        Graph *gr = (Graph *)graphsList.at(k);
        if (!gr)
            continue;
        if (gr->linkedParentLayer() || d_inset_specs.contains(gr))
            continue;
        primaryGraphs.append(gr);
    }
    if (primaryGraphs.isEmpty()) {
        syncChildOverlayAndInsetGeometries();
        return QSize(l_canvas_width, l_canvas_height);
    }

    const int nRows = qMax(1, rows);
    const int nCols = qMax(1, cols);
    const int gridCap = nRows * nCols;
    if (primaryGraphs.size() > gridCap)
        primaryGraphs = primaryGraphs.mid(0, gridCap);
    const int nPrimary = primaryGraphs.size();

    QVector<int> topHeights(nPrimary, 0);
    QVector<int> bottomHeights(nPrimary, 0);
    QVector<int> leftWidths(nPrimary, 0);
    QVector<int> rightWidths(nPrimary, 0);
    QVector<int> reqTopHeights(nPrimary, 0);
    QVector<int> reqBottomHeights(nPrimary, 0);
    QVector<int> reqLeftWidths(nPrimary, 0);
    QVector<int> reqRightWidths(nPrimary, 0);
    QVector<int> maxTopH(nRows, 0);
    QVector<int> maxBottomH(nRows, 0);
    QVector<int> maxLeftW(nCols, 0);
    QVector<int> maxRightW(nCols, 0);

    const int panelTopExtra = computeOutsidePanelTopExtra(
            primaryGraphs, d_panel_labels_enabled, d_panel_label_placement, d_panel_label_font_pt);

    int i;
    for (i = 0; i < nPrimary; i++) {
        Graph *gr = primaryGraphs.at(i);
        QwtPlot *plot = gr->plotWidget();
        plot->updateLayout();
        QwtPlotLayout *plotLayout = plot->plotLayout();
        QRect cRect = plotLayout->canvasRect();

        const int topHeight = qMax(0, cRect.top());
        const int bottomHeight = qMax(0, plot->height() - (cRect.top() + cRect.height()));
        const int leftWidth = qMax(0, cRect.left());
        const int rightWidth = qMax(0, plot->width() - (cRect.left() + cRect.width()));

        topHeights[i] = topHeight;
        bottomHeights[i] = bottomHeight;
        leftWidths[i] = leftWidth;
        rightWidths[i] = rightWidth;

        int effTop = topHeight;
        int effBottom = bottomHeight;
        int effLeft = leftWidth;
        int effRight = rightWidth;
        for (int k = 0; k < graphsList.count(); ++k) {
            Graph *ch = qobject_cast<Graph *>(graphsList.at(k));
            if (!ch || ch->linkedParentLayer() != gr || !ch->plotWidget())
                continue;
            Plot *chPlot = ch->plotWidget();
            chPlot->updateLayout();
            const QRect chRect = chPlot->plotLayout()->canvasRect();
            effTop = qMax(effTop, qMax(0, chRect.top()));
            effBottom = qMax(effBottom,
                             qMax(0, chPlot->height() - (chRect.top() + chRect.height())));
            effLeft = qMax(effLeft, qMax(0, chRect.left()));
            effRight = qMax(effRight,
                            qMax(0, chPlot->width() - (chRect.left() + chRect.width())));
        }
        reqTopHeights[i] = effTop + panelTopExtra;
        reqBottomHeights[i] = effBottom;
        reqLeftWidths[i] = effLeft;
        reqRightWidths[i] = effRight;

        int row = i / nCols;
        if (row >= nRows)
            row = nRows - 1;
        int col = i % nCols;

        if (reqTopHeights[i] > maxTopH[row])
            maxTopH[row] = reqTopHeights[i];
        if (effBottom > maxBottomH[row])
            maxBottomH[row] = effBottom;
        if (effLeft > maxLeftW[col])
            maxLeftW[col] = effLeft;
        if (effRight > maxRightW[col])
            maxRightW[col] = effRight;
    }

    int sumMarginH = 0;
    for (i = 0; i < nRows; i++)
        sumMarginH += maxTopH[i] + maxBottomH[i];

    int sumMarginW = 0;
    for (i = 0; i < nCols; i++)
        sumMarginW += maxLeftW[i] + maxRightW[i];

    d_arrange_overflow_px = QSize();
    bool gridOverflows = false;
    if (!userSize) {
        const double aspect = (d_keep_aspect_ratio && d_target_aspect_ratio > 0.0)
                ? d_target_aspect_ratio
                : ((l_canvas_width > 0 && l_canvas_height > 0)
                           ? (double)l_canvas_width / (double)l_canvas_height
                           : 1.0);
        int availW = (rect.width() - (nCols - 1) * colsSpace - right_margin - left_margin
                      - sumMarginW)
                / nCols;
        int availH = (rect.height() - (nRows - 1) * rowsSpace - top_margin - bottom_margin
                      - sumMarginH)
                / nRows;
        const int minCanvasFloor = d_allow_page_growth_for_layout ? 80 : 50;
        d_frame_clamped = false;
        if (d_frame_mm.isValid()) {
            // A fixed frame size (グラフ操作改善 2): the frame keeps its size whatever the page,
            // the window or the decorations do. A page that cannot hold it shows it smaller (same
            // shape) without changing the size kept.
            const double z = qMax(0.25, d_page_zoom);
            const double fw = d_frame_mm.width() * screenPxPerMm() * z;
            const double fh = d_frame_mm.height() * screenPxPerMm() * z;
            double scale = 1.0;
            if (fw > 0.0 && fh > 0.0)
                scale = qMin(1.0, qMin(double(qMax(1, availW)) / fw, double(qMax(1, availH)) / fh));
            d_frame_clamped = scale < 1.0 - 1e-6;
            l_canvas_width = qMax(50, qRound(fw * scale));
            l_canvas_height = qMax(50, qRound(fh * scale));
            gridOverflows = (availW < minCanvasFloor || availH < minCanvasFloor);
        } else if (d_keep_aspect_ratio) {
            int fitW = availW;
            int fitH = qRound(fitW / aspect);
            if (fitH > availH) {
                fitH = availH;
                fitW = qRound(fitH * aspect);
            }
            l_canvas_width = qMax(50, fitW);
            l_canvas_height = qMax(50, fitH);
            gridOverflows = (fitW < minCanvasFloor || fitH < minCanvasFloor);
        } else {
            l_canvas_width = qMax(50, availW);
            l_canvas_height = qMax(50, availH);
            gridOverflows = (availW < minCanvasFloor || availH < minCanvasFloor);
        }
        // ページを広げてよいのは利用者が配置をはっきり求めたときだけ（LayoutPageGrowthScope:
        // graph.arrange_layers、レイヤー配置ダイアログ、グラフの結合、graph.add_layer の再配置）。
        // ページ寸法の指定・プリセット・縦横比固定の尺度変更・
        // ウィンドウのリサイズから来た再配置では、従来どおり 50 px の下限だけで指定のページに収める。
        if (!d_allow_page_growth_for_layout)
            gridOverflows = false;
        if (gridOverflows) {
            // The axis margins of all the columns (rows) leave the plot areas less than the 50 px
            // floor, so the grid would run off the page (1 x 3 on a journal-size page). Give
            // each plot area at least the room of its own axis decorations instead and let
            // arrangeLayers(bool, bool) widen the page to hold the grid.
            int panelMarginW = 0;
            for (i = 0; i < nCols; i++)
                panelMarginW = qMax(panelMarginW, maxLeftW[i] + maxRightW[i]);
            int panelMarginH = 0;
            for (i = 0; i < nRows; i++)
                panelMarginH = qMax(panelMarginH, maxTopH[i] + maxBottomH[i]);
            const int minSide = qMax(100, qMax(panelMarginW, panelMarginH));
            if (d_keep_aspect_ratio) {
                int w = minSide;
                int h = qRound(w / aspect);
                if (h < minSide) {
                    h = minSide;
                    w = qRound(h * aspect);
                }
                l_canvas_width = qMax(l_canvas_width, w);
                l_canvas_height = qMax(l_canvas_height, h);
            } else {
                if (availW < minCanvasFloor)
                    l_canvas_width = minSide;
                if (availH < minCanvasFloor)
                    l_canvas_height = minSide;
            }
        }
    }

    QSize size = QSize(l_canvas_width, l_canvas_height);

    QVector<int> colX(nCols, 0);
    int accumW = 0;
    for (i = 0; i < nCols; i++) {
        colX[i] = accumW;
        accumW += maxLeftW[i] + l_canvas_width + maxRightW[i];
    }

    QVector<int> rowY(nRows, 0);
    int accumH = 0;
    for (i = 0; i < nRows; i++) {
        rowY[i] = accumH;
        accumH += maxTopH[i] + l_canvas_height + maxBottomH[i];
    }

    const int totalW = accumW + (nCols - 1) * colsSpace + left_margin + right_margin;
    const int totalH = accumH + (nRows - 1) * rowsSpace + top_margin + bottom_margin;
    if (gridOverflows && (totalW > rect.width() || totalH > rect.height()))
        d_arrange_overflow_px = QSize(totalW, totalH);
    const int offsetX = userSize ? 0 : qMax(0, (rect.width() - totalW) / 2);
    const int offsetY = userSize ? 0 : qMax(0, (rect.height() - totalH) / 2);

    for (i = 0; i < nPrimary; i++) {
        int row = i / nCols;
        if (row >= nRows)
            row = nRows - 1;

        int col = i % nCols;

        const int w = l_canvas_width + leftWidths[i] + rightWidths[i];
        const int h = l_canvas_height + topHeights[i] + bottomHeights[i];

        int x = left_margin + offsetX + col * colsSpace + colX[col];
        if (hor_align == HCenter)
            x += maxLeftW[col] - leftWidths[i];
        else if (hor_align == Right)
            x += (maxLeftW[col] - leftWidths[i]) + (maxRightW[col] - rightWidths[i]);
        else
            x += qMax(0, reqLeftWidths[i] - leftWidths[i]);

        int y = top_margin + offsetY + row * rowsSpace + rowY[row];
        if (vert_align == VCenter)
            y += maxTopH[row] - topHeights[i];
        else if (vert_align == Bottom)
            y += (maxTopH[row] - topHeights[i]) + (maxBottomH[row] - bottomHeights[i]);
        else
            y += qMax(0, reqTopHeights[i] - topHeights[i]);

        Graph *gr = primaryGraphs.at(i);
        bool autoscaleFonts = false;
        if (!userSize) {
            autoscaleFonts = gr->autoscaleFonts();
            gr->setAutoscaleFonts(false);
        }

        gr->setGeometry(QRect(x, y, w, h));
        gr->setProperty(kGivenPlaceProp, QVariant());
        gr->plotWidget()->resize(QSize(w, h));
        gr->plotWidget()->updateLayout();

        if (!userSize)
            gr->setAutoscaleFonts(autoscaleFonts);
    }

    syncChildOverlayAndInsetGeometries();
    return size;
}

void MultiLayer::findBestLayout(int &rows, int &cols)
{
    int NumGraph = 0;
    const int nGraphs = qMin(graphs, graphsList.size());
    for (int k = 0; k < nGraphs; ++k) {
        Graph *gr = (Graph *)graphsList.at(k);
        if (gr && !gr->linkedParentLayer() && !d_inset_specs.contains(gr))
            ++NumGraph;
    }
    if (NumGraph <= 0)
        NumGraph = qMax(1, graphs);
    if (NumGraph % 2 == 0) // NumGraph is an even number
    {
        if (NumGraph <= 2)
            cols = NumGraph / 2 + 1;
        else if (NumGraph > 2)
            cols = NumGraph / 2;

        if (NumGraph < 8)
            rows = NumGraph / 4 + 1;
        if (NumGraph >= 8)
            rows = NumGraph / 4;
    } else if (NumGraph % 2 != 0) // NumGraph is an odd number
    {
        int Num = NumGraph + 1;

        if (Num <= 2)
            cols = 1;
        else if (Num > 2)
            cols = Num / 2;

        if (Num < 8)
            rows = Num / 4 + 1;
        if (Num >= 8)
            rows = Num / 4;
    }
}

void MultiLayer::arrangeLayers(bool fit, bool userSize)
{
    if (!graphs)
        return;

    settleOpenedPage(); // lay out on the page, not on a window about to change
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool wasClamped = d_frame_clamped;

    if (d_layers_selector)
        clearLayerSelector();

    if (fit)
        findBestLayout(rows, cols);

    // (with userSize the layers get their size on the screen and the window follows them)
    QScopedPointer<LayoutAt100> at100(userSize ? nullptr : new LayoutAt100(this));

    // the canvas sizes of all layers become equal only after several
    // resize iterations, due to the way Qwt handles the plot layout
    const auto arrangeUntilStable = [this, userSize]() {
        int iterations = 0;
        QSize size = arrangeLayers(userSize);
        QSize canvas_size = QSize(1, 1);
        while ((canvas_size != size || iterations < 1) && iterations < 10) {
            iterations++;
            canvas_size = size;
            size = arrangeLayers(userSize);
        }
    };
    arrangeUntilStable();
    // An autoscaled axis keeps room for the symbols, so its range and labels depend on the size of
    // the frame: they are updated for the new one, which can change the room the frame has.
    for (int pass = 0; !userSize && pass < 3; ++pass) {
        bool changed = false;
        for (Graph *g : gridLayers()) {
            Plot *plot = g->plotWidget();
            const QSize frame = plot->plotLayout()->canvasRect().size();
            bool autoscaled = false;
            for (int a = 0; a < QwtPlot::axisCnt; ++a)
                autoscaled = autoscaled || plot->axisAutoScale(a);
            // so do the angles of category names
            const CanvasPaintPause noPainting(plot);
            if (autoscaled)
                plot->replot();
            else
                changed = g->fitCategoryLabels() || changed;
            changed = changed || plot->plotLayout()->canvasRect().size() != frame;
        }
        if (!changed)
            break;
        arrangeUntilStable();
    }

    // A grid that does not fit the page even at the minimum plot-area size widens (or
    // heightens) the page to hold it, then is laid out again on the larger page.
    if (!userSize && d_allow_page_growth_for_layout && d_arrange_overflow_px.isValid()
        && !d_growing_page_for_layout) {
        const QSize need = d_arrange_overflow_px;
        const QSize have = canvas ? canvas->size() : QSize();
        if (have.width() > 0 && have.height() > 0 && d_page_width_val > 0.0
            && d_page_height_val > 0.0) {
            const double fw = qMax(1.0, double(need.width() + 2) / double(have.width()));
            const double fh = qMax(1.0, double(need.height() + 2) / double(have.height()));
            // Keep the page within the 16,384 px export limit at its dpi.
            const double pxPerUnit = (d_page_unit == UnitInch)
                    ? double(d_page_dpi)
                    : ((d_page_unit == UnitMm)
                               ? double(d_page_dpi) / 25.4
                               : ((d_page_unit == UnitCm) ? double(d_page_dpi) / 2.54 : 1.0));
            const double maxVal = 16384.0 / qMax(1e-9, pxPerUnit);
            const double newW = qMin(maxVal, qMax(d_page_width_val, d_page_width_val * fw));
            const double newH = qMin(maxVal, qMax(d_page_height_val, d_page_height_val * fh));
            if (newW > d_page_width_val + 1e-9 || newH > d_page_height_val + 1e-9) {
                if (!d_layout_page_grown_from.isValid())
                    d_layout_page_grown_from = QSizeF(d_page_width_val, d_page_height_val);
                d_growing_page_for_layout = true;
                setPageSizePhysical(newW, newH, d_page_unit, d_page_dpi); // re-arranges
                d_growing_page_for_layout = false;
            }
        }
    }

    if (userSize) { // resize window
        bool ignoreResize = active_graph ? active_graph->ignoresResizeEvents() : false;
        for (int i = 0; i < (int)graphsList.count(); i++) {
            Graph *gr = (Graph *)graphsList.at(i);
            if (gr)
                gr->setIgnoreResizeEvents(true);
        }

        this->showNormal();
        QSize size = canvas->childrenRect().size();
        const bool freePx =
                (d_page_unit == UnitPx && !d_page_view_mode && qAbs(d_page_zoom - 1.0) <= 1e-4);
        resizeMultiLayerSubWindowForCanvas(this, widget(), d_layer_pill_frame,
                                           size.width() + right_margin,
                                           size.height() + bottom_margin, freePx);

        for (int i = 0; i < (int)graphsList.count(); i++) {
            Graph *gr = (Graph *)graphsList.at(i);
            if (gr)
                gr->setIgnoreResizeEvents(ignoreResize);
        }
    }

    alignLinkedLayers();
    for (Graph *g : gridLayers())
        g->setProperty(kArrangedGeomProp, g->geometry());
    d_changed_frames.clear();
    at100.reset();

    // The pill tells a frame drawn smaller than its size (監査 19); keep it current.
    if (d_frame_clamped || wasClamped)
        updateCanvasStatusPill();
    emit modifiedPlot();
    QApplication::restoreOverrideCursor();
}

QSizeF MultiLayer::takeLayoutPageGrowth()
{
    const QSizeF from = d_layout_page_grown_from;
    d_layout_page_grown_from = QSizeF();
    return from;
}

QString MultiLayer::layoutPageGrowthMessage(const QSizeF &from) const
{
    const QString unit = (d_page_unit == UnitMm)
            ? QStringLiteral("mm")
            : ((d_page_unit == UnitCm)
                       ? QStringLiteral("cm")
                       : ((d_page_unit == UnitInch) ? QStringLiteral("in") : QStringLiteral("px")));
    return tr("The panels did not fit the %1 x %2 %3 page, so the page was enlarged to %4 x %5 "
              "%3.")
            .arg(from.width(), 0, 'g', 6)
            .arg(from.height(), 0, 'g', 6)
            .arg(unit)
            .arg(d_page_width_val, 0, 'g', 6)
            .arg(d_page_height_val, 0, 'g', 6);
}

void MultiLayer::setCols(int c)
{
    if (cols != c)
        cols = c;
}

void MultiLayer::setRows(int r)
{
    if (rows != r)
        rows = r;
}

// Layout values come from project files and scripts; the layout arithmetic (sums of margins,
// gaps and canvas sizes in int) must not overflow on a damaged value such as -2147483648.
static int clampLayoutPx(int v, int lo = 0, int hi = 100000)
{
    return std::clamp(v, lo, hi);
}

void MultiLayer::setMargins(int lm, int rm, int tm, int bm)
{
    lm = clampLayoutPx(lm);
    rm = clampLayoutPx(rm);
    tm = clampLayoutPx(tm);
    bm = clampLayoutPx(bm);
    if (left_margin != lm)
        left_margin = lm;
    if (right_margin != rm)
        right_margin = rm;
    if (top_margin != tm)
        top_margin = tm;
    if (bottom_margin != bm)
        bottom_margin = bm;
}

void MultiLayer::setSpacing(int rgap, int cgap)
{
    rgap = clampLayoutPx(rgap);
    cgap = clampLayoutPx(cgap);
    if (rowsSpace != rgap)
        rowsSpace = rgap;
    if (colsSpace != cgap)
        colsSpace = cgap;
}

void MultiLayer::setLayerCanvasSize(int w, int h)
{
    w = clampLayoutPx(w);
    h = clampLayoutPx(h);
    if (l_canvas_width != w)
        l_canvas_width = w;
    if (l_canvas_height != h)
        l_canvas_height = h;
    if (w > 0 && h > 0)
        d_target_aspect_ratio = (double)w / (double)h;
}

namespace {
//! 0.1 mm steps: a frame taken back from screen pixels (1 px = 0.26 mm at 100 %, 0.17 mm at
//! 160 %) must give the same size again, not drift by a rounding step each time.
double roundFrameMm(double mm)
{
    return std::round(mm * 10.0) / 10.0;
}
} // namespace

QSizeF MultiLayer::measuredFrameSizeMm() const
{
    for (int k = 0; k < graphsList.count(); ++k) {
        Graph *gr = qobject_cast<Graph *>(graphsList.at(k));
        if (!gr || gr->linkedParentLayer() || d_inset_specs.contains(gr))
            continue;
        const QRect fr = layerFrameRect(gr);
        if (!fr.isValid())
            continue;
        const double z = qMax(0.25, d_page_zoom);
        return QSizeF(roundFrameMm(fr.width() / z / screenPxPerMm()),
                      roundFrameMm(fr.height() / z / screenPxPerMm()));
    }
    return QSizeF();
}

QSizeF MultiLayer::frameSizeMm() const
{
    return d_frame_mm.isValid() ? d_frame_mm : measuredFrameSizeMm();
}

QString MultiLayer::frameSizeClampText() const
{
    if (!d_frame_mm.isValid() || !d_frame_clamped)
        return QString();
    QSizeF drawn = measuredFrameSizeMm();
    if (!drawn.isValid() && l_canvas_width > 0 && l_canvas_height > 0) {
        const double z = qMax(0.25, d_page_zoom);
        drawn = QSizeF(roundFrameMm(l_canvas_width / z / screenPxPerMm()),
                       roundFrameMm(l_canvas_height / z / screenPxPerMm()));
    }
    if (!drawn.isValid())
        return QString();
    const QString times = QString(QChar(0x00D7));
    auto dims = [&times](const QSizeF &s) {
        return QString::number(s.width(), 'f', 1) + times + QString::number(s.height(), 'f', 1);
    };
    return tr("Frame set %1 mm, drawn %2 mm").arg(dims(d_frame_mm), dims(drawn));
}

void MultiLayer::recordFrameSizeFromCanvasPx(int w, int h)
{
    if (w < 10 || h < 10)
        return;
    const double z = qMax(0.25, d_page_zoom);
    d_frame_mm = QSizeF(roundFrameMm(w / z / screenPxPerMm()), roundFrameMm(h / z / screenPxPerMm()));
    // The size the zoom scales from is the new frame (setPageZoom() would otherwise scale the
    // previous 100 % canvas size).
    d_zoom_applied_lcanvas = QSize();
    d_zoom_base_lcanvas = QSizeF();
}

void MultiLayer::adoptCurrentFrameSize()
{
    if (d_frame_mm.isValid())
        return;
    const QSizeF mm = measuredFrameSizeMm();
    if (mm.width() >= 2.0 && mm.height() >= 2.0)
        d_frame_mm = mm;
}

void MultiLayer::setFrameSizeMm(const QSizeF &mm)
{
    if (!(mm.width() > 0.0) || !(mm.height() > 0.0))
        return;
    const LayoutAt100 at100(this, LayoutAt100::AllZooms);
    d_frame_mm = QSizeF(roundFrameMm(qBound(5.0, mm.width(), 1000.0)),
                        roundFrameMm(qBound(5.0, mm.height(), 1000.0)));
    // With the aspect ratio kept, a size that has that ratio up to the 0.1 mm rounding keeps the
    // exact ratio: taking it again from the rounded frame let it drift a little at every edit.
    const double newRatio = d_frame_mm.width() / d_frame_mm.height();
    if (!(d_keep_aspect_ratio && d_target_aspect_ratio > 0.0
          && std::fabs(newRatio / d_target_aspect_ratio - 1.0) < 0.01))
        d_target_aspect_ratio = newRatio;
    if (graphs > 0) {
        arrangeLayers(false, false);
        for (int i = 0; i < graphsList.count(); ++i) {
            Graph *gr = qobject_cast<Graph *>(graphsList.at(i));
            if (gr && !gr->linkedParentLayer() && !d_inset_specs.contains(gr))
                clampGraphCalloutMarkersInCanvas(gr);
        }
    }
    updateCanvasStatusPill();
    emit modifiedPlot();
}

void MultiLayer::fillPageWithFrames()
{
    if (graphs <= 0)
        return;
    const LayoutAt100 at100(this, LayoutAt100::AllZooms);
    d_frame_mm = QSizeF();
    fitLayersToPage();
    // 物理単位のページでは、広げた大きさをそのまま描画枠の大きさとして覚える。px のページは
    // 旧来どおりウィンドウに合わせて広がる（固定しない）。
    if (d_page_unit != UnitPx)
        adoptCurrentFrameSize();
    if (d_frame_mm.isValid())
        d_target_aspect_ratio = d_frame_mm.width() / d_frame_mm.height();
    updateCanvasStatusPill();
}

void MultiLayer::relayoutKeepingFrames(const QVector<Graph *> &layers)
{
    if (graphs <= 0)
        return;
    if (d_frame_mm.isValid()) {
        arrangeLayers(false, false);
        return;
    }
    // Not fixed: the frames stay exactly where they are (the layer rectangles take up the room
    // of the new decorations).
    LayerFrameKeeper keeper(layers);
    for (Graph *g : layers) {
        if (g && g->plotWidget())
            g->plotWidget()->updateLayout();
    }
    keeper.restore();
    syncChildOverlayAndInsetGeometries();
}

double MultiLayer::nextPageZoomStep(double current, bool up)
{
    // Steps through 100 %, so Ctrl+wheel can always come back to 100 % (the old 1.1x steps
    // never did: 1.1^k skips 1.0 after a 160 % auto zoom).
    static const double kSteps[] = { 0.25, 0.33, 0.5, 0.67, 0.75, 0.9, 1.0,  1.1,
                                     1.25, 1.5,  1.75, 2.0, 2.5,  3.0, 3.5, 4.0 };
    const int n = int(sizeof(kSteps) / sizeof(kSteps[0]));
    if (up) {
        for (int i = 0; i < n; ++i) {
            if (kSteps[i] > current + 1e-3)
                return kSteps[i];
        }
        return kSteps[n - 1];
    }
    for (int i = n - 1; i >= 0; --i) {
        if (kSteps[i] < current - 1e-3)
            return kSteps[i];
    }
    return kSteps[0];
}

QRect MultiLayer::layerFrameRect(Graph *g)
{
    if (!g || !g->plotWidget() || !g->plotWidget()->plotLayout())
        return QRect();
    Plot *p = g->plotWidget();
    p->updateLayout();
    const QRect cr = p->plotLayout()->canvasRect();
    if (cr.width() <= 0 || cr.height() <= 0)
        return QRect();
    return cr.translated(g->pos() + p->pos());
}

void MultiLayer::setLayerFrameRect(Graph *g, const QRect &frame)
{
    if (!g || !g->plotWidget() || !g->plotWidget()->plotLayout() || frame.width() <= 0
        || frame.height() <= 0)
        return;
    Plot *p = g->plotWidget();
    // A frame size must not rescale the fonts (Graph::resizeEvent would with autoscaleFonts).
    const bool savedAutoFonts = g->autoscaleFonts();
    g->setAutoscaleFonts(false);
    // The decorations depend a little on the frame size (tick labels come and go), so the
    // layer rectangle is corrected until the frame itself has the size asked for.
    for (int iter = 0; iter < 6; ++iter) {
        p->updateLayout();
        const QRect cr = p->plotLayout()->canvasRect();
        if (cr.width() <= 0 || cr.height() <= 0)
            break;
        const int left = p->x() + cr.left();
        const int top = p->y() + cr.top();
        const int right = g->width() - (left + cr.width());
        const int bottom = g->height() - (top + cr.height());
        const QRect geo(frame.x() - left, frame.y() - top, qMax(40, frame.width() + left + right),
                        qMax(40, frame.height() + top + bottom));
        if (geo == g->geometry())
            break;
        g->setGeometry(geo);
        p->resize(geo.size() - QSize(p->x(), p->y()));
    }
    p->updateLayout();
    g->setAutoscaleFonts(savedAutoFonts);
    g->refreshMarkerPixelCaches();
}

LayerFrameKeeper::LayerFrameKeeper(const QVector<Graph *> &layers)
{
    for (Graph *g : layers)
        take(g);
}

LayerFrameKeeper::LayerFrameKeeper(Graph *layer)
{
    take(layer);
}

void LayerFrameKeeper::take(Graph *layer)
{
    // A linked (twin-axis) layer follows its parent's frame on its own.
    if (!layer || layer->linkedParentLayer())
        return;
    for (const auto &f : d_frames) {
        if (f.first.data() == layer)
            return;
    }
    const QRect frame = MultiLayer::layerFrameRect(layer);
    if (frame.isValid()) {
        d_frames.append(qMakePair(QPointer<Graph>(layer), frame));
        if (const MultiLayer *ml = layer->multiLayerParent()) {
            for (const QPointer<Graph> &g : ml->d_changed_frames)
                d_waiting.append(g);
        }
    }
}

void LayerFrameKeeper::restore() const
{
    for (const auto &f : d_frames) {
        Graph *g = f.first.data();
        if (!g)
            continue;
        if (MultiLayer::layerFrameRect(g) == f.second) {
            settled(g);
            continue;
        }
        const bool arranged = g->property(kArrangedGeomProp).toRect() == g->geometry();
        MultiLayer *ml = g->multiLayerParent();
        const MultiLayer::GivenPlace given = ml ? ml->givenPlace(g) : MultiLayer::GivenPlace();
        const QRect before = g->geometry();
        MultiLayer::setLayerFrameRect(g, f.second);
        if (arranged)
            g->setProperty(kArrangedGeomProp, g->geometry());
        if (given.noted) {
            // The layer got other margins for the same frame: so does its given place.
            const QRect now = g->geometry();
            ml->setGivenPlace(g,
                              given.geometry.adjusted(now.left() - before.left(),
                                                      now.top() - before.top(),
                                                      now.right() - before.right(),
                                                      now.bottom() - before.bottom()),
                              given.frame);
        }
        g->syncChildLinkedLayers();
        g->replot();
        if (MultiLayer::layerFrameRect(g) == f.second)
            settled(g);
    }
}

void LayerFrameKeeper::settled(Graph *layer) const
{
    // The frame is as it was: MultiLayer::settleFrames() has nothing to do for this change.
    MultiLayer *ml = layer->multiLayerParent();
    if (!ml)
        return;
    auto &changed = ml->d_changed_frames;
    for (int i = changed.size() - 1; i >= 0; --i) {
        Graph *g = changed.at(i);
        if (g && !d_waiting.contains(changed.at(i)) && (g == layer || g->linkedParentLayer() == layer))
            changed.removeAt(i);
    }
}

namespace {
bool hasLockedShape(const QSize &frame, double ratio)
{
    // both sides are rounded to pixels
    return frame.width() > 0 && frame.height() > 0
            && std::fabs(frame.width() - frame.height() * ratio) <= 0.5 + 0.5 * qMax(1.0, ratio);
}

void putLayer(Graph *g, const QRect &geometry)
{
    if (g->geometry() == geometry)
        return;
    const bool autoFonts = g->autoscaleFonts();
    g->setAutoscaleFonts(false);
    g->setGeometry(geometry);
    g->plotWidget()->resize(geometry.size());
    g->plotWidget()->updateLayout();
    g->setAutoscaleFonts(autoFonts);
}

QVector<double> scaleBounds(const Graph *g)
{
    QVector<double> bounds;
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        const QwtScaleDiv *div = g->plotWidget()->axisScaleDiv(a);
        bounds << div->lowerBound() << div->upperBound()
               << div->ticks(QwtScaleDiv::MajorTick).size();
    }
    return bounds;
}
} // namespace

QList<Graph *> MultiLayer::gridLayers() const
{
    QList<Graph *> grid;
    for (Graph *g : layersList()) {
        if (g && g->plotWidget() && !g->linkedParentLayer() && !d_inset_specs.contains(g)
            && grid.size() < qMax(1, rows) * qMax(1, cols))
            grid << g;
    }
    return grid;
}

bool MultiLayer::gridLayersArranged() const
{
    for (Graph *g : gridLayers()) {
        if (g->property(kArrangedGeomProp).toRect() != g->geometry())
            return false;
    }
    return true;
}

MultiLayer::GivenPlace MultiLayer::givenPlace(Graph *g, const QRect &frame) const
{
    const QRect now = g->geometry();
    const QVariantList noted = g->property(kGivenPlaceProp).toList();
    const QRect fitted = noted.value(2).toRect();
    if (noted.size() == 3 && fitted.size() == now.size()) {
        const auto onPage = [this](const QRectF &r) {
            return QRect(qRound(r.x() * d_page_zoom), qRound(r.y() * d_page_zoom),
                         qRound(r.width() * d_page_zoom), qRound(r.height() * d_page_zoom));
        };
        // A layer that was only moved keeps its size, if there is room for it.
        const QPoint moved = now.topLeft() - fitted.topLeft();
        const QRect geometry = onPage(noted.at(0).toRectF()).translated(moved);
        if (moved.isNull() || canvas->rect().contains(geometry))
            return { geometry, onPage(noted.at(1).toRectF()).translated(moved), true };
    }
    return { now, frame, false };
}

void MultiLayer::setGivenPlace(Graph *g, const QRect &geometry, const QRect &frame)
{
    const auto at100 = [this, g](const QRect &r, const char *applied, const char *base) {
        // the exact rectangle, if the zoom gave the layer this one: a pixel at 25 % is 4 at 100 %
        if (qAbs(d_page_zoom - 1.0) > 1e-4 && g->property(applied).toRect() == r) {
            const QRectF exact = g->property(base).toRectF();
            if (exact.isValid())
                return exact;
        }
        return QRectF(r.x() / d_page_zoom, r.y() / d_page_zoom, r.width() / d_page_zoom,
                      r.height() / d_page_zoom);
    };
    g->setProperty(kGivenPlaceProp,
                   QVariantList{ at100(geometry, kZoomAppliedGeomProp, kZoomBaseGeomProp),
                                 at100(frame, kZoomAppliedFrameProp, kZoomBaseFrameProp),
                                 g->geometry() });
}

bool MultiLayer::keepsFrame(Graph *g, const QSize &frame) const
{
    return (d_frame_mm.isValid()
            || (d_keep_aspect_ratio && hasLockedShape(frame, d_target_aspect_ratio)
                // a pie has no frame to keep: the legend beside it takes the width only
                && !(g->isPiePlot() && g->plotWidget()->property("_outsideRightMargin").toInt() > 0)))
            && gridLayers().contains(g);
}

bool MultiLayer::lostFrame(Graph *g, const QSize &frame) const
{
    const QSize now = layerFrameRect(g).size();
    return keepsFrame(g, frame)
            && (d_frame_mm.isValid() ? now != frame : !hasLockedShape(now, d_target_aspect_ratio));
}

void MultiLayer::noteFrameChange(Graph *g, const QRect &before)
{
    if (d_is_restoring_snapshot || d_settling_frames || !before.isValid() || !g->plotWidget())
        return;
    const QList<Graph *> layers = layersList();
    const bool overlay = g->linkedParentLayer()
            || std::any_of(layers.cbegin(), layers.cend(),
                           [g](Graph *l) { return l && l->linkedParentLayer() == g; });
    if (!overlay
        && (before.size() == g->plotWidget()->plotLayout()->canvasRect().size()
            || !keepsFrame(g, before.size())))
        return;
    if (!g->linkedParentLayer() && !givenPlace(g).noted)
        setGivenPlace(g, g->geometry(), before);
    if (!d_changed_frames.contains(g))
        d_changed_frames.append(g);
    scheduleSettleFrames(0);
}

void MultiLayer::trimLayer(Graph *g, const QRect &geometry)
{
    const QRect frame = layerFrameRect(g);
    const bool arranged = g->property(kArrangedGeomProp).toRect() == g->geometry();
    MultiLayer *ml = g->multiLayerParent();
    const GivenPlace given = ml ? ml->givenPlace(g, frame) : GivenPlace();
    g->setGeometry(geometry);
    g->plotWidget()->resize(geometry.size());
    g->plotWidget()->updateLayout();
    if (arranged)
        g->setProperty(kArrangedGeomProp, g->geometry());
    if (ml) {
        ml->setGivenPlace(g, given.geometry, given.frame);
        ml->noteFrameChange(g, frame);
    }
}

void MultiLayer::scheduleSettleFrames(int delayMs)
{
    if (d_settle_scheduled)
        return;
    d_settle_scheduled = true;
    QTimer::singleShot(delayMs, this, [this]() {
        d_settle_scheduled = false;
        if (d_changed_frames.isEmpty())
            return;
        if (QApplication::mouseButtons() != Qt::NoButton)
            scheduleSettleFrames(50); // an axis being dragged
        else
            settleFrames(false);
    });
}

void MultiLayer::settleFrames(bool updateLayouts)
{
    if (d_settling_frames || d_is_restoring_snapshot
        || (d_hold_opened_page && canvas->size() != d_base_page_px)
        || (!updateLayouts && d_changed_frames.isEmpty()))
        return;
    const QList<Graph *> grid = gridLayers();
    for (Graph *g : layersList()) {
        if (g && g->plotWidget() && (grid.contains(g) || g->linkedParentLayer()))
            g->plotWidget()->updateLayout();
    }
    const auto changed = d_changed_frames;
    d_changed_frames.clear();

    const bool arrangedPage = gridLayersArranged();
    bool arrange = false;
    QList<Graph *> toFit;
    for (Graph *g : changed) {
        if (!g || !g->plotWidget())
            continue;
        const QRect frame = layerFrameRect(g);
        for (int depth = 0; g->linkedParentLayer() && depth < 8; ++depth)
            g = g->linkedParentLayer();
        const GivenPlace given = givenPlace(g, layerFrameRect(g));
        if (layerFrameRect(g) == frame && g->geometry() == given.geometry
            && !lostFrame(g, given.frame.size()))
            continue;
        if (arrangedPage && keepsFrame(g, given.frame.size()))
            arrange = true;
        else if (!toFit.contains(g))
            toFit << g;
    }
    d_settling_frames = true;
    const auto rectangles = [this]() {
        QVector<QRect> r;
        for (Graph *g : layersList())
            r << (g ? g->geometry() : QRect());
        return r;
    };
    const QVector<QRect> before = rectangles();
    {
        QScopedPointer<LayoutAt100> at100(arrange || !toFit.isEmpty() ? new LayoutAt100(this)
                                                                      : nullptr);
        if (arrange)
            fitArrangedLayers();
        for (Graph *g : toFit)
            fitLayer(g);
        alignLinkedLayers();
        if (!toFit.isEmpty())
            syncChildOverlayAndInsetGeometries();
    }
    if (rectangles() != before)
        emit modifiedPlot();
    d_changed_frames.clear();
    d_settling_frames = false;
}

void MultiLayer::fitLayer(Graph *g)
{
    const GivenPlace given = givenPlace(g, layerFrameRect(g));
    const bool keep = keepsFrame(g, given.frame.size());
    const bool arranged = g->property(kArrangedGeomProp).toRect() == g->geometry();
    const QRect page = canvas->rect();
    const auto give = [g](const QRect &wanted) {
        setLayerFrameRect(g, wanted);
        g->replot(); // an autoscaled axis gets the labels for this size
        if (layerFrameRect(g) != wanted)
            setLayerFrameRect(g, wanted);
    };
    const QVector<double> scales = scaleBounds(g);
    if (keep) {
        give(given.frame);
        syncChildOverlayAndInsetGeometries();
    }
    if (!keep || (page.contains(given.geometry) && !page.contains(g->geometry()))
        || layerFrameRect(g).size() != given.frame.size()) {
        putLayer(g, given.geometry);
        g->replot();
        syncChildOverlayAndInsetGeometries();
        if (keep) {
            // no room for the frame as it was: the largest one of its shape in the layer
            const QRect frame = layerFrameRect(g);
            QRect fit(QPoint(), given.frame.size().scaled(frame.size(), Qt::KeepAspectRatio));
            fit.moveCenter(frame.center());
            give(fit);
        }
    }
    updateLinkedLayers(g, scales);
    setGivenPlace(g, given.geometry, given.frame);
    if (arranged)
        g->setProperty(kArrangedGeomProp, g->geometry());
}

void MultiLayer::fitArrangedLayers()
{
    const QList<Graph *> grid = gridLayers();
    if (grid.isEmpty())
        return;
    QVector<GivenPlace> given;
    for (Graph *g : grid)
        given << givenPlace(g, layerFrameRect(g));
    for (int i = 0; i < grid.size(); ++i) {
        const QVector<double> scales = scaleBounds(grid.at(i));
        putLayer(grid.at(i), given.at(i).geometry);
        grid.at(i)->replot(); // an autoscaled axis gets the labels for this size
        updateLinkedLayers(grid.at(i), scales);
    }
    bool lost = false;
    for (int i = 0; i < grid.size(); ++i)
        lost = lost || lostFrame(grid.at(i), given.at(i).frame.size());
    if (lost) {
        arrangeLayers(false, false);
        LayoutLint::pruneCrowdedLinkedHorizontalTicks(this);
    } else {
        const QSize frame = layerFrameRect(grid.first()).size();
        l_canvas_width = frame.width();
        l_canvas_height = frame.height();
        d_frame_clamped = d_frame_mm.isValid()
                && frame.width() < int(d_frame_mm.width() * screenPxPerMm() * d_page_zoom);
        for (Graph *g : grid)
            g->setProperty(kArrangedGeomProp, g->geometry());
        syncChildOverlayAndInsetGeometries();
        updateCanvasStatusPill();
    }
    for (int i = 0; i < grid.size(); ++i)
        setGivenPlace(grid.at(i), given.at(i).geometry, given.at(i).frame);
}

void MultiLayer::updateLinkedLayers(Graph *g, const QVector<double> &scales)
{
    if (scaleBounds(g) != scales) {
        g->syncChildLinkedLayers();
        LayoutLint::pruneCrowdedLinkedHorizontalTicks(this); // of the new scale, as for an export
        return;
    }
    syncChildOverlayAndInsetGeometries();
    for (Graph *l : layersList()) {
        if (l && l->plotWidget() && l->linkedParentLayer() == g)
            l->replot(); // its own autoscaled axis gets the labels for this size
    }
    syncChildOverlayAndInsetGeometries();
}

void MultiLayer::alignLinkedLayers()
{
    for (int pass = 0; pass < 3; ++pass) {
        bool aligned = true;
        for (Graph *g : layersList()) {
            Graph *parent = g && g->plotWidget() ? g->linkedParentLayer() : nullptr;
            if (parent && parent->plotWidget() && layerFrameRect(g) != layerFrameRect(parent))
                aligned = false;
        }
        if (aligned)
            break;
        syncChildOverlayAndInsetGeometries();
    }
}

QVector<MultiLayer::LayerPlace> MultiLayer::layerPlaces()
{
    QVector<LayerPlace> places;
    for (Graph *g : layersList()) {
        if (g && g->plotWidget())
            places.append({ g, g->geometry(), layerFrameRect(g),
                            g->property(kArrangedGeomProp).toRect(),
                            g->property(kGivenPlaceProp) });
    }
    return places;
}

void MultiLayer::restoreLayerPlaces(const QVector<LayerPlace> &places)
{
    const bool wasSettling = d_settling_frames;
    d_settling_frames = true;
    for (const LayerPlace &p : places) {
        Graph *g = p.graph.data();
        if (!g || !g->plotWidget() || (g->geometry() == p.geometry && layerFrameRect(g) == p.frame))
            continue;
        g->setGeometry(p.geometry);
        g->plotWidget()->resize(p.geometry.size());
        g->plotWidget()->updateLayout();
        g->replot(); // autoscaled axes get their labels for this size
        if (layerFrameRect(g) != p.frame)
            setLayerFrameRect(g, p.frame);
    }
    for (const LayerPlace &p : places) {
        if (p.graph) {
            p.graph->setProperty(kArrangedGeomProp, p.arranged);
            p.graph->setProperty(kGivenPlaceProp, p.given);
        }
    }
    d_changed_frames.clear();
    d_settling_frames = wasSettling;
}

QString MultiLayer::layerFramesTag()
{
    QStringList frames, places;
    bool fitted = false;
    for (Graph *g : layersList()) {
        const Plot *p = g->plotWidget();
        const bool own = p && !g->linkedParentLayer() && !d_inset_specs.contains(g)
                && p->size() == g->size(); // else a hidden layer that waits for its resize event
        const QRect f = own ? layerFrameRect(g) : QRect();
        frames << QStringLiteral("%1,%2,%3,%4,%5").arg(f.x()).arg(f.y()).arg(f.width()).arg(f.height())
                          .arg(g->property(kArrangedGeomProp).toRect() == g->geometry() ? 1 : 0);
        const GivenPlace given = own ? givenPlace(g) : GivenPlace();
        if (given.noted && given.geometry != g->geometry()) {
            const QRect &r = given.geometry, &gf = given.frame;
            places << QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                              .arg(gf.x()).arg(gf.y()).arg(gf.width()).arg(gf.height());
            fitted = true;
        } else {
            places << QString();
        }
    }
    return QStringLiteral("<ToriLayerFrames frames=\"%1\"%2/>\n")
            .arg(frames.join(QLatin1Char(';')),
                 fitted ? QStringLiteral(" given=\"%1\"").arg(places.join(QLatin1Char(';'))) : QString());
}

void MultiLayer::restoreSavedFrames()
{
    const auto saved = d_saved_frames;
    d_saved_frames.clear();
    d_changed_frames.clear();
    for (QWidget *w : graphsList)
        w->setProperty(kGivenPlaceProp, QVariant());
    if (saved.isEmpty() || saved.size() != graphsList.size())
        return;
    // The layers are where they belong on a page of the saved size: no new layout for it.
    lastSize = QSize(qMax(80, qRound(d_base_page_px.width() * d_page_zoom)),
                     qMax(80, qRound(d_base_page_px.height() * d_page_zoom)));
    const QRect page(QPoint(0, 0), lastSize);
    QVector<QPointer<Graph>> noRoom;
    for (int i = 0; i < saved.size(); ++i) {
        Graph *g = qobject_cast<Graph *>(graphsList.at(i));
        const QRect frame = saved.at(i).frame;
        if (!g || !frame.isValid())
            continue;
        const QRect room = g->geometry();
        // An autoscaled range keeps room for the symbols at the present range and frame size, so
        // it is computed from the saved ones: 0..9 came back as 0..10 from the unfinished layout.
        Plot *plot = g->plotWidget();
        const QVector<QwtScaleDiv> autoDivs = g->savedAutoDivs();
        g->setSavedAutoDivs({});
        QVector<int> autoAxes;
        for (int a = 0; a < autoDivs.size(); ++a) {
            if (autoDivs[a].isValid() && plot->axisAutoScale(a)) {
                plot->setAxisScaleDiv(a, autoDivs[a]);
                autoAxes << a;
            }
        }
        setLayerFrameRect(g, frame);
        for (int a : autoAxes)
            plot->setAxisAutoScale(a);
        g->replot(); // autoscaled axes get their final labels
        if (layerFrameRect(g) != frame)
            setLayerFrameRect(g, frame);
        QRect givenGeometry = saved.at(i).givenGeometry, givenFrame = saved.at(i).givenFrame;
        if (page.contains(room) && !page.contains(g->geometry())) {
            // The labels need more room than then (Undo after an edit of the table, another font).
            noRoom << g;
            g->setGeometry(room);
            g->plotWidget()->resize(room.size());
            g->plotWidget()->updateLayout();
            if (!givenGeometry.isValid()) {
                givenGeometry = room;
                givenFrame = frame;
            }
        }
        if (givenGeometry.isValid())
            setGivenPlace(g, givenGeometry, givenFrame);
        if (saved.at(i).arranged)
            g->setProperty(kArrangedGeomProp, g->geometry());
    }
    d_changed_frames.clear();
    if (!noRoom.isEmpty() && gridLayersArranged())
        fitArrangedLayers();
    else
        d_changed_frames = noRoom; // fitted by settleFrames(), when the linked layers are there
}

void MultiLayer::setKeepAspectRatio(bool keep)
{
    if (d_keep_aspect_ratio == keep)
        return;
    d_keep_aspect_ratio = keep;
    // A fixed frame keeps its size and shape; locking takes the ratio from it.
    if (d_keep_aspect_ratio && d_frame_mm.isValid())
        d_target_aspect_ratio = d_frame_mm.width() / d_frame_mm.height();
    if (d_keep_aspect_ratio && d_target_aspect_ratio <= 0.05) {
        if (l_canvas_width > 0 && l_canvas_height > 0)
            d_target_aspect_ratio = (double)l_canvas_width / (double)l_canvas_height;
        else
            d_target_aspect_ratio = 1.0;
    }
    if (graphs > 0)
        arrangeLayers(false, false);
    updateCanvasStatusPill();
    if (ApplicationWindow *app = findMultiLayerApp(this)) {
        if (ModernRibbonBar *rb = app->modernRibbonBar())
            rb->syncCheckableStates();
        if (GraphInspectorDock *dock = app->graphInspectorDock()) {
            if (dock->targetMultiLayer() == this)
                dock->setTargetMultiLayer(this, true);
        }
    }
    emit modifiedPlot();
}

void MultiLayer::setTargetAspectRatio(double ratio)
{
    if (ratio <= 0.05 || ratio > 20.0)
        return;
    const LayoutAt100 at100(this);
    d_target_aspect_ratio = ratio;
    if (l_canvas_height <= 0)
        l_canvas_height = 360;
    l_canvas_width = qMax(50, qRound(l_canvas_height * d_target_aspect_ratio));
    if (d_frame_mm.isValid()) {
        // A new shape for a fixed frame keeps its width and changes its height (60 x 60 mm ->
        // 60 x 45 mm at 4:3): the width is what a journal column fixes. A height the page
        // cannot hold is shrunk below (same shape).
        const double w = d_frame_mm.width();
        d_frame_mm = QSizeF(w, roundFrameMm(qBound(5.0, w / ratio, 1000.0)));
    }
    if (graphs > 0) {
        const bool prevKeep = d_keep_aspect_ratio;
        d_keep_aspect_ratio = true;
        arrangeLayers(false, false);
        d_keep_aspect_ratio = prevKeep;
        // Asked for explicitly: what the page could hold becomes the size.
        if (d_frame_mm.isValid() && d_frame_clamped) {
            d_frame_mm = QSizeF();
            adoptCurrentFrameSize();
            // The drawn size is now the set size: no "set A, drawn B" note in the status pill.
            if (d_frame_mm.isValid())
                d_frame_clamped = false;
        }
        for (int i = 0; i < graphsList.count(); ++i) {
            Graph *gr = qobject_cast<Graph *>(graphsList.at(i));
            if (gr && !gr->linkedParentLayer() && !d_inset_specs.contains(gr))
                clampGraphCalloutMarkersInCanvas(gr);
        }
    }
    updateCanvasStatusPill();
    if (ApplicationWindow *app = findMultiLayerApp(this)) {
        if (ModernRibbonBar *rb = app->modernRibbonBar())
            rb->syncCheckableStates();
        if (GraphInspectorDock *dock = app->graphInspectorDock()) {
            if (dock->targetMultiLayer() == this)
                dock->setTargetMultiLayer(this, true);
        }
    }
    emit modifiedPlot();
}

void MultiLayer::applyAspectRatioPreset(double ratio, bool keepLocked)
{
    if (ratio <= 0.05 || ratio > 20.0)
        return;
    d_keep_aspect_ratio = keepLocked;
    setTargetAspectRatio(ratio);
}

void MultiLayer::syncAspectRatioAfterManualResize(double newRatio, int canvasW, int canvasH,
                                                  bool unlockAspect)
{
    const bool wasLocked = d_keep_aspect_ratio;
    if (unlockAspect)
        d_keep_aspect_ratio = false;
    if (unlockAspect && wasLocked && !d_is_restoring_snapshot) {
        // 辺のつまみ（または Shift）で変えたので縦横比の固定を外した、と知らせる（改善候補 22）。
        d_last_layout_notice =
                tr("The aspect ratio lock was released because a side handle changed only one "
                   "side. Drag a corner handle to resize while keeping the aspect ratio.");
        if (ApplicationWindow *app = findMultiLayerApp(this)) {
            if (app->statusBar())
                app->statusBar()->showMessage(d_last_layout_notice, 10000);
        }
    }
    if (newRatio > 0.05 && newRatio <= 20.0)
        d_target_aspect_ratio = newRatio;
    if (canvasW >= 50 && canvasH >= 50) {
        l_canvas_width = canvasW;
        l_canvas_height = canvasH;
        // A frame resized with the mouse keeps that size from now on (グラフ操作改善 2/22).
        recordFrameSizeFromCanvasPx(canvasW, canvasH);
    }
    syncChildOverlayAndInsetGeometries();
    updateCanvasStatusPill();
    if (ApplicationWindow *app = findMultiLayerApp(this)) {
        if (ModernRibbonBar *rb = app->modernRibbonBar())
            rb->syncCheckableStates();
        if (GraphInspectorDock *dock = app->graphInspectorDock()) {
            if (dock->targetMultiLayer() == this)
                dock->setTargetMultiLayer(this, true);
        }
    }
    emit modifiedPlot();
}

void MultiLayer::setAlignement(int ha, int va)
{
    if (hor_align != ha)
        hor_align = ha;

    if (vert_align != va)
        vert_align = va;
}

// ============================================================================
// OriginPro Page View, Physical Page Sizing, Zoom, Linked Axes & Inset Layers
// ============================================================================

void MultiLayer::syncChildOverlayAndInsetGeometries()
{
    const bool prevSync = d_syncing_inset_geometries;
    d_syncing_inset_geometries = true;

    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr)
            continue;
        ExtraPlotTypes::syncPoleFigureLayout(gr);
        if (Graph *parentLayer = gr->linkedParentLayer()) {
            Plot *pPlot = parentLayer->plotWidget();
            Plot *cPlot = gr->plotWidget();
            if (!pPlot || !cPlot)
                continue;
            pPlot->updateLayout();
            QRect pCanvas = pPlot->plotLayout()->canvasRect();
            if (pCanvas.width() >= 20 && pCanvas.height() >= 20) {
                QRect targetInner = pCanvas.translated(parentLayer->pos());
                if (!prevSync && !d_is_restoring_snapshot) {
                    cPlot->updateLayout();
                    const QRect cCanvas0 = cPlot->plotLayout()->canvasRect();
                    const int cL0 = qMax(0, cCanvas0.left());
                    const int cT0 = qMax(0, cCanvas0.top());
                    const int cR0 =
                            qMax(0, cPlot->width() - (cCanvas0.left() + cCanvas0.width()));
                    const int cB0 =
                            qMax(0, cPlot->height() - (cCanvas0.top() + cCanvas0.height()));
                    QRect pGeo = parentLayer->geometry();
                    int shiftTop = 0;
                    if (targetInner.top() - cT0 < 4
                        && pGeo.height() - (4 - (targetInner.top() - cT0)) >= 80) {
                        shiftTop = 4 - (targetInner.top() - cT0);
                    }
                    int shiftLeft = 0;
                    if (targetInner.left() - cL0 < 4
                        && pGeo.width() - (4 - (targetInner.left() - cL0)) >= 80) {
                        shiftLeft = 4 - (targetInner.left() - cL0);
                    }
                    int trimRight = 0;
                    int trimBottom = 0;
                    if (canvas && canvas->width() >= 140) {
                        const int overR =
                                (targetInner.left() + targetInner.width() + cR0)
                                - (canvas->width() - 4);
                        if (overR > 0 && pGeo.width() - shiftLeft - overR >= 80)
                            trimRight = overR;
                    }
                    if (canvas && canvas->height() >= 140) {
                        const int overB =
                                (targetInner.top() + targetInner.height() + cB0)
                                - (canvas->height() - 4);
                        if (overB > 0 && pGeo.height() - shiftTop - overB >= 80)
                            trimBottom = overB;
                    }
                    if (shiftTop > 0 || shiftLeft > 0 || trimRight > 0 || trimBottom > 0) {
                        const bool prevPIgnore = parentLayer->ignoresResizeEvents();
                        const bool prevPAuto = parentLayer->autoscaleFonts();
                        parentLayer->setIgnoreResizeEvents(true);
                        parentLayer->setAutoscaleFonts(false);
                        pGeo = QRect(pGeo.x() + shiftLeft, pGeo.y() + shiftTop,
                                     pGeo.width() - shiftLeft - trimRight,
                                     pGeo.height() - shiftTop - trimBottom);
                        trimLayer(parentLayer, pGeo);
                        parentLayer->setAutoscaleFonts(prevPAuto);
                        parentLayer->setIgnoreResizeEvents(prevPIgnore);
                        pCanvas = pPlot->plotLayout()->canvasRect();
                        targetInner = pCanvas.translated(parentLayer->pos());
                    }
                }
                for (int pass = 0; pass < 2; ++pass) {
                    cPlot->updateLayout();
                    const QRect cCanvas = cPlot->plotLayout()->canvasRect();
                    const int cL = qMax(0, cCanvas.left());
                    const int cT = qMax(0, cCanvas.top());
                    const int cR = qMax(0, cPlot->width() - (cCanvas.left() + cCanvas.width()));
                    const int cB = qMax(0, cPlot->height() - (cCanvas.top() + cCanvas.height()));
                    const QRect targetGeo(targetInner.left() - cL, targetInner.top() - cT,
                                          qMax(40, targetInner.width() + cL + cR),
                                          qMax(40, targetInner.height() + cT + cB));
                    if (gr->geometry() != targetGeo) {
                        gr->setGeometry(targetGeo);
                        cPlot->resize(targetGeo.size());
                    }
                }
                cPlot->updateLayout();
            } else {
                const QRect pGeo = parentLayer->geometry();
                if (gr->geometry() != pGeo) {
                    gr->setGeometry(pGeo);
                    cPlot->resize(pGeo.size());
                    cPlot->updateLayout();
                }
            }
            installLayerEventFilters(gr);
        } else if (d_inset_specs.contains(gr)) {
            Graph *srcLayer = d_inset_specs[gr].sourceLayer.data();
            const QRectF rel = d_inset_specs[gr].normGeo;
            if (srcLayer) {
                if (Plot *srcPlot = srcLayer->plotWidget())
                    srcPlot->updateLayout();
                const QRect srcGeo = srcLayer->geometry();
                QRect srcCanvasInMl = srcGeo;
                if (Plot *srcPlot = srcLayer->plotWidget()) {
                    const QRect cr = srcPlot->plotLayout()->canvasRect();
                    if (cr.width() >= 20 && cr.height() >= 20)
                        srcCanvasInMl = cr.translated(srcGeo.topLeft());
                }
                int iw = qMax(40, qRound(rel.width() * srcGeo.width()));
                int ih = qMax(40, qRound(rel.height() * srcGeo.height()));
                int ix = srcGeo.x() + qRound(rel.x() * srcGeo.width());
                int iy = srcGeo.y() + qRound(rel.y() * srcGeo.height());
                QRect insetBounds = (srcCanvasInMl.width() >= 48 && srcCanvasInMl.height() >= 48)
                        ? srcCanvasInMl.adjusted(4, 4, -4, -4)
                        : srcGeo;
                if (canvas && canvas->width() >= 60 && canvas->height() >= 60) {
                    const QRect pageBounds = canvas->rect().adjusted(4, 4, -4, -4);
                    const QRect clipped = insetBounds.intersected(pageBounds);
                    if (clipped.width() >= 40 && clipped.height() >= 40)
                        insetBounds = clipped;
                    else if (insetBounds.width() < 40 || insetBounds.height() < 40)
                        insetBounds = pageBounds;
                }
                if (insetBounds.width() >= 48 && insetBounds.height() >= 48) {
                    iw = qMin(iw, qMax(40, insetBounds.width()));
                    ih = qMin(ih, qMax(40, insetBounds.height()));
                    ix = qBound(insetBounds.left(), ix,
                                qMax(insetBounds.left(), insetBounds.right() - iw + 1));
                    iy = qBound(insetBounds.top(), iy,
                                qMax(insetBounds.top(), insetBounds.bottom() - ih + 1));
                }
                const QRect targetGeo(ix, iy, iw, ih);
                if (gr->geometry() != targetGeo) {
                    gr->setGeometry(targetGeo);
                    if (gr->plotWidget()) {
                        gr->plotWidget()->resize(targetGeo.size());
                        gr->plotWidget()->updateLayout();
                    }
                } else if (gr->plotWidget() && gr->plotWidget()->size() != targetGeo.size()) {
                    gr->plotWidget()->resize(targetGeo.size());
                    gr->plotWidget()->updateLayout();
                }
                installLayerEventFilters(gr);
            }
        }
    }

    d_syncing_inset_geometries = prevSync;
    enforceLayerZOrder();
    syncCanvasOverlayVisibility();
}

void MultiLayer::openLayerButtonContextMenu(LayerButton *btn, const QPoint &globalPos)
{
    if (btn)
        activateGraph(btn);

    SafeWidgetGuard<QMenu> menuGuard{ QPointer<QMenu>(new QMenu(this)) };
    if (!menuGuard.ptr)
        return;
    QMenu *menu = menuGuard.ptr.data();
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("plot-line-symbol"), 18, false),
                    tr("&Add/Remove Curves..."), this, [this]() { emit showCurvesDialog(); });
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("layer-arrange"), 18, false),
                    tr("&Layer Properties..."), this, [this]() { emit showPlotDialog(-1); });
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("layer-linked"), 18, false),
                    tr("Link Axes &Scales..."), this, [this]() {
        QPointer<MultiLayer> self(this);
        SafeWidgetGuard<LayerDialog> dlgGuard{ QPointer<LayerDialog>(new LayerDialog(this)) };
        if (!dlgGuard.ptr)
            return;
        dlgGuard.ptr->setMultiLayer(this);
        dlgGuard.ptr->exec();
        if (!self)
            return;
        self->refreshLayerButtonBadges();
    });
    menu->addSeparator();
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("plot-double-y"), 18, false),
                    tr("Enable &Right-Y Axis on Active Layer (Double-Y)"), this, [this]() {
        Graph *g = activeGraph() ? activeGraph() : layer(1);
        if (!g || !g->plotWidget())
            return;
        const QString snap = captureUndoSnapshot();
        // グラフ操作改善 2: the frame keeps its size; the right axis takes room outside it.
        LayerFrameKeeper keeper(g);
        g->enableAxis(QwtPlot::yRight, true);
        g->setAxisBackboneVisible(QwtPlot::yRight, true);
        if (QwtScaleDraw *sd = g->plotWidget()->axisScaleDraw(QwtPlot::yRight))
            sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
        g->plotWidget()->setMajorTicksType(QwtPlot::yRight, ScaleDraw::In);
        g->plotWidget()->setMinorTicksType(QwtPlot::yRight, ScaleDraw::In);
        if (g->axisTitle(QwtPlot::yRight).trimmed().isEmpty()) {
            g->setAxisTitleAuto(QwtPlot::yRight, true);
            g->refreshAutoAxisTitlesFromColumns();
        }
        if (hasFixedFrameSize()) {
            arrangeLayers(false, false);
        } else {
            g->plotWidget()->updateLayout();
            keeper.restore();
        }
        g->plotWidget()->replot();
        refreshLayerButtonBadges();
        emit modifiedPlot();
        pushUndoSnapshot(tr("Enable Right-Y Axis"), snap);
    });
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("layer-linked"), 18, false),
                    tr("Add Linked &Overlay Layer (Twin-Axis)"), this, [this]() {
        const QString snap = captureUndoSnapshot();
        Graph *g = addLinkedLayer(activeGraph(), true, false, QString("x"), QString("y"));
        if (g && g->plotWidget()) {
            g->enableAxis(QwtPlot::yRight, true);
            g->enableAxis(QwtPlot::xTop, false);
            g->setAxisBackboneVisible(QwtPlot::xTop, false);
            g->setAxisBackboneVisible(QwtPlot::yRight, true);
            if (QwtScaleDraw *sd = g->plotWidget()->axisScaleDraw(QwtPlot::yRight))
                sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
            g->plotWidget()->setMajorTicksType(QwtPlot::yRight, ScaleDraw::In);
            g->plotWidget()->setMinorTicksType(QwtPlot::yRight, ScaleDraw::In);
            g->plotWidget()->replot();
            setActiveGraph(g);
        }
        refreshLayerButtonBadges();
        pushUndoSnapshot(tr("Add Linked Layer"), snap);
    });
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("layer-linked"), 18, false),
                    tr("Add Linked &Top-X / Right-Y Layer"), this, [this]() {
        const QString snap = captureUndoSnapshot();
        Graph *g = addLinkedLayer(activeGraph(), true, true, QString("x"), QString("y"));
        if (g) {
            if (g->plotWidget()) {
                g->plotWidget()->updateLayout();
                g->plotWidget()->replot();
            }
            setActiveGraph(g);
        }
        refreshLayerButtonBadges();
        pushUndoSnapshot(tr("Add Linked Layer"), snap);
    });
    menu->addAction(IconLoader::duotoneIcon(QStringLiteral("layer-inset"), 18, false),
                    tr("Add &Zoom Inset Layer"), this, [this]() {
        const QString snap = captureUndoSnapshot();
        addInsetLayer(activeGraph());
        refreshLayerButtonBadges();
        pushUndoSnapshot(tr("Add Inset Layer"), snap);
    });
    Graph *actGr = activeGraph();
    if (actGr && d_inset_specs.contains(actGr)) {
        menu->addSeparator();
        QAction *actConn = menu->addAction(tr("Show Zoom Connectors"));
        actConn->setCheckable(true);
        actConn->setChecked(insetShowConnectors(actGr));
        QPointer<Graph> safeAct(actGr);
        connect(actConn, &QAction::toggled, this, [this, safeAct](bool checked) {
            if (!safeAct || !d_inset_specs.contains(safeAct.data()))
                return;
            const QString snap = captureUndoSnapshot();
            setInsetShowConnectors(safeAct.data(), checked);
            pushUndoSnapshot(tr("Toggle Zoom Connectors"), snap);
        });
    }
    menu->addSeparator();
    QAction *actRemove = menu->addAction(
            IconLoader::duotoneIcon(QStringLiteral("delete"), 18, false),
            tr("Re&move Layer"), this, [this]() {
                QPointer<MultiLayer> self(this);
                const QString snap = captureUndoSnapshot();
                const int prevGraphs = graphs;
                if (graphs > 1)
                    confirmRemoveLayer();
                else if (graphs == 1)
                    removeLayer();
                if (!self)
                    return;
                self->refreshLayerButtonBadges();
                if (self->graphs != prevGraphs && self->graphs > 0)
                    self->pushUndoSnapshot(tr("Remove Layer"), snap);
            });
    actRemove->setEnabled(graphs > 0);
    ModernUiTheme::upgradeMenuIcons(menu);
    const QRect btnRectGlobal =
            btn ? QRect(btn->mapToGlobal(QPoint(0, 0)), btn->size()) : QRect();
    menu->exec(ToriUx::menuPosOutsideGraph(menu, globalPos, activeGraph(), this, btnRectGlobal));
}

void MultiLayer::setPageViewMode(bool enabled)
{
    if (enabled && d_page_unit == UnitPx && canvas && canvas->width() >= 80
        && canvas->height() >= 80) {
        d_base_page_px = QSize(qMax(80, qRound(canvas->width() / d_page_zoom)),
                               qMax(80, qRound(canvas->height() / d_page_zoom)));
        d_page_width_val = d_base_page_px.width();
        d_page_height_val = d_base_page_px.height();
    }
    d_page_view_mode = enabled;
    setPageBackgroundColor(d_page_view_mode && !d_page_bg_color.isValid() ? QColor("#FFFFFF")
                                                                          : d_page_bg_color);
}

bool MultiLayer::pageViewMode() const
{
    return d_page_view_mode;
}

void MultiLayer::setPageBackgroundColor(const QColor &color)
{
    d_page_bg_color = color.isValid() ? color : QColor("#FFFFFF");
    syncMultiLayerPageHost(this, widget(), canvas, d_page_unit, d_page_view_mode, d_base_page_px,
                           d_page_zoom, d_page_bg_color);
    if (canvas)
        canvas->update();
    repositionCanvasStatusPill();
    emit modifiedPlot();
}

MultiLayer::LayoutAt100::LayoutAt100(MultiLayer *page, Zooms zooms)
{
    if (!page || page->d_layout_at_100 || page->d_syncing_inset_geometries
        || qAbs(page->d_page_zoom - 1.0) <= 1e-4
        || (zooms == OnlyReduced && page->d_page_zoom > 1.0))
        return;
    page->settleFrames(false); // on the page as it is, not half way to 100 %
    d_page = page;
    d_zoom = page->d_page_zoom;
    d_page_px = page->d_base_page_px;
    if (QWidget *w = page->widget()) {
        d_updates = !w->testAttribute(Qt::WA_UpdatesDisabled);
        w->setUpdatesEnabled(false);
    }
    page->d_layout_at_100 = true;
    page->setPageZoom(1.0);
}

MultiLayer::LayoutAt100::~LayoutAt100()
{
    if (!d_page)
        return;
    MultiLayer *page = d_page.data();
    page->setPageZoom(d_zoom);
    page->d_layout_at_100 = false;
    if (page->d_base_page_px != d_page_px) // the layout changed the page: so does its window
        page->applyPageSizeToView(QSize(qMax(80, qRound(page->d_base_page_px.width() * d_zoom)),
                                        qMax(80, qRound(page->d_base_page_px.height() * d_zoom))));
    page->repositionCanvasStatusPill();
    page->updateCanvasStatusPill();
    if (QWidget *w = page->widget())
        w->setUpdatesEnabled(d_updates);
}

void MultiLayer::applyPageSizeToView(const QSize &canvasSize, bool windowToo)
{
    const bool prevSuppressResizeLayout = d_suppress_canvas_resize_layout;
    if (graphs > 0)
        d_suppress_canvas_resize_layout = true;
    if (d_layout_at_100) {
        // only for the layout: the window and the scroll bars stay as they are
        if (canvas)
            canvas->resize(canvasSize);
    } else {
        syncMultiLayerPageHost(this, widget(), canvas, d_page_unit, d_page_view_mode,
                               d_base_page_px, d_page_zoom, d_page_bg_color);
        const bool freePx =
                (d_page_unit == UnitPx && !d_page_view_mode && qAbs(d_page_zoom - 1.0) <= 1e-4);
        if (windowToo)
            resizeMultiLayerSubWindowForCanvas(this, widget(), d_layer_pill_frame,
                                               canvasSize.width(), canvasSize.height(), freePx);
    }
    d_suppress_canvas_resize_layout = prevSuppressResizeLayout;
}

void MultiLayer::setPageZoom(double factor)
{
    if (!d_layout_at_100) {
        if (!d_internal_zoom_change)
            d_user_zoomed = true;
        clearCtrlFontGestureBaseline();
    }

    const double clamped = qBound(0.25, factor, 4.0);
    if (qAbs(clamped - d_page_zoom) < 1e-6)
        return;
    settleFrames(false);

    if (!d_base_page_px.isValid() || d_base_page_px.width() < 50 || d_base_page_px.height() < 50) {
        const QSize cur = (canvas && canvas->width() >= 50 && canvas->height() >= 50)
                ? canvas->size()
                : QSize(graph_width, graph_height);
        d_base_page_px = QSize(qMax(80, qRound(cur.width() / d_page_zoom)),
                               qMax(80, qRound(cur.height() / d_page_zoom)));
    }

    if (!d_internal_zoom_change && !d_layout_at_100)
        takePageSizeFromWindow();
    const double prevZoom = d_page_zoom;
    d_page_zoom = clamped;

    const QSize newCanvasSize(qMax(80, qRound(d_base_page_px.width() * d_page_zoom)),
                              qMax(80, qRound(d_base_page_px.height() * d_page_zoom)));

    const bool prevSync = d_syncing_inset_geometries;
    d_syncing_inset_geometries = true;

    QVector<bool> savedIgnore(graphsList.count(), false);
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (gr) {
            savedIgnore[i] = gr->ignoresResizeEvents();
            gr->setIgnoreResizeEvents(true);
        }
    }

    lastSize = newCanvasSize;
    applyPageSizeToView(newCanvasSize, !d_is_restoring_snapshot);

    // Every zoom is computed from the layer rectangles at 100 % (kept as doubles), never from the
    // previous zoomed rectangle: chaining qRound(x * ratio) shifted layers by a pixel per zoom
    // step (and per export, which unzooms to 100 % and back), and the 60 px minimum of a small
    // inset at 50 % stuck (100x80 -> 60x60 -> 120x120). A layer whose rectangle is no longer the
    // one the last zoom gave it (moved, resized, added, loaded, undone) takes its 100 % rectangle
    // from where it is now.
    auto baseRect = [prevZoom](const QRect &r) {
        return QRectF(r.x() / prevZoom, r.y() / prevZoom, r.width() / prevZoom, r.height() / prevZoom);
    };
    QHash<Graph *, QVariantList> fittedLayers;
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr)
            continue;
        const QRect gRect = gr->geometry();
        const bool arranged = gr->property(kArrangedGeomProp).toRect() == gRect;
        QVariantList given = gr->property(kGivenPlaceProp).toList();
        if (given.value(2).toRect() == gRect) { // goes with the zoom, like the layer
            const QRectF f = given.at(1).toRectF();
            given[1] = QRectF(qRound(f.x()), qRound(f.y()), qRound(f.width()), qRound(f.height()));
            fittedLayers.insert(gr, given);
        }
        const QVariant appliedV = gr->property(kZoomAppliedGeomProp);
        const QVariant baseV = gr->property(kZoomBaseGeomProp);
        QRectF base = baseRect(gRect);
        if (appliedV.isValid() && baseV.isValid()) {
            const QRect applied = appliedV.toRect();
            if (applied == gRect) {
                base = baseV.toRectF();
            } else if (applied.size() == gRect.size()) {
                // Only moved: keep the 100 % size (the view may show it at the 60 px minimum).
                base.setSize(baseV.toRectF().size());
            }
        }
        gr->setProperty(kZoomBaseGeomProp, base);
        // The frame (plot area) at 100 %, taken the same way as the layer rectangle.
        QRectF baseFrame;
        {
            const QRect curFrame = layerFrameRect(gr);
            const QVariant bfV = gr->property(kZoomBaseFrameProp);
            const QVariant afV = gr->property(kZoomAppliedFrameProp);
            const bool sameSize = appliedV.isValid() && bfV.isValid() && afV.isValid()
                    && appliedV.toRect().size() == gRect.size();
            const QPoint moved =
                    sameSize ? gRect.topLeft() - appliedV.toRect().topLeft() : QPoint();
            if (sameSize && afV.toRect().translated(moved) == curFrame) {
                baseFrame = bfV.toRectF().translated(moved.x() / prevZoom, moved.y() / prevZoom);
            } else if (curFrame.isValid()) {
                baseFrame = baseRect(curFrame);
            }
            // Whole pixels at 100 %: a whole-pixel frame comes back unchanged from a zoom of 100 %
            // or more (|rounding| / zoom < 0.5), so taking it again from the zoomed frame (after an
            // Undo, a reload or an export) gives the same 100 % frame. A fractional one moved
            // the 100 % frame by a pixel (89.65 -> 90 before, 143 / 1.6 = 89.38 -> 89 after).
            if (baseFrame.isValid())
                baseFrame = QRectF(qRound(baseFrame.x()), qRound(baseFrame.y()),
                                   qRound(baseFrame.width()), qRound(baseFrame.height()));
        }
        gr->setProperty(kZoomBaseFrameProp, baseFrame.isValid() ? QVariant(baseFrame) : QVariant());
        // The 60 px minimum is for the view only; the 100 % rectangle keeps its own size.
        const QRect scaledRect(qRound(base.x() * d_page_zoom), qRound(base.y() * d_page_zoom),
                               qMax(60, qRound(base.width() * d_page_zoom)),
                               qMax(60, qRound(base.height() * d_page_zoom)));
        gr->setGeometry(scaledRect);
        gr->plotWidget()->resize(scaledRect.size());
        // The text grows with the page like under a magnifier; the stored pt stay as they are.
        gr->plotWidget()->setDisplayFontScale(d_page_zoom);
        gr->plotWidget()->updateAxes();
        // Tick lengths, pen widths and spacing stay in pixels, so the decorations do not grow
        // exactly with the zoom and the frame came out of shape (a square 208 x 208 frame was
        // 375 x 365 at 160 %). The frame itself is magnified exactly; the layer rectangle takes
        // up the difference.
        if (baseFrame.isValid() && !gr->linkedParentLayer()
            && base.width() * d_page_zoom >= 60 && base.height() * d_page_zoom >= 60) {
            const QRect targetFrame(qRound(baseFrame.x() * d_page_zoom),
                                    qRound(baseFrame.y() * d_page_zoom),
                                    qRound(baseFrame.width() * d_page_zoom),
                                    qRound(baseFrame.height() * d_page_zoom));
            if (targetFrame.width() >= 20 && targetFrame.height() >= 20)
                setLayerFrameRect(gr, targetFrame);
        }
        gr->plotWidget()->replot();
        if (arranged)
            gr->setProperty(kArrangedGeomProp, gr->geometry());
        gr->setIgnoreResizeEvents(savedIgnore[i]);
    }
    {
        const QSize cur(l_canvas_width, l_canvas_height);
        if (!(d_zoom_applied_lcanvas == cur && d_zoom_base_lcanvas.isValid()))
            d_zoom_base_lcanvas = QSizeF(cur.width() / prevZoom, cur.height() / prevZoom);
        l_canvas_width = qMax(50, qRound(d_zoom_base_lcanvas.width() * d_page_zoom));
        l_canvas_height = qMax(50, qRound(d_zoom_base_lcanvas.height() * d_page_zoom));
        d_zoom_applied_lcanvas = QSize(l_canvas_width, l_canvas_height);
    }
    d_syncing_inset_geometries = prevSync;

    if (!prevSync && !d_is_restoring_snapshot && (d_layout_at_100 || !d_internal_zoom_change)) {
        const QList<Graph *> allLayers = layersList();
        for (Graph *pg : allLayers)
            syncLinkedTopTitleSpacingForLayer(this, pg, allLayers, true, false);
    }

    syncChildOverlayAndInsetGeometries();
    // What this zoom left each layer at (after the overlay / inset sync), to recognise later
    // whether the layer was moved since.
    // The markers' pixel caches follow the new canvas (their axis coordinates stay).
    for (int i = 0; i < graphsList.count(); ++i) {
        if (Graph *gr = (Graph *)graphsList.at(i)) {
            gr->setProperty(kZoomAppliedGeomProp, gr->geometry());
            if (fittedLayers.contains(gr)) {
                QVariantList given = fittedLayers.value(gr);
                given[2] = gr->geometry();
                gr->setProperty(kGivenPlaceProp, given);
            }
            if (Plot *pl = gr->plotWidget()) {
                // A hidden window gets no resize events: the plot of an inset moved by the sync
                // above may still have its old size.
                if (pl->size() != gr->size())
                    pl->resize(gr->size());
                pl->updateLayout();
                gr->refreshMarkerPixelCaches();
            }
            const QRect fr = layerFrameRect(gr);
            gr->setProperty(kZoomAppliedFrameProp, fr.isValid() ? QVariant(fr) : QVariant());
        }
    }
    d_changed_frames.clear();
    lastSize = canvas ? canvas->size() : newCanvasSize;
    if (d_layout_at_100)
        return;
    repositionCanvasStatusPill();
    updateCanvasStatusPill();
    syncCanvasOverlayVisibility();
    emit pageZoomChanged(d_page_zoom);
}

double MultiLayer::pageZoom() const
{
    return d_page_zoom;
}

double MultiLayer::fitPageZoomFactor() const
{
    double basePxW = 0.0;
    double basePxH = 0.0;
    if (d_page_unit != UnitPx && d_page_width_val > 0.0 && d_page_height_val > 0.0) {
        auto toPx96 = [](double val, PageUnit u) -> double {
            switch (u) {
            case UnitMm:
                return (val / 25.4) * 96.0;
            case UnitCm:
                return (val / 2.54) * 96.0;
            case UnitInch:
                return val * 96.0;
            case UnitPx:
            default:
                return val;
            }
        };
        basePxW = std::max(120.0, toPx96(d_page_width_val, d_page_unit));
        basePxH = std::max(120.0, toPx96(d_page_height_val, d_page_unit));
    } else if (d_base_page_px.isValid() && d_base_page_px.width() >= 50
               && d_base_page_px.height() >= 50) {
        basePxW = double(d_base_page_px.width());
        basePxH = double(d_base_page_px.height());
    } else {
        const double z = qMax(0.25, d_page_zoom);
        const int cw = (canvas && canvas->width() >= 50) ? qRound(canvas->width() / z) : graph_width;
        const int ch = (canvas && canvas->height() >= 50) ? qRound(canvas->height() / z)
                                                          : graph_height;
        basePxW = std::max(120.0, double(cw));
        basePxH = std::max(120.0, double(ch));
    }

    ApplicationWindow *app = findMultiLayerApp(const_cast<MultiLayer *>(this));
    QMdiArea *mdi = mdiArea();
    const bool splitMode = app && app->modernRibbonBar()
            && app->modernRibbonBar()->workspaceLayoutMode()
                    == ModernRibbonBar::LayoutSplitTableGraph;
    const bool tabbedMode = (mdi && mdi->viewMode() == QMdiArea::TabbedView);
    const bool sideBySidePane = property("_tg_side_by_side_pane").toBool();
    const bool constrainedPane = isMaximized() || tabbedMode || splitMode || sideBySidePane || !mdi;

    int availW = 0;
    int availH = 0;
    // True once a visible, laid-out viewport supplied availW/availH. A measured viewport that is
    // smaller than the page margins must fit to the minimum zoom; only an unmeasured one may use
    // the preset fallback below (which is the 1.6 upper bound for small pages).
    bool viewportMeasured = false;
    QScrollArea *cs = widget()
            ? widget()->findChild<QScrollArea *>(QStringLiteral("MultiLayerCanvasScroll"))
            : nullptr;
    QWidget *csVp = cs ? cs->viewport() : nullptr;

    const int topBarH = (d_layer_pill_frame && !d_layer_pill_frame->isHidden())
            ? qMax(LayerButton::btnSize() + 4, d_layer_pill_frame->sizeHint().height() + 6)
            : (LayerButton::btnSize() + 4);
    const int styleFrameW = mdi
            ? qMax(4, style()->pixelMetric(QStyle::PM_MdiSubWindowFrameWidth, nullptr, this))
            : 0;
    const int styleTitleH = mdi
            ? qMax(24, style()->pixelMetric(QStyle::PM_TitleBarHeight, nullptr, this))
            : 0;

    if (constrainedPane) {
        if (csVp && csVp->isVisible() && csVp->width() >= 80 && csVp->height() >= 80) {
            availW = csVp->width() - 28;
            availH = csVp->height() - 28;
            viewportMeasured = true;
        } else if (splitMode && mdi && mdi->viewport() && mdi->viewport()->isVisible()
                   && mdi->viewport()->width() >= 200 && mdi->viewport()->height() >= 120) {
            const double leftRatio =
                    qBound(0.15, app->modernRibbonBar()->splitLeftRatio(), 0.85);
            const int leftPaneW = qMax(120, qRound(mdi->viewport()->width() * leftRatio));
            const int rightPaneW = qMax(120, mdi->viewport()->width() - leftPaneW);
            const int paneH = mdi->viewport()->height();
            availW = rightPaneW - (2 * styleFrameW + 28);
            availH = paneH - (styleTitleH + 2 * styleFrameW + topBarH + 28);
            viewportMeasured = true;
        } else if (mdi && mdi->viewport() && mdi->viewport()->isVisible()
                   && mdi->viewport()->width() >= 160 && mdi->viewport()->height() >= 160) {
            availW = mdi->viewport()->width() - (tabbedMode ? 28 : (2 * styleFrameW + 28));
            availH = mdi->viewport()->height()
                    - (tabbedMode ? (topBarH + 28) : (styleTitleH + 2 * styleFrameW + topBarH + 28));
            viewportMeasured = true;
        }
    } else {
        if (mdi && mdi->viewport() && mdi->viewport()->isVisible()
            && mdi->viewport()->width() >= 160 && mdi->viewport()->height() >= 160) {
            const int vpW = mdi->viewport()->width();
            const int vpH = mdi->viewport()->height();
            availW = vpW - (2 * styleFrameW + 20);
            availH = vpH - (styleTitleH + 2 * styleFrameW + topBarH + 20);
            viewportMeasured = true;
        } else if (csVp && csVp->isVisible() && csVp->width() >= 80 && csVp->height() >= 80) {
            availW = csVp->width() - 28;
            availH = csVp->height() - 28;
            viewportMeasured = true;
        }
    }

    if (viewportMeasured && basePxW > 0.0 && basePxH > 0.0) {
        const double fitZoom = std::min(double(qMax(1, availW)) / basePxW,
                                        double(qMax(1, availH)) / basePxH);
        return qBound(0.35, fitZoom, 1.6);
    }

    if (d_page_unit != UnitPx) {
        double wMm = d_page_width_val;
        double hMm = d_page_height_val;
        if (d_page_unit == UnitCm) {
            wMm *= 10.0;
            hMm *= 10.0;
        } else if (d_page_unit == UnitInch) {
            wMm *= 25.4;
            hMm *= 25.4;
        }
        return (wMm <= 110.5 && hMm <= 110.5) ? 1.6 : 1.0;
    }
    return 1.0;
}

double MultiLayer::autoFitTargetZoom() const
{
    double desiredUpper = 1.0;
    if (d_page_unit != UnitPx) {
        double wMm = d_page_width_val;
        double hMm = d_page_height_val;
        if (d_page_unit == UnitCm) {
            wMm *= 10.0;
            hMm *= 10.0;
        } else if (d_page_unit == UnitInch) {
            wMm *= 25.4;
            hMm *= 25.4;
        }
        desiredUpper = (wMm <= 110.5 && hMm <= 110.5) ? 1.6 : 1.0;
    }
    return qBound(0.35, std::min(desiredUpper, fitPageZoomFactor()), 1.6);
}

void MultiLayer::autoFitPageZoomToViewport()
{
    if (d_user_zoomed || (d_page_unit == UnitPx && !d_page_view_mode))
        return;
    const double target = autoFitTargetZoom();
    ApplicationWindow *app = findMultiLayerApp(this);
    const bool splitMode = app && app->modernRibbonBar()
            && app->modernRibbonBar()->workspaceLayoutMode()
                    == ModernRibbonBar::LayoutSplitTableGraph;
    const bool tabbedMode = (mdiArea() && mdiArea()->viewMode() == QMdiArea::TabbedView);
    const bool sideBySidePane = property("_tg_side_by_side_pane").toBool();
    const bool keepFreeMdiGeo = (property("_tg_has_saved_window_geo").toBool() || sideBySidePane)
            && !isMaximized() && !tabbedMode && !splitMode;
    const QRect savedGeo = geometry();
    const bool prevInternal = d_internal_zoom_change;
    d_internal_zoom_change = true;
    setPageZoom(target);
    d_internal_zoom_change = prevInternal;
    if (keepFreeMdiGeo && savedGeo.width() >= 260 && savedGeo.height() >= 220
        && geometry() != savedGeo) {
        setGeometry(savedGeo);
    }
}

void MultiLayer::fitPageZoomToViewport()
{
    takePageSizeFromWindow();
    const double target = fitPageZoomFactor();
    const bool prevInternal = d_internal_zoom_change;
    d_internal_zoom_change = true;
    setPageZoom(target);
    d_internal_zoom_change = prevInternal;
}

void MultiLayer::keepNewPageReadable()
{
    if (d_page_unit != UnitPx || d_page_view_mode || qAbs(d_page_zoom - 1.0) > 1e-4 || !canvas)
        return;
    if (widget() && widget()->layout())
        widget()->layout()->activate();
    const QSize seen = canvas->size();
    if (seen.width() < 80 || seen.height() < 80 || seen.height() >= 320)
        return;
    const QSize page(640, 520);
    setPageSizePhysical(page.width(), page.height(), UnitPx, d_page_dpi);
    const bool prevInternal = d_internal_zoom_change;
    d_internal_zoom_change = true;
    setPageZoom(qMin(double(seen.width()) / page.width(), double(seen.height()) / page.height()));
    d_internal_zoom_change = prevInternal;
    setProperty("_tg_low_window_zoom", d_page_zoom);
}

QSize MultiLayer::openedPagePx() const
{
    return currentPageSize().toSize() == d_opened_page_px ? d_opened_page_px : QSize();
}

void MultiLayer::settleOpenedPage()
{
    if (!d_hold_opened_page || !isVisible())
        return;
    keepPxPage(d_base_page_px);
    d_hold_opened_page = false;
    settleFrames(false);
}

bool MultiLayer::keepPxPage(const QSize &page)
{
    if (d_page_unit != UnitPx || d_page_view_mode || qAbs(d_page_zoom - 1.0) > 1e-4 || !canvas
        || !isVisible() || !page.isValid())
        return false;
    const auto windowGivesPage = [this, &page]() {
        if (widget() && widget()->layout())
            widget()->layout()->activate();
        return canvas->size() == page;
    };
    const bool prevSuppress = d_suppress_canvas_resize_layout;
    d_suppress_canvas_resize_layout = true; // the layers have their places on this page already
    d_base_page_px = page;
    d_page_width_val = page.width();
    d_page_height_val = page.height();
    bool zoomed = false;
    if (!windowGivesPage()) {
        applyPageSizeToView(page);
        if (!windowGivesPage()) {
            zoomed = true;
            double zoom = fitPageZoomFactor();
            if (qAbs(zoom - 1.0) < 0.01) // at 100 % it would follow the window
                zoom = 0.99;
            const bool prevInternal = d_internal_zoom_change;
            d_internal_zoom_change = true;
            setPageZoom(zoom);
            d_internal_zoom_change = prevInternal;
            setProperty("_tg_low_window_zoom", d_page_zoom); // no choice of the user
        }
    }
    lastSize = canvas->size();
    d_suppress_canvas_resize_layout = prevSuppress;
    return zoomed;
}

QString MultiLayer::appliedStylePresetId() const
{
    return d_applied_style_preset_id;
}

void MultiLayer::setPageSizePhysical(double widthVal, double heightVal, PageUnit unit, int dpi)
{
    if (widthVal <= 0.0 || heightVal <= 0.0)
        return;

    d_page_width_val = widthVal;
    d_page_height_val = heightVal;
    d_page_unit = unit;
    d_page_dpi = qBound(36, dpi, 2400);

    const double screenPpi = 96.0;
    double pxW = widthVal;
    double pxH = heightVal;
    switch (unit) {
    case UnitPx:
        pxW = widthVal;
        pxH = heightVal;
        break;
    case UnitMm:
        pxW = (widthVal / 25.4) * screenPpi;
        pxH = (heightVal / 25.4) * screenPpi;
        break;
    case UnitCm:
        pxW = (widthVal / 2.54) * screenPpi;
        pxH = (heightVal / 2.54) * screenPpi;
        break;
    case UnitInch:
        pxW = widthVal * screenPpi;
        pxH = heightVal * screenPpi;
        break;
    }

    d_base_page_px = QSize(qMax(120, qRound(pxW)), qMax(120, qRound(pxH)));
    graph_width = d_base_page_px.width();
    graph_height = d_base_page_px.height();
    if (!d_keep_aspect_ratio)
        d_target_aspect_ratio = pxW / qMax(1.0, pxH);
    else if (qAbs(pxW - pxH) <= 2.0)
        d_target_aspect_ratio = 1.0;

    const QSize targetCanvasSize(qMax(80, qRound(d_base_page_px.width() * d_page_zoom)),
                                 qMax(80, qRound(d_base_page_px.height() * d_page_zoom)));

    QVector<bool> savedIgnore(graphsList.count(), false);
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (gr) {
            savedIgnore[i] = gr->ignoresResizeEvents();
            gr->setIgnoreResizeEvents(true);
        }
    }

    lastSize = targetCanvasSize;
    applyPageSizeToView(targetCanvasSize);

    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (gr)
            gr->setIgnoreResizeEvents(savedIgnore[i]);
    }

    if (graphs > 0)
        fitLayersToPage();
    lastSize = canvas ? canvas->size() : targetCanvasSize;
    repositionCanvasStatusPill();
    emit modifiedPlot();
}

//! A px page that follows its window becomes a page of a fixed size when it is zoomed: the size
//! it has now, not the one that was set (or the default) before the window was resized.
void MultiLayer::takePageSizeFromWindow()
{
    if (d_page_unit != UnitPx || d_page_view_mode || qAbs(d_page_zoom - 1.0) > 1e-4)
        return;
    d_base_page_px = currentPageSize().toSize();
    d_page_width_val = d_base_page_px.width();
    d_page_height_val = d_base_page_px.height();
}

QSizeF MultiLayer::currentPageSize() const
{
    if (d_page_unit != UnitPx)
        return QSizeF(d_page_width_val, d_page_height_val);
    const bool followsWindow =
            !d_page_view_mode && qAbs(d_page_zoom - 1.0) <= 1e-4 && !d_hold_opened_page;
    if (followsWindow && canvas && canvas->width() >= 80 && canvas->height() >= 80)
        return QSizeF(canvas->size());
    return QSizeF(d_base_page_px);
}

int MultiLayer::pageDpi() const
{
    return d_page_dpi;
}

MultiLayer::PageUnit MultiLayer::pageUnit() const
{
    return d_page_unit;
}

void MultiLayer::fitPageToLayers(int marginPx)
{
    if (graphsList.isEmpty())
        return;

    const LayoutAt100 at100(this, LayoutAt100::AllZooms);
    QRect unionRect;
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (!gr)
            continue;
        const QSize sz = gr->plotWidget() ? gr->plotWidget()->size() : gr->size();
        unionRect = unionRect.united(QRect(gr->pos(), sz));
    }
    if (unionRect.isEmpty())
        return;

    const int m = qMax(0, marginPx);
    const QPoint shift(m - unionRect.left(), m - unionRect.top());
    const QSize tightSize(qMax(100, unionRect.width() + 2 * m),
                          qMax(100, unionRect.height() + 2 * m));

    QVector<bool> savedIgnore(graphsList.count(), false);
    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (gr) {
            savedIgnore[i] = gr->ignoresResizeEvents();
            gr->setIgnoreResizeEvents(true);
            gr->move(gr->pos() + shift);
        }
    }

    d_base_page_px = QSize(qMax(80, qRound(tightSize.width() / d_page_zoom)),
                           qMax(80, qRound(tightSize.height() / d_page_zoom)));
    graph_width = d_base_page_px.width();
    graph_height = d_base_page_px.height();
    switch (d_page_unit) {
    case UnitPx:
        d_page_width_val = d_base_page_px.width();
        d_page_height_val = d_base_page_px.height();
        break;
    case UnitMm:
        d_page_width_val = (double(d_base_page_px.width()) / 96.0) * 25.4;
        d_page_height_val = (double(d_base_page_px.height()) / 96.0) * 25.4;
        break;
    case UnitCm:
        d_page_width_val = (double(d_base_page_px.width()) / 96.0) * 2.54;
        d_page_height_val = (double(d_base_page_px.height()) / 96.0) * 2.54;
        break;
    case UnitInch:
        d_page_width_val = double(d_base_page_px.width()) / 96.0;
        d_page_height_val = double(d_base_page_px.height()) / 96.0;
        break;
    }

    lastSize = tightSize;
    if (!d_layout_at_100)
        syncMultiLayerPageHost(this, widget(), canvas, d_page_unit, d_page_view_mode,
                               d_base_page_px, d_page_zoom, d_page_bg_color);
    if (d_page_unit == UnitPx && !d_page_view_mode && qAbs(d_page_zoom - 1.0) <= 1e-4) {
        if (canvas)
            canvas->resize(tightSize);
    }
    if (d_layout_at_100) {
        canvas->resize(tightSize);
    } else {
        const bool freePx =
                (d_page_unit == UnitPx && !d_page_view_mode && qAbs(d_page_zoom - 1.0) <= 1e-4);
        resizeMultiLayerSubWindowForCanvas(this, widget(), d_layer_pill_frame, tightSize.width(),
                                           tightSize.height(), freePx);
    }
    lastSize = canvas ? canvas->size() : tightSize;

    for (int i = 0; i < graphsList.count(); ++i) {
        Graph *gr = (Graph *)graphsList.at(i);
        if (gr)
            gr->setIgnoreResizeEvents(savedIgnore[i]);
    }

    repositionCanvasStatusPill();
    emit modifiedPlot();
}

void MultiLayer::fitLayersToPage()
{
    if (graphs <= 0)
        return;

    const LayoutAt100 at100(this);
    const bool savedKeepAspect = d_keep_aspect_ratio;
    const double savedTargetAspect = d_target_aspect_ratio;
    arrangeLayers(false, false);
    d_keep_aspect_ratio = savedKeepAspect;
    if (savedKeepAspect && savedTargetAspect > 0.05)
        d_target_aspect_ratio = savedTargetAspect;
    else if (l_canvas_width > 0 && l_canvas_height > 0)
        d_target_aspect_ratio = double(l_canvas_width) / double(l_canvas_height);
    syncChildOverlayAndInsetGeometries();
    emit modifiedPlot();
}

void MultiLayer::showPageSetupDialog()
{
    QPointer<MultiLayer> self(this);
    const QString beforeSnap = captureUndoSnapshot();
    bool anyApplied = false;

    QWidget *dlgParent = (window() && window() != this) ? window() : nullptr;
    SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(dlgParent)) };
    if (!dlgGuard.ptr)
        return;
    QPointer<QDialog> dlgPtr = dlgGuard.ptr;
    QDialog *dlg = dlgGuard.ptr.data();
    dlg->setWindowTitle(tr("Page Setup"));
    dlg->setMinimumWidth(420);

    QVBoxLayout *mainLayout = new QVBoxLayout(dlg);

    QGroupBox *grpPreset = new QGroupBox(tr("Page Size"), dlg);
    QGridLayout *grid = new QGridLayout(grpPreset);

    grid->addWidget(new QLabel(tr("Preset:"), grpPreset), 0, 0);
    QComboBox *comboPreset = new QComboBox(grpPreset);
    comboPreset->addItem(tr("Custom"));
    comboPreset->addItem(tr("Journal 1-Column (85 x 85 mm)"));
    comboPreset->addItem(tr("Journal 1.5-Column (120 x 90 mm)"));
    comboPreset->addItem(tr("Journal 2-Column (170 x 120 mm)"));
    comboPreset->addItem(tr("Presentation 16:9 (254 x 143 mm)"));
    comboPreset->addItem(tr("A4 Landscape"));
    grid->addWidget(comboPreset, 0, 1, 1, 2);

    grid->addWidget(new QLabel(tr("Units:"), grpPreset), 1, 0);
    QComboBox *comboUnit = new QComboBox(grpPreset);
    comboUnit->addItem(QStringLiteral("px"), int(UnitPx));
    comboUnit->addItem(QStringLiteral("mm"), int(UnitMm));
    comboUnit->addItem(QStringLiteral("cm"), int(UnitCm));
    comboUnit->addItem(tr("inch"), int(UnitInch));
    comboUnit->setCurrentIndex(int(d_page_unit));
    grid->addWidget(comboUnit, 1, 1, 1, 2);

    grid->addWidget(new QLabel(tr("Width:"), grpPreset), 2, 0);
    QDoubleSpinBox *spinW = new QDoubleSpinBox(grpPreset);
    spinW->setRange(1.0, 10000.0);
    spinW->setDecimals(2);
    spinW->setValue(currentPageSize().width());
    grid->addWidget(spinW, 2, 1, 1, 2);

    grid->addWidget(new QLabel(tr("Height:"), grpPreset), 3, 0);
    QDoubleSpinBox *spinH = new QDoubleSpinBox(grpPreset);
    spinH->setRange(1.0, 10000.0);
    spinH->setDecimals(2);
    spinH->setValue(currentPageSize().height());
    grid->addWidget(spinH, 3, 1, 1, 2);

    grid->addWidget(new QLabel(tr("Resolution (DPI):"), grpPreset), 4, 0);
    QSpinBox *spinDpi = new QSpinBox(grpPreset);
    spinDpi->setRange(72, 2400);
    spinDpi->setSingleStep(50);
    spinDpi->setValue(d_page_dpi);
    grid->addWidget(spinDpi, 4, 1, 1, 2);

    mainLayout->addWidget(grpPreset);

    QGroupBox *grpView = new QGroupBox(tr("Page View Mode"), dlg);
    QGridLayout *vGrid = new QGridLayout(grpView);

    QCheckBox *chkPageView = new QCheckBox(tr("Page View Mode"), grpView);
    chkPageView->setChecked(d_page_view_mode);
    vGrid->addWidget(chkPageView, 0, 0, 1, 2);

    vGrid->addWidget(new QLabel(tr("Zoom") + QStringLiteral(" (%):"), grpView), 1, 0);
    QDoubleSpinBox *spinZoom = new QDoubleSpinBox(grpView);
    spinZoom->setRange(25.0, 400.0);
    spinZoom->setDecimals(0);
    spinZoom->setSingleStep(10.0);
    spinZoom->setValue(d_page_zoom * 100.0);
    vGrid->addWidget(spinZoom, 1, 1);

    vGrid->addWidget(new QLabel(tr("Background Color:"), grpView), 2, 0);
    ColorButton *btnBg = new ColorButton(grpView);
    QColor initBg = d_page_bg_color;
    const bool initTransparent = (initBg.isValid() && initBg.alpha() == 0);
    if (initTransparent)
        initBg = QColor(Qt::white);
    btnBg->setColor(initBg);
    btnBg->setEnabled(!initTransparent);
    vGrid->addWidget(btnBg, 2, 1);

    QCheckBox *chkTransparentBg = new QCheckBox(tr("Transparent page background"), grpView);
    chkTransparentBg->setChecked(initTransparent);
    vGrid->addWidget(chkTransparentBg, 3, 0, 1, 2);
    QObject::connect(chkTransparentBg, &QCheckBox::toggled, btnBg,
                     [btnBg](bool on) { btnBg->setEnabled(!on); });

    QHBoxLayout *fitRow = new QHBoxLayout();
    QPushButton *btnFitPage = new QPushButton(tr("Fit Page to Layers"), grpView);
    QPushButton *btnFitLayers = new QPushButton(tr("Fit Layers to Page"), grpView);
    fitRow->addWidget(btnFitPage);
    fitRow->addWidget(btnFitLayers);
    vGrid->addLayout(fitRow, 4, 0, 1, 2);

    mainLayout->addWidget(grpView);

    auto toMm = [](double val, PageUnit u) -> double {
        switch (u) {
        case UnitPx:
            return (val / 96.0) * 25.4;
        case UnitMm:
            return val;
        case UnitCm:
            return val * 10.0;
        case UnitInch:
            return val * 25.4;
        }
        return val;
    };
    auto fromMm = [](double mm, PageUnit u) -> double {
        switch (u) {
        case UnitPx:
            return (mm / 25.4) * 96.0;
        case UnitMm:
            return mm;
        case UnitCm:
            return mm / 10.0;
        case UnitInch:
            return mm / 25.4;
        }
        return mm;
    };

    PageUnit lastUnit = d_page_unit;
    QObject::connect(comboUnit, QOverload<int>::of(&QComboBox::currentIndexChanged), dlg,
                     [&](int idx) {
                         const PageUnit newUnit = PageUnit(comboUnit->itemData(idx).toInt());
                         const double wMm = toMm(spinW->value(), lastUnit);
                         const double hMm = toMm(spinH->value(), lastUnit);
                         spinW->blockSignals(true);
                         spinH->blockSignals(true);
                         spinW->setValue(fromMm(wMm, newUnit));
                         spinH->setValue(fromMm(hMm, newUnit));
                         spinW->blockSignals(false);
                         spinH->blockSignals(false);
                         lastUnit = newUnit;
                     });

    QObject::connect(comboPreset, QOverload<int>::of(&QComboBox::currentIndexChanged), dlg,
                     [&](int idx) {
                         double wMm = 0.0, hMm = 0.0;
                         if (idx == 1) {
                             wMm = 85.0;
                             hMm = 85.0;
                         } else if (idx == 2) {
                             wMm = 120.0;
                             hMm = 90.0;
                         } else if (idx == 3) {
                             wMm = 170.0;
                             hMm = 120.0;
                         } else if (idx == 4) {
                             wMm = 254.0;
                             hMm = 143.0;
                         } else if (idx == 5) {
                             wMm = 297.0;
                             hMm = 210.0;
                         } else {
                             return;
                         }
                         comboUnit->setCurrentIndex(int(UnitMm));
                         lastUnit = UnitMm;
                         spinW->setValue(wMm);
                         spinH->setValue(hMm);
                     });

    // The fit buttons change the page at once; the boxes then show the new page, so that OK
    // or Apply afterwards keeps it instead of setting the size from before the fit again.
    auto reloadPageFields = [&]() {
        if (!self || !dlgPtr)
            return;
        QSignalBlocker bp(comboPreset);
        QSignalBlocker bu(comboUnit);
        QSignalBlocker bw(spinW);
        QSignalBlocker bh(spinH);
        QSignalBlocker bz(spinZoom);
        comboPreset->setCurrentIndex(0);
        comboUnit->setCurrentIndex(comboUnit->findData(int(d_page_unit)));
        lastUnit = d_page_unit;
        spinW->setValue(currentPageSize().width());
        spinH->setValue(currentPageSize().height());
        spinZoom->setValue(d_page_zoom * 100.0);
    };
    QObject::connect(btnFitPage, &QPushButton::clicked, dlg, [&]() {
        if (!self || !dlgPtr)
            return;
        fitPageToLayers(14);
        anyApplied = true;
        if (self && dlgPtr)
            reloadPageFields();
    });
    QObject::connect(btnFitLayers, &QPushButton::clicked, dlg, [&]() {
        if (!self || !dlgPtr)
            return;
        fillPageWithFrames();
        anyApplied = true;
        if (self && dlgPtr)
            reloadPageFields();
    });

    auto applyNow = [&]() {
        if (!self || !dlgPtr)
            return;
        const PageUnit u = PageUnit(comboUnit->currentData().toInt());
        QColor bg = btnBg->color();
        bg.setAlpha(chkTransparentBg->isChecked() ? 0 : 255);
        // Only what was changed: setting the same values again would lay out the page anew.
        if (bg != d_page_bg_color)
            setPageBackgroundColor(bg);
        if (chkPageView->isChecked() != d_page_view_mode)
            setPageViewMode(chkPageView->isChecked());
        setPageZoom(spinZoom->value() / 100.0);
        // The boxes round to 0.01: a page they show unchanged (after a fit, say) is not set
        // again, which would lay the panels out once more.
        const QSizeF now = currentPageSize();
        const bool sameSize = u == d_page_unit && qAbs(spinW->value() - now.width()) < 0.006
                && qAbs(spinH->value() - now.height()) < 0.006
                && spinDpi->value() == d_page_dpi;
        if (!sameSize) {
            const QSizeF wanted(spinW->value(), spinH->value());
            {
                const LayoutAt100 at100(this, LayoutAt100::AllZooms);
                setPageSizePhysical(wanted.width(), wanted.height(), u, spinDpi->value());
            }
            const QSizeF got = currentPageSize();
            if (u == UnitPx
                && (qAbs(got.width() - wanted.width()) > 2.0
                    || qAbs(got.height() - wanted.height()) > 2.0)) {
                spinW->setValue(got.width());
                spinH->setValue(got.height());
                ApplicationWindow *app = findMultiLayerApp(this);
                if (app && app->statusBar())
                    app->statusBar()->showMessage(
                            tr("A page in px follows its window and is now %1 x %2 px. Turn on "
                               "Page View Mode or use mm to set the size exactly.")
                                    .arg(got.width())
                                    .arg(got.height()),
                            10000);
            }
        }
        anyApplied = true;
    };

    QHBoxLayout *btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    QPushButton *btnApply = new QPushButton(tr("&Apply"), dlg);
    QPushButton *btnOk = new QPushButton(tr("&OK"), dlg);
    QPushButton *btnCancel = new QPushButton(tr("&Cancel"), dlg);
    btnOk->setDefault(true);
    btnLayout->addWidget(btnApply);
    btnLayout->addWidget(btnOk);
    btnLayout->addWidget(btnCancel);
    mainLayout->addLayout(btnLayout);

    QObject::connect(btnApply, &QPushButton::clicked, dlg, applyNow);
    QObject::connect(btnOk, &QPushButton::clicked, dlg, [&]() {
        applyNow();
        if (dlgPtr)
            dlgPtr->accept();
    });
    QObject::connect(btnCancel, &QPushButton::clicked, dlg, &QDialog::reject);

    dlgGuard.ptr->exec();
    if (!self || !dlgGuard.ptr)
        return;
    if (anyApplied)
        pushUndoSnapshot(tr("Page Setup"), beforeSnap);
}

namespace {

void configureOverlayAxisLayer(Graph *parentLayer, Graph *child, bool useTop, bool useRight,
                             bool hideParentTopTicks, bool hideParentRightTicks)
{
    if (!parentLayer || !child)
        return;

    child->setIgnoreResizeEvents(true);
    child->removeLegend();
    child->setTitle(QString());
    child->setFrame(0);
    child->drawCanvasFrame(false, 0);
    child->setBackgroundColor(QColor(255, 255, 255, 0));
    child->setCanvasBackground(QColor(255, 255, 255, 0));

    Plot *cPlot = child->plotWidget();
    Plot *pPlot = parentLayer->plotWidget();
    if (cPlot) {
        cPlot->setAutoFillBackground(false);
        cPlot->setAttribute(Qt::WA_TranslucentBackground, true);
        if (cPlot->canvas())
            cPlot->canvas()->setAutoFillBackground(false);
        cPlot->setMargin(pPlot ? pPlot->margin() : 14);
    }
    child->setAttribute(Qt::WA_TranslucentBackground, true);

    child->enableAxis(QwtPlot::xBottom, false);
    child->enableAxis(QwtPlot::yLeft, false);
    child->enableAxis(QwtPlot::xTop, useTop);
    child->enableAxis(QwtPlot::yRight, useRight);

    child->setAxisBackboneVisible(QwtPlot::xBottom, false);
    child->setAxisBackboneVisible(QwtPlot::yLeft, false);
    child->setAxisBackboneVisible(QwtPlot::xTop, useTop);
    child->setAxisBackboneVisible(QwtPlot::yRight, useRight);

    if (pPlot) {
        if (hideParentTopTicks) {
            pPlot->setMajorTicksType(QwtPlot::xTop, ScaleDraw::None);
            pPlot->setMinorTicksType(QwtPlot::xTop, ScaleDraw::None);
        }
        if (hideParentRightTicks) {
            pPlot->setMajorTicksType(QwtPlot::yRight, ScaleDraw::None);
            pPlot->setMinorTicksType(QwtPlot::yRight, ScaleDraw::None);
        }
    }

    if (cPlot) {
        if (QwtScaleDraw *sdTop = cPlot->axisScaleDraw(QwtPlot::xTop))
            sdTop->enableComponent(QwtAbstractScaleDraw::Labels, useTop);
        if (QwtScaleDraw *sdRight = cPlot->axisScaleDraw(QwtPlot::yRight))
            sdRight->enableComponent(QwtAbstractScaleDraw::Labels, useRight);
        cPlot->setMajorTicksType(QwtPlot::xTop, useTop ? ScaleDraw::In : ScaleDraw::None);
        cPlot->setMinorTicksType(QwtPlot::xTop, useTop ? ScaleDraw::In : ScaleDraw::None);
        cPlot->setMajorTicksType(QwtPlot::yRight, useRight ? ScaleDraw::In : ScaleDraw::None);
        cPlot->setMinorTicksType(QwtPlot::yRight, useRight ? ScaleDraw::In : ScaleDraw::None);
        if (QwtScaleWidget *swTop = cPlot->axisWidget(QwtPlot::xTop))
            swTop->setSpacing(5);
        if (QwtScaleWidget *swRight = cPlot->axisWidget(QwtPlot::yRight))
            swRight->setSpacing(6);
    }

    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        child->setAxisTitleAuto(a, false);
        child->setAxisTitle(a, QString());
        child->setAxisFont(a, parentLayer->axisFont(a));
        child->setAxisTitleFont(a, parentLayer->axisTitleFont(a));
    }
}

} // namespace

Graph *MultiLayer::addLinkedLayer(Graph *parentLayer, bool linkX, bool linkY,
                                  const QString &xFormula, const QString &yFormula)
{
    if (!parentLayer)
        parentLayer = active_graph ? active_graph.data() : layer(1);
    if (!parentLayer)
        return addLayer();

    const LayoutAt100 at100(this);
    const QRect pGeo = parentLayer->geometry();
    Graph *child = addLayer(pGeo.x(), pGeo.y(), pGeo.width(), pGeo.height());
    if (!child)
        return nullptr;

    const bool useTop = linkX;
    const bool useRight = linkY || !linkX;
    configureOverlayAxisLayer(parentLayer, child, useTop, useRight, linkX, linkY);

    auto classifyMode = [](bool enabled, const QString &expr, const QString &ident1,
                           const QString &ident2) -> int {
        if (!enabled)
            return 0;
        const QString e = expr.trimmed();
        if (e.isEmpty() || e.compare(ident1, Qt::CaseInsensitive) == 0
            || e.compare(ident2, Qt::CaseInsensitive) == 0)
            return 1;
        return 2;
    };

    const int xMode = classifyMode(linkX, xFormula, QString("x"), QString("x1"));
    const int yMode = classifyMode(linkY, yFormula, QString("y"), QString("y1"));

    child->setLinkedParentLayer(parentLayer, xMode, xFormula, yMode, yFormula);
    syncChildOverlayAndInsetGeometries();
    if (Plot *cPlot = child->plotWidget()) {
        cPlot->updateLayout();
        cPlot->replot();
    }
    installLayerEventFilters(child);
    setActiveGraph(parentLayer);
    enforceLayerZOrder();
    refreshLayerButtonBadges();
    emit modifiedPlot();
    return child;
}

Graph *MultiLayer::addAxisLayer(AxisLayerPreset preset, Graph *parentLayer)
{
    if (!parentLayer)
        parentLayer = active_graph ? active_graph.data() : layer(1);

    const LayoutAt100 at100(this);
    if (preset == AxisStandardBottomLeft || !parentLayer) {
        const QRect refGeo = parentLayer
                ? parentLayer->geometry()
                : (canvas ? QRect(0, 0, canvas->width(), canvas->height())
                          : QRect(0, 0, graph_width, graph_height));
        Graph *child = addLayer(refGeo.x(), refGeo.y(), refGeo.width(), refGeo.height());
        if (!child)
            return nullptr;
        child->enableAxis(QwtPlot::xBottom, true);
        child->enableAxis(QwtPlot::yLeft, true);
        child->setAxisBackboneVisible(QwtPlot::xBottom, true);
        child->setAxisBackboneVisible(QwtPlot::yLeft, true);
        if (Plot *cPlot = child->plotWidget()) {
            if (QwtScaleDraw *sdB = cPlot->axisScaleDraw(QwtPlot::xBottom))
                sdB->enableComponent(QwtAbstractScaleDraw::Labels, true);
            if (QwtScaleDraw *sdL = cPlot->axisScaleDraw(QwtPlot::yLeft))
                sdL->enableComponent(QwtAbstractScaleDraw::Labels, true);
            cPlot->updateLayout();
            cPlot->replot();
        }
        installLayerEventFilters(child);
        setActiveGraph(child);
        enforceLayerZOrder();
        refreshLayerButtonBadges();
        emit modifiedPlot();
        return child;
    }

    if (preset == AxisLinkedTopX || preset == AxisLinkedRightY || preset == AxisLinkedTopRight) {
        const bool linkX = (preset == AxisLinkedTopX || preset == AxisLinkedTopRight);
        const bool linkY = (preset == AxisLinkedRightY || preset == AxisLinkedTopRight);
        Graph *child = addLinkedLayer(parentLayer, linkX, linkY, QStringLiteral("x"),
                                      QStringLiteral("y"));
        if (child) {
            setActiveGraph(child);
            enforceLayerZOrder();
            refreshLayerButtonBadges();
            emit modifiedPlot();
        }
        return child;
    }

    const QRect pGeo = parentLayer->geometry();
    Graph *child = addLayer(pGeo.x(), pGeo.y(), pGeo.width(), pGeo.height());
    if (!child)
        return nullptr;

    const bool useTop = (preset == AxisIndependentTopX || preset == AxisIndependentTopRight);
    const bool useRight = (preset == AxisIndependentRightY || preset == AxisIndependentTopRight);
    configureOverlayAxisLayer(parentLayer, child, useTop, useRight, useTop, useRight);

    Plot *pPlot = parentLayer->plotWidget();
    Plot *cPlot = child->plotWidget();
    if (pPlot && cPlot) {
        pPlot->updateLayout();
        const QRect pCanvas = pPlot->plotLayout()->canvasRect();
        if (pCanvas.width() >= 20 && pCanvas.height() >= 20) {
            const QRect targetInner = pCanvas.translated(parentLayer->pos());
            for (int pass = 0; pass < 2; ++pass) {
                cPlot->updateLayout();
                const QRect cCanvas = cPlot->plotLayout()->canvasRect();
                const int cL = qMax(0, cCanvas.left());
                const int cT = qMax(0, cCanvas.top());
                const int cR = qMax(0, cPlot->width() - (cCanvas.left() + cCanvas.width()));
                const int cB = qMax(0, cPlot->height() - (cCanvas.top() + cCanvas.height()));
                const QRect targetGeo(targetInner.left() - cL, targetInner.top() - cT,
                                      qMax(40, targetInner.width() + cL + cR),
                                      qMax(40, targetInner.height() + cT + cB));
                if (child->geometry() != targetGeo) {
                    child->setGeometry(targetGeo);
                    cPlot->resize(targetGeo.size());
                }
            }
        }
        cPlot->updateLayout();
        cPlot->replot();
    }

    installLayerEventFilters(child);
    setActiveGraph(child);
    enforceLayerZOrder();
    refreshLayerButtonBadges();
    emit modifiedPlot();
    return child;
}

namespace {
bool isLogAxis(Graph *g, int axis)
{
    return dynamic_cast<const QwtLog10ScaleEngine *>(g->plotWidget()->axisScaleEngine(axis))
            != nullptr;
}

//! True if tick labels of \a a also describe positions along the same axis of \a b, once both
//! have the same range.
bool axesReadAlike(Graph *a, Graph *b, int axis)
{
    const Graph::AxisBreakSpec ba = a->axisBreak(axis), bb = b->axisBreak(axis);
    const QwtScaleDiv *da = a->plotWidget()->axisScaleDiv(axis);
    const QwtScaleDiv *db = b->plotWidget()->axisScaleDiv(axis);
    return a->axesType().value(axis) == b->axesType().value(axis)
            && a->categoryLabels(axis) == b->categoryLabels(axis)
            && isLogAxis(a, axis) == isLogAxis(b, axis)
            && (da->lowerBound() > da->upperBound()) == (db->lowerBound() > db->upperBound())
            && a->hasWeibullProbabilityAxis(axis) == b->hasWeibullProbabilityAxis(axis)
            && a->customTickPositions(axis) == b->customTickPositions(axis)
            && a->customTickLabels(axis) == b->customTickLabels(axis)
            && a->getAxesFormulas().value(axis) == b->getAxesFormulas().value(axis)
            && a->tickDivideFactor(axis) == b->tickDivideFactor(axis)
            && a->tickPrefix(axis) == b->tickPrefix(axis)
            && a->tickSuffix(axis) == b->tickSuffix(axis)
            && ba.enabled == bb.enabled
            && (!ba.enabled || (ba.breakFrom == bb.breakFrom && ba.breakTo == bb.breakTo));
}
} // namespace

bool MultiLayer::shareInnerAxes(int cols, bool shareX, bool shareY)
{
    cols = qMax(1, cols);
    QList<Graph *> panels;
    for (Graph *gr : layersList()) {
        if (gr && gr->plotWidget() && !gr->linkedParentLayer() && !isInsetLayer(gr))
            panels << gr;
    }

    bool allShared = true;
    auto share = [&](const QList<Graph *> &group, int axis) {
        if (group.size() < 2)
            return;
        double lo = 0.0, hi = 0.0;
        bool sameRange = true;
        for (int i = 0; i < group.size(); ++i) {
            if (!axesReadAlike(group.first(), group[i], axis)) {
                allShared = false;
                return;
            }
            const QwtScaleDiv *div = group[i]->plotWidget()->axisScaleDiv(axis);
            const double l = qMin(div->lowerBound(), div->upperBound());
            const double h = qMax(div->lowerBound(), div->upperBound());
            if (i > 0) {
                const double eps = 1e-9 * qMax(hi - lo, h - l);
                sameRange = sameRange && std::fabs(l - lo) <= eps && std::fabs(h - hi) <= eps;
            }
            lo = i ? qMin(lo, l) : l;
            hi = i ? qMax(hi, h) : h;
        }
        for (Graph *gr : group) {
            if (sameRange) {
                // Only the outer panel shows numbers: a panel must not rescale alone later on.
                // Categories have their own range.
                const QwtScaleDiv keep = *gr->plotWidget()->axisScaleDiv(axis);
                if (gr->axesType().value(axis) != Graph::AxisType::Txt) {
                    gr->setAxisUserLocked(axis, true);
                    gr->plotWidget()->setAxisScaleDiv(axis, keep);
                }
                continue;
            }
            const Plot *pl = gr->plotWidget();
            const QwtScaleDiv *div = pl->axisScaleDiv(axis);
            gr->setScale(axis, lo, hi, 0.0, pl->axisMaxMajor(axis), pl->axisMaxMinor(axis),
                         isLogAxis(gr, axis) ? 1 : 0, div->lowerBound() > div->upperBound());
            gr->replot();
        }
        // The outer panel is the first one of a row and the last one of a column.
        for (Graph *gr : group) {
            if (gr == (axis == QwtPlot::yLeft ? group.first() : group.last()))
                continue;
            gr->setTickLabelsOnAxis(axis, false);
            gr->setAxisTitleAuto(axis, false);
            gr->setAxisTitle(axis, QString());
        }
    };
    auto hasAxis = [](Graph *gr, int axis) {
        return gr->plotWidget()->axisEnabled(axis) && !gr->hasColorScaleOnAxis(axis);
    };
    if (shareY) {
        for (int first = 0; first < panels.size(); first += cols) {
            QList<Graph *> row;
            for (Graph *gr : panels.mid(first, cols)) {
                if (hasAxis(gr, QwtPlot::yLeft))
                    row << gr;
            }
            share(row, QwtPlot::yLeft);
        }
    }
    if (shareX) {
        for (int c = 0; c < cols; ++c) {
            QList<Graph *> column;
            for (int i = c; i < panels.size(); i += cols) {
                if (hasAxis(panels[i], QwtPlot::xBottom))
                    column << panels[i];
            }
            share(column, QwtPlot::xBottom);
        }
    }
    return allShared;
}

bool MultiLayer::isInsetLayer(const Graph *g) const
{
    return g && d_inset_specs.contains(const_cast<Graph *>(g));
}

Graph *MultiLayer::insetSourceLayer(const Graph *g) const
{
    if (!g)
        return nullptr;
    auto it = d_inset_specs.constFind(const_cast<Graph *>(g));
    return (it != d_inset_specs.constEnd()) ? it.value().sourceLayer.data() : nullptr;
}

QRectF MultiLayer::insetNormGeo(const Graph *g) const
{
    if (!g)
        return QRectF();
    auto it = d_inset_specs.constFind(const_cast<Graph *>(g));
    return (it != d_inset_specs.constEnd()) ? it.value().normGeo : QRectF();
}

QRectF MultiLayer::insetZoomDataRect(const Graph *g) const
{
    if (!g)
        return QRectF();
    auto it = d_inset_specs.constFind(const_cast<Graph *>(g));
    return (it != d_inset_specs.constEnd()) ? it.value().zoomDataRect : QRectF();
}

bool MultiLayer::insetShowConnectors(const Graph *g) const
{
    if (!g)
        return false;
    auto it = d_inset_specs.constFind(const_cast<Graph *>(g));
    return (it != d_inset_specs.constEnd()) ? it.value().showConnectors : false;
}

void MultiLayer::setInsetShowConnectors(Graph *insetLayer, bool show)
{
    if (!insetLayer || !d_inset_specs.contains(insetLayer))
        return;
    if (d_inset_specs[insetLayer].showConnectors == show)
        return;
    d_inset_specs[insetLayer].showConnectors = show;
    if (canvas)
        canvas->update();
    update();
    emit modifiedPlot();
}

int MultiLayer::resolveInsetYAxis(const Graph *insetLayer, const Graph *sourceLayer) const
{
    if (insetLayer) {
        auto it = d_inset_specs.constFind(const_cast<Graph *>(insetLayer));
        if (it != d_inset_specs.constEnd()) {
            if (it.value().yAxis == QwtPlot::yRight)
                return QwtPlot::yRight;
            if (!sourceLayer)
                sourceLayer = it.value().sourceLayer.data();
        }
    }
    auto inspectGraph = [](const Graph *g) -> int {
        if (!g)
            return -1;
        bool hasL = false, hasR = false;
        for (int k = 0; k < g->curves(); ++k) {
            const int cType = const_cast<Graph *>(g)->curveType(k);
            if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
                continue;
            const QwtPlotCurve *cv = g->curve(k);
            if (!cv || !cv->isVisible())
                continue;
            if (cv->yAxis() == QwtPlot::yRight)
                hasR = true;
            else
                hasL = true;
        }
        if (hasR && !hasL)
            return QwtPlot::yRight;
        return hasL ? QwtPlot::yLeft : -1;
    };
    const int fromInset = inspectGraph(insetLayer);
    if (fromInset >= 0)
        return fromInset;
    const int fromSrc = inspectGraph(sourceLayer);
    return (fromSrc >= 0) ? fromSrc : QwtPlot::yLeft;
}

void MultiLayer::setInsetZoomDataRect(Graph *insetLayer, const QRectF &roi)
{
    if (!insetLayer || !d_inset_specs.contains(insetLayer))
        return;
    const QRectF norm = roi.normalized();
    if (norm.isNull())
        return;

    Plot *inPlot = insetLayer->plotWidget();
    Graph *srcLayer = d_inset_specs[insetLayer].sourceLayer.data();
    Plot *srcPlot = srcLayer ? srcLayer->plotWidget() : nullptr;

    d_inset_specs[insetLayer].zoomDataRect = norm;
    insetLayer->enableAutoscaling(false);

    auto scaleTypeForAxis = [&](int axisId) -> int {
        if (inPlot && Plot::isLog10ScaleEngine(inPlot->axisScaleEngine(axisId)))
            return 1;
        if (srcPlot && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(axisId)))
            return 1;
        return 0;
    };
    auto invertedForAxis = [&](int axisId) -> bool {
        if (inPlot && inPlot->axisScaleEngine(axisId))
            return inPlot->axisScaleEngine(axisId)->testAttribute(QwtScaleEngine::Inverted);
        if (srcPlot && srcPlot->axisScaleEngine(axisId))
            return srcPlot->axisScaleEngine(axisId)->testAttribute(QwtScaleEngine::Inverted);
        return false;
    };

    const int targetYAxis = resolveInsetYAxis(insetLayer, srcLayer);
    const int xType = scaleTypeForAxis(QwtPlot::xBottom);
    const int yType = scaleTypeForAxis(targetYAxis);
    const bool xInv = invertedForAxis(QwtPlot::xBottom);
    const bool yInv = invertedForAxis(targetYAxis);

    if (norm.width() > 0.0) {
        const double xLo = qMin(norm.left(), norm.right());
        const double xHi = qMax(norm.left(), norm.right());
        if (xType != 1 || (xLo > 0.0 && xHi > xLo)) {
            const int inXMaj = (insetLayer->width() < 105) ? 2 : 3;
            insetLayer->setScale(QwtPlot::xBottom, xLo, xHi, 0.0, inXMaj, 1, xType, xInv);
            insetLayer->setScale(QwtPlot::xTop, xLo, xHi, 0.0, inXMaj, 1, xType, xInv);
        }
    }
    if (norm.height() > 0.0) {
        const double yLo = qMin(norm.top(), norm.bottom());
        const double yHi = qMax(norm.top(), norm.bottom());
        if (yType != 1 || (yLo > 0.0 && yHi > yLo)) {
            insetLayer->setScale(targetYAxis, yLo, yHi, 0.0, 3, 1, yType, yInv);
            const int otherYAxis =
                    (targetYAxis == QwtPlot::yRight) ? QwtPlot::yLeft : QwtPlot::yRight;
            bool hasOtherY = false;
            for (int k = 0; k < insetLayer->curves(); ++k) {
                const int cType = insetLayer->curveType(k);
                if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
                    continue;
                if (const QwtPlotCurve *cv = insetLayer->curve(k)) {
                    if (cv->isVisible() && cv->yAxis() == otherYAxis) {
                        hasOtherY = true;
                        break;
                    }
                }
            }
            if (!hasOtherY)
                insetLayer->setScale(otherYAxis, yLo, yHi, 0.0, 3, 1, yType, yInv);
        }
    }
    if (inPlot) {
        inPlot->updateAxes();
        inPlot->updateLayout();
        inPlot->replot();
    }
    syncCanvasOverlayVisibility();
    if (canvas)
        canvas->update();
    update();
    emit modifiedPlot();
}

Graph *MultiLayer::addInsetLayer(Graph *sourceLayer, const QRectF &roiDataRect, bool showConnectors)
{
    if (!sourceLayer)
        sourceLayer = active_graph ? active_graph.data() : layer(1);
    if (!sourceLayer)
        return addLayer();
    const LayoutAt100 at100(this); // the sizes below are pixels of the page at 100 %

    Plot *srcPlot = sourceLayer->plotWidget();

    bool hasLeftY = false;
    bool hasRightY = false;
    for (int k = 0; k < sourceLayer->curves(); ++k) {
        const int cType = sourceLayer->curveType(k);
        if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
            continue;
        QwtPlotCurve *cv = sourceLayer->curve(k);
        if (!cv || !cv->isVisible())
            continue;
        if (cv->yAxis() == QwtPlot::yRight)
            hasRightY = true;
        else
            hasLeftY = true;
    }

    auto scanYInXWindowForAxis = [&](int targetYAxis, double xMin, double xMax, double &yMinOut,
                                      double &yMaxOut) -> bool {
        bool hasY = false;
        yMinOut = 0.0;
        yMaxOut = 0.0;
        auto considerY = [&](double yv) {
            if (!std::isfinite(yv))
                return;
            if (!hasY) {
                yMinOut = yMaxOut = yv;
                hasY = true;
            } else {
                if (yv < yMinOut)
                    yMinOut = yv;
                if (yv > yMaxOut)
                    yMaxOut = yv;
            }
        };
        auto scanCurve = [&](int cIdx) {
            if (cIdx < 0 || cIdx >= sourceLayer->curves())
                return;
            const int cType = sourceLayer->curveType(cIdx);
            if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
                return;
            QwtPlotCurve *cv = sourceLayer->curve(cIdx);
            if (!cv || !cv->isVisible())
                return;
            if (targetYAxis >= 0 && cv->yAxis() != targetYAxis)
                return;
            const int n = cv->dataSize();
            for (int k = 0; k < n; ++k) {
                const double xv = cv->x(k);
                const double yv = cv->y(k);
                if (std::isfinite(xv) && xv >= xMin && xv <= xMax)
                    considerY(yv);
                if (k + 1 < n) {
                    const double xNext = cv->x(k + 1);
                    const double yNext = cv->y(k + 1);
                    if (std::isfinite(xv) && std::isfinite(xNext) && std::isfinite(yv)
                        && std::isfinite(yNext) && xNext != xv) {
                        const double segLo = qMin(xv, xNext);
                        const double segHi = qMax(xv, xNext);
                        if (xMin >= segLo && xMin <= segHi) {
                            const double t = (xMin - xv) / (xNext - xv);
                            considerY(yv + t * (yNext - yv));
                        }
                        if (xMax >= segLo && xMax <= segHi) {
                            const double t = (xMax - xv) / (xNext - xv);
                            considerY(yv + t * (yNext - yv));
                        }
                    }
                }
            }
            if (auto *dc = dynamic_cast<DataCurve *>(cv)) {
                for (DataCurve *ebBase : dc->errorBarsList()) {
                    auto *eb = dynamic_cast<QwtErrorPlotCurve *>(ebBase);
                    if (!eb || !eb->isVisible() || eb->direction() != QwtErrorPlotCurve::Vertical)
                        continue;
                    const int en = qMin(n, eb->dataSize());
                    for (int k = 0; k < en; ++k) {
                        const double xv = cv->x(k);
                        const double yv = cv->y(k);
                        const double ev = eb->errorValue(k);
                        if (std::isfinite(xv) && xv >= xMin && xv <= xMax && std::isfinite(yv)
                            && std::isfinite(ev)) {
                            if (eb->minusSide())
                                considerY(yv - ev);
                            if (eb->plusSide())
                                considerY(yv + ev);
                        }
                    }
                }
            }
        };

        for (int k = 0; k < sourceLayer->curves(); ++k)
            scanCurve(k);
        return hasY;
    };
    int primaryYAxis = hasLeftY ? QwtPlot::yLeft : (hasRightY ? QwtPlot::yRight : QwtPlot::yLeft);
    if (hasRightY) {
        const Graph::GraphSelection sel = sourceLayer->currentSelection();
        if (sel.kind == Graph::GraphSelection::Curve && sel.primaryId >= 0
            && sel.primaryId < sourceLayer->curves()) {
            if (const QwtPlotCurve *selCv = sourceLayer->curve(sel.primaryId)) {
                if (selCv->yAxis() == QwtPlot::yRight)
                    primaryYAxis = QwtPlot::yRight;
            }
        }
    }
    auto scanYInXWindow = [&](double xMin, double xMax, double &yMinOut, double &yMaxOut) -> bool {
        return scanYInXWindowForAxis(primaryYAxis, xMin, xMax, yMinOut, yMaxOut);
    };

    auto fallbackAxisSubRange = [&](int axisId, double frac0, double frac1, double &loOut,
                                    double &hiOut) {
        double aLo = 0.0;
        double aHi = 1.0;
        if (srcPlot) {
            if (const QwtScaleDiv *sd = srcPlot->axisScaleDiv(axisId)) {
                aLo = qMin(sd->lowerBound(), sd->upperBound());
                aHi = qMax(sd->lowerBound(), sd->upperBound());
            }
        }
        if (!(aHi > aLo)) {
            aLo = 0.0;
            aHi = 1.0;
        }
        if (srcPlot && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(axisId)) && aLo > 0.0
            && aHi > aLo) {
            const double l0 = std::log10(aLo);
            const double l1 = std::log10(aHi);
            loOut = std::pow(10.0, l0 + frac0 * (l1 - l0));
            hiOut = std::pow(10.0, l0 + frac1 * (l1 - l0));
        } else {
            loOut = aLo + frac0 * (aHi - aLo);
            hiOut = aLo + frac1 * (aHi - aLo);
        }
    };

    QRectF effectiveRoi = roiDataRect;
    if (effectiveRoi.isEmpty()) {
        if (RoiGadgetTool *roiTool = dynamic_cast<RoiGadgetTool *>(sourceLayer->activeTool())) {
            const QRectF r = roiTool->roiRect();
            if (!r.isNull())
                effectiveRoi = r.normalized();
        } else if (sourceLayer->rangeSelectorsEnabled()) {
            // the inset shows a region of the graph: the range at its shown (offset) position
            const double shift = PlotCurve::shownPoint(
                    sourceLayer->curve(sourceLayer->selectedCurveTitle()), 0.0, 0.0).x();
            const double x0 = sourceLayer->selectedXStartValue() + shift;
            const double x1 = sourceLayer->selectedXEndValue() + shift;
            const double xMin = qMin(x0, x1);
            const double xMax = qMax(x0, x1);
            if (xMax > xMin) {
                double yMin = 0.0, yMax = 0.0;
                if (scanYInXWindow(xMin, xMax, yMin, yMax)) {
                    const bool logY = srcPlot
                            && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(primaryYAxis));
                    double yLo = yMin;
                    double yHi = yMax;
                    if (logY && yMin > 0.0 && yMax > 0.0) {
                        const double ly0 = std::log10(yMin);
                        const double ly1 = std::log10(yMax);
                        const double lSpan = qMax(0.05, ly1 - ly0);
                        yLo = std::pow(10.0, ly0 - 0.08 * lSpan);
                        yHi = std::pow(10.0, ly1 + 0.08 * lSpan);
                    } else {
                        const double padY = (yMax > yMin) ? 0.08 * (yMax - yMin)
                                                          : (yMax != 0.0 ? qAbs(yMax) * 0.05 : 1e-6);
                        yLo = yMin - padY;
                        yHi = yMax + padY;
                    }
                    effectiveRoi = QRectF(QPointF(xMin, yLo), QPointF(xMax, yHi));
                } else {
                    double fy0 = 0.0, fy1 = 1.0;
                    fallbackAxisSubRange(primaryYAxis, 0.30, 0.70, fy0, fy1);
                    effectiveRoi = QRectF(QPointF(xMin, fy0), QPointF(xMax, fy1));
                }
            }
        }
    }

    if (!effectiveRoi.isEmpty() && hasRightY && hasLeftY && srcPlot) {
        const Graph::GraphSelection sel = sourceLayer->currentSelection();
        const bool explicitLeftSel = (sel.kind == Graph::GraphSelection::Curve && sel.primaryId >= 0
                                      && sel.primaryId < sourceLayer->curves()
                                      && sourceLayer->curve(sel.primaryId)
                                      && sourceLayer->curve(sel.primaryId)->yAxis()
                                              == QwtPlot::yLeft);
        if (!explicitLeftSel) {
            const QwtScaleDiv *lDiv = srcPlot->axisScaleDiv(QwtPlot::yLeft);
            const QwtScaleDiv *rDiv = srcPlot->axisScaleDiv(QwtPlot::yRight);
            if (lDiv && rDiv) {
                const double lLo = qMin(lDiv->lowerBound(), lDiv->upperBound());
                const double lHi = qMax(lDiv->lowerBound(), lDiv->upperBound());
                const double rLo = qMin(rDiv->lowerBound(), rDiv->upperBound());
                const double rHi = qMax(rDiv->lowerBound(), rDiv->upperBound());
                const double roiLo = qMin(effectiveRoi.top(), effectiveRoi.bottom());
                const double roiHi = qMax(effectiveRoi.top(), effectiveRoi.bottom());
                const double roiMid = 0.5 * (roiLo + roiHi);
                const bool inRight = (roiHi >= rLo && roiLo <= rHi)
                        && (roiMid >= rLo && roiMid <= rHi);
                const bool outLeft = (roiHi < lLo || roiLo > lHi)
                        || (roiMid < lLo || roiMid > lHi);
                if (inRight && outLeft)
                    primaryYAxis = QwtPlot::yRight;
            }
        }
    }

    if (effectiveRoi.isEmpty()) {
            double dataXMin = 0.0, dataXMax = 0.0;
            bool hasDataX = false;
            for (int k = 0; k < sourceLayer->curves(); ++k) {
                const int cType = sourceLayer->curveType(k);
                if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
                    continue;
                QwtPlotCurve *cv = sourceLayer->curve(k);
                if (!cv || !cv->isVisible())
                    continue;
                const int n = cv->dataSize();
                for (int p = 0; p < n; ++p) {
                    const double xv = cv->x(p);
                    if (!std::isfinite(xv))
                        continue;
                    if (!hasDataX) {
                        dataXMin = dataXMax = xv;
                        hasDataX = true;
                    } else {
                        if (xv < dataXMin)
                            dataXMin = xv;
                        if (xv > dataXMax)
                            dataXMax = xv;
                    }
                }
            }

            double zX0 = 0.0, zX1 = 1.0;
            const bool logX = srcPlot
                    && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(QwtPlot::xBottom));
            if (hasDataX && dataXMax > dataXMin) {
                if (logX && dataXMin > 0.0) {
                    const double l0 = std::log10(dataXMin);
                    const double l1 = std::log10(dataXMax);
                    zX0 = std::pow(10.0, l0 + 0.30 * (l1 - l0));
                    zX1 = std::pow(10.0, l0 + 0.70 * (l1 - l0));
                } else {
                    zX0 = dataXMin + 0.30 * (dataXMax - dataXMin);
                    zX1 = dataXMin + 0.70 * (dataXMax - dataXMin);
                }
            } else {
                fallbackAxisSubRange(QwtPlot::xBottom, 0.30, 0.70, zX0, zX1);
            }

            double yMin = 0.0, yMax = 0.0;
            double zY0 = 0.0, zY1 = 1.0;
            const bool logY = srcPlot
                    && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(primaryYAxis));
            if (scanYInXWindow(zX0, zX1, yMin, yMax)) {
                if (logY && yMin > 0.0 && yMax > 0.0) {
                    const double ly0 = std::log10(yMin);
                    const double ly1 = std::log10(yMax);
                    const double lSpan = qMax(0.05, ly1 - ly0);
                    zY0 = std::pow(10.0, ly0 - 0.08 * lSpan);
                    zY1 = std::pow(10.0, ly1 + 0.08 * lSpan);
                } else {
                    const double padY = (yMax > yMin) ? 0.08 * (yMax - yMin)
                                                      : (yMax != 0.0 ? qAbs(yMax) * 0.08 : 1e-6);
                    zY0 = yMin - padY;
                    zY1 = yMax + padY;
                }
            } else {
                fallbackAxisSubRange(primaryYAxis, 0.30, 0.70, zY0, zY1);
            }
            effectiveRoi = QRectF(QPointF(zX0, zY0), QPointF(zX1, zY1)).normalized();
    }

    const QRect srcGeo = sourceLayer->geometry();
    QRectF initialNormGeo(0.54, 0.08, 0.38, 0.38);
    int iw = qMax(40, qRound(initialNormGeo.width() * srcGeo.width()));
    int ih = qMax(40, qRound(initialNormGeo.height() * srcGeo.height()));
    int ix = srcGeo.x() + qRound(initialNormGeo.x() * srcGeo.width());
    int iy = srcGeo.y() + qRound(initialNormGeo.y() * srcGeo.height());
    QRect pCanvasBound;
    //! Finds the free place for an inset of one of the given sizes: sets ix, iy, iw and ih.
    std::function<void(const QVector<QSize> &)> findPlace;
    QVector<QRect> occupied; // legend, text and other insets
    if (srcPlot) {
        srcPlot->updateLayout();
        const QRect pCanvas = srcPlot->plotLayout()->canvasRect().translated(srcGeo.topLeft());
        pCanvasBound = pCanvas;
        if (pCanvas.width() > 60 && pCanvas.height() > 60) {
            const int baseMinW = hasRightY ? qMin(qMax(60, pCanvas.width() - 12), 165)
                                           : qMin(qMax(60, pCanvas.width() - 12), 125);
            const int baseMinH = hasRightY ? qMin(qMax(50, pCanvas.height() - 12), 115)
                                           : qMin(qMax(50, pCanvas.height() - 12), 90);
            const double wFrac = hasRightY ? 0.44 : 0.40;
            const double hFrac = hasRightY ? 0.42 : 0.40;
            const int baseW =
                    qBound(baseMinW, qRound(wFrac * pCanvas.width()), qMax(baseMinW, pCanvas.width() - 12));
            const int baseH =
                    qBound(baseMinH, qRound(hFrac * pCanvas.height()), qMax(baseMinH, pCanvas.height() - 12));
            iw = baseW;
            ih = baseH;
            ix = qMax(pCanvas.left() + 8, pCanvas.right() - iw - 8);
            iy = qBound(pCanvas.top() + 6, pCanvas.top() + 8,
                        qMax(pCanvas.top() + 6, pCanvas.bottom() - ih - 6));

            const QPoint cvOff = srcPlot->canvas()
                    ? srcPlot->canvas()->mapTo(sourceLayer, QPoint(0, 0)) + srcGeo.topLeft()
                    : pCanvas.topLeft();

            QVector<QRect> avoidLegendAndMarkers;
            if (Legend *srcLeg = sourceLayer->legend(); srcLeg && srcLeg->isVisible()) {
                avoidLegendAndMarkers.append(srcLeg->rect().translated(cvOff));
            }
            for (int mk : sourceLayer->textMarkerKeys()) {
                if (Legend *tm = sourceLayer->textMarker(mk); tm && tm->isVisible())
                    avoidLegendAndMarkers.append(tm->rect().translated(cvOff));
            }
            QVector<QRect> avoidInsets;
            for (auto it = d_inset_specs.constBegin(); it != d_inset_specs.constEnd(); ++it) {
                if (it.value().sourceLayer == sourceLayer && it.key() && it.key()->isVisible())
                    avoidInsets.append(it.key()->geometry());
            }
            QRect roiRectPx;
            if (!effectiveRoi.isNull()) {
                const QwtScaleMap xm = srcPlot->canvasMap(QwtPlot::xBottom);
                const QwtScaleMap ym = srcPlot->canvasMap(primaryYAxis);
                const double rx0 = xm.xTransform(effectiveRoi.left()) + cvOff.x();
                const double rx1 = xm.xTransform(effectiveRoi.right()) + cvOff.x();
                const double ry0 = ym.xTransform(effectiveRoi.top()) + cvOff.y();
                const double ry1 = ym.xTransform(effectiveRoi.bottom()) + cvOff.y();
                if (std::isfinite(rx0) && std::isfinite(rx1) && std::isfinite(ry0)
                    && std::isfinite(ry1)) {
                    roiRectPx = QRect(QPoint(qRound(qMin(rx0, rx1)), qRound(qMin(ry0, ry1))),
                                      QPoint(qRound(qMax(rx0, rx1)), qRound(qMax(ry0, ry1))))
                                        .normalized();
                }
            }

            QVector<QPointF> dataSamples;
            for (int k = 0; k < sourceLayer->curves(); ++k) {
                QwtPlotCurve *qc = sourceLayer->curve(k);
                if (!qc || !qc->isVisible() || qc->dataSize() <= 0)
                    continue;
                const QwtScaleMap xm = srcPlot->canvasMap(qc->xAxis());
                const QwtScaleMap ym = srcPlot->canvasMap(qc->yAxis());
                const int n = qc->dataSize();
                const int stride = qMax(1, n / 600);
                QPointF prevPt;
                bool hasPrev = false;
                for (int i = 0; i < n; i += stride) {
                    const double px = xm.xTransform(qc->x(i)) + cvOff.x();
                    const double py = ym.xTransform(qc->y(i)) + cvOff.y();
                    if (!std::isfinite(px) || !std::isfinite(py)) {
                        hasPrev = false;
                        continue;
                    }
                    const QPointF cur(px, py);
                    dataSamples.append(cur);
                    if (hasPrev && qc->style() != QwtPlotCurve::NoCurve) {
                        const double segLen = std::hypot(cur.x() - prevPt.x(), cur.y() - prevPt.y());
                        const int steps = qMin(24, int(segLen / 10.0));
                        for (int s = 1; s < steps; ++s) {
                            const double t = double(s) / double(steps);
                            dataSamples.append(QPointF(prevPt.x() + t * (cur.x() - prevPt.x()),
                                                       prevPt.y() + t * (cur.y() - prevPt.y())));
                        }
                    }
                    prevPt = cur;
                    hasPrev = true;
                }
            }

            const int minCompactW = hasRightY ? qMin(baseW, qMax(60, qMin(132, pCanvas.width() - 12)))
                                              : qMin(baseW, qMax(60, qMin(108, pCanvas.width() - 12)));
            const int minCompactH = hasRightY ? qMin(baseH, qMax(50, qMin(94, pCanvas.height() - 12)))
                                              : qMin(baseH, qMax(50, qMin(78, pCanvas.height() - 12)));
            QVector<QSize> sizeCandidates;
            sizeCandidates << QSize(baseW, baseH);
            for (double scale : { 0.85, 0.72 }) {
                const int cw = qMax(minCompactW, qRound(baseW * scale));
                const int ch = qMax(minCompactH, qRound(baseH * scale));
                const QSize sz(cw, ch);
                if (!sizeCandidates.contains(sz))
                    sizeCandidates << sz;
            }

            occupied = avoidLegendAndMarkers + avoidInsets;
            findPlace = [=, &ix, &iy, &iw, &ih](const QVector<QSize> &sizeCandidates) {
                qint64 bestScore = std::numeric_limits<qint64>::max();
                for (int si = 0; si < sizeCandidates.size(); ++si) {
                    const int candW = sizeCandidates[si].width();
                    const int candH = sizeCandidates[si].height();
                    const int xLeft = pCanvas.left() + 8;
                    const int xRight = qMax(xLeft, pCanvas.right() - candW - 8);
                    const int yTop = qBound(pCanvas.top() + 6, pCanvas.top() + 8,
                                            qMax(pCanvas.top() + 6, pCanvas.bottom() - candH - 6));
                    const int yBottom = qMax(yTop, pCanvas.bottom() - candH - 8);

                    QVector<QPoint> candidates;
                    candidates << QPoint(xRight, yTop) << QPoint(xLeft, yTop) << QPoint(xRight, yBottom)
                               << QPoint(xLeft, yBottom)
                               << QPoint((xLeft + xRight) / 2, yTop)
                               << QPoint((xLeft + xRight) / 2, yBottom)
                               << QPoint(xLeft, (yTop + yBottom) / 2)
                               << QPoint(xRight, (yTop + yBottom) / 2);
                    const int gxCount = 7;
                    const int gyCount = 7;
                    for (int gy = 0; gy < gyCount; ++gy) {
                        for (int gx = 0; gx < gxCount; ++gx) {
                            const int cx = xLeft
                                    + qRound((double(gx) / double(qMax(1, gxCount - 1)))
                                             * double(qMax(0, xRight - xLeft)));
                            const int cy = yTop
                                    + qRound((double(gy) / double(qMax(1, gyCount - 1)))
                                             * double(qMax(0, yBottom - yTop)));
                            candidates.append(QPoint(cx, cy));
                        }
                    }

                    for (int ci = 0; ci < candidates.size(); ++ci) {
                        const QPoint cPos = candidates[ci];
                        const QRect cand(cPos.x(), cPos.y(), candW, candH);
                        qint64 score = qint64(si) * 50;
                        for (const QRect &ar : avoidLegendAndMarkers) {
                            const QRect inter = cand.intersected(ar.adjusted(-6, -6, 6, 6));
                            if (!inter.isEmpty())
                                score += 100000 + qint64(inter.width()) * qint64(inter.height()) * 800;
                        }
                        for (const QRect &ir : avoidInsets) {
                            const QRect inter = cand.intersected(ir.adjusted(-6, -6, 6, 6));
                            if (!inter.isEmpty())
                                score += 100000 + qint64(inter.width()) * qint64(inter.height()) * 800;
                        }
                        if (!roiRectPx.isEmpty()) {
                            const QRect inter = cand.intersected(roiRectPx);
                            if (!inter.isEmpty())
                                score += qint64(inter.width()) * qint64(inter.height()) * 25;
                        }
                        const QRectF hitZone(cand.adjusted(-5, -5, 5, 5));
                        qint64 curveHits = 0;
                        for (const QPointF &pt : dataSamples) {
                            if (hitZone.contains(pt))
                                ++curveHits;
                        }
                        score += curveHits * 5000;
                        score += qint64(ci);
                        if (score < bestScore) {
                            bestScore = score;
                            ix = cPos.x();
                            iy = cPos.y();
                            iw = candW;
                            ih = candH;
                            if (score == 0)
                                break;
                        }
                    }
                    if (bestScore < 500)
                        break;
                }
            };
            findPlace(sizeCandidates);

            if (srcGeo.width() >= 20 && srcGeo.height() >= 20) {
                initialNormGeo = QRectF(double(ix - srcGeo.x()) / double(srcGeo.width()),
                                        double(iy - srcGeo.y()) / double(srcGeo.height()),
                                        double(iw) / double(srcGeo.width()),
                                        double(ih) / double(srcGeo.height()));
            }
        }
    }

    const bool prevSync = d_syncing_inset_geometries;
    d_syncing_inset_geometries = true;

    Graph *inset = addLayer(ix, iy, iw, ih);
    if (!inset) {
        d_syncing_inset_geometries = prevSync;
        return nullptr;
    }

    InsetSpec spec;
    spec.sourceLayer = QPointer<Graph>(sourceLayer);
    spec.normGeo = initialNormGeo;
    spec.zoomDataRect = effectiveRoi.normalized();
    spec.showConnectors = showConnectors;
    spec.yAxis = primaryYAxis;
    d_inset_specs[inset] = spec;

    inset->setIgnoreResizeEvents(true);
    if (!effectiveRoi.isNull()) {
        inset->enableAutoscaling(false);
    }
    inset->removeLegend();
    inset->setTitle("");
    inset->setBackgroundColor(QColor(Qt::white));
    inset->setCanvasBackground(QColor("#FFFFFF"));
    Plot::setFillColor(inset, QColor(Qt::white));
    inset->setAutoFillBackground(true);
    if (inset->plotWidget()) {
        inset->plotWidget()->setAutoFillBackground(true);
        inset->plotWidget()->setMargin(4);
    }

    for (int i = 0; i < sourceLayer->curves(); ++i) {
        QwtPlotItem *it = sourceLayer->plotItem(i);
        if (!it || it->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;
        const int cType = sourceLayer->curveType(i);
        if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
            continue;
        QwtPlotCurve *srcCurve = sourceLayer->curve(i);
        if (!srcCurve)
            continue;

        DataCurve *dc = dynamic_cast<DataCurve *>(srcCurve);
        if (dc && dc->table()) {
            if (inset->insertCurve(dc->table(), dc->xColumnName(), dc->yColumnName(), cType,
                                   dc->startRow(), dc->endRow(), false, dc->numbersInText())) {
                if (QwtPlotCurve *dstCurve = inset->curve(inset->curves() - 1)) {
                    dstCurve->setAxis(srcCurve->xAxis(), srcCurve->yAxis());
                    dstCurve->setPen(srcCurve->pen());
                    dstCurve->setSymbol(srcCurve->symbol());
                    dstCurve->setBrush(srcCurve->brush());
                    dstCurve->setStyle(srcCurve->style());
                    if (PlotCurve *dstPc = dynamic_cast<PlotCurve *>(dstCurve)) {
                        dstPc->setSymbolSkip(dc->symbolSkip());
                        dstPc->applyStackTransformOf(dc);
                    }
                    if (sourceLayer->fitCurvesList().contains(srcCurve))
                        inset->addFitCurve(dstCurve);
                }
            }
        } else if (auto *srcFc = dynamic_cast<FunctionCurve *>(srcCurve)) {
            const int n = srcFc->dataSize();
            if (n > 0) {
                auto *dstFc = new FunctionCurve(findMultiLayerApp(this), srcFc->functionType(),
                                                srcFc->title().text());
                dstFc->copy(srcFc);
                QVector<double> xv(n), yv(n);
                for (int j = 0; j < n; ++j) {
                    xv[j] = srcFc->x(j);
                    yv[j] = srcFc->y(j);
                }
                dstFc->setData(xv.constData(), yv.constData(), n);
                dstFc->setAxis(srcFc->xAxis(), srcFc->yAxis());
                dstFc->setPen(srcFc->pen());
                dstFc->setSymbol(srcFc->symbol());
                dstFc->setBrush(srcFc->brush());
                dstFc->setStyle(srcFc->style());
                dstFc->setSymbolSkip(srcFc->symbolSkip());
                dstFc->copyStackTransform(srcFc);
                inset->insertPlotItem(dstFc, Graph::Function);
                if (sourceLayer->fitCurvesList().contains(srcCurve))
                    inset->addFitCurve(dstFc);
            }
        } else {
            const int n = srcCurve->dataSize();
            if (n > 0) {
                const int safeType = (cType == Graph::Function) ? Graph::Line : cType;
                PlotCurve *pc = new PlotCurve(srcCurve->title().text());
                pc->setType(safeType);
                QVector<double> xv(n), yv(n);
                for (int j = 0; j < n; ++j) {
                    xv[j] = srcCurve->x(j);
                    yv[j] = srcCurve->y(j);
                }
                pc->setData(xv.constData(), yv.constData(), n);
                pc->setAxis(srcCurve->xAxis(), srcCurve->yAxis());
                pc->setPen(srcCurve->pen());
                pc->setSymbol(srcCurve->symbol());
                pc->setBrush(srcCurve->brush());
                pc->setStyle(srcCurve->style());
                if (PlotCurve *srcPc = dynamic_cast<PlotCurve *>(srcCurve)) {
                    pc->setSymbolSkip(srcPc->symbolSkip());
                    pc->copyStackTransform(srcPc);
                }
                inset->insertPlotItem(pc, safeType);
                if (sourceLayer->fitCurvesList().contains(srcCurve))
                    inset->addFitCurve(pc);
            }
        }
    }

    // Clone attached error bar curves onto the inset layer
    for (int i = 0; i < sourceLayer->curves(); ++i) {
        if (sourceLayer->curveType(i) != Graph::ErrorBars)
            continue;
        auto *srcErr = dynamic_cast<QwtErrorPlotCurve *>(sourceLayer->curve(i));
        if (!srcErr || !srcErr->table() || !srcErr->masterCurve())
            continue;
        if (inset->addErrorBars(srcErr->masterCurve()->title().text(), srcErr->table(),
                                srcErr->title().text(), srcErr->direction(),
                                qMax(1, srcErr->width()), srcErr->capLength(), srcErr->color(),
                                srcErr->throughSymbol(), srcErr->minusSide(),
                                srcErr->plusSide())) {
            if (QwtPlotCurve *dstErr = inset->curve(inset->curves() - 1)) {
                dstErr->setAxis(srcErr->xAxis(), srcErr->yAxis());
                dstErr->setVisible(srcErr->isVisible());
            }
        }
    }

    inset->removeLegend();
    const int srcTickPt = sourceLayer->axisFont(QwtPlot::yLeft).pointSize();
    const int insetTickPt = hasRightY
            ? qBound(7, (srcTickPt >= 16) ? (srcTickPt / 2) : 7, 10)
            : ((srcTickPt >= 20) ? qBound(9, srcTickPt / 2, 12) : 8);
    QFont insetFont("Arial", insetTickPt, QFont::Normal, false);
    insetFont.setHintingPreference(QFont::PreferNoHinting);
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        inset->setAxisTitleAuto(a, false);
        inset->setAxisTitle(a, QString());
        inset->setAxisFont(a, insetFont);
        inset->setAxisTitleFont(a, insetFont);
    }
    inset->applyFramePreset(Graph::FrameBoxInwardTicks);
    inset->setMargin(2);
    inset->setTicksLength(2, 3);
    inset->setAxesLinewidth(1);
    if (hasRightY) {
        inset->enableAxis(QwtPlot::yRight, true);
        inset->setAxisBackboneVisible(QwtPlot::yRight, true);
        if (Plot *inPlot = inset->plotWidget()) {
            if (QwtScaleDraw *sdRight = inPlot->axisScaleDraw(QwtPlot::yRight))
                sdRight->enableComponent(QwtAbstractScaleDraw::Labels, true);
            inPlot->setMajorTicksType(QwtPlot::yRight, ScaleDraw::In);
            inPlot->setMinorTicksType(QwtPlot::yRight, ScaleDraw::In);
            if (srcPlot && srcPlot->axisWidget(QwtPlot::yRight)
                && inPlot->axisWidget(QwtPlot::yRight)) {
                // kept as ink colours, or the next style sheet turns them black
                const QPalette src = srcPlot->axisWidget(QwtPlot::yRight)->palette();
                for (QPalette::ColorRole role : { QPalette::WindowText, QPalette::Text })
                    Plot::setInkColor(inPlot->axisWidget(QwtPlot::yRight), role,
                                      src.color(QPalette::Active, role));
            }
        }
    }

    const int xScaleType = (srcPlot && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(QwtPlot::xBottom)))
            ? 1
            : 0;
    const int yScaleType = (srcPlot && Plot::isLog10ScaleEngine(srcPlot->axisScaleEngine(primaryYAxis)))
            ? 1
            : 0;
    const bool xInv = srcPlot && srcPlot->axisScaleEngine(QwtPlot::xBottom)
            && srcPlot->axisScaleEngine(QwtPlot::xBottom)->testAttribute(QwtScaleEngine::Inverted);
    const bool yInv = srcPlot && srcPlot->axisScaleEngine(primaryYAxis)
            && srcPlot->axisScaleEngine(primaryYAxis)->testAttribute(QwtScaleEngine::Inverted);
    const QList<Graph::AxisType> srcAxisTypes = sourceLayer->axesType();
    const bool xWideTickFormat = (QwtPlot::xBottom < srcAxisTypes.size())
            && (srcAxisTypes[QwtPlot::xBottom] == Graph::AxisType::Date
                || srcAxisTypes[QwtPlot::xBottom] == Graph::AxisType::Time
                || srcAxisTypes[QwtPlot::xBottom] == Graph::AxisType::DateTime
                || srcAxisTypes[QwtPlot::xBottom] == Graph::AxisType::Txt);

    if (!effectiveRoi.isNull()) {
        inset->enableAutoscaling(false);
        const double xLo = qMin(effectiveRoi.left(), effectiveRoi.right());
        const double xHi = qMax(effectiveRoi.left(), effectiveRoi.right());
        if (effectiveRoi.width() != 0.0) {
            const int inXMaj = (xWideTickFormat || iw < 160 || hasRightY) ? 2 : 3;
            inset->setScale(QwtPlot::xBottom, xLo, xHi, 0.0, inXMaj, 1, xScaleType, xInv);
            inset->setScale(QwtPlot::xTop, xLo, xHi, 0.0, inXMaj, 1, xScaleType, xInv);
        }
        const int inYMaj = (ih < 120) ? 2 : 3;
        if (effectiveRoi.height() != 0.0) {
            const double yLo = qMin(effectiveRoi.top(), effectiveRoi.bottom());
            const double yHi = qMax(effectiveRoi.top(), effectiveRoi.bottom());
            inset->setScale(primaryYAxis, yLo, yHi, 0.0, inYMaj, 1, yScaleType, yInv);
            if (!hasRightY)
                inset->setScale(QwtPlot::yRight, yLo, yHi, 0.0, inYMaj, 1, yScaleType, yInv);
        }
        const int secondaryYAxis =
                (primaryYAxis == QwtPlot::yRight) ? QwtPlot::yLeft : QwtPlot::yRight;
        const bool hasSecondaryY = (primaryYAxis == QwtPlot::yRight) ? hasLeftY : hasRightY;
        if (hasSecondaryY) {
            const int ySecScaleType = (srcPlot
                                       && Plot::isLog10ScaleEngine(
                                               srcPlot->axisScaleEngine(secondaryYAxis)))
                    ? 1
                    : 0;
            const bool ySecInv = srcPlot && srcPlot->axisScaleEngine(secondaryYAxis)
                    && srcPlot->axisScaleEngine(secondaryYAxis)
                               ->testAttribute(QwtScaleEngine::Inverted);
            double ysMin = 0.0, ysMax = 0.0;
            double zYS0 = 0.0, zYS1 = 1.0;
            if (scanYInXWindowForAxis(secondaryYAxis, xLo, xHi, ysMin, ysMax)) {
                if (ySecScaleType == 1 && ysMin > 0.0 && ysMax > 0.0) {
                    const double ly0 = std::log10(ysMin);
                    const double ly1 = std::log10(ysMax);
                    const double lSpan = qMax(0.05, ly1 - ly0);
                    zYS0 = std::pow(10.0, ly0 - 0.08 * lSpan);
                    zYS1 = std::pow(10.0, ly1 + 0.08 * lSpan);
                } else {
                    const double padY = (ysMax > ysMin)
                            ? 0.08 * (ysMax - ysMin)
                            : (ysMax != 0.0 ? qAbs(ysMax) * 0.08 : 1e-6);
                    zYS0 = ysMin - padY;
                    zYS1 = ysMax + padY;
                }
            } else {
                fallbackAxisSubRange(secondaryYAxis, 0.30, 0.70, zYS0, zYS1);
            }
            inset->setScale(secondaryYAxis, zYS0, zYS1, 0.0, inYMaj, 1, ySecScaleType, ySecInv);
        }
    } else {
        inset->setAutoScale();
    }

    inset->setGeometry(ix, iy, iw, ih);
    if (inset->plotWidget()) {
        inset->plotWidget()->resize(QSize(iw, ih));
        inset->plotWidget()->updateLayout();
        const QRect innerCv = inset->plotWidget()->plotLayout()->canvasRect();
        const int targetMinCvW = 95;
        const int targetMinCvH = 65;
        if (!pCanvasBound.isEmpty()
            && (innerCv.width() < targetMinCvW || innerCv.height() < targetMinCvH)) {
            const int needW = qMax(0, targetMinCvW - innerCv.width());
            const int needH = qMax(0, targetMinCvH - innerCv.height());
            const int newW = qMin(qMax(iw, pCanvasBound.width() - 12), iw + needW);
            const int newH = qMin(qMax(ih, pCanvasBound.height() - 12), ih + needH);
            if (newW != iw || newH != ih) {
                iw = newW;
                ih = newH;
                ix = qBound(pCanvasBound.left() + 6, ix,
                            qMax(pCanvasBound.left() + 6, pCanvasBound.right() - iw - 6));
                iy = qBound(pCanvasBound.top() + 6, iy,
                            qMax(pCanvasBound.top() + 6, pCanvasBound.bottom() - ih - 6));
                // The larger inset may reach what the smaller one was kept clear of.
                const QRect grown(ix, iy, iw, ih);
                if (std::any_of(occupied.cbegin(), occupied.cend(),
                                [&](const QRect &r) { return r.intersects(grown); }))
                    findPlace({ QSize(iw, ih) });
                inset->setGeometry(ix, iy, iw, ih);
                inset->plotWidget()->resize(QSize(iw, ih));
                inset->plotWidget()->updateLayout();
                if (srcGeo.width() >= 20 && srcGeo.height() >= 20) {
                    initialNormGeo = QRectF(double(ix - srcGeo.x()) / double(srcGeo.width()),
                                            double(iy - srcGeo.y()) / double(srcGeo.height()),
                                            double(iw) / double(srcGeo.width()),
                                            double(ih) / double(srcGeo.height()));
                }
            }
        }
        inset->plotWidget()->replot();
    }
    d_inset_specs[inset].normGeo = initialNormGeo;
    d_inset_specs[inset].zoomDataRect = effectiveRoi.normalized();
    d_syncing_inset_geometries = prevSync;

    installLayerEventFilters(inset);
    setActiveGraph(sourceLayer);
    enforceLayerZOrder();
    refreshLayerButtonBadges();
    syncCanvasOverlayVisibility();
    emit modifiedPlot();
    return inset;
}

void MultiLayer::updateCanvasStatusPill()
{
    if (!d_canvas_status_pill)
        return;

    double wDisp = d_page_width_val;
    double hDisp = d_page_height_val;
    QString unitStr = QStringLiteral("mm");
    int decimals = 1;

    switch (d_page_unit) {
    case UnitPx: {
        const double zoom = qMax(0.25, d_page_zoom);
        const double unzoomedW = (canvas && canvas->width() >= 50)
                ? (double(canvas->width()) / zoom)
                : double(qMax(120, d_base_page_px.width()));
        const double unzoomedH = (canvas && canvas->height() >= 50)
                ? (double(canvas->height()) / zoom)
                : double(qMax(120, d_base_page_px.height()));
        wDisp = (unzoomedW / 96.0) * 25.4;
        hDisp = (unzoomedH / 96.0) * 25.4;
        unitStr = QStringLiteral("mm");
        decimals = 1;
        break;
    }
    case UnitMm:
        unitStr = QStringLiteral("mm");
        decimals = 1;
        break;
    case UnitCm:
        unitStr = QStringLiteral("cm");
        decimals = 2;
        break;
    case UnitInch:
        unitStr = QStringLiteral("in");
        decimals = 2;
        break;
    }

    QString fontFam = QStringLiteral("Arial");
    Graph *g = active_graph ? active_graph.data() : layer(1);
    if (g) {
        const QString af = g->axisFont(QwtPlot::xBottom).family().trimmed();
        if (!af.isEmpty())
            fontFam = af;
    }

    double liveAspect = (d_target_aspect_ratio > 0.05) ? d_target_aspect_ratio : 1.0;
    if (!d_keep_aspect_ratio) {
        if (g && g->plotWidget() && g->plotWidget()->plotLayout()) {
            const QRect cr = g->plotWidget()->plotLayout()->canvasRect();
            if (cr.width() > 20 && cr.height() > 20)
                liveAspect = double(cr.width()) / double(cr.height());
            else if (l_canvas_width > 0 && l_canvas_height > 0)
                liveAspect = double(l_canvas_width) / double(l_canvas_height);
        } else if (l_canvas_width > 0 && l_canvas_height > 0) {
            liveAspect = double(l_canvas_width) / double(l_canvas_height);
        }
    }

    auto formatRatioStr = [](double r) -> QString {
        if (qAbs(r - 1.0) < 0.02)
            return QStringLiteral("1:1");
        if (qAbs(r - (4.0 / 3.0)) < 0.02)
            return QStringLiteral("4:3");
        if (qAbs(r - (16.0 / 9.0)) < 0.02)
            return QStringLiteral("16:9");
        if (qAbs(r - (3.0 / 4.0)) < 0.02)
            return QStringLiteral("3:4");
        return QStringLiteral("%1:1").arg(QString::number(r, 'f', 2));
    };
    const QString ratioStr = formatRatioStr(liveAspect);
    const QString aspectBadge = d_keep_aspect_ratio
            ? QStringLiteral("%1 %2").arg(ratioStr, tr("Lock"))
            : QStringLiteral("%1 (%2)").arg(tr("Free"), ratioStr);

    const int zoomPct = qRound(d_page_zoom * 100.0);
    // グラフ操作改善 16: a zoom the window chose by itself (small pages open at 160 %) says so,
    // so the larger text is not taken for the real size.
    const QString zoomText = pageZoomIsAutomatic()
            ? tr("View %1% (auto)").arg(zoomPct)
            : tr("View %1%").arg(zoomPct);
    const QString sep = QString(QChar(0x00B7));
    const QString times = QString(QChar(0x00D7));
    auto fmtDim = [&](double v) -> QString {
        QString s = QString::number(v, 'f', decimals);
        if (decimals > 0) {
            while (s.endsWith(QLatin1Char('0')))
                s.chop(1);
            if (s.endsWith(QLatin1Char('.')))
                s.chop(1);
        }
        return s;
    };
    const QString wStr = fmtDim(wDisp);
    const QString hStr = fmtDim(hDisp);
    const QString dpiStr = QString::number(d_page_dpi);
    const QString caret = QStringLiteral(" %1").arg(QChar(0x25BE));
    QString presetLabel;
    const QString presetId = appliedStylePresetId();
    if (!presetId.isEmpty()) {
        GraphStylePresetSpec spec;
        if (findStylePreset(presetId, &spec) && !spec.name.isEmpty())
            presetLabel = spec.name;
    }
    const QString presetPrefix =
            presetLabel.isEmpty() ? QString() : (presetLabel + QStringLiteral(" ") + sep + QStringLiteral(" "));
    const QString fullStatusText = ((zoomPct == 100)
            ? QStringLiteral("%1%2%3%4 %5 %6 %7 DPI %6 %8")
                      .arg(presetPrefix, wStr, times, hStr, unitStr, sep, dpiStr, fontFam)
            : QStringLiteral("%1%2%3%4 %5 %6 %7 DPI %6 %8 %6 %9")
                      .arg(presetPrefix, wStr, times, hStr, unitStr, sep, dpiStr, fontFam, zoomText))
            + caret;
    const QString compactStatusText =
            QStringLiteral("%1%2%3%4 %5 %6 %7 %6 %8")
                    .arg(presetPrefix, wStr, times, hStr, unitStr, sep, dpiStr, fontFam)
            + caret;
    const QString shortStatusText =
            QStringLiteral("%1%2%3 %4 %5 %6 DPI %5 %7")
                    .arg(wStr, times, hStr, unitStr, sep, dpiStr, fontFam)
            + caret;
    const QString miniStatusText =
            QStringLiteral("%1%2%3%4 %5 %6 %5 %7").arg(wStr, times, hStr, unitStr, sep, dpiStr, fontFam)
            + caret;
    const QString microStatusText = QStringLiteral("%1%2%3 %4").arg(wStr, times, hStr, unitStr) + caret;
    const QString picoStatusText = QStringLiteral("%1 DPI").arg(dpiStr);

    const QString detailTipText =
            QStringLiteral("%1%2%3 %4 %5 %6 %5 %7 DPI %5 %8 %5 %9")
                    .arg(wStr, times, hStr, unitStr, sep, aspectBadge, dpiStr, fontFam, zoomText);

    // 監査 19: a frame the page shows smaller than its size says so next to the page size.
    const QString clampText = frameSizeClampText();
    const QString clampSuffix =
            clampText.isEmpty() ? QString() : QStringLiteral(" %1 %2").arg(sep, clampText);
    d_canvas_status_pill->setProperty("_fullStatusText", fullStatusText + clampSuffix);
    d_canvas_status_pill->setProperty("_compactStatusText", compactStatusText + clampSuffix);
    d_canvas_status_pill->setProperty("_shortStatusText", shortStatusText);
    d_canvas_status_pill->setProperty("_miniStatusText", miniStatusText);
    d_canvas_status_pill->setProperty("_microStatusText", microStatusText);
    d_canvas_status_pill->setProperty("_picoStatusText", picoStatusText);
    d_canvas_status_pill->setText(fullStatusText + clampSuffix);
    d_canvas_status_pill->setToolTip(
            tr("Page Size, Aspect Ratio, DPI, Font & Zoom — Click for Quick Presets")
            + QLatin1Char('\n') + detailTipText
            + (clampText.isEmpty() ? QString() : QString(QLatin1Char('\n')) + clampText));
    repositionCanvasStatusPill();
}

void MultiLayer::repositionCanvasStatusPill()
{
    if (!widget())
        return;

    if (canvas) {
        if (QWidget *ov = widget()->findChild<QWidget *>(
                    QStringLiteral("MultiLayerPanelLabelOverlay"))) {
            ov->setGeometry(canvas->geometry());
            const bool showOv = d_panel_labels_enabled || !d_inset_specs.isEmpty();
            if (showOv) {
                ov->show();
                ov->raise();
            } else {
                ov->hide();
            }
        }
        if (d_drop_zone_overlay && d_drop_zone_overlay->isVisible()) {
            d_drop_zone_overlay->setGeometry(canvas->geometry());
            d_drop_zone_overlay->raise();
        }
    }

    if (!d_canvas_status_pill)
        return;

    const QSize hostSz = widget()->size();
    const QSize refSz = (hostSz.width() >= 140 && hostSz.height() >= 90) ? hostSz : size();
    bool anyExporting = property("isExporting").toBool();
    if (!anyExporting) {
        for (int i = 0; i < graphsList.count(); ++i) {
            if (const Graph *gr = qobject_cast<const Graph *>(graphsList.at(i))) {
                if (gr->isExporting()) {
                    anyExporting = true;
                    break;
                }
            }
        }
    }
    if (refSz.width() < 260 || refSz.height() < 200 || anyExporting
        || d_canvas_status_pill->text().trimmed().isEmpty()) {
        d_canvas_status_pill->hide();
        return;
    }

    int sbRight = 0;
    int sbBottom = 0;
    if (QScrollArea *cs = widget()->findChild<QScrollArea *>(
                QStringLiteral("MultiLayerCanvasScroll"))) {
        if (cs->verticalScrollBar() && cs->verticalScrollBar()->isVisible())
            sbRight = cs->verticalScrollBar()->width();
        if (cs->horizontalScrollBar() && cs->horizontalScrollBar()->isVisible())
            sbBottom = cs->horizontalScrollBar()->height();
    }
    const QString fullTxt = d_canvas_status_pill->property("_fullStatusText").toString();
    const QString compactTxt = d_canvas_status_pill->property("_compactStatusText").toString();
    const QString shortTxt = d_canvas_status_pill->property("_shortStatusText").toString();
    const QString miniTxt = d_canvas_status_pill->property("_miniStatusText").toString();
    const QString microTxt = d_canvas_status_pill->property("_microStatusText").toString();
    const QString picoTxt = d_canvas_status_pill->property("_picoStatusText").toString();
    auto measurePillWidth = [&](const QString &txt) -> int {
        const QFontMetrics fm(d_canvas_status_pill->font());
        const int textW = fm.horizontalAdvance(txt) + 26;
        d_canvas_status_pill->setText(txt);
        d_canvas_status_pill->adjustSize();
        const QSize sh = d_canvas_status_pill->sizeHint().expandedTo(
                d_canvas_status_pill->minimumSizeHint());
        return qMax(textW, sh.width());
    };
    if (!fullTxt.isEmpty() && d_canvas_status_pill->text() != fullTxt)
        d_canvas_status_pill->setText(fullTxt);

    d_canvas_status_pill->adjustSize();
    QSize pillSz =
            d_canvas_status_pill->sizeHint().expandedTo(d_canvas_status_pill->minimumSizeHint());
    const int fullW = !fullTxt.isEmpty() ? measurePillWidth(fullTxt) : pillSz.width();
    int pw = qMin(fullW, qMax(80, refSz.width() - 16 - sbRight));
    int ph = qMax(22, pillSz.height());
    int x = qMax(8, refSz.width() - pw - 10 - sbRight);
    int y = qMax(LayerButton::btnSize() + 8, refSz.height() - ph - 8 - sbBottom);

    // Always keep the status pill anchored consistently in the top-right header strip
    // aligned with the layer switcher pill (prevents jumping to bottom-right on compact presets).
    {
        int leftReserved = 8;
        if (d_layer_pill_frame && d_layer_pill_frame->isVisible()) {
            if (QLayout *pl = d_layer_pill_frame->layout())
                pl->activate();
            const int frameW = qMax(d_layer_pill_frame->width(),
                                    d_layer_pill_frame->sizeHint().width());
            const QWidget *pillParent = d_canvas_status_pill->parentWidget();
            const int leftEdge = (pillParent && pillParent->isAncestorOf(d_layer_pill_frame))
                    ? d_layer_pill_frame->mapTo(pillParent, QPoint(0, 0)).x()
                    : d_layer_pill_frame->x();
            leftReserved = qMax(8, leftEdge + frameW + 10);
        }
        const int availTopW = refSz.width() - leftReserved - 8 - sbRight;
        if (availTopW < 64) {
            d_canvas_status_pill->hide();
            return;
        }
        if (availTopW < fullW) {
            QString chosen = fullTxt;
            int chosenW = fullW;
            for (const QString &cand : { compactTxt, shortTxt, miniTxt, microTxt, picoTxt }) {
                if (cand.isEmpty())
                    continue;
                chosen = cand;
                chosenW = measurePillWidth(cand);
                if (chosenW <= availTopW)
                    break;
            }
            if (chosenW > availTopW && !chosen.isEmpty()) {
                const QFontMetrics fm(d_canvas_status_pill->font());
                const QString rightElided = fm.elidedText(chosen, Qt::ElideRight, qMax(36, availTopW - 26));
                chosenW = measurePillWidth(rightElided);
            }
            pw = qMin(chosenW, availTopW);
            pillSz = d_canvas_status_pill->sizeHint().expandedTo(
                    d_canvas_status_pill->minimumSizeHint());
            ph = qMax(20, qMin(LayerButton::btnSize(), pillSz.height()));
        } else {
            pw = fullW;
            ph = qMax(20, qMin(LayerButton::btnSize(), ph));
        }
        x = qMax(leftReserved, refSz.width() - pw - 8 - sbRight);
        y = qMax(1, (LayerButton::btnSize() + 4 - ph) / 2);
    }

    d_canvas_status_pill->setGeometry(x, y, pw, ph);
    if (!d_canvas_status_pill->isVisible())
        d_canvas_status_pill->show();
    d_canvas_status_pill->raise();
}

void MultiLayer::openCanvasStatusQuickMenu()
{
    if (d_canvas_status_pill && d_canvas_status_pill->menu())
        d_canvas_status_pill->showMenu();
}

void MultiLayer::applySquareCanvasFrame70Percent()
{
    if (graphs <= 0 || graphsList.isEmpty())
        return;

    QList<Graph *> primaryGraphs;
    primaryGraphs.reserve(graphs);
    for (int k = 0; k < graphsList.count(); ++k) {
        Graph *gr = qobject_cast<Graph *>(graphsList.at(k));
        if (!gr || !gr->plotWidget())
            continue;
        if (gr->linkedParentLayer() || d_inset_specs.contains(gr))
            continue;
        primaryGraphs.append(gr);
    }
    if (primaryGraphs.isEmpty())
        return;

    const LayoutAt100 at100(this);
    if (isVisible() && widget() && widget()->layout())
        widget()->layout()->activate();
    if (!d_layout_at_100
        && (d_page_unit != UnitPx || d_page_view_mode || qAbs(d_page_zoom - 1.0) > 1e-4)) {
        syncMultiLayerPageHost(this, widget(), canvas, d_page_unit, d_page_view_mode,
                               d_base_page_px, d_page_zoom, d_page_bg_color);
    }

    QSize pageSz = (canvas && canvas->width() >= 100 && canvas->height() >= 100)
            ? canvas->size()
            : QSize(qMax(160, qRound(d_base_page_px.width() * d_page_zoom)),
                    qMax(160, qRound(d_base_page_px.height() * d_page_zoom)));
    if (pageSz.width() < 120 || pageSz.height() < 120)
        pageSz = QSize(640, 640);

    const int nRows = qMax(1, rows);
    const int nCols = qMax(1, cols);
    const int gridCap = nRows * nCols;
    if (primaryGraphs.size() > gridCap)
        primaryGraphs = primaryGraphs.mid(0, gridCap);
    const int nPrimary = primaryGraphs.size();
    const int outerPad = qMax(4, qMin(left_margin, top_margin));
    const int gapX = (nCols > 1) ? qMax(0, colsSpace) : 0;
    const int gapY = (nRows > 1) ? qMax(0, rowsSpace) : 0;
    const int panelTopExtra = computeOutsidePanelTopExtra(
            primaryGraphs, d_panel_labels_enabled, d_panel_label_placement, d_panel_label_font_pt);

    const bool prevSync = d_syncing_inset_geometries;
    d_syncing_inset_geometries = true;

    QVector<bool> savedIgnore(graphsList.count(), false);
    QVector<bool> savedAutoFonts(graphsList.count(), false);
    for (int k = 0; k < graphsList.count(); ++k) {
        if (Graph *gr = qobject_cast<Graph *>(graphsList.at(k))) {
            savedIgnore[k] = gr->ignoresResizeEvents();
            savedAutoFonts[k] = gr->autoscaleFonts();
            gr->setIgnoreResizeEvents(true);
            gr->setAutoscaleFonts(false);
        }
    }

    int targetSide = qMax(60, qRound(0.70 * qMin(double(pageSz.width()) / nCols,
                                                 double(pageSz.height()) / nRows)));

    // グラフ操作改善 13: the frame size is the only thing this changes. It used to lower the
    // major-tick count, throw away the step the user had typed and tilt category labels by -35
    // degrees when the numbers looked crowded at the new size; now crowded tick numbers are only
    // reported (status bar) so the user decides.
    QStringList crowdedAxes;
    auto checkCrowdedTicks = [&](int side) {
        crowdedAxes.clear();
        const double z = qMax(0.25, d_page_zoom);
        const int baseSide = qMax(60, qRound(double(side) / z));
        for (Graph *gr : primaryGraphs) {
            Plot *pl = gr ? gr->plotWidget() : nullptr;
            if (!pl || gr->isTernaryPlot() || gr->isPolarPlot() || gr->isPoleFigurePlot()
                || gr->isPiePlot())
                continue;
            if (const QwtScaleDiv *xsd = pl->axisScaleDiv(QwtPlot::xBottom)) {
                const QwtValueList mTicks = xsd->ticks(QwtScaleDiv::MajorTick);
                if (mTicks.size() >= 3 && pl->axisScaleDraw(QwtPlot::xBottom)) {
                    const QFont xAxFont = gr->axisFont(QwtPlot::xBottom);
                    int sumW = 0;
                    for (double t : mTicks) {
                        const QSizeF lsz = pl->axisScaleDraw(QwtPlot::xBottom)
                                                   ->label(t)
                                                   .textSize(xAxFont);
                        sumW += static_cast<int>(std::ceil(lsz.width())) + 8;
                    }
                    if (gr->labelsRotation(QwtPlot::xBottom) == 0
                        && sumW > qRound(0.90 * double(baseSide))
                        && !crowdedAxes.contains(tr("X axis")))
                        crowdedAxes << tr("X axis");
                }
            }
            if (const QwtScaleDiv *ysd = pl->axisScaleDiv(QwtPlot::yLeft)) {
                const QFontMetricsF yfm(gr->axisFont(QwtPlot::yLeft));
                const int yLineH = qMax(10, static_cast<int>(std::ceil(yfm.height())));
                const int yTickCnt = ysd->ticks(QwtScaleDiv::MajorTick).size();
                if (yTickCnt >= 3 && yTickCnt * qRound(double(yLineH) * 1.2) > baseSide
                    && !crowdedAxes.contains(tr("Y axis")))
                    crowdedAxes << tr("Y axis");
            }
        }
    };

    checkCrowdedTicks(targetSide);

    int titleShrinkSteps = 0;
    for (int iter = 0; iter < 8; ++iter) {
        QVector<int> ownL(nPrimary, 0), ownR(nPrimary, 0), ownT(nPrimary, 0), ownB(nPrimary, 0);
        QVector<int> reqL(nPrimary, 0), reqR(nPrimary, 0), reqT(nPrimary, 0), reqB(nPrimary, 0);
        QVector<int> colMaxL(nCols, 0), colMaxR(nCols, 0);
        QVector<int> rowMaxT(nRows, 0), rowMaxB(nRows, 0);

        auto measureExactAndBudgetChrome = [](Graph *g, int &exactL, int &exactR, int &exactT,
                                              int &exactB, int &budgetL, int &budgetR, int &budgetT,
                                              int &budgetB) {
            exactL = exactR = exactT = exactB = 0;
            budgetL = budgetR = budgetT = budgetB = 4;
            Plot *pl = g ? g->plotWidget() : nullptr;
            if (!pl)
                return;
            pl->updateLayout();
            const QRect cr = pl->plotLayout()->canvasRect();
            const bool validLayout = (cr.width() > 0 && cr.height() > 0 && pl->width() >= 20
                                      && pl->height() >= 20);
            if (validLayout) {
                exactL = qMax(0, cr.left());
                exactR = qMax(0, pl->width() - (cr.left() + cr.width()));
                exactT = qMax(0, cr.top());
                exactB = qMax(0, pl->height() - (cr.top() + cr.height()));
            } else {
                if (pl->axisEnabled(QwtPlot::yLeft) && pl->axisWidget(QwtPlot::yLeft))
                    exactL = qMax(0, pl->axisWidget(QwtPlot::yLeft)->minimumSizeHint().width());
                if (pl->axisEnabled(QwtPlot::yRight) && pl->axisWidget(QwtPlot::yRight))
                    exactR = qMax(0, pl->axisWidget(QwtPlot::yRight)->minimumSizeHint().width());
                if (pl->axisEnabled(QwtPlot::xTop) && pl->axisWidget(QwtPlot::xTop))
                    exactT = qMax(0, pl->axisWidget(QwtPlot::xTop)->minimumSizeHint().height());
                if (pl->axisEnabled(QwtPlot::xBottom) && pl->axisWidget(QwtPlot::xBottom))
                    exactB = qMax(0, pl->axisWidget(QwtPlot::xBottom)->minimumSizeHint().height());
            }

            budgetL = qMax(4, exactL + 4);
            budgetR = qMax(4, exactR + 4);
            budgetT = qMax(4, exactT + 4);
            budgetB = qMax(4, exactB + 4);

            if (pl->axisEnabled(QwtPlot::yLeft)) {
                if (const QwtScaleWidget *sw = pl->axisWidget(QwtPlot::yLeft))
                    budgetL = qMax(budgetL, sw->minimumSizeHint().width() + 4);
            }
            if (pl->axisEnabled(QwtPlot::yRight)) {
                if (const QwtScaleWidget *sw = pl->axisWidget(QwtPlot::yRight))
                    budgetR = qMax(budgetR, sw->minimumSizeHint().width() + 4);
            }
            if (pl->axisEnabled(QwtPlot::xTop)) {
                if (const QwtScaleWidget *sw = pl->axisWidget(QwtPlot::xTop))
                    budgetT = qMax(budgetT, sw->minimumSizeHint().height() + 4);
            }
            if (pl->axisEnabled(QwtPlot::xBottom)) {
                if (const QwtScaleWidget *sw = pl->axisWidget(QwtPlot::xBottom))
                    budgetB = qMax(budgetB, sw->minimumSizeHint().height() + 4);
            }
        };

        for (int i = 0; i < nPrimary; ++i) {
            Graph *gr = primaryGraphs.at(i);
            measureExactAndBudgetChrome(gr, ownL[i], ownR[i], ownT[i], ownB[i], reqL[i], reqR[i],
                                        reqT[i], reqB[i]);
            reqT[i] += panelTopExtra;

            // Include linked Double-Y / Top-X child overlay extents in outer margin budgets only!
            for (int k = 0; k < graphsList.count(); ++k) {
                Graph *ch = qobject_cast<Graph *>(graphsList.at(k));
                if (!ch || ch->linkedParentLayer() != gr)
                    continue;
                int ceL = 0, ceR = 0, ceT = 0, ceB = 0;
                int cbL = 0, cbR = 0, cbT = 0, cbB = 0;
                measureExactAndBudgetChrome(ch, ceL, ceR, ceT, ceB, cbL, cbR, cbT, cbB);
                reqL[i] = qMax(reqL[i], cbL);
                reqR[i] = qMax(reqR[i], cbR);
                reqT[i] = qMax(reqT[i], cbT + panelTopExtra);
                reqB[i] = qMax(reqB[i], cbB);
            }

            const int r = qMin(nRows - 1, i / nCols);
            const int c = i % nCols;
            colMaxL[c] = qMax(colMaxL[c], reqL[i]);
            colMaxR[c] = qMax(colMaxR[c], reqR[i]);
            rowMaxT[r] = qMax(rowMaxT[r], reqT[i]);
            rowMaxB[r] = qMax(rowMaxB[r], reqB[i]);
        }

        int sumChromeW = 0;
        for (int c = 0; c < nCols; ++c)
            sumChromeW += colMaxL[c] + colMaxR[c];
        int sumChromeH = 0;
        for (int r = 0; r < nRows; ++r)
            sumChromeH += rowMaxT[r] + rowMaxB[r];

        const int cellBudgetW = (pageSz.width() - 2 * outerPad - (nCols - 1) * gapX) / nCols;
        const int cellBudgetH = (pageSz.height() - 2 * outerPad - (nRows - 1) * gapY) / nRows;
        const int ideal70 = qRound(0.70 * qMin(cellBudgetW, cellBudgetH));

        const int maxFitW =
                (pageSz.width() - 2 * outerPad - (nCols - 1) * gapX - sumChromeW) / nCols;
        const int maxFitH =
                (pageSz.height() - 2 * outerPad - (nRows - 1) * gapY - sumChromeH) / nRows;

        const int nextSide = qMax(50, qMin(ideal70, qMin(maxFitW, maxFitH)));

        // Guard against runaway positive-feedback collapse where multi-line CJK/long GraphTitles
        // wrap onto 3-5 lines inside a narrow frame, inflating ownT and collapsing nextSide.
        if (titleShrinkSteps < 4 && nextSide < qRound(0.45 * qMin(cellBudgetW, cellBudgetH))) {
            bool shrunkAnyTitle = false;
            for (int i = 0; i < nPrimary; ++i) {
                Graph *gr = primaryGraphs.at(i);
                Plot *pl = gr ? gr->plotWidget() : nullptr;
                if (!pl || pl->title().text().trimmed().isEmpty())
                    continue;
                QwtText t = pl->title();
                QFont tf = t.font();
                double curPt = tf.pointSizeF();
                if (curPt <= 0.0 && tf.pointSize() > 0)
                    curPt = double(tf.pointSize());
                if (curPt <= 8.55)
                    continue;
                const QwtTextLabel *tl = pl->titleLabel();
                const double lineH = QFontMetricsF(tf).height();
                const bool multiLineWrap = tl && !tl->isHidden() && lineH > 1.0
                        && double(tl->height()) > 2.3 * lineH;
                if (multiLineWrap || ownT[i] > qRound(0.28 * cellBudgetH)) {
                    const double nextPt = qMax(8.5, curPt * 0.88);
                    if (nextPt < curPt - 0.05) {
                        tf.setPointSizeF(nextPt);
                        tf.setHintingPreference(QFont::PreferNoHinting);
                        t.setFont(tf);
                        pl->setTitle(t);
                        pl->updateLayout();
                        shrunkAnyTitle = true;
                    }
                }
            }
            if (shrunkAnyTitle) {
                ++titleShrinkSteps;
                continue;
            }
        }

        QVector<int> colOriginX(nCols, 0);
        int accW = 0;
        for (int c = 0; c < nCols; ++c) {
            colOriginX[c] = accW;
            accW += colMaxL[c] + nextSide + colMaxR[c];
        }
        QVector<int> rowOriginY(nRows, 0);
        int accH = 0;
        for (int r = 0; r < nRows; ++r) {
            rowOriginY[r] = accH;
            accH += rowMaxT[r] + nextSide + rowMaxB[r];
        }

        const int totalBlockW = accW + (nCols - 1) * gapX;
        const int totalBlockH = accH + (nRows - 1) * gapY;
        const int startX = qMax(outerPad, (pageSz.width() - totalBlockW) / 2);
        const int startY = qMax(outerPad, (pageSz.height() - totalBlockH) / 2);

        bool allCanvasesConverged = true;
        for (int i = 0; i < nPrimary; ++i) {
            Graph *gr = primaryGraphs.at(i);
            Plot *pl = gr->plotWidget();
            const int r = qMin(nRows - 1, i / nCols);
            const int c = i % nCols;

            // Align every cell's inner square canvas at (innerX, innerY)
            const int innerX = startX + c * gapX + colOriginX[c] + colMaxL[c];
            const int innerY = startY + r * gapY + rowOriginY[r] + rowMaxT[r];
            const int gx = innerX - ownL[i];
            const int gy = innerY - ownT[i];
            const int gw = ownL[i] + nextSide + ownR[i];
            const int gh = ownT[i] + nextSide + ownB[i];

            gr->setGeometry(QRect(gx, gy, gw, gh));
            gr->setProperty(kGivenPlaceProp, QVariant());
            pl->resize(QSize(gw, gh));
            pl->updateLayout();

            const QRect crNow = pl->plotLayout()->canvasRect();
            if (qAbs(crNow.width() - nextSide) > 1 || qAbs(crNow.height() - nextSide) > 1)
                allCanvasesConverged = false;
        }

        syncChildOverlayAndInsetGeometries();
        if (iter >= 2 && qAbs(nextSide - targetSide) <= 1 && allCanvasesConverged) {
            targetSide = nextSide;
            break;
        }
        targetSide = nextSide;
    }

    // 1-step residual trim so every primary plot's canvasRect() is exact targetSide x targetSide
    for (int i = 0; i < nPrimary; ++i) {
        Graph *gr = primaryGraphs.at(i);
        Plot *pl = gr ? gr->plotWidget() : nullptr;
        if (!pl)
            continue;
        pl->updateLayout();
        const QRect crNow = pl->plotLayout()->canvasRect();
        if (crNow.width() > 0 && crNow.height() > 0
            && (crNow.width() != targetSide || crNow.height() != targetSide)) {
            QRect geo = gr->geometry();
            const int gw = qMax(40, geo.width() + (targetSide - crNow.width()));
            const int gh = qMax(40, geo.height() + (targetSide - crNow.height()));
            gr->setGeometry(QRect(geo.x(), geo.y(), gw, gh));
            pl->resize(QSize(gw, gh));
            pl->updateLayout();
        }
    }

    l_canvas_width = targetSide;
    l_canvas_height = targetSide;
    d_keep_aspect_ratio = true;
    d_target_aspect_ratio = 1.0;
    // The square frame becomes the figure's frame size (グラフ操作改善 2).
    recordFrameSizeFromCanvasPx(targetSide, targetSide);
    d_frame_mm.setHeight(d_frame_mm.width());
    checkCrowdedTicks(targetSide);
    d_last_layout_notice.clear();
    if (!crowdedAxes.isEmpty()) {
        d_last_layout_notice =
                tr("Tick numbers of the %1 look crowded at this frame size. The ticks were left "
                   "as they are; reduce them in the axis settings if needed.")
                        .arg(crowdedAxes.join(tr(", ")));
        d_last_preset_warnings << d_last_layout_notice;
        if (ApplicationWindow *wApp = findMultiLayerApp(this)) {
            if (wApp->statusBar())
                wApp->statusBar()->showMessage(d_last_layout_notice, 10000);
        }
    }

    for (int k = 0; k < graphsList.count(); ++k) {
        if (Graph *gr = qobject_cast<Graph *>(graphsList.at(k))) {
            gr->setAutoscaleFonts(savedAutoFonts[k]);
            gr->setIgnoreResizeEvents(savedIgnore[k]);
            if (gr->plotWidget())
                gr->plotWidget()->replot();
        }
    }
    for (Graph *g : gridLayers())
        g->setProperty(kArrangedGeomProp, g->geometry());

    syncChildOverlayAndInsetGeometries();
    d_syncing_inset_geometries = prevSync;

    for (int i = 0; i < nPrimary; ++i) {
        Graph *gr = primaryGraphs.at(i);
        if (!gr || !gr->plotWidget())
            continue;
        ExtraPlotTypes::syncPoleFigureLayout(gr);
        clampGraphCalloutMarkersInCanvas(gr);
        if (!gr->legend() || !gr->isLegendVisible())
            continue;
        const QVariant ancProp = gr->plotWidget()->property("_toriLegendAnchor");
        if (ancProp.isValid()) {
            gr->placeLegendAnchor(static_cast<Graph::LegendAnchor>(ancProp.toInt()));
            gr->plotWidget()->updateLayout();
            gr->plotWidget()->replot();
        }
    }

    repositionCanvasStatusPill();
    emit modifiedPlot();
}

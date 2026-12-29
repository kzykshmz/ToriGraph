/***************************************************************************
    File                 : CanvasPicker.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006,2007 by Ion Vasilief,
                           Tilman Benkert, Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
                           knut.franke*gmx.de
    Description          : Canvas picker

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
#include "CanvasPicker.h"
#include "ImageMarker.h"
#include "Legend.h"
#include "ArrowMarker.h"
#include "GraphMiniToolbar.h"
#include "CanvasInlineTextEditor.h"
#include "SelectionMoveResizer.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"
#include "Spectrogram.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "MultiLayer.h"
#include "ApplicationWindow.h"
#include "UxNavigation.h"

#include <QApplication>
#include <QChildEvent>
#include <QCoreApplication>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QRegularExpression>
#include <QRubberBand>
#include <QScreen>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QVector>

#include <cmath>

#include <qwt_plot_canvas.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_map.h>
#include <qwt_scale_widget.h>
#include <qwt_symbol.h>
#include <qwt_text_label.h>

namespace {
const Plot *s_lastHoverPlot = nullptr;
QPoint s_lastHoverPos(-99999, -99999);
int s_lastHoverKey = -1;
int s_lastHoverDist = 99999;
int s_lastHoverPt = -1;
QPoint s_resizerPressCanvasPos(0, 0);
QPointer<SelectionMoveResizer> s_smrDragTarget;
QPoint s_smrPressPos(0, 0);
bool s_smrIsMoveOp = false;
bool s_forwardingSmr = false;

struct PointerMarqueeState {
    bool active = false;
    bool additive = false;
    QPoint origin;
    QPointer<QRubberBand> band;
};

QHash<const CanvasPicker *, PointerMarqueeState> &pointerMarquees()
{
    static QHash<const CanvasPicker *, PointerMarqueeState> s_map;
    return s_map;
}

bool segmentIntersectsRect(const QPoint &p1, const QPoint &p2, const QRect &r)
{
    if (r.contains(p1) || r.contains(p2))
        return true;
    const QRect segBounds = QRect(p1, p2).normalized();
    if (!segBounds.intersects(r))
        return false;
    const QLineF seg(p1, p2);
    const QLineF edges[4] = {
        QLineF(r.topLeft(), r.topRight()),
        QLineF(r.topRight(), r.bottomRight()),
        QLineF(r.bottomRight(), r.bottomLeft()),
        QLineF(r.bottomLeft(), r.topLeft())
    };
    QPointF isect;
    for (const QLineF &edge : edges) {
        if (seg.intersect(edge, &isect) == QLineF::BoundedIntersection)
            return true;
    }
    return false;
}

double canvasDprScale(const Plot *pl)
{
    if (!pl || !pl->canvas())
        return 1.0;
    return qBound(1.0, double(pl->canvas()->devicePixelRatioF()), 3.0);
}

QPoint constrainAxisPoint(const QPoint &origin, const QPoint &target)
{
    const int dx = target.x() - origin.x();
    const int dy = target.y() - origin.y();
    if (std::abs(dx) >= std::abs(dy))
        return QPoint(target.x(), origin.y());
    return QPoint(origin.x(), target.y());
}

int hitShiftedAxisTitleAxisOnCanvas(Plot *pl, Graph *g, const QPoint &canvasPos)
{
    if (!pl || !pl->canvas() || !g || !g->scalePicker)
        return -1;
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        if (!pl->axisEnabled(a))
            continue;
        QwtScaleWidget *sw = pl->axisWidget(a);
        if (!sw || !sw->isVisible() || sw->title().text().isEmpty())
            continue;
        const QPointF shift = sw->property("_toriAxisTitleShift").toPointF();
        if (std::hypot(shift.x(), shift.y()) <= 1e-4)
            continue;
        const QRect trSw = g->scalePicker->titleRect(sw);
        if (!trSw.isValid() || trSw.isEmpty())
            continue;
        const QSize ts = sw->title().textSize();
        const int flags = sw->title().renderFlags();
        QRect tightSw = trSw;
        if (sw->alignment() == QwtScaleDraw::BottomScale
            || sw->alignment() == QwtScaleDraw::TopScale) {
            const int tw = qBound(12, ts.width() + 8, trSw.width());
            int x0 = trSw.left() + (trSw.width() - tw) / 2;
            if (flags & Qt::AlignLeft)
                x0 = trSw.left();
            else if (flags & Qt::AlignRight)
                x0 = trSw.right() - tw + 1;
            tightSw = QRect(x0, trSw.top() - 2, tw, trSw.height() + 4);
        } else {
            const int th = qBound(12, ts.width() + 8, trSw.height());
            int y0 = trSw.top() + (trSw.height() - th) / 2;
            if (sw->alignment() == QwtScaleDraw::LeftScale) {
                if (flags & Qt::AlignLeft)
                    y0 = trSw.bottom() - th + 1;
                else if (flags & Qt::AlignRight)
                    y0 = trSw.top();
            } else {
                if (flags & Qt::AlignLeft)
                    y0 = trSw.top();
                else if (flags & Qt::AlignRight)
                    y0 = trSw.bottom() - th + 1;
            }
            tightSw = QRect(trSw.left() - 2, y0, trSw.width() + 4, th);
        }
        const QPoint topLeftInCv = pl->canvas()->mapFromGlobal(sw->mapToGlobal(tightSw.topLeft()));
        if (QRect(topLeftInCv, tightSw.size()).contains(canvasPos))
            return a;
    }
    return -1;
}

QPoint snapLineEndpoint45(const QPoint &startPt, const QPoint &endPt)
{
    const double dx = double(endPt.x() - startPt.x());
    const double dy = double(endPt.y() - startPt.y());
    const double r = std::hypot(dx, dy);
    if (r < 2.0)
        return endPt;
    constexpr double kQuarterPi = 0.78539816339744830962;
    const double snappedAngle = std::round(std::atan2(dy, dx) / kQuarterPi) * kQuarterPi;
    return QPoint(startPt.x() + qRound(r * std::cos(snappedAngle)),
                  startPt.y() + qRound(r * std::sin(snappedAngle)));
}
} // namespace

namespace {
class PassiveDataHoverTooltip : public QFrame
{
public:
    static PassiveDataHoverTooltip *instance()
    {
        static QPointer<PassiveDataHoverTooltip> s_tip;
        if (!s_tip)
            s_tip = new PassiveDataHoverTooltip();
        return s_tip;
    }

    static void hideIfVisible()
    {
        if (PassiveDataHoverTooltip *tip = instance()) {
            if (tip->isVisible())
                tip->hide();
        }
    }

    void showHtmlAtCursor(const QString &html, const QPoint &globalCursorPos)
    {
        if (html.isEmpty()) {
            hide();
            return;
        }
        d_label->setText(html);
        d_label->adjustSize();
        adjustSize();

        const QSize sz = sizeHint();
        QPoint pos = globalCursorPos + QPoint(14, 16);
        QScreen *scr = QGuiApplication::screenAt(globalCursorPos);
        if (!scr)
            scr = QGuiApplication::primaryScreen();
        if (scr) {
            const QRect avail = scr->availableGeometry();
            if (pos.x() + sz.width() > avail.right() - 4)
                pos.setX(qMax(avail.left() + 4, globalCursorPos.x() - sz.width() - 12));
            if (pos.y() + sz.height() > avail.bottom() - 4)
                pos.setY(qMax(avail.top() + 4, globalCursorPos.y() - sz.height() - 12));
            pos.setX(qBound(avail.left() + 2, pos.x(), qMax(avail.left() + 2, avail.right() - sz.width() - 2)));
            pos.setY(qBound(avail.top() + 2, pos.y(), qMax(avail.top() + 2, avail.bottom() - sz.height() - 2)));
        }
        setGeometry(QRect(pos, sz));
        if (!isVisible())
            show();
        raise();
    }

private:
    PassiveDataHoverTooltip()
        : QFrame(nullptr,
                 Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput
                         | Qt::WindowDoesNotAcceptFocus)
    {
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_StyledBackground, true);
        setObjectName(QStringLiteral("ToriPassiveDataHoverTooltip"));
        setStyleSheet(QStringLiteral(
                "#ToriPassiveDataHoverTooltip {"
                "  background-color: rgba(24, 28, 36, 238);"
                "  border: 1px solid rgba(148, 163, 184, 120);"
                "  border-radius: 5px;"
                "}"
                "QLabel {"
                "  color: #f8fafc;"
                "  background: transparent;"
                "  border: none;"
                "}"));
        QHBoxLayout *lay = new QHBoxLayout(this);
        lay->setContentsMargins(8, 5, 8, 5);
        lay->setSpacing(0);
        d_label = new QLabel(this);
        d_label->setTextFormat(Qt::RichText);
        QFont f(QStringLiteral("Arial"), 9, QFont::Normal);
        d_label->setFont(f);
        lay->addWidget(d_label);

        if (qApp) {
            QObject::connect(qApp, &QGuiApplication::applicationStateChanged, this,
                             [this](Qt::ApplicationState st) {
                                 if (st != Qt::ApplicationActive && isVisible())
                                     hide();
                             });
        }
    }

    QLabel *d_label = nullptr;
};

bool isAutoGeneratedRefLabel(const QString &lbl)
{
    const QString t = lbl.trimmed();
    if (t.isEmpty())
        return false;
    return t.startsWith(QStringLiteral("Y = ")) || t.startsWith(QStringLiteral("X = "))
            || t.startsWith(QStringLiteral("Y=")) || t.startsWith(QStringLiteral("X="));
}

// Curve labels (column long names, curve titles) may carry rich-text markup such as
// "<i>x</i>" or entities like "&alpha;".
bool looksLikeHtmlLabel(const QString &s)
{
    static const QRegularExpression entityRe(
            QStringLiteral("&(#[0-9]+|#[xX][0-9a-fA-F]+|[a-zA-Z][a-zA-Z0-9]*);"));
    return Plot::hasRichText(s) || s.contains(entityRe);
}

// Status-bar text is plain: strip tags and decode entities instead of showing raw HTML.
QString toPlainStatusText(const QString &s)
{
    if (!looksLikeHtmlLabel(s))
        return s;
    return QTextDocumentFragment::fromHtml(Plot::richTextHtml(s)).toPlainText().simplified();
}

// Rich-text tooltip fragment: keep markup that is already HTML (no double escaping),
// escape plain text so "<" / "&" in ordinary names render literally.
QString toTooltipHtmlFragment(const QString &s)
{
    return looksLikeHtmlLabel(s) ? Plot::richTextHtml(s) : s.toHtmlEscaped();
}
} // namespace

CanvasPicker::CanvasPicker(Graph *graph) : QObject(graph)
{
    pointSelected = false;
    d_editing_marker = nullptr;
    d_forwarded_resizer = nullptr;
    d_left_click_pending = false;

    plotWidget = graph->plotWidget();

    d_hover_dwell_timer = new QTimer(this);
    d_hover_dwell_timer->setSingleShot(true);
    d_hover_dwell_timer->setInterval(120);
    connect(d_hover_dwell_timer, &QTimer::timeout, this, &CanvasPicker::showPendingHoverTooltip);

    QwtPlotCanvas *canvas = plotWidget->canvas();
    canvas->setMouseTracking(true);
    canvas->installEventFilter(this);
    plotWidget->installEventFilter(this);
}

CanvasPicker::~CanvasPicker()
{
    if (d_hover_dwell_timer)
        d_hover_dwell_timer->stop();
    hidePassiveHoverTooltip();
    if (d_z_marquee_band)
        delete d_z_marquee_band;
    auto it = pointerMarquees().find(this);
    if (it != pointerMarquees().end()) {
        if (it->band)
            delete it->band;
        pointerMarquees().erase(it);
    }
}

void CanvasPicker::hidePassiveHoverTooltip()
{
    PassiveDataHoverTooltip::hideIfVisible();
}

bool CanvasPicker::cancelActiveInteraction()
{
    hidePassiveHoverTooltip();
    if (d_hover_dwell_timer)
        d_hover_dwell_timer->stop();
    if (plotWidget)
        plotWidget->clearHoverPoint();

    if (d_z_marquee_active) {
        d_z_marquee_active = false;
        if (d_z_marquee_band)
            d_z_marquee_band->hide();
        if (plotWidget && plotWidget->canvas())
            plotWidget->canvas()->setCursor(Qt::ArrowCursor);
        return true;
    }

    {
        auto it = pointerMarquees().find(this);
        if (it != pointerMarquees().end() && it->active) {
            it->active = false;
            if (it->band)
                it->band->hide();
            return true;
        }
    }

    if (d_ref_line_dragging) {
        Graph *g = plot();
        if (g && d_ref_line_moved && d_ref_line_index >= 0
            && d_ref_line_index < g->referenceLines().size()) {
            Graph::ReferenceLineSpec orig = g->referenceLines()[d_ref_line_index];
            orig.value = d_ref_line_orig_value;
            orig.statMode = d_ref_line_orig_stat_mode;
            orig.label = d_ref_line_orig_label;
            g->updateReferenceLine(d_ref_line_index, orig);
        }
        d_ref_line_dragging = false;
        d_ref_line_moved = false;
        d_ref_line_index = -1;
        d_ref_line_undo_before.clear();
        if (plotWidget && plotWidget->canvas())
            plotWidget->canvas()->setCursor(Qt::ArrowCursor);
        return true;
    }

    if (d_outer_legend_dragging) {
        Graph *g = plot();
        if (g && d_outer_legend_moved && d_outer_legend_key >= 0) {
            if (Legend *leg = dynamic_cast<Legend *>(plotWidget->marker(d_outer_legend_key))) {
                leg->setOrigin(d_outer_legend_orig_origin);
                plotWidget->replot();
            }
        }
        d_outer_legend_dragging = false;
        d_outer_legend_moved = false;
        d_outer_legend_key = -1;
        d_outer_legend_undo_before.clear();
        return true;
    }

    if (d_editing_marker) {
        disableEditing();
        return true;
    }
    return false;
}

bool CanvasPicker::eventFilter(QObject *object, QEvent *e)
{
    Graph *g = plot();
    if (!g || !plotWidget || !plotWidget->canvas())
        return false;

    QVector<int> images = g->imageMarkerKeys();
    QVector<int> texts = g->textMarkerKeys();
    QVector<int> lines = g->lineMarkerKeys();

    if (object == plotWidget) {
        QwtPlotCanvas *cv = plotWidget->canvas();
        if (e->type() == QEvent::MouseMove && d_outer_legend_dragging) {
            const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
            if (!(me->buttons() & Qt::LeftButton)) {
                d_outer_legend_dragging = false;
                d_outer_legend_moved = false;
                d_outer_legend_key = -1;
                d_outer_legend_undo_before.clear();
                return false;
            }
            const QPoint canvasPos = me->pos() - cv->pos();
            if (!d_outer_legend_moved) {
                const int dragThresh = qMax(4, QApplication::startDragDistance());
                if ((canvasPos - d_outer_legend_press_pos).manhattanLength() < dragThresh)
                    return true;
                d_outer_legend_moved = true;
                if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                    bar->hide();
                if (MultiLayer *ml = g->multiLayerParent())
                    d_outer_legend_undo_before = ml->captureUndoSnapshot();
            }
            Legend *leg = (d_outer_legend_key >= 0)
                    ? dynamic_cast<Legend *>(plotWidget->marker(d_outer_legend_key))
                    : nullptr;
            if (leg) {
                const QPoint effCanvasPos = (me->modifiers() & Qt::ShiftModifier)
                        ? constrainAxisPoint(d_outer_legend_press_pos, canvasPos)
                        : canvasPos;
                leg->setOrigin(d_outer_legend_orig_origin
                               + (effCanvasPos - d_outer_legend_press_pos));
                plotWidget->replot();
                if (SelectionMoveResizer *sel = cv->findChild<SelectionMoveResizer *>())
                    sel->recalcBoundingRect();
            }
            return true;
        }

        if (e->type() == QEvent::MouseButtonRelease && d_outer_legend_dragging) {
            const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
            if (me->button() == Qt::LeftButton) {
                const bool moved = d_outer_legend_moved;
                const long legKey = d_outer_legend_key;
                const QString beforeSnap = d_outer_legend_undo_before;
                const QPoint rawCanvasPos = me->pos() - cv->pos();
                const QPoint canvasPos = (me->modifiers() & Qt::ShiftModifier)
                        ? constrainAxisPoint(d_outer_legend_press_pos, rawCanvasPos)
                        : rawCanvasPos;
                const QPoint targetOrigin =
                        d_outer_legend_orig_origin + (canvasPos - d_outer_legend_press_pos);
                d_outer_legend_dragging = false;
                d_outer_legend_moved = false;
                d_outer_legend_key = -1;
                d_outer_legend_undo_before.clear();

                Legend *leg = (legKey >= 0) ? dynamic_cast<Legend *>(plotWidget->marker(legKey))
                                            : nullptr;
                if (moved) {
                    if (leg) {
                        leg->setOrigin(targetOrigin);
                        if (g->legend() == leg)
                            plotWidget->setProperty("_toriLegendAnchor", QVariant());
                        if (g->legend() == leg
                            && plotWidget->property("_outsideRightMargin").toInt() > 0
                            && leg->rect().right() <= cv->width()) {
                            plotWidget->setProperty("_outsideRightMargin", 0);
                            plotWidget->updateLayout();
                            leg->setOrigin(targetOrigin);
                        }
                        plotWidget->replot();
                        if (SelectionMoveResizer *sel = cv->findChild<SelectionMoveResizer *>())
                            sel->recalcBoundingRect();
                        emit g->modifiedGraph();
                        if (MultiLayer *ml = g->multiLayerParent()) {
                            if (!beforeSnap.isEmpty())
                                ml->pushUndoSnapshot(tr("Move Object"), beforeSnap);
                        }
                    }
                } else if (leg && GraphMiniToolbar::isMiniToolbarEnabled()) {
                    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                        bar->popupForLegend(g, leg, me->globalPos(), leg->itemIndexAt(canvasPos));
                }
                return true;
            }
        }

        if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick) {
            const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
            const QPoint canvasPos = me->pos() - cv->pos();
            if (!cv->rect().contains(canvasPos)) {
                Legend *hitLeg = nullptr;
                long hitKey = -1;
                for (auto it = texts.crbegin(); it != texts.crend(); ++it) {
                    const int k = *it;
                    Legend *m = g->textMarker(k);
                    if (m && m->isVisible() && m->rect().contains(canvasPos)) {
                        hitLeg = m;
                        hitKey = k;
                        break;
                    }
                }
                if (hitLeg && hitKey >= 0) {
                    if (e->type() == QEvent::MouseButtonPress) {
                        emit selectPlot();
                        disableEditing();
                        const Graph::GraphSelection::Kind kind = (g->legend() == hitLeg)
                                ? Graph::GraphSelection::LegendBox
                                : Graph::GraphSelection::TextAnnotation;
                        g->setCurrentSelection({ kind, int(hitKey), -1 });
                        if (cv)
                            cv->setFocus(Qt::MouseFocusReason);
                        if (me->button() == Qt::RightButton) {
                            d_outer_legend_dragging = false;
                            emit showMarkerPopupMenu();
                        } else if (me->button() == Qt::LeftButton) {
                            d_outer_legend_dragging = true;
                            d_outer_legend_moved = false;
                            d_outer_legend_key = hitKey;
                            d_outer_legend_press_pos = canvasPos;
                            d_outer_legend_orig_origin = hitLeg->rect().topLeft();
                            d_outer_legend_undo_before.clear();
                        }
                        return true;
                    }
                    if (e->type() == QEvent::MouseButtonDblClick
                        && me->button() == Qt::LeftButton) {
                        d_outer_legend_dragging = false;
                        d_outer_legend_moved = false;
                        d_outer_legend_key = -1;
                        d_outer_legend_undo_before.clear();
                        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                            bar->cancelScheduledAndHide();
                        const int rowIdx =
                                (g->legend() == hitLeg) ? hitLeg->itemIndexAt(canvasPos) : -1;
                        openInlineTextEditorForMarker(g, hitKey, rowIdx);
                        return true;
                    }
                }
            }
        }
        return false;
    }

    if (object != static_cast<QObject *>(plotWidget->canvas())) {
        if (auto *smr = qobject_cast<SelectionMoveResizer *>(object)) {
            if (!s_forwardingSmr && smr->parentWidget() == plotWidget->canvas()) {
                if (e->type() == QEvent::ShortcutOverride) {
                    auto *ke = static_cast<QKeyEvent *>(e);
                    if (ke->key() == Qt::Key_Delete && ke->modifiers() == Qt::NoModifier
                        && !smr->selectedMarkerKeysForGraph(g).isEmpty()) {
                        ke->accept();
                        return true;
                    }
                }
                if (e->type() == QEvent::MouseButtonPress) {
                    const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
                    if (me->button() == Qt::LeftButton
                        && (me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
                        const QPoint canvasPos = smr->mapTo(plotWidget->canvas(), me->pos());
                        QMouseEvent canvasEv(QEvent::MouseButtonPress, canvasPos, me->windowPos(),
                                             me->screenPos(), me->button(), me->buttons(),
                                             me->modifiers(), me->source());
                        if (selectMarker(&canvasEv))
                            return true;
                    }
                    if (me->button() == Qt::LeftButton) {
                        s_smrDragTarget = smr;
                        s_smrPressPos = me->pos();
                        const Qt::CursorShape cs = smr->cursor().shape();
                        s_smrIsMoveOp = (cs == Qt::SizeAllCursor || cs == Qt::ArrowCursor);
                    }
                } else if ((e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease)
                           && smr == s_smrDragTarget && s_smrIsMoveOp) {
                    const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
                    const bool activeDrag = (e->type() == QEvent::MouseButtonRelease)
                            ? (me->button() == Qt::LeftButton)
                            : ((me->buttons() & Qt::LeftButton) != 0);
                    if (activeDrag && (me->modifiers() & Qt::ShiftModifier)) {
                        const QPoint snapped = constrainAxisPoint(s_smrPressPos, me->pos());
                        if (snapped != me->pos()) {
                            s_forwardingSmr = true;
                            QMouseEvent fwd(e->type(), snapped, me->windowPos(), me->screenPos(),
                                            me->button(), me->buttons(), me->modifiers(),
                                            me->source());
                            QCoreApplication::sendEvent(smr, &fwd);
                            s_forwardingSmr = false;
                            if (e->type() == QEvent::MouseButtonRelease)
                                s_smrDragTarget = nullptr;
                            return true;
                        }
                    }
                    if (e->type() == QEvent::MouseButtonRelease)
                        s_smrDragTarget = nullptr;
                }
            }
            return false;
        }
        if (e->type() == QEvent::Hide || e->type() == QEvent::WindowDeactivate
            || e->type() == QEvent::FocusOut) {
            if (d_hover_dwell_timer)
                d_hover_dwell_timer->stop();
            hidePassiveHoverTooltip();
            plotWidget->clearHoverPoint();
        }
        return false;
    }

    if (e->type() == QEvent::ChildAdded) {
        QPointer<QObject> ch(static_cast<QChildEvent *>(e)->child());
        if (auto *smr = qobject_cast<SelectionMoveResizer *>(ch.data())) {
            smr->installEventFilter(this);
        } else if (ch) {
            QTimer::singleShot(0, this, [this, ch]() {
                if (auto *smr = qobject_cast<SelectionMoveResizer *>(ch.data()))
                    smr->installEventFilter(this);
            });
        }
        return false;
    }

    if (e->type() == QEvent::Leave || e->type() == QEvent::Wheel || e->type() == QEvent::Hide
        || e->type() == QEvent::FocusOut || e->type() == QEvent::WindowDeactivate) {
        if (d_hover_dwell_timer)
            d_hover_dwell_timer->stop();
        d_hover_pending_curve_key = -1;
        d_hover_pending_point = -1;
        hidePassiveHoverTooltip();
        plotWidget->clearHoverPoint();
        g->clearHoverHighlight();
        if (e->type() == QEvent::Leave && !d_z_marquee_active && !d_ref_line_dragging
            && !g->zoomOn() && !g->activeTool() && !g->drawLineActive() && !g->drawTextActive()) {
            plotWidget->canvas()->setCursor(Qt::ArrowCursor);
        }
        if (e->type() != QEvent::KeyPress)
            return QObject::eventFilter(object, e);
    }

    switch (e->type()) {
    case QEvent::MouseButtonPress: {
        if (d_hover_dwell_timer)
            d_hover_dwell_timer->stop();
        d_hover_pending_curve_key = -1;
        d_hover_pending_point = -1;
        hidePassiveHoverTooltip();
        plotWidget->clearHoverPoint();
        g->clearHoverHighlight();
        d_frame_click_pending = false;
        d_frame_click_axis = -1;
        plotWidget->flushPendingWheelUndo();
        if (g->scalePicker)
            g->scalePicker->flushPendingWheelUndo();

        emit selectPlot();

        const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
        d_forwarded_resizer = nullptr;

        const Qt::CursorShape curShape = plotWidget->canvas()->cursor().shape();
        if (me->button() == Qt::MiddleButton
            || (me->button() == Qt::LeftButton && !plotWidget->isZKeyPressed()
                && ((me->modifiers() & Qt::AltModifier) || plotWidget->isSpaceKeyPressed()
                    || curShape == Qt::OpenHandCursor || curShape == Qt::ClosedHandCursor))) {
            return false;
        }

        // OriginPro Key-Chord: Z + Left-Drag rubber-band marquee zoom in Pointer mode
        // without locking into sticky modal btnZoomIn!
        if (me->button() == Qt::LeftButton && plotWidget->isZKeyPressed()
            && !(me->modifiers() & (Qt::ControlModifier | Qt::AltModifier))
            && !g->zoomOn() && !g->activeTool() && !g->rangeSelectorsEnabled()
            && !g->drawLineActive() && !g->drawTextActive() && !g->isPiePlot()
            && !g->isTernaryPlot()) {
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
            d_left_click_pending = false;
            d_z_marquee_active = true;
            d_z_marquee_origin = me->pos();
            if (!d_z_marquee_band)
                d_z_marquee_band = new QRubberBand(QRubberBand::Rectangle, plotWidget->canvas());
            d_z_marquee_band->setGeometry(QRect(d_z_marquee_origin, QSize()));
            d_z_marquee_band->show();
            plotWidget->canvas()->setCursor(Qt::CrossCursor);
            return true;
        }

        if (me->button() == Qt::LeftButton && g->drawLineActive()) {
            startLinePoint = me->pos();
            return true;
        }

        if (me->button() == Qt::LeftButton && g->drawTextActive()) {
            MultiLayer *ml = g->multiLayerParent();
            const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
            // With the inline editor open, the editor pushes the one Undo step (adding and
            // typing the text) or removes the text if it is cancelled or left unchanged.
            if (!drawTextMarker(me->pos(), beforeSnap) && ml && !beforeSnap.isEmpty())
                ml->pushUndoSnapshot(tr("Add Text Annotation"), beforeSnap);
            return true;
        }

        if (!g->zoomOn() && !g->activeTool() && !g->rangeSelectorsEnabled()
            && selectMarker(me)) {
            d_left_click_pending = false;
            if (me->button() == Qt::RightButton)
                emit showMarkerPopupMenu();
            return true;
        }

        if (d_editing_marker) {
            d_editing_marker->setEditable(false);
            d_editing_marker = nullptr;
        }

        // Shift/Ctrl + click on an empty spot is an "additive" gesture: it must not wipe the
        // current (possibly multi-) selection. Hits on curves / reference lines still
        // replace the marker selection below.
        const bool additiveClick = (me->button() == Qt::LeftButton)
                && (me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
        const bool toolMode = g->zoomOn() || g->activeTool() || g->rangeSelectorsEnabled();
        if (g->markerSelected() && (!additiveClick || toolMode))
            g->deselectMarker();

        if (toolMode) {
            d_left_click_pending = false;
            return !(me->modifiers() & Qt::ShiftModifier);
        }

        const double dpr = canvasDprScale(plotWidget);
        const int refTolPx = qMax(6, qRound(6.0 * dpr));
        const int curveTolPx = qMax(10, qRound(10.0 * dpr));

        // Check interactive Reference Lines unless cursor is right on top of a data vertex (< 5 px)
        int vDistCheck = 999;
        int vPtCheck = -1;
        const int vKeyCheck =
                g->isPiePlot() ? -1 : plotWidget->closestDataPoint(me->pos(), vDistCheck, vPtCheck);
        const int refHitIdx = (vKeyCheck >= 0 && vDistCheck < qMax(5, qRound(5.0 * dpr)))
                ? -1
                : g->referenceLineAtCanvasPos(me->pos(), refTolPx);
        if (refHitIdx >= 0) {
            d_left_click_pending = false;
            if (g->markerSelected())
                g->deselectMarker();
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
            g->setCurrentSelection({ Graph::GraphSelection::ReferenceLine, refHitIdx, -1 });
            const QVector<Graph::ReferenceLineSpec> refs = g->referenceLines();
            const Graph::ReferenceLineSpec &rspec = refs[refHitIdx];
            if (me->button() == Qt::LeftButton) {
                // The drag threshold in MouseMove is measured from d_press_pos; it must be
                // this press (not a stale earlier click) or a plain click would move the
                // line, clear its statMode and push a bogus undo entry.
                d_press_pos = me->pos();
                d_ref_line_dragging = true;
                d_ref_line_moved = false;
                d_ref_line_index = refHitIdx;
                d_ref_line_orig_value = rspec.value;
                d_ref_line_orig_stat_mode = rspec.statMode;
                d_ref_line_orig_label = rspec.label;
                d_ref_line_undo_before.clear();
                plotWidget->canvas()->setCursor(rspec.orientation == 0 ? Qt::SplitVCursor
                                                                       : Qt::SplitHCursor);
                return true;
            }
            if (me->button() == Qt::RightButton) {
                QMenu refMenu(plotWidget->canvas());
                QAction *editAct = refMenu.addAction(tr("&Edit Reference Line..."));
                QAction *delAct = refMenu.addAction(tr("&Delete Reference Line"));
                QAction *picked = refMenu.exec(ToriUx::menuPosOutsideGraph(
                        &refMenu, me->globalPos(), g, g->multiLayerParent()));
                if (picked == editAct)
                    g->editReferenceLineDialog(refHitIdx);
                else if (picked == delAct)
                    g->removeReferenceLine(refHitIdx);
                return true;
            }
        }

        const int hitAxis = (me->button() == Qt::LeftButton || me->button() == Qt::RightButton)
                ? hitShiftedAxisTitleAxisOnCanvas(plotWidget, g, me->pos())
                : -1;
        if (hitAxis >= 0 && g->scalePicker) {
            d_left_click_pending = false;
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
            if (QwtScaleWidget *sw = plotWidget->axisWidget(hitAxis)) {
                g->deselect();
                g->scalePicker->selectTitle(sw, true);
                if (me->button() == Qt::RightButton)
                    g->showAxisTitleMenu(sw->alignment());
                return true;
            }
        }

        int dist = 999;
        int point = -1;
        int curveKey = g->isPiePlot()
                ? -1
                : plotWidget->closestCurveInteractive(me->pos(), dist, point);
        // Curves drawn on top of each other: clicking the same place again selects the next
        // one there (the nearest comes first). Shift/Ctrl clicks keep their own meaning.
        int overlapPos = -1;
        int overlapCount = 0;
        if (curveKey >= 0 && dist < curveTolPx && me->button() == Qt::LeftButton
            && !(me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
            const QVector<QPair<int, int>> near =
                    plotWidget->curvesNearInteractive(me->pos(), curveTolPx);
            overlapCount = near.size();
            if (overlapCount > 1) {
                const Graph::GraphSelection cur = g->currentSelection();
                const int curKey = (cur.kind == Graph::GraphSelection::Curve && cur.primaryId >= 0
                                    && cur.primaryId < g->curves())
                        ? g->curveKey(cur.primaryId)
                        : -1;
                int at = -1;
                for (int i = 0; i < near.size(); ++i) {
                    if (near[i].first == curKey)
                        at = i;
                }
                const bool samePlace = d_last_curve_click_valid
                        && (me->pos() - d_last_curve_click_pos).manhattanLength() <= 4;
                if (samePlace && at >= 0) {
                    overlapPos = (at + 1) % near.size();
                    curveKey = near[overlapPos].first;
                    point = near[overlapPos].second;
                } else {
                    for (int i = 0; i < near.size(); ++i) {
                        if (near[i].first == curveKey)
                            overlapPos = i;
                    }
                }
            }
        }
        // A right click keeps the curve picked there (one of several drawn on top of each
        // other), so the context menu is for that curve and not the nearest one.
        if (curveKey >= 0 && dist < curveTolPx && me->button() == Qt::RightButton) {
            const Graph::GraphSelection cur = g->currentSelection();
            const int curKey = (cur.kind == Graph::GraphSelection::Curve && cur.primaryId >= 0
                                && cur.primaryId < g->curves())
                    ? g->curveKey(cur.primaryId)
                    : -1;
            if (curKey >= 0 && curKey != curveKey) {
                for (const QPair<int, int> &hit :
                     plotWidget->curvesNearInteractive(me->pos(), curveTolPx)) {
                    if (hit.first == curKey) {
                        curveKey = curKey;
                        point = hit.second;
                        break;
                    }
                }
            }
        }
        const int frameTolPx = qMax(5, qRound(6.0 * dpr));
        int frameDistPx = 999;
        const int hitFrameAxis = (!g->isPiePlot() && !g->isTernaryPlot()
                                  && (me->button() == Qt::LeftButton || me->button() == Qt::RightButton))
                ? hitCanvasFrameBorderAxis(me->pos(), frameTolPx, &frameDistPx)
                : -1;
        const int vertexGuardPx = qMax(6, qRound(6.0 * dpr));
        const bool onDataVertex = (vKeyCheck >= 0 && vDistCheck < vertexGuardPx);
        const bool frameWinsOverCurve = hitFrameAxis >= 0 && !onDataVertex
                && (curveKey < 0 || dist >= curveTolPx
                    || (dist >= vertexGuardPx && frameDistPx <= dist));

        if (frameWinsOverCurve) {
            d_left_click_pending = false;
            d_last_curve_click_valid = false;
            if (g->markerSelected())
                g->deselectMarker();
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
            if (QwtScaleWidget *sw = plotWidget->axisWidget(hitFrameAxis); sw && g->scalePicker) {
                g->deselect();
                g->setProperty("_tg_axis_sel_frame_only", true);
                g->scalePicker->selectLabels(sw, true);
                g->updateSelectionOverlayGeometry();
                if (me->button() == Qt::RightButton) {
                    emit g->scalePicker->axisRightClicked(sw->alignment());
                    return true;
                }
            } else {
                g->setCurrentSelection({ Graph::GraphSelection::Axis, hitFrameAxis, -1 });
                g->setProperty("_tg_axis_sel_frame_only", true);
                g->updateSelectionOverlayGeometry();
            }
            if (me->button() == Qt::LeftButton && !(me->modifiers() & Qt::ShiftModifier)) {
                d_press_pos = me->pos();
                d_frame_click_pending = true;
                d_frame_click_axis = hitFrameAxis;
            }
            return true;
        }

        if (curveKey >= 0 && dist < curveTolPx) {
            d_last_curve_click_pos = me->pos();
            d_last_curve_click_valid = true;
            if (g->markerSelected())
                g->deselectMarker();
            QwtPlotCurve *hitCurve = plotWidget->curve(curveKey);
            if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(hitCurve)) {
                if (DataCurve *mc = er->masterCurve()) {
                    hitCurve = mc;
                    const int mcIdx = g->curveIndex(mc);
                    if (mcIdx >= 0)
                        curveKey = g->curveKey(mcIdx);
                }
            }
            const int cIdx = hitCurve ? g->curveIndex(hitCurve) : g->curveIndex(curveKey);
            const Graph::GraphSelection::Kind kind =
                    (cIdx >= 0 && g->curveType(cIdx) == Graph::ErrorBars)
                    ? Graph::GraphSelection::ErrorBars
                    : Graph::GraphSelection::Curve;
            g->setCurrentSelection({ kind, cIdx, point });
            if (hitCurve && point >= 0 && point < hitCurve->dataSize()) {
                const DataCurve *dc = dynamic_cast<const DataCurve *>(hitCurve);
                const int tblRow = dc ? dc->tableRow(point) : -1;
                const int rowOneBased = (tblRow >= 0 ? tblRow : point) + 1;
                QString dispLabel = (cIdx >= 0) ? g->resolvedAutoCurveLabel(cIdx) : QString();
                if (dispLabel.isEmpty())
                    dispLabel = hitCurve->title().text();
                QString info = QString("%1 [%2]: X=%3, Y=%4")
                                       .arg(toPlainStatusText(dispLabel))
                                       .arg(rowOneBased)
                                       .arg(axisReadoutText(plotWidget, hitCurve->xAxis(),
                                                            hitCurve->x(point)))
                                       .arg(axisReadoutText(plotWidget, hitCurve->yAxis(),
                                                            hitCurve->y(point)));
                if (overlapCount > 1 && overlapPos >= 0)
                    info += QStringLiteral("  ")
                            + tr("(overlapping curves %1/%2: click the same place again for the "
                                 "next one, [ ] keys also step)")
                                      .arg(overlapPos + 1)
                                      .arg(overlapCount);
                emit g->cursorInfo(info);
            }
            if (me->button() == Qt::LeftButton && !(me->modifiers() & Qt::ShiftModifier)) {
                d_press_pos = me->pos();
                d_left_click_pending = true;
            } else {
                d_left_click_pending = false;
            }
        } else {
            d_left_click_pending = false;
            d_last_curve_click_valid = false;
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
            if (me->button() == Qt::LeftButton || me->button() == Qt::RightButton) {
                if (!additiveClick) {
                    g->deselect();
                    g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
                }
                // Pull keyboard focus off any title label / scale widget that kept it,
                // so a later Delete / arrow key cannot act on an unselected title.
                plotWidget->canvas()->setFocus(Qt::MouseFocusReason);
                if (me->button() == Qt::LeftButton && !g->zoomOn() && !g->activeTool()
                    && !g->rangeSelectorsEnabled() && !g->drawLineActive() && !g->drawTextActive()
                    && !plotWidget->isZKeyPressed() && !(me->modifiers() & Qt::AltModifier)) {
                    PointerMarqueeState &ms = pointerMarquees()[this];
                    ms.active = true;
                    ms.additive = additiveClick;
                    ms.origin = me->pos();
                    if (ms.band)
                        ms.band->hide();
                }
                if (additiveClick && g->markerSelected())
                    return true;
            }
        }

        return !(me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
    } break;

    case QEvent::MouseButtonDblClick: {
        if (d_hover_dwell_timer)
            d_hover_dwell_timer->stop();
        hidePassiveHoverTooltip();
        plotWidget->clearHoverPoint();
        d_left_click_pending = false;
        d_ref_line_dragging = false;
        d_forwarded_resizer = nullptr;
        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
            bar->cancelScheduledAndHide();

        const QMouseEvent *dblMe = static_cast<const QMouseEvent *>(e);
        if (dblMe->button() == Qt::MiddleButton)
            return false;
        if (d_editing_marker) {
            return d_editing_marker->eventFilter(plotWidget->canvas(), e);
        }

        long mrkKey = g->selectedMarkerKey();
        if (mrkKey < 0 || !texts.contains(mrkKey)) {
            for (auto it = texts.crbegin(); it != texts.crend(); ++it) {
                const int k = *it;
                Legend *m = g->textMarker(k);
                if (m && m->isVisible() && m->rect().contains(dblMe->pos())) {
                    mrkKey = k;
                    break;
                }
            }
        }
        if (mrkKey >= 0) {
            if (texts.contains(mrkKey)) {
                Legend *leg = g->textMarker(mrkKey);
                if (leg && leg->isVisible() && dblMe->button() == Qt::LeftButton) {
                    const int rowIdx =
                            (g->legend() == leg) ? leg->itemIndexAt(dblMe->pos()) : -1;
                    openInlineTextEditorForMarker(g, mrkKey, rowIdx);
                    return true;
                }
                emit viewTextDialog();
                return true;
            } else if (lines.contains(mrkKey)) {
                emit viewLineDialog();
                return true;
            } else if (images.contains(mrkKey)) {
                emit viewImageDialog();
                return true;
            }
        }

        const double dblDpr = canvasDprScale(plotWidget);
        const int dblRefTolPx = qMax(6, qRound(6.0 * dblDpr));
        const int dblCurveTolPx = qMax(12, qRound(12.0 * dblDpr));

        if (dblMe->button() == Qt::LeftButton && !g->isPiePlot()) {
            const int refIdx = g->referenceLineAtCanvasPos(dblMe->pos(), dblRefTolPx);
            if (refIdx >= 0) {
                g->setCurrentSelection({ Graph::GraphSelection::ReferenceLine, refIdx, -1 });
                g->editReferenceLineDialog(refIdx);
                return true;
            }
        }

        if (dblMe->button() == Qt::LeftButton) {
            const int hitAxis = hitShiftedAxisTitleAxisOnCanvas(plotWidget, g, dblMe->pos());
            if (hitAxis >= 0) {
                if (QwtScaleWidget *sw = plotWidget->axisWidget(hitAxis)) {
                    QRect trRect = g->scalePicker ? g->scalePicker->titleRect(sw) : QRect();
                    if (!trRect.isValid() || trRect.isEmpty())
                        trRect = sw->rect();
                    const QRect globalRect(sw->mapToGlobal(trRect.topLeft()), trRect.size());
                    CanvasInlineTextEditor::openForAxisTitle(g, hitAxis, globalRect);
                    return true;
                }
            }
        }

        if (g->isPiePlot()) {
            emit showPlotDialog(g->curveKey(0));
            return true;
        } else {
            // A double-click on an error bar (off the data marker) opens the error bar
            // settings: the dialog shows the Error Bars tab for an error bar curve.
            int dist = 999, point = -1;
            int curveKey = plotWidget->closestCurveInteractive(dblMe->pos(), dist, point);
            int errDist = 99999;
            const int errKey = plotWidget->errorBarCurveAt(dblMe->pos(), dblCurveTolPx, &errDist);
            if (errKey >= 0 && (curveKey < 0 || errDist <= dist)) {
                // The error bars' own curve (not the master curve): the plot details dialog
                // opens on their "Error Bars" page (ApplicationWindow::showPlotDialog() calls
                // PlotDialog::selectErrorBars()).
                emit showPlotDialog(errKey);
                return true;
            }
            if (curveKey >= 0 && dist < dblCurveTolPx) {
                if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(plotWidget->curve(curveKey))) {
                    if (DataCurve *mc = er->masterCurve()) {
                        const int mcIdx = g->curveIndex(mc);
                        if (mcIdx >= 0)
                            curveKey = g->curveKey(mcIdx);
                    }
                }
                emit showPlotDialog(curveKey);
            } else {
                // A-31: Double-clicking a spectrogram / contour / heatmap opens PlotDialog
                // directly on that spectrogram item (its Colors / Contour tab).
                int specKey = -1;
                for (int i = g->curves() - 1; i >= 0; --i) {
                    Spectrogram *sp = dynamic_cast<Spectrogram *>(g->plotItem(i));
                    if (!sp || !sp->isVisible())
                        continue;
                    const QRectF br = sp->boundingRect();
                    if (!br.isValid() && !br.isNull())
                        continue;
                    const int pxMin = qMin(plotWidget->transform(sp->xAxis(), br.left()),
                                           plotWidget->transform(sp->xAxis(), br.right()));
                    const int pxMax = qMax(plotWidget->transform(sp->xAxis(), br.left()),
                                           plotWidget->transform(sp->xAxis(), br.right()));
                    const int pyMin = qMin(plotWidget->transform(sp->yAxis(), br.top()),
                                           plotWidget->transform(sp->yAxis(), br.bottom()));
                    const int pyMax = qMax(plotWidget->transform(sp->yAxis(), br.top()),
                                           plotWidget->transform(sp->yAxis(), br.bottom()));
                    const QRect hitPx = QRect(QPoint(pxMin, pyMin), QPoint(pxMax, pyMax))
                                                .adjusted(-dblCurveTolPx, -dblCurveTolPx,
                                                          dblCurveTolPx, dblCurveTolPx);
                    if (br.isNull() || hitPx.contains(dblMe->pos())) {
                        specKey = g->curveKey(i);
                        break;
                    }
                }
                emit showPlotDialog(specKey);
            }
            return true;
        }
    } break;

    case QEvent::MouseMove: {
        const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
        if (d_z_marquee_active) {
            if (!(me->buttons() & Qt::LeftButton)) {
                d_z_marquee_active = false;
                if (d_z_marquee_band)
                    d_z_marquee_band->hide();
                return false;
            }
            if (d_z_marquee_band) {
                const QRect box = QRect(d_z_marquee_origin, me->pos())
                                          .normalized()
                                          .intersected(plotWidget->canvas()->rect());
                d_z_marquee_band->setGeometry(box);
            }
            return true;
        }

        {
            auto it = pointerMarquees().find(this);
            if (it != pointerMarquees().end() && it->active) {
                PointerMarqueeState &ms = *it;
                if (!(me->buttons() & Qt::LeftButton)) {
                    ms.active = false;
                    if (ms.band)
                        ms.band->hide();
                    return false;
                }
                const int thresh = qMax(4, QApplication::startDragDistance());
                if ((me->pos() - ms.origin).manhattanLength() >= thresh
                    || (ms.band && ms.band->isVisible())) {
                    if (!ms.band)
                        ms.band = new QRubberBand(QRubberBand::Rectangle, plotWidget->canvas());
                    const QRect box = QRect(ms.origin, me->pos())
                                              .normalized()
                                              .intersected(plotWidget->canvas()->rect());
                    ms.band->setGeometry(box);
                    ms.band->show();
                    return true;
                }
            }
        }

        if (d_ref_line_dragging) {
            if (!(me->buttons() & Qt::LeftButton) || d_ref_line_index < 0
                || d_ref_line_index >= g->referenceLines().size()) {
                d_ref_line_dragging = false;
                d_ref_line_moved = false;
                d_ref_line_index = -1;
                d_ref_line_undo_before.clear();
                hidePassiveHoverTooltip();
                return false;
            }
            const QRect cr = plotWidget->canvas()->rect();
            const QPoint clampedPos(qBound(cr.left(), me->pos().x(), cr.right()),
                                    qBound(cr.top(), me->pos().y(), cr.bottom()));
            if (!d_ref_line_moved) {
                const int dragThresh = qMax(3, QApplication::startDragDistance());
                if ((me->pos() - d_press_pos).manhattanLength() < dragThresh)
                    return true;
                d_ref_line_moved = true;
                if (MultiLayer *ml = g->multiLayerParent())
                    d_ref_line_undo_before = ml->captureUndoSnapshot();
            }
            Graph::ReferenceLineSpec spec = g->referenceLines()[d_ref_line_index];
            const int mapAxis = (spec.orientation == 0) ? QwtPlot::yLeft : QwtPlot::xBottom;
            const double newVal = plotWidget->canvasMap(mapAxis).invTransform(
                    spec.orientation == 0 ? clampedPos.y() : clampedPos.x());
            if (std::isfinite(newVal)) {
                spec.value = newVal;
                spec.statMode.clear();
                if (isAutoGeneratedRefLabel(spec.label)) {
                    spec.label = QStringLiteral("%1 = %2")
                                         .arg(spec.orientation == 0 ? QStringLiteral("Y")
                                                                    : QStringLiteral("X"))
                                         .arg(axisReadoutText(plotWidget, mapAxis, newVal, 4));
                }
                g->updateReferenceLine(d_ref_line_index, spec);
                const QString axisTag =
                        (spec.orientation == 0) ? QStringLiteral("Y") : QStringLiteral("X");
                const QString valStr = axisReadoutText(plotWidget, mapAxis, newVal);
                emit g->cursorInfo(QStringLiteral("%1 = %2").arg(axisTag, valStr));
                const QString tipHtml =
                        QStringLiteral("<span style='color:%1;'>&#9679;</span> <b>%2 = %3</b>")
                                .arg(spec.color.name(), axisTag, valStr);
                PassiveDataHoverTooltip::instance()->showHtmlAtCursor(tipHtml, me->globalPos());
            }
            return true;
        }

        if (d_forwarded_resizer && (me->buttons() & Qt::LeftButton)) {
            const QPoint effCanvasPos = (me->modifiers() & Qt::ShiftModifier)
                    ? constrainAxisPoint(s_resizerPressCanvasPos, me->pos())
                    : me->pos();
            const QPoint localPos =
                    d_forwarded_resizer->mapFrom(plotWidget->canvas(), effCanvasPos);
            QMouseEvent mappedMove(QEvent::MouseMove, localPos, me->windowPos(), me->screenPos(),
                                   me->button(), me->buttons(), me->modifiers(), me->source());
            QCoreApplication::sendEvent(d_forwarded_resizer, &mappedMove);
            return true;
        }

        if (me->buttons() == Qt::NoButton) {
            updatePassiveHoverReadout(me->pos());
            updateHoverCursor(me->pos());
            s_lastHoverPlot = nullptr;
            return false;
        }

        if ((me->buttons() & Qt::MiddleButton)
            || ((me->buttons() & Qt::LeftButton) && (me->modifiers() & Qt::AltModifier)))
            return false;
        if (me->buttons() != Qt::LeftButton)
            return false;

        const QPoint pos = me->pos();
        if (d_left_click_pending && (pos - d_press_pos).manhattanLength() > 5)
            d_left_click_pending = false;
        if (d_frame_click_pending && (pos - d_press_pos).manhattanLength() > 5)
            d_frame_click_pending = false;

        if (g->drawLineActive()) {
            const QPoint endPt = (me->modifiers() & Qt::ShiftModifier)
                    ? snapLineEndpoint45(startLinePoint, pos)
                    : pos;
            drawLineMarker(endPt, g->drawArrow());
            return true;
        }

        return false;
    } break;

    case QEvent::MouseButtonRelease: {
        const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
        if (d_z_marquee_active && me->button() == Qt::LeftButton) {
            d_z_marquee_active = false;
            if (d_z_marquee_band)
                d_z_marquee_band->hide();
            const QRect cr = plotWidget->canvas()->rect();
            const QRect zoomBox = QRect(d_z_marquee_origin, me->pos()).normalized().intersected(cr);
            if (zoomBox.width() >= 6 && zoomBox.height() >= 6) {
                MultiLayer *ml = g->multiLayerParent();
                const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
                g->recordZoomHistorySnapshot();

                auto applyAxisPixelSpan = [&](int axis, int pStart, int pEnd) {
                    if (axis < 0 || axis >= QwtPlot::axisCnt)
                        return;
                    QwtScaleEngine *se = plotWidget->axisScaleEngine(axis);
                    const QwtScaleDiv *scDiv = plotWidget->axisScaleDiv(axis);
                    if (!se || !scDiv)
                        return;
                    const QwtScaleMap map = plotWidget->canvasMap(axis);
                    const double v1 = map.invTransform(pStart);
                    const double v2 = map.invTransform(pEnd);
                    if (!std::isfinite(v1) || !std::isfinite(v2))
                        return;
                    const double newMin = qMin(v1, v2);
                    const double newMax = qMax(v1, v2);
                    if (newMax - newMin <= 1e-15 * qMax(qAbs(newMin), qAbs(newMax)))
                        return;
                    const bool hasBreak = g->axisBreak(axis).enabled;
                    const Graph::AxisBreakSpec brk = g->axisBreak(axis);
                    const bool isLog = hasBreak ? (brk.log10Before && brk.log10After)
                                                : Plot::isLog10ScaleEngine(se);
                    if (isLog && (newMin <= 0.0 || newMax <= 0.0))
                        return;
                    const bool inverted = se->testAttribute(QwtScaleEngine::Inverted)
                            || (scDiv->lowerBound() > scDiv->upperBound());
                    double effStep = 0.0;
                    if (!isLog) {
                        const double userStep = g->axisStep(axis);
                        const double nMaj = (userStep > 0.0) ? ((newMax - newMin) / userStep) : 0.0;
                        if (userStep > 0.0 && nMaj >= 1.5 && nMaj <= 25.0)
                            effStep = userStep;
                    }
                    int maxMajor = qMax(plotWidget->axisMaxMajor(axis), 2);
                    if (hasBreak && g->axisFont(axis).pointSize() >= 20)
                        maxMajor = qMin(maxMajor, 5);
                    const int minorTicks = plotWidget->axisMaxMinor(axis);
                    const int maxMinIntervals =
                            (minorTicks == 1) ? (hasBreak ? 2 : 3)
                                              : ((minorTicks > 1) ? (minorTicks + 1) : 0);
                    QwtScaleDiv div =
                            se->divideScale(newMin, newMax, maxMajor, maxMinIntervals, effStep);
                    if (inverted) {
                        se->setAttribute(QwtScaleEngine::Inverted);
                        if (div.lowerBound() < div.upperBound())
                            div.invert();
                    }
                    plotWidget->setAxisScaleDiv(axis, div);
                    if (hasBreak)
                        plotWidget->applyBreakIndicator(axis);
                    g->setAxisRangeUserFixed(axis, true);
                    plotWidget->syncMirrorAxisIfNeeded(axis);
                };

                applyAxisPixelSpan(QwtPlot::xBottom, zoomBox.left(), zoomBox.right());
                if (plotWidget->movesWithCanvas(QwtPlot::xTop))
                    applyAxisPixelSpan(QwtPlot::xTop, zoomBox.left(), zoomBox.right());
                applyAxisPixelSpan(QwtPlot::yLeft, zoomBox.bottom(), zoomBox.top());
                if (plotWidget->movesWithCanvas(QwtPlot::yRight))
                    applyAxisPixelSpan(QwtPlot::yRight, zoomBox.bottom(), zoomBox.top());

                g->enableAutoscaling(false);
                g->syncChildLinkedLayers();
                g->repositionAnchoredOutsideRightLegend();
                plotWidget->replot();
                g->notifyChanges();
                if (ml && !beforeSnap.isEmpty())
                    ml->pushUndoSnapshot(tr("Zoom Marquee"), beforeSnap);
            }
            plotWidget->canvas()->setCursor(plotWidget->isZKeyPressed() ? Qt::CrossCursor
                                                                        : Qt::ArrowCursor);
            return true;
        }

        if (d_ref_line_dragging && me->button() == Qt::LeftButton) {
            const bool moved = d_ref_line_moved;
            const int refIdx = d_ref_line_index;
            const QString beforeSnap = d_ref_line_undo_before;
            d_ref_line_dragging = false;
            d_ref_line_moved = false;
            d_ref_line_index = -1;
            d_ref_line_undo_before.clear();
            hidePassiveHoverTooltip();
            if (moved) {
                if (MultiLayer *ml = g->multiLayerParent()) {
                    if (!beforeSnap.isEmpty())
                        ml->pushUndoSnapshot(tr("Move Reference Line"), beforeSnap);
                }
            } else if (refIdx >= 0 && !g->zoomOn() && !g->activeTool()) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::isMiniToolbarEnabled()
                            ? GraphMiniToolbar::instance()
                            : nullptr) {
                    bar->popupForReferenceLine(g, refIdx, me->globalPos());
                }
            }
            updateHoverCursor(me->pos());
            return true;
        }

        if (d_forwarded_resizer) {
            QPointer<SelectionMoveResizer> resizer = d_forwarded_resizer;
            d_forwarded_resizer = nullptr;
            d_left_click_pending = false;
            if (resizer) {
                const QPoint prevLegPos = g->legend() ? g->legend()->rect().topLeft() : QPoint();
                const QPoint effCanvasPos = (me->modifiers() & Qt::ShiftModifier)
                        ? constrainAxisPoint(s_resizerPressCanvasPos, me->pos())
                        : me->pos();
                const QPoint localPos = resizer->mapFrom(plotWidget->canvas(), effCanvasPos);
                QMouseEvent mappedRel(QEvent::MouseButtonRelease, localPos, me->windowPos(),
                                      me->screenPos(), me->button(), me->buttons(), me->modifiers(),
                                      me->source());
                QCoreApplication::sendEvent(resizer, &mappedRel);
                if (g->legend() && g->legend()->rect().topLeft() != prevLegPos)
                    plotWidget->setProperty("_toriLegendAnchor", QVariant());
            }
            return true;
        }

        if (g->drawLineActive()) {
            MultiLayer *ml = g->multiLayerParent();
            const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();

            const QPoint rawEndPt(me->x(), me->y());
            const QPoint endPt = (me->modifiers() & Qt::ShiftModifier)
                    ? snapLineEndpoint45(startLinePoint, rawEndPt)
                    : rawEndPt;

            ArrowMarker mrk;
            mrk.attach(g->plotWidget());
            mrk.setStartPoint(startLinePoint);
            mrk.setEndPoint(endPt);
            mrk.setColor(g->arrowDefaultColor());
            mrk.setWidth(g->arrowDefaultWidth());
            mrk.setStyle(g->arrowLineDefaultStyle());
            mrk.setHeadLength(g->arrowHeadDefaultLength());
            mrk.setHeadAngle(g->arrowHeadDefaultAngle());
            mrk.fillArrowHead(g->arrowHeadDefaultFill());
            mrk.drawEndArrow(g->drawArrow());
            mrk.drawStartArrow(false);

            g->addArrow(&mrk);
            g->drawLine(false);
            mrk.detach();
            plotWidget->replot();
            if (ml && !beforeSnap.isEmpty())
                ml->pushUndoSnapshot(tr("Add Arrow"), beforeSnap);

            return true;
        }

        if (me->button() == Qt::LeftButton) {
            auto it = pointerMarquees().find(this);
            if (it != pointerMarquees().end() && it->active) {
                PointerMarqueeState &ms = *it;
                ms.active = false;
                const bool hadBand = ms.band && ms.band->isVisible();
                if (ms.band)
                    ms.band->hide();
                const QRect cr = plotWidget->canvas()->rect();
                const QRect box = QRect(ms.origin, me->pos()).normalized().intersected(cr);
                if (hadBand && box.width() >= 4 && box.height() >= 4) {
                    if (d_editing_marker) {
                        d_editing_marker->setEditable(false);
                        d_editing_marker = nullptr;
                    }
                    if (!ms.additive && g->markerSelected())
                        g->deselectMarker();

                    QVector<QPair<int, Graph::GraphSelection::Kind>> hits;
                    for (int k : g->textMarkerKeys()) {
                        if (Legend *m = g->textMarker(k)) {
                            if (m->isVisible() && m->rect().intersects(box)) {
                                const auto kind = (g->legend() == m)
                                        ? Graph::GraphSelection::LegendBox
                                        : Graph::GraphSelection::TextAnnotation;
                                hits.append(qMakePair(k, kind));
                            }
                        }
                    }
                    for (int k : g->imageMarkerKeys()) {
                        if (ImageMarker *m = g->imageMarker(k)) {
                            if (m->isVisible() && m->rect().intersects(box))
                                hits.append(qMakePair(k, Graph::GraphSelection::ImageAnnotation));
                        }
                    }
                    for (int k : g->lineMarkerKeys()) {
                        if (ArrowMarker *m = g->arrow(k)) {
                            if (m->isVisible()
                                && (m->rect().adjusted(-2, -2, 2, 2).intersects(box)
                                    || segmentIntersectsRect(m->startPoint(), m->endPoint(), box))) {
                                hits.append(qMakePair(k, Graph::GraphSelection::ArrowAnnotation));
                            }
                        }
                    }

                    if (!hits.isEmpty()) {
                        for (const auto &h : hits)
                            g->setSelectedMarker(h.first, g->markerSelected());
                        g->setCurrentSelection({ hits.last().second, hits.last().first, -1 });
                        if (auto *smr = plotWidget->canvas()->findChild<SelectionMoveResizer *>())
                            smr->installEventFilter(this);
                    } else if (!ms.additive) {
                        g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
                    }
                    return true;
                }
            }
        }

        if (me->button() == Qt::LeftButton && d_frame_click_pending) {
            const int frameAxis = d_frame_click_axis;
            d_frame_click_pending = false;
            d_frame_click_axis = -1;
            if (frameAxis >= 0 && (me->pos() - d_press_pos).manhattanLength() <= 5
                && !g->zoomOn() && !g->activeTool() && !g->rangeSelectorsEnabled()
                && !(me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))
                && !g->markerSelected() && !d_editing_marker
                && GraphMiniToolbar::isMiniToolbarEnabled()) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                    bar->popupForAxis(g, frameAxis, me->globalPos(), false);
            }
            return true;
        }

        if (me->button() == Qt::LeftButton && d_left_click_pending) {
            d_left_click_pending = false;
            if ((me->pos() - d_press_pos).manhattanLength() <= 5
                && !g->zoomOn() && !g->activeTool() && !g->rangeSelectorsEnabled()
                && !(me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))
                && !g->markerSelected() && !d_editing_marker && !g->isPiePlot()) {
                GraphMiniToolbar *bar = GraphMiniToolbar::isMiniToolbarEnabled()
                        ? GraphMiniToolbar::instance()
                        : nullptr;
                const Graph::GraphSelection sel = g->currentSelection();
                if (bar
                    && (sel.kind == Graph::GraphSelection::Curve
                        || sel.kind == Graph::GraphSelection::ErrorBars)
                    && sel.primaryId >= 0) {
                    bar->popupForCurve(g, sel.primaryId, me->globalPos(), sel.secondaryId);
                }
            }
        }
        return false;
    } break;

    case QEvent::ShortcutOverride: {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Delete && ke->modifiers() == Qt::NoModifier) {
            const Graph::GraphSelection curSel = g->currentSelection();
            SelectionMoveResizer *smr =
                    plotWidget->canvas()->findChild<SelectionMoveResizer *>();
            const bool hasDeletable =
                    (curSel.kind == Graph::GraphSelection::ReferenceLine && curSel.primaryId >= 0
                     && curSel.primaryId < g->referenceLines().size())
                    || g->markerSelected() || d_editing_marker
                    || (smr && !smr->selectedMarkerKeysForGraph(g).isEmpty())
                    || ((curSel.kind == Graph::GraphSelection::Curve
                         || curSel.kind == Graph::GraphSelection::ErrorBars)
                        && curSel.primaryId >= 0 && curSel.primaryId < g->curves());
            if (hasDeletable) {
                ke->accept();
                return true;
            }
        }
        return false;
    }

    case QEvent::KeyPress: {
        if (d_hover_dwell_timer)
            d_hover_dwell_timer->stop();
        hidePassiveHoverTooltip();
        plotWidget->clearHoverPoint();

        const QKeyEvent *ke = static_cast<const QKeyEvent *>(e);
        const int key = ke->key();
        const Qt::KeyboardModifiers mods = ke->modifiers();

        if (key == Qt::Key_Escape) {
            if (cancelActiveInteraction())
                return true;
            if (g->handleEscapeKey())
                return true;
            disableEditing();
            g->deselect();
            return true;
        }

        const Graph::GraphSelection curSel = g->currentSelection();
        if (key == Qt::Key_Delete) {
            if (curSel.kind == Graph::GraphSelection::ReferenceLine
                && curSel.primaryId >= 0 && curSel.primaryId < g->referenceLines().size()) {
                g->removeReferenceLine(curSel.primaryId);
                return true;
            }
            SelectionMoveResizer *smr =
                    plotWidget->canvas()->findChild<SelectionMoveResizer *>();
            if (g->markerSelected() || d_editing_marker
                || (smr && !smr->selectedMarkerKeysForGraph(g).isEmpty())) {
                disableEditing();
                if (!SelectionMoveResizer::deleteAllSelectedMarkers(g, smr))
                    g->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
                return true;
            }
            if ((curSel.kind == Graph::GraphSelection::Curve
                 || curSel.kind == Graph::GraphSelection::ErrorBars)
                && curSel.primaryId >= 0 && curSel.primaryId < g->curves()) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                    bar->cancelScheduledAndHide();
                MultiLayer *ml = g->multiLayerParent();
                const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
                g->removeCurve(curSel.primaryId);
                g->updatePlot();
                g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
                if (ml && !beforeSnap.isEmpty())
                    ml->pushUndoSnapshot(tr("Remove Curve"), beforeSnap);
                return true;
            }
        }

        if (curSel.kind == Graph::GraphSelection::ReferenceLine && curSel.primaryId >= 0
            && curSel.primaryId < g->referenceLines().size()) {
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                g->editReferenceLineDialog(curSel.primaryId);
                return true;
            }
            const int stepPx = (mods & Qt::ShiftModifier)
                    ? 10
                    : ((mods & (Qt::ControlModifier | Qt::AltModifier)) ? 1 : 2);
            Graph::ReferenceLineSpec rspec = g->referenceLines()[curSel.primaryId];
            int dPx = 0;
            if (rspec.orientation == 0 && (key == Qt::Key_Up || key == Qt::Key_Down))
                dPx = (key == Qt::Key_Up) ? -stepPx : stepPx;
            else if (rspec.orientation == 1 && (key == Qt::Key_Left || key == Qt::Key_Right))
                dPx = (key == Qt::Key_Left) ? -stepPx : stepPx;
            if (dPx != 0) {
                const int mapAxis = (rspec.orientation == 0) ? QwtPlot::yLeft : QwtPlot::xBottom;
                const QwtScaleMap map = plotWidget->canvasMap(mapAxis);
                const double curPx = map.transform(rspec.value);
                const double nextVal = map.invTransform(curPx + double(dPx));
                if (std::isfinite(nextVal)) {
                    MultiLayer *ml = g->multiLayerParent();
                    const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
                    rspec.value = nextVal;
                    rspec.statMode.clear();
                    if (isAutoGeneratedRefLabel(rspec.label)) {
                        rspec.label = QStringLiteral("%1 = %2")
                                              .arg(rspec.orientation == 0 ? QStringLiteral("Y")
                                                                          : QStringLiteral("X"))
                                              .arg(axisReadoutText(plotWidget, mapAxis, nextVal, 4));
                    }
                    g->updateReferenceLine(curSel.primaryId, rspec);
                    if (ml && !beforeSnap.isEmpty())
                        ml->pushUndoSnapshot(tr("Move Reference Line"), beforeSnap, 709);
                }
                return true;
            }
        }

        if (d_editing_marker
            && (key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up
                || key == Qt::Key_Down)) {
            if (d_editing_marker->eventFilter(plotWidget->canvas(), e))
                return true;
        }

        const long selectedMarker = g->selectedMarkerKey();
        if (isEditKey(key) && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
            // Enter / Return / F2 start the same editor as a double-click on the element.
            if (texts.contains(selectedMarker)) {
                if (!openInlineTextEditorForMarker(g, selectedMarker))
                    emit viewTextDialog();
                return true;
            }
            if (lines.contains(selectedMarker)) {
                emit viewLineDialog();
                return true;
            }
            if (images.contains(selectedMarker)) {
                emit viewImageDialog();
                return true;
            }
            if (key == Qt::Key_F2 && curSel.kind == Graph::GraphSelection::ReferenceLine
                && curSel.primaryId >= 0 && curSel.primaryId < g->referenceLines().size()) {
                g->editReferenceLineDialog(curSel.primaryId);
                return true;
            }
            if (curSel.kind == Graph::GraphSelection::PlotTitle) {
                if (QwtTextLabel *tl = plotWidget->titleLabel()) {
                    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                        bar->cancelScheduledAndHide();
                    QRect trRect = tl->textRect();
                    if (!trRect.isValid() || trRect.isEmpty())
                        trRect = tl->rect();
                    const QRect globalRect(tl->mapToGlobal(trRect.topLeft()), trRect.size());
                    CanvasInlineTextEditor::openForPlotTitle(g, globalRect);
                    return true;
                }
            }
            if (curSel.kind == Graph::GraphSelection::AxisTitle && curSel.primaryId >= 0
                && curSel.primaryId < QwtPlot::axisCnt) {
                if (QwtScaleWidget *sw = plotWidget->axisWidget(curSel.primaryId)) {
                    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                        bar->cancelScheduledAndHide();
                    QRect trRect = g->scalePicker ? g->scalePicker->titleRect(sw) : QRect();
                    if (!trRect.isValid() || trRect.isEmpty())
                        trRect = sw->rect();
                    const QRect globalRect(sw->mapToGlobal(trRect.topLeft()), trRect.size());
                    CanvasInlineTextEditor::openForAxisTitle(g, curSel.primaryId, globalRect);
                    return true;
                }
            }
            if (curSel.kind == Graph::GraphSelection::Axis && curSel.primaryId >= 0
                && curSel.primaryId < QwtPlot::axisCnt) {
                if (QwtScaleWidget *sw = plotWidget->axisWidget(curSel.primaryId)) {
                    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                        bar->cancelScheduledAndHide();
                    emit g->axisDblClicked(sw->alignment());
                    return true;
                }
            }
            if ((curSel.kind == Graph::GraphSelection::Curve
                 || curSel.kind == Graph::GraphSelection::ErrorBars)
                && curSel.primaryId >= 0 && curSel.primaryId < g->curves()) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                    bar->cancelScheduledAndHide();
                emit showPlotDialog(int(g->curveKey(curSel.primaryId)));
                return true;
            }
        }
    } break;

    default:
        break;
    }
    return QObject::eventFilter(object, e);
}

void CanvasPicker::disableEditing()
{
    if (d_editing_marker) {
        d_editing_marker->setEditable(false);
        d_editing_marker = nullptr;
    }
}

bool CanvasPicker::openInlineTextEditorForMarker(Graph *g, long markerKey, int legendRow)
{
    if (!g || markerKey < 0 || !g->textMarkerKeys().contains(int(markerKey)))
        return false;
    Plot *pw = g->plotWidget();
    Legend *leg = g->textMarker(markerKey);
    if (!pw || !pw->canvas() || !leg || !leg->isVisible())
        return false;
    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
        bar->cancelScheduledAndHide();
    const QRect localRect = leg->rect();
    const QRect anchorGlobalRect(pw->canvas()->mapToGlobal(localRect.topLeft()), localRect.size());
    return CanvasInlineTextEditor::openForLegendOrText(g, markerKey, legendRow, anchorGlobalRect)
            != nullptr;
}

void CanvasPicker::updateHoverCursor(const QPoint &canvasPos)
{
    Graph *g = plot();
    if (!g || !plotWidget || !plotWidget->canvas())
        return;
    if (g->zoomOn() || g->activeTool() || g->rangeSelectorsEnabled() || g->drawLineActive()
        || g->drawTextActive()) {
        return;
    }
    QwtPlotCanvas *cv = plotWidget->canvas();
    if (plotWidget->isSpaceKeyPressed()) {
        cv->setCursor(Qt::OpenHandCursor);
        return;
    }
    if (plotWidget->isZKeyPressed()) {
        cv->setCursor(Qt::CrossCursor);
        return;
    }

    // Draggable Legend / text / image / arrow annotations (topmost first)
    const QVector<int> hoverTextKeys = g->textMarkerKeys();
    for (auto it = hoverTextKeys.crbegin(); it != hoverTextKeys.crend(); ++it) {
        Legend *m = g->textMarker(*it);
        if (m && m->isVisible() && m->rect().contains(canvasPos)) {
            const QRect mr = m->rect().adjusted(-2, -2, 2, 2);
            g->setHoverHighlightRect(QRect(cv->mapTo(g, mr.topLeft()), mr.size()));
            cv->setCursor(Qt::SizeAllCursor);
            return;
        }
    }
    for (int id : g->imageMarkerKeys()) {
        ImageMarker *im = g->imageMarker(id);
        if (im && im->isVisible() && im->rect().contains(canvasPos)) {
            g->clearHoverHighlight();
            cv->setCursor(Qt::SizeAllCursor);
            return;
        }
    }
    constexpr double kPi = 3.141592653589793238462643;
    for (int id : g->lineMarkerKeys()) {
        ArrowMarker *am = g->arrow(id);
        if (!am || !am->isVisible())
            continue;
        const int tol = qMax(
                6,
                am->width()
                        + int(std::floor(am->headLength() * std::tan(kPi * am->headAngle() / 180.0)
                                         + 0.5)));
        if (am->dist(canvasPos.x(), canvasPos.y()) <= tol) {
            g->clearHoverHighlight();
            cv->setCursor(Qt::SizeAllCursor);
            return;
        }
    }

    const int shiftedAxisEarly = hitShiftedAxisTitleAxisOnCanvas(plotWidget, g, canvasPos);
    if (shiftedAxisEarly >= 0) {
        if (g->scalePicker) {
            if (QwtScaleWidget *sw = plotWidget->axisWidget(shiftedAxisEarly)) {
                const QRect trLocal = g->scalePicker->titleRect(sw).adjusted(-3, -2, 3, 2);
                if (trLocal.isValid() && !trLocal.isEmpty())
                    g->setHoverHighlightRect(QRect(sw->mapTo(g, trLocal.topLeft()), trLocal.size()));
            }
        }
        cv->setCursor(Qt::ArrowCursor);
        return;
    }

    // Reference lines vs curves
    int vDist = 999;
    int vPt = -1;
    int vKey = -1;
    if (!g->isPiePlot()) {
        if (s_lastHoverPlot == plotWidget && s_lastHoverPos == canvasPos) {
            vKey = s_lastHoverKey;
            vDist = s_lastHoverDist;
            vPt = s_lastHoverPt;
        } else {
            vKey = plotWidget->closestDataPoint(canvasPos, vDist, vPt);
        }
    }
    const double dpr = canvasDprScale(plotWidget);
    const int refTolPx = qMax(6, qRound(6.0 * dpr));
    const int curveTolPx = qMax(10, qRound(10.0 * dpr));
    if (!(vKey >= 0 && vDist < qMax(5, qRound(5.0 * dpr)))) {
        const int refIdx = g->referenceLineAtCanvasPos(canvasPos, refTolPx);
        const auto refs = g->referenceLines();
        if (refIdx >= 0 && refIdx < refs.size()) {
            const auto &spec = refs[refIdx];
            const int orient = spec.orientation;
            cv->setCursor(orient == 0 ? Qt::SplitVCursor : Qt::SplitHCursor);
            const QRect cr = cv->rect();
            const int px = plotWidget->canvasMap(orient == 0 ? QwtPlot::yLeft : QwtPlot::xBottom)
                                   .transform(spec.value);
            const QRect refLocal = (orient == 0) ? QRect(cr.left(), px - 4, cr.width(), 8)
                                                 : QRect(px - 4, cr.top(), 8, cr.height());
            g->setHoverHighlightRect(QRect(cv->mapTo(g, refLocal.topLeft()), refLocal.size()));
            return;
        }
    }

    if (!g->isPiePlot()) {
        if (vKey >= 0 && vDist < curveTolPx) {
            g->clearHoverHighlight();
            cv->setCursor(Qt::PointingHandCursor);
            return;
        }
        int cDist = 999;
        int cPt = -1;
        const int cKey = plotWidget->closestCurveInteractive(canvasPos, cDist, cPt);
        if (cKey >= 0 && cDist < curveTolPx) {
            g->clearHoverHighlight();
            cv->setCursor(Qt::PointingHandCursor);
            return;
        }
    }

    if (!g->isPiePlot() && !g->isTernaryPlot()) {
        const int frameAxis = hitCanvasFrameBorderAxis(canvasPos, qMax(5, qRound(6.0 * dpr)));
        if (frameAxis >= 0) {
            g->setHoverHighlightRect(canvasFrameBorderOverlayRect(frameAxis));
            cv->setCursor(Qt::ArrowCursor);
            return;
        }
    }

    g->clearHoverHighlight();
    cv->setCursor(Qt::ArrowCursor);
}

int CanvasPicker::hitCanvasFrameBorderAxis(const QPoint &canvasPos, int tolPx, int *outDistPx) const
{
    if (outDistPx)
        *outDistPx = 999;
    Graph *g = const_cast<CanvasPicker *>(this)->plot();
    if (!g || !plotWidget || !plotWidget->canvas())
        return -1;
    const QRect cr = plotWidget->canvas()->rect();
    if (!cr.contains(canvasPos))
        return -1;
    struct Edge { int axis; int dist; };
    const Edge edges[4] = {
        { QwtPlot::xBottom, cr.bottom() - canvasPos.y() },
        { QwtPlot::yLeft, canvasPos.x() - cr.left() },
        { QwtPlot::xTop, canvasPos.y() - cr.top() },
        { QwtPlot::yRight, cr.right() - canvasPos.x() },
    };
    int bestAxis = -1;
    int bestDist = tolPx + 1;
    for (const Edge &ed : edges) {
        if (ed.dist >= 0 && ed.dist <= tolPx && ed.dist < bestDist
            && plotWidget->axisEnabled(ed.axis) && g->isAxisBackboneVisible(ed.axis)) {
            bestAxis = ed.axis;
            bestDist = ed.dist;
        }
    }
    if (bestAxis >= 0 && outDistPx)
        *outDistPx = bestDist;
    return bestAxis;
}

QRect CanvasPicker::canvasFrameBorderOverlayRect(int axisId) const
{
    Graph *g = const_cast<CanvasPicker *>(this)->plot();
    if (!g || !plotWidget || !plotWidget->canvas())
        return QRect();
    QwtPlotCanvas *cv = plotWidget->canvas();
    const QRect cr(cv->mapTo(g, QPoint(0, 0)), cv->size());
    switch (axisId) {
    case QwtPlot::xBottom:
        return QRect(cr.left(), cr.bottom() - 4, cr.width(), 8);
    case QwtPlot::xTop:
        return QRect(cr.left(), cr.top() - 4, cr.width(), 8);
    case QwtPlot::yLeft:
        return QRect(cr.left() - 4, cr.top(), 8, cr.height());
    case QwtPlot::yRight:
        return QRect(cr.right() - 4, cr.top(), 8, cr.height());
    default:
        return QRect();
    }
}

void CanvasPicker::showPendingHoverTooltip()
{
    Graph *g = plot();
    if (!g || !plotWidget || !plotWidget->canvas() || !plotWidget->canvas()->isVisible()
        || g->zoomOn() || g->activeTool() || g->rangeSelectorsEnabled() || g->drawLineActive()
        || g->drawTextActive() || g->isPiePlot() || QApplication::mouseButtons() != Qt::NoButton
        || plotWidget->isZKeyPressed() || plotWidget->isSpaceKeyPressed()) {
        hidePassiveHoverTooltip();
        return;
    }

    if (d_hover_pending_curve_key < 0 || d_hover_pending_point < 0) {
        hidePassiveHoverTooltip();
        return;
    }

    QwtPlotCurve *c = plotWidget->curve(d_hover_pending_curve_key);
    if (!c || !c->isVisible() || d_hover_pending_point >= c->dataSize()) {
        hidePassiveHoverTooltip();
        return;
    }

    const DataCurve *dc = dynamic_cast<const DataCurve *>(c);
    if (dc && dc->isPointMasked(d_hover_pending_point)) {
        hidePassiveHoverTooltip();
        return;
    }

    const int cIdx = g->curveIndex(c);
    QString curveLabel = (cIdx >= 0) ? g->resolvedAutoCurveLabel(cIdx) : QString();
    if (curveLabel.isEmpty())
        curveLabel = c->title().text().trimmed();

    QColor swatch = c->pen().color();
    if (!swatch.isValid() || swatch.alpha() == 0)
        swatch = c->symbol().pen().color();
    if (!swatch.isValid() || swatch.alpha() == 0)
        swatch = QColor(30, 102, 184);

    const int hoverTblRow = dc ? dc->tableRow(d_hover_pending_point) : -1;
    const int rowOneBased = (hoverTblRow >= 0 ? hoverTblRow : d_hover_pending_point) + 1;
    const double xv = c->x(d_hover_pending_point);
    const double yv = c->y(d_hover_pending_point);

    QString xStr = axisReadoutText(plotWidget, c->xAxis(), xv);
    QString yStr = axisReadoutText(plotWidget, c->yAxis(), yv);

    if (dc) {
        const QList<DataCurve *> errList = const_cast<DataCurve *>(dc)->errorBarsList();
        for (DataCurve *eb : errList) {
            QwtErrorPlotCurve *er = dynamic_cast<QwtErrorPlotCurve *>(eb);
            if (!er || !er->isVisible() || d_hover_pending_point >= er->dataSize())
                continue;
            const double ev = std::fabs(er->errorValue(d_hover_pending_point));
            if (!std::isfinite(ev) || ev <= 0.0)
                continue;
            const QString errTxt =
                    QStringLiteral(" &plusmn; %1").arg(QLocale::c().toString(ev, 'g', 4));
            if (er->direction() == QwtErrorPlotCurve::Vertical)
                yStr += errTxt;
            else
                xStr += errTxt;
        }
    }

    const QString html = QStringLiteral(
                                 "<span style='color:%1;'>&#9679;</span> <b>%2</b><br>"
                                 "<span style='color:#cbd5e1;'>[%3 %4]</span>"
                                 "&nbsp;&nbsp;X = %5,&nbsp;&nbsp;Y = %6")
                                 .arg(swatch.name(), toTooltipHtmlFragment(curveLabel), tr("Row"),
                                      QString::number(rowOneBased), xStr, yStr);

    const QPoint globalCursor = QCursor::pos();
    const QPoint localCursor = plotWidget->canvas()->mapFromGlobal(globalCursor);
    if (!plotWidget->canvas()->rect().adjusted(-4, -4, 4, 4).contains(localCursor)) {
        hidePassiveHoverTooltip();
        return;
    }
    PassiveDataHoverTooltip::instance()->showHtmlAtCursor(html, globalCursor);
}

void CanvasPicker::updatePassiveHoverReadout(const QPoint &canvasPos)
{
    Graph *g = plot();
    if (!g || !plotWidget || g->activeTool() || g->zoomOn() || g->rangeSelectorsEnabled()
        || g->drawLineActive() || g->drawTextActive() || g->isPiePlot()) {
        if (d_hover_dwell_timer)
            d_hover_dwell_timer->stop();
        hidePassiveHoverTooltip();
        if (plotWidget)
            plotWidget->clearHoverPoint();
        return;
    }

    d_hover_last_canvas_pos = canvasPos;
    int vDist = 99999;
    int bestPoint = -1;
    const int bestKey = plotWidget->closestDataPoint(canvasPos, vDist, bestPoint);
    s_lastHoverPlot = plotWidget;
    s_lastHoverPos = canvasPos;
    s_lastHoverKey = bestKey;
    s_lastHoverDist = vDist;
    s_lastHoverPt = bestPoint;
    const QwtPlotCurve *bestCurve = (bestKey >= 0) ? plotWidget->curve(bestKey) : nullptr;

    if (bestCurve && bestPoint >= 0 && vDist <= 14) {
        const DataCurve *dc = dynamic_cast<const DataCurve *>(bestCurve);
        const int bestTblRow = dc ? dc->tableRow(bestPoint) : -1;
        const int rowOneBased = (bestTblRow >= 0 ? bestTblRow : bestPoint) + 1;
        const int cIdx = g->curveIndex(const_cast<QwtPlotCurve *>(bestCurve));
        QString dispLabel = (cIdx >= 0) ? g->resolvedAutoCurveLabel(cIdx) : QString();
        if (dispLabel.isEmpty())
            dispLabel = bestCurve->title().text();
        emit g->cursorInfo(QString("%1 [%2]: X=%3, Y=%4")
                                   .arg(toPlainStatusText(dispLabel))
                                   .arg(rowOneBased)
                                   .arg(axisReadoutText(plotWidget, bestCurve->xAxis(),
                                                        bestCurve->x(bestPoint)))
                                   .arg(axisReadoutText(plotWidget, bestCurve->yAxis(),
                                                        bestCurve->y(bestPoint))));

        // Passive tooltip + subtle hover ring activate within 10 px after 120 ms dwell
        if (vDist < 10 && QApplication::mouseButtons() == Qt::NoButton
            && !plotWidget->isZKeyPressed() && !plotWidget->isSpaceKeyPressed()) {
            plotWidget->setHoverPoint(bestKey, bestPoint);
            if (d_hover_pending_curve_key != bestKey || d_hover_pending_point != bestPoint
                || !PassiveDataHoverTooltip::instance()->isVisible()) {
                d_hover_pending_curve_key = bestKey;
                d_hover_pending_point = bestPoint;
                if (PassiveDataHoverTooltip::instance()->isVisible())
                    showPendingHoverTooltip();
                else if (d_hover_dwell_timer)
                    d_hover_dwell_timer->start(120);
            }
        } else {
            if (d_hover_dwell_timer)
                d_hover_dwell_timer->stop();
            d_hover_pending_curve_key = -1;
            d_hover_pending_point = -1;
            hidePassiveHoverTooltip();
            plotWidget->clearHoverPoint();
        }
    } else {
        if (d_hover_dwell_timer)
            d_hover_dwell_timer->stop();
        d_hover_pending_curve_key = -1;
        d_hover_pending_point = -1;
        hidePassiveHoverTooltip();
        plotWidget->clearHoverPoint();

        int xAxis = (!plotWidget->axisEnabled(QwtPlot::xBottom)
                     && plotWidget->axisEnabled(QwtPlot::xTop))
                ? QwtPlot::xTop
                : QwtPlot::xBottom;
        int yAxis = (!plotWidget->axisEnabled(QwtPlot::yLeft)
                     && plotWidget->axisEnabled(QwtPlot::yRight))
                ? QwtPlot::yRight
                : QwtPlot::yLeft;

        // Use selected curve's (xAxis, yAxis) if a curve is currently selected
        const Graph::GraphSelection sel = g->currentSelection();
        if ((sel.kind == Graph::GraphSelection::Curve
             || sel.kind == Graph::GraphSelection::ErrorBars)
            && sel.primaryId >= 0 && sel.primaryId < g->curves()) {
            if (const QwtPlotItem *selIt = g->plotItem(sel.primaryId)) {
                xAxis = selIt->xAxis();
                yAxis = selIt->yAxis();
            }
        }

        const double vx = plotWidget->invTransform(xAxis, canvasPos.x());
        const double vy = plotWidget->invTransform(yAxis, canvasPos.y());
        emit g->cursorInfo(QString("X=%1, Y=%2")
                                   .arg(axisReadoutText(plotWidget, xAxis, vx))
                                   .arg(axisReadoutText(plotWidget, yAxis, vy)));
    }
}

bool CanvasPicker::drawTextMarker(const QPoint &point, const QString &beforeSnapshot)
{
    Legend mrkT(plotWidget);
    mrkT.setOrigin(point);
    mrkT.setFrameStyle(plot()->textMarkerDefaultFrame());
    mrkT.setFont(plot()->defaultTextMarkerFont());
    mrkT.setTextColor(plot()->textMarkerDefaultColor());
    mrkT.setBackgroundColor(plot()->textMarkerDefaultBackground());
    mrkT.setText(tr("enter your text here"));
    const long newKey = plot()->insertTextMarker(&mrkT);
    plot()->drawText(false);
    emit drawTextOff();

    // C9: type the new text right where it was placed (placeholder is pre-selected).
    if (newKey >= 0 && !ApplicationWindow::isNonInteractiveContext(plotWidget)) {
        if (Legend *created = plot()->textMarker(newKey)) {
            const QRect localRect = created->rect();
            const QRect anchorGlobalRect(plotWidget->canvas()->mapToGlobal(localRect.topLeft()),
                                         localRect.size());
            if (CanvasInlineTextEditor *ed = CanvasInlineTextEditor::openForLegendOrText(
                        plot(), newKey, -1, anchorGlobalRect)) {
                ed->setNewTextAnnotation(beforeSnapshot);
                return true;
            }
        }
    }
    return false;
}

void CanvasPicker::drawLineMarker(const QPoint &point, bool endArrow)
{
    plot()->plotWidget()->canvas()->repaint();
    ArrowMarker mrk;
    mrk.attach(plotWidget);

    int clw = plotWidget->canvas()->lineWidth();
    mrk.setStartPoint(QPoint(startLinePoint.x() + clw, startLinePoint.y() + clw));
    mrk.setEndPoint(QPoint(point.x() + clw, point.y() + clw));
    mrk.setWidth(1);
    mrk.setStyle(Qt::SolidLine);
    mrk.drawEndArrow(endArrow);
    mrk.drawStartArrow(false);

    if (plot()->drawLineActive())
        mrk.setColor(Qt::black);
    else
        mrk.setColor(Qt::red);

    plotWidget->replot();
    mrk.detach();
}

bool CanvasPicker::selectMarker(const QMouseEvent *e)
{
    Graph *g = plot();
    if (!g || !plotWidget || !plotWidget->canvas())
        return false;

    const QPoint point = e->pos();
    const bool shiftMod = (e->modifiers() & Qt::ShiftModifier) != 0;
    const bool ctrlMod = (e->modifiers() & Qt::ControlModifier) != 0;
    const bool additiveMod = shiftMod || ctrlMod;

    // If an ArrowMarker is currently in single-edit mode and the user starts Shift/Ctrl
    // multi-selection on another marker, promote that arrow into SelectionMoveResizer first.
    auto clearOrPromoteEditingMarker = [&](const ArrowMarker *skipArrow = nullptr) {
        if (!d_editing_marker || d_editing_marker == skipArrow)
            return;
        ArrowMarker *prev = d_editing_marker;
        d_editing_marker->setEditable(false);
        d_editing_marker = nullptr;
        if (additiveMod) {
            for (int k : g->lineMarkerKeys()) {
                if (g->arrow(k) == prev) {
                    g->setSelectedMarker(k, g->markerSelected());
                    break;
                }
            }
        }
    };

    auto markerKindForKey = [g](long key) -> Graph::GraphSelection::Kind {
        if (g->textMarkerKeys().contains(int(key))) {
            Legend *leg = g->textMarker(key);
            return (g->legend() == leg) ? Graph::GraphSelection::LegendBox
                                        : Graph::GraphSelection::TextAnnotation;
        }
        if (g->imageMarkerKeys().contains(int(key)))
            return Graph::GraphSelection::ImageAnnotation;
        if (g->lineMarkerKeys().contains(int(key)))
            return Graph::GraphSelection::ArrowAnnotation;
        return Graph::GraphSelection::Layer;
    };

    auto toggleOutOfResizer = [&](SelectionMoveResizer *smr, auto *markerPtr) -> bool {
        if (!smr || !markerPtr || !smr->contains(markerPtr))
            return false;
        smr->removeAll(markerPtr);
        const QList<long> rem = smr->selectedMarkerKeysForGraph(g);
        if (rem.isEmpty()) {
            g->deselectMarker();
            g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
        } else {
            const long keepKey = rem.last();
            g->setSelectedMarker(keepKey, true);
            g->setCurrentSelection({ markerKindForKey(keepKey), int(keepKey), -1 });
        }
        return true;
    };

    auto forwardPressToResizer = [&](const QMouseEvent *me) {
        if (me->button() != Qt::LeftButton || (me->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)))
            return;
        SelectionMoveResizer *resizer =
                plotWidget->canvas()->findChild<SelectionMoveResizer *>();
        if (!resizer)
            return;
        d_forwarded_resizer = resizer;
        s_resizerPressCanvasPos = me->pos();
        const QPoint localPos = resizer->mapFrom(plotWidget->canvas(), me->pos());
        QMouseEvent mappedPress(QEvent::MouseButtonPress, localPos, me->windowPos(),
                                me->screenPos(), me->button(), me->buttons(), me->modifiers(),
                                me->source());
        QCoreApplication::sendEvent(resizer, &mappedPress);
    };

    SelectionMoveResizer *curSmr = plotWidget->canvas()->findChild<SelectionMoveResizer *>();

    // Hit-test topmost (last created, drawn last) first so an annotation placed over
    // the legend wins over the legend underneath it.
    const QVector<int> textKeys = g->textMarkerKeys();
    for (auto it = textKeys.crbegin(); it != textKeys.crend(); ++it) {
        const int i = *it;
        Legend *m = static_cast<Legend *>(plotWidget->marker(i));
        if (!m || !m->isVisible())
            continue;
        if (m->rect().contains(point)) {
            clearOrPromoteEditingMarker();
            if (ctrlMod && curSmr && curSmr->contains(m)) {
                toggleOutOfResizer(curSmr, m);
                return true;
            }
            g->setSelectedMarker(i, additiveMod);
            if (auto *smr = plotWidget->canvas()->findChild<SelectionMoveResizer *>())
                smr->installEventFilter(this);
            const Graph::GraphSelection::Kind kind = (g->legend() == m)
                    ? Graph::GraphSelection::LegendBox
                    : Graph::GraphSelection::TextAnnotation;
            g->setCurrentSelection({ kind, i, -1 });
            forwardPressToResizer(e);
            return true;
        }
    }
    const QVector<int> imageKeys = g->imageMarkerKeys();
    for (auto it = imageKeys.crbegin(); it != imageKeys.crend(); ++it) {
        const int i = *it;
        ImageMarker *m = static_cast<ImageMarker *>(plotWidget->marker(i));
        if (!m || !m->isVisible())
            continue;
        if (m->rect().contains(point)) {
            clearOrPromoteEditingMarker();
            if (ctrlMod && curSmr && curSmr->contains(m)) {
                toggleOutOfResizer(curSmr, m);
                return true;
            }
            g->setSelectedMarker(i, additiveMod);
            if (auto *smr = plotWidget->canvas()->findChild<SelectionMoveResizer *>())
                smr->installEventFilter(this);
            g->setCurrentSelection({ Graph::GraphSelection::ImageAnnotation, i, -1 });
            forwardPressToResizer(e);
            return true;
        }
    }
    constexpr double kPi = 3.141592653589793238462643;
    const QVector<int> lineKeys = g->lineMarkerKeys();
    for (auto it = lineKeys.crbegin(); it != lineKeys.crend(); ++it) {
        const int i = *it;
        ArrowMarker *mrkL = static_cast<ArrowMarker *>(plotWidget->marker(i));
        if (!mrkL || !mrkL->isVisible())
            continue;
        const int d = qMax(
                6,
                mrkL->width()
                        + int(std::floor(mrkL->headLength() * std::tan(kPi * mrkL->headAngle() / 180.0)
                                         + 0.5)));
        const double dist = mrkL->dist(point.x(), point.y());
        if (dist <= d) {
            clearOrPromoteEditingMarker(mrkL);
            if (ctrlMod && curSmr && curSmr->contains(mrkL)) {
                toggleOutOfResizer(curSmr, mrkL);
                return true;
            }
            if (ctrlMod && d_editing_marker == mrkL) {
                mrkL->setEditable(false);
                d_editing_marker = nullptr;
                g->deselectMarker();
                g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
                return true;
            }
            if (additiveMod) {
                if (d_editing_marker == mrkL) {
                    mrkL->setEditable(false);
                    d_editing_marker = nullptr;
                }
                g->setSelectedMarker(i, g->markerSelected());
                if (auto *smr = plotWidget->canvas()->findChild<SelectionMoveResizer *>())
                    smr->installEventFilter(this);
                g->setCurrentSelection({ Graph::GraphSelection::ArrowAnnotation, i, -1 });
                forwardPressToResizer(e);
                return true;
            } else if (e->button() == Qt::RightButton) {
                mrkL->setEditable(false);
                d_editing_marker = nullptr;
                g->setSelectedMarker(i, false);
                g->setCurrentSelection({ Graph::GraphSelection::ArrowAnnotation, i, -1 });
                return true;
            }
            g->deselectMarker();
            mrkL->setEditable(true);
            d_editing_marker = mrkL;
            g->setCurrentSelection({ Graph::GraphSelection::ArrowAnnotation, i, -1 });
            if (e->button() == Qt::LeftButton && !g->zoomOn() && !g->activeTool()) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::isMiniToolbarEnabled()
                            ? GraphMiniToolbar::instance()
                            : nullptr) {
                    bar->popupForArrow(g, i, e->globalPos());
                }
            }
            mrkL->eventFilter(plotWidget->canvas(), const_cast<QMouseEvent *>(e));
            return true;
        }
    }
    return false;
}

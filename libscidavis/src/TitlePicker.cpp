/***************************************************************************
    File                 : TitlePicker.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Title picker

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
#include "TitlePicker.h"
#include "CanvasInlineTextEditor.h"
#include "Graph.h"
#include "GraphMiniToolbar.h"
#include "MultiLayer.h"
#include "Plot.h"

#include <qwt_plot.h>
#include <qwt_plot_canvas.h>
#include <qwt_text_label.h>

#include <QCursor>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPen>

TitlePicker::TitlePicker(QwtPlot *plot) : QObject(plot)
{
    d_selected = false;
    title = (QwtTextLabel *)plot->titleLabel();
    if (title) {
        title->setFocusPolicy(Qt::StrongFocus);
        title->setMouseTracking(true);
        title->installEventFilter(this);
    }
    if (Graph *g = plot ? qobject_cast<Graph *>(plot->parent()) : nullptr) {
        connect(g, &Graph::selectionChanged, this,
                [this](Graph *, const Graph::GraphSelection &) { updateEmptyTitlePlaceholder(); });
        connect(g, &Graph::modifiedGraph, this, [this]() { updateEmptyTitlePlaceholder(); });
    }
}

TitlePicker::~TitlePicker()
{
    // The placeholder lives on the page, outside this layer: take it with the layer.
    if (d_placeholder)
        d_placeholder->deleteLater();
}

void TitlePicker::updateEmptyTitlePlaceholder()
{
    QwtPlot *plt = qobject_cast<QwtPlot *>(parent());
    Graph *g = plt ? qobject_cast<Graph *>(plt->parent()) : nullptr;
    QWidget *host = g ? (g->parentWidget() ? g->parentWidget() : static_cast<QWidget *>(g))
                      : nullptr;
    const bool wanted = g && host && g->isVisible() && plt->canvas()
            && plt->title().text().trimmed().isEmpty()
            && g->currentSelection().kind == Graph::GraphSelection::Layer
            && !CanvasInlineTextEditor::activeEditor()
            && !(g->multiLayerParent() && g->multiLayerParent()->isRestoringSnapshot());
    if (!wanted) {
        if (d_placeholder)
            d_placeholder->hide();
        return;
    }
    if (d_placeholder && d_placeholder->parentWidget() != host) {
        d_placeholder->deleteLater();
        d_placeholder = nullptr;
    }
    if (!d_placeholder) {
        QLabel *lbl = new QLabel(host);
        lbl->setObjectName(QStringLiteral("EmptyGraphTitlePlaceholder"));
        lbl->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(71, 85, 105, 190); background: rgba(255, 255, 255, 200);"
                " border: 1px dashed rgba(100, 116, 139, 160); border-radius: 3px;"
                " padding: 1px 6px; font-family: 'Arial'; font-size: 9pt; }"));
        lbl->setCursor(Qt::PointingHandCursor);
        lbl->installEventFilter(this);
        d_placeholder = lbl;
    }
    QLabel *lbl = d_placeholder.data();
    lbl->setText(tr("Click to add graph title"));
    lbl->setToolTip(tr("Click to type the graph title (not printed or exported)"));
    lbl->adjustSize();
    const QRect pr(plt->mapTo(host, QPoint(0, 0)), plt->size());
    const QRect cr(plt->canvas()->mapTo(host, QPoint(0, 0)), plt->canvas()->size());
    int x = cr.center().x() - lbl->width() / 2;
    int y = pr.top() - lbl->height() - 2;
    if (y < 0)
        y = pr.top() + 2;
    x = qBound(0, x, qMax(0, host->width() - lbl->width()));
    y = qBound(0, y, qMax(0, host->height() - lbl->height()));
    lbl->move(x, y);
    lbl->show();
    lbl->raise();
}

bool TitlePicker::eventFilter(QObject *object, QEvent *e)
{
    Graph *g = parent() ? qobject_cast<Graph *>(parent()->parent()) : nullptr;
    if (d_placeholder && object == d_placeholder.data()) {
        if (e->type() == QEvent::MouseButtonPress
            && static_cast<const QMouseEvent *>(e)->button() == Qt::LeftButton && g) {
            const QRect globalRect(d_placeholder->mapToGlobal(QPoint(0, 0)),
                                   d_placeholder->size());
            d_placeholder->hide();
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
            CanvasInlineTextEditor::openForPlotTitle(g, globalRect);
            return true;
        }
        return false;
    }
    if (object != (QObject *)title)
        return false;

    if (object->inherits("QwtTextLabel") && e->type() == QEvent::MouseButtonDblClick) {
        const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
        if (me->button() != Qt::LeftButton)
            return false;
        d_click_pending = false;
        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
            bar->cancelScheduledAndHide();
        setSelected(true);
        if (g && title) {
            QRect trRect = title->textRect();
            if (!trRect.isValid() || trRect.isEmpty())
                trRect = title->rect();
            const QRect globalRect(title->mapToGlobal(trRect.topLeft()), trRect.size());
            CanvasInlineTextEditor::openForPlotTitle(g, globalRect);
        } else {
            emit doubleClicked();
        }
        return true;
    }

    if (object->inherits("QwtTextLabel") && e->type() == QEvent::MouseButtonPress) {
        const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
        if (me->button() != Qt::LeftButton && me->button() != Qt::RightButton)
            return false;
        if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
            bar->hide();
        if (title)
            title->setFocus();
        setSelected(true);
        emit clicked();
        d_press_pos = me->pos();
        d_click_pending = (me->button() == Qt::LeftButton)
                && !(me->modifiers() & Qt::ShiftModifier);

        if (me->button() == Qt::RightButton)
            emit showTitleMenu();
        // Consume Left/Right press (including Shift+click) so clicking the plot title never
        // bubbles to MultiLayer::mousePressEvent and creates a stale d_layers_selector on Graph.
        return true;
    }

    if (object->inherits("QwtTextLabel") && e->type() == QEvent::MouseButtonRelease) {
        const QMouseEvent *me = static_cast<const QMouseEvent *>(e);
        // A click on the graph title brings up the mini toolbar for its text.
        if (me->button() == Qt::LeftButton && d_click_pending) {
            d_click_pending = false;
            if (g && d_selected && (me->pos() - d_press_pos).manhattanLength() <= 5
                && GraphMiniToolbar::isMiniToolbarEnabled()) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                    bar->popupForGraphTitle(g, me->globalPos());
            }
            return true;
        }
    }

    if (object->inherits("QwtTextLabel") && e->type() == QEvent::KeyPress) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Escape) {
            if (g)
                g->deselect();
            else
                setSelected(false);
            return true;
        }
        if (!d_selected)
            return QObject::eventFilter(object, e);

        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter || ke->key() == Qt::Key_F2)
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
            if (g && title) {
                if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                    bar->cancelScheduledAndHide();
                QRect trRect = title->textRect();
                if (!trRect.isValid() || trRect.isEmpty())
                    trRect = title->rect();
                const QRect globalRect(title->mapToGlobal(trRect.topLeft()), trRect.size());
                CanvasInlineTextEditor::openForPlotTitle(g, globalRect);
                ke->accept();
                return true;
            }
        }
        if (ke->key() == Qt::Key_Left || ke->key() == Qt::Key_Right || ke->key() == Qt::Key_Up
            || ke->key() == Qt::Key_Down) {
            const Qt::KeyboardModifiers mods = ke->modifiers();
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
            if (g && g->nudgeSelectedElement(dx, dy)) {
                ke->accept();
                return true;
            }
        }
        if (ke->key() == Qt::Key_Delete) {
            emit removeTitle();
            return true;
        }
    }

    return QObject::eventFilter(object, e);
}

void TitlePicker::setSelected(bool select)
{
    if (!title)
        return;

    QwtPlot *plt = qobject_cast<QwtPlot *>(parent());
    if (title->text().backgroundPen().style() != Qt::NoPen) {
        QwtText cleanText = title->text();
        cleanText.setBackgroundPen(QPen(Qt::NoPen));
        if (plt)
            plt->setTitle(cleanText);
    }

    if (!select && title->hasFocus()) {
        title->clearFocus();
        if (plt && plt->canvas())
            plt->canvas()->setFocus(Qt::OtherFocusReason);
    }

    if (d_selected == select)
        return;

    d_selected = select;

    if (Graph *g = parent() ? qobject_cast<Graph *>(parent()->parent()) : nullptr) {
        if (select) {
            if (g->currentSelection().kind != Graph::GraphSelection::PlotTitle)
                g->setCurrentSelection({ Graph::GraphSelection::PlotTitle, -1, -1 });
        } else {
            if (g->currentSelection().kind == Graph::GraphSelection::PlotTitle)
                g->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
        }
    }
}

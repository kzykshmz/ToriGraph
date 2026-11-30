/***************************************************************************
    File                 : DataPickerTool.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006,2007 by Ion Vasilief,
                           Tilman Benkert, Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net,
                           knut.franke*gmx.de
    Description          : Plot tool for selecting points on curves.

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
#include "DataPickerTool.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "FunctionCurve.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"
#include "ApplicationWindow.h"
#include "core/Project.h"
#include "core/column/Column.h"

#include <qwt_symbol.h>
#include <qwt_plot_picker.h>
#include <qwt_plot_curve.h>
#include <qwt_scale_draw.h>
#include <QMessageBox>
#include <QLocale>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QUndoStack>

namespace {
QUndoStack *resolveProjectUndoStack(ApplicationWindow *app, Table *t)
{
    if (app && app->project() && app->project()->undoStack())
        return app->project()->undoStack();
    if (t && t->d_future_table)
        return t->d_future_table->undoStack();
    return nullptr;
}

bool isSelectablePickerCurve(Graph *g, int idx, const QwtPlotCurve *c)
{
    if (!c || c->rtti() != QwtPlotItem::Rtti_PlotCurve || c->dataSize() <= 0)
        return false;
    if (g && idx >= 0 && g->curveType(idx) == Graph::ErrorBars)
        return false;
    if (const PlotCurve *pc = dynamic_cast<const PlotCurve *>(c)) {
        if (pc->type() == Graph::ErrorBars)
            return false;
    }
    if (dynamic_cast<const QwtErrorPlotCurve *>(c) != nullptr)
        return false;
    return true;
}
} // namespace

DataPickerTool::DataPickerTool(Graph *graph, ApplicationWindow *app, Mode mode,
                               const QObject *status_target, const char *status_slot)
    : QwtPlotPicker(graph->plotWidget()->canvas()),
      PlotToolInterface(graph),
      d_app(app),
      d_mode(mode),
      d_selected_curve(NULL),
      d_selected_point(0),
      d_move_mode(Free)
{

    d_selection_marker.setTitle(QStringLiteral("__tg_transient_ui_marker__"));
    d_selection_marker.setSymbol(QwtSymbol(QwtSymbol::Ellipse, QBrush(QColor(255, 255, 0, 128)),
                                           QPen(Qt::black, 2), QSize(20, 20)));
    d_selection_marker.setLineStyle(QwtPlotMarker::Cross);
    d_selection_marker.setLinePen(QPen(Qt::red, 1));

    setTrackerMode(QwtPicker::AlwaysOn);
    if (d_mode == Move) {
        setSelectionFlags(QwtPicker::PointSelection | QwtPicker::DragSelection);
        d_graph->plotWidget()->canvas()->setCursor(Qt::PointingHandCursor);
    } else {
        setSelectionFlags(QwtPicker::PointSelection | QwtPicker::ClickSelection);
        d_graph->plotWidget()->canvas()->setCursor(QCursor(QPixmap(":/vizor.xpm"), -1, -1));
    }

    if (status_target)
        connect(this, SIGNAL(statusText(const QString &)), status_target, status_slot);
    switch (d_mode) {
    case Display:
        emit statusText(tr("Click on plot or move cursor to display coordinates!"));
        break;
    case Move:
        emit statusText(tr("Please, click on plot and move cursor!"));
        break;
    case Remove:
        emit statusText(tr("Select point and double click to remove it!"));
        break;
    case Mask:
        emit statusText(tr("Click on a data point to mask it (non-destructively exclude from analysis)!"));
        break;
    case Unmask:
        emit statusText(tr("Click on a masked data point to unmask it!"));
        break;
    }
}

DataPickerTool::~DataPickerTool()
{
    d_selection_marker.detach();
    d_graph->plotWidget()->canvas()->unsetCursor();
}

void DataPickerTool::append(const QPoint &pos)
{
    int dist = 99999, point_index = -1;
    // The tool acts on a data point (mask, remove, move, read): hit-test the points
    // themselves. closestCurve() measures the distance to the line between two points and
    // then returns the nearer end, which can lie far from the cursor.
    const int curve = (d_mode == Unmask)
            ? d_graph->plotWidget()->closestDataPoint(pos, dist, point_index, true, true)
            : d_graph->plotWidget()->closestDataPoint(pos, dist, point_index);
    const int pixelTol = 10;
    if (curve < 0 || dist >= pixelTol) {
        setSelection(NULL, 0);
        return;
    }
    setSelection((QwtPlotCurve *)d_graph->plotWidget()->curve(curve), point_index);
    if (!d_selected_curve)
        return;
    // setSelection() returns early for the same point; the axes may have been rescaled or
    // the window resized since, so the drag must start from the point's current pixel.
    if (d_mode == Move && d_selected_point >= 0
        && d_selected_point < d_selected_curve->dataSize()) {
        d_move_target_pos =
                QPoint(plot()->transform(xAxis(), d_selected_curve->x(d_selected_point)),
                       plot()->transform(yAxis(), d_selected_curve->y(d_selected_point)));
    }

    QwtPlotPicker::append(transform(QwtDoublePoint(d_selected_curve->x(d_selected_point),
                                                   d_selected_curve->y(d_selected_point))));
}

void DataPickerTool::setSelection(QwtPlotCurve *curve, int point_index)
{
    if (curve == d_selected_curve && point_index == d_selected_point
        && d_mode != Mask && d_mode != Unmask)
        return;

    d_selected_curve = curve;
    d_selected_point = point_index;

    if (!d_selected_curve || d_selected_point < 0
        || d_selected_point >= d_selected_curve->dataSize()) {
        d_selected_curve = NULL;
        d_selection_marker.detach();
        if (d_graph && d_graph->plotWidget())
            d_graph->plotWidget()->replot();
        return;
    }

    setAxis(d_selected_curve->xAxis(), d_selected_curve->yAxis());

    d_move_target_pos = QPoint(plot()->transform(xAxis(), d_selected_curve->x(d_selected_point)),
                               plot()->transform(yAxis(), d_selected_curve->y(d_selected_point)));

    const PlotCurve *pcSel = dynamic_cast<const PlotCurve *>(d_selected_curve);
    const int decDigits = d_app ? d_app->d_decimal_digits : 6;
    if (pcSel && pcSel->type() == Graph::Function) {
        emit statusText(QString("%1[%2]: x=%3; y=%4")
                                .arg(d_selected_curve->title().text())
                                .arg(d_selected_point + 1)
                                .arg(QLocale().toString(d_selected_curve->x(d_selected_point), 'G',
                                                        decDigits))
                                .arg(QLocale().toString(d_selected_curve->y(d_selected_point), 'G',
                                                        decDigits)));
    } else {
        DataCurve *dc = dynamic_cast<DataCurve *>(d_selected_curve);
        int row = dc ? dc->tableRow(d_selected_point) : -1;
        Table *t = dc ? dc->table() : nullptr;

        if (dc && (d_mode == Mask || d_mode == Unmask) && row < 0) {
            emit statusText(tr("This data point does not correspond to a single table row and "
                               "cannot be edited."));
        } else if (dc && (d_mode == Mask || d_mode == Unmask)) {
            const bool doMask = (d_mode == Mask);
            MultiLayer *ml = d_graph ? d_graph->multiLayerParent() : nullptr;
            if (ml && ml->undoStack()) {
                if (d_graph->runWithColumnMaskUndo(
                            doMask ? tr("Mask Data Point") : tr("Unmask Data Point"),
                            QList<DataCurve *>() << dc,
                            [&]() { dc->maskPoint(d_selected_point, doMask); })) {
                    d_graph->updateStatReferenceLines();
                    d_graph->notifyChanges();
                }
            } else {
                // Fallback when Graph has no MultiLayer undo stack.
                QUndoStack *undoStack = resolveProjectUndoStack(d_app, t);
                if (undoStack)
                    undoStack->beginMacro(doMask ? tr("Mask Data Point") : tr("Unmask Data Point"));
                dc->maskPoint(d_selected_point, doMask);
                if (undoStack)
                    undoStack->endMacro();
            }
            const int xCol = t ? t->colIndex(dc->xColumnName()) : -1;
            const int yCol = t ? t->colIndex(d_selected_curve->title().text()) : -1;
            const QString xStr = (t && row >= 0 && xCol >= 0)
                    ? t->text(row, xCol)
                    : QLocale().toString(d_selected_curve->x(d_selected_point), 'G', decDigits);
            const QString yStr = (t && row >= 0 && yCol >= 0)
                    ? t->text(row, yCol)
                    : QLocale().toString(d_selected_curve->y(d_selected_point), 'G', decDigits);
            emit statusText(QString("%1 %2[%3]: x=%4; y=%5")
                                    .arg(doMask ? tr("[Masked]") : tr("[Unmasked]"))
                                    .arg(d_selected_curve->title().text())
                                    .arg(row + 1)
                                    .arg(xStr)
                                    .arg(yStr));
            if (d_app)
                d_app->modifiedProject();
        } else if (t && row >= 0) {
            int xCol = t->colIndex(dc->xColumnName());
            int yCol = t->colIndex(d_selected_curve->title().text());
            const QString xStr = (xCol >= 0)
                    ? t->text(row, xCol)
                    : QLocale().toString(d_selected_curve->x(d_selected_point), 'G', decDigits);
            const QString yStr = (yCol >= 0)
                    ? t->text(row, yCol)
                    : QLocale().toString(d_selected_curve->y(d_selected_point), 'G', decDigits);

            emit statusText(QString("%1[%2]: x=%3; y=%4")
                                    .arg(d_selected_curve->title().text())
                                    .arg(row + 1)
                                    .arg(xStr)
                                    .arg(yStr));
        } else {
            emit statusText(QString("%1[%2]: x=%3; y=%4")
                                    .arg(d_selected_curve->title().text())
                                    .arg(d_selected_point + 1)
                                    .arg(QLocale().toString(d_selected_curve->x(d_selected_point),
                                                            'G', decDigits))
                                    .arg(QLocale().toString(d_selected_curve->y(d_selected_point),
                                                            'G', decDigits)));
        }
    }

    QwtDoublePoint selected_point_value(d_selected_curve->x(d_selected_point),
                                        d_selected_curve->y(d_selected_point));
    d_selection_marker.setValue(selected_point_value);
    if (d_selection_marker.plot() == NULL)
        d_selection_marker.attach(d_graph->plotWidget());
    d_graph->replot();
}

bool DataPickerTool::eventFilter(QObject *obj, QEvent *event)
{
    if (d_selected_curve && (!d_graph || d_graph->curveIndex(d_selected_curve) < 0)) {
        d_selected_curve = NULL;
        d_selection_marker.detach();
    }
    switch (event->type()) {
    case QEvent::MouseButtonDblClick:
        switch (d_mode) {
        case Remove:
            removePoint();
            return true;
        default:
            if (d_selected_curve)
                emit selected(d_selected_curve, d_selected_point);
            return true;
        }
    case QEvent::MouseMove:
        if (((QMouseEvent *)event)->modifiers() == Qt::ControlModifier)
            d_move_mode = Vertical;
        else if (((QMouseEvent *)event)->modifiers() == Qt::AltModifier)
            d_move_mode = Horizontal;
        else
            d_move_mode = Free;
        break;

    case QEvent::KeyPress:
        if (keyEventFilter((QKeyEvent *)event))
            return true;
        break;
    default:
        break;
    }
    return QwtPlotPicker::eventFilter(obj, event);
}

bool DataPickerTool::keyEventFilter(QKeyEvent *ke)
{
    const int delta = 5;
    switch (ke->key()) {
    case Qt::Key_Escape:
        if (d_graph && d_graph->handleEscapeKey())
            return true;
        return false;

    case Qt::Key_Enter:
    case Qt::Key_Return:
        if (d_selected_curve)
            emit selected(d_selected_curve, d_selected_point);
        return true;

    case Qt::Key_Up:
        if (d_graph && d_selected_curve) {
            int n_curves = d_graph->curves();
            if (n_curves > 0) {
                int curIdx = d_graph->curveIndex(d_selected_curve);
                int start = (curIdx >= 0 ? curIdx : 0) + 1;
                for (int i = start; i < start + n_curves; ++i) {
                    const int idx = i % n_curves;
                    QwtPlotCurve *c = d_graph->curve(idx);
                    if (isSelectablePickerCurve(d_graph, idx, c)) {
                        setSelection(c, qMin(c->dataSize() - 1, qMax(0, d_selected_point)));
                        break;
                    }
                }
                d_graph->plotWidget()->replot();
            }
        }
        return true;

    case Qt::Key_Down:
        if (d_graph && d_selected_curve) {
            int n_curves = d_graph->curves();
            if (n_curves > 0) {
                int curIdx = d_graph->curveIndex(d_selected_curve);
                int start = (curIdx >= 0 ? curIdx : 0) + n_curves - 1;
                for (int i = start; i > start - n_curves; --i) {
                    const int idx = i % n_curves;
                    QwtPlotCurve *c = d_graph->curve(idx);
                    if (isSelectablePickerCurve(d_graph, idx, c)) {
                        setSelection(c, qMin(c->dataSize() - 1, qMax(0, d_selected_point)));
                        break;
                    }
                }
                d_graph->plotWidget()->replot();
            }
        }
        return true;

    case Qt::Key_Right:
    case Qt::Key_Plus:
        if (d_graph) {
            if (d_selected_curve) {
                int n_points = d_selected_curve->dataSize();
                if (n_points > 0) {
                    setSelection(d_selected_curve, (qMax(0, d_selected_point) + 1) % n_points);
                    d_graph->plotWidget()->replot();
                }
            } else if (d_graph->curves() > 0) {
                for (int i = 0; i < d_graph->curves(); ++i) {
                    if (QwtPlotCurve *c = d_graph->curve(i)) {
                        if (isSelectablePickerCurve(d_graph, i, c)) {
                            setSelection(c, 0);
                            break;
                        }
                    }
                }
            }
        }
        return true;

    case Qt::Key_Left:
    case Qt::Key_Minus:
        if (d_graph) {
            if (d_selected_curve) {
                int n_points = d_selected_curve->dataSize();
                if (n_points > 0) {
                    setSelection(d_selected_curve,
                                 (qMax(0, d_selected_point) - 1 + n_points) % n_points);
                    d_graph->plotWidget()->replot();
                }
            } else if (d_graph->curves() > 0) {
                for (int i = d_graph->curves() - 1; i >= 0; --i) {
                    if (QwtPlotCurve *c = d_graph->curve(i)) {
                        if (isSelectablePickerCurve(d_graph, i, c)) {
                            setSelection(c, 0);
                            break;
                        }
                    }
                }
            }
        }
        return true;

    // The following keys represent a direction, they are
    // organized on the keyboard.
    case Qt::Key_1:
        if (d_mode == Move) {
            moveBy(-delta, delta);
            return true;
        }
        break;
    case Qt::Key_2:
        if (d_mode == Move) {
            moveBy(0, delta);
            return true;
        }
        break;
    case Qt::Key_3:
        if (d_mode == Move) {
            moveBy(delta, delta);
            return true;
        }
        break;
    case Qt::Key_4:
        if (d_mode == Move) {
            moveBy(-delta, 0);
            return true;
        }
        break;
    case Qt::Key_6:
        if (d_mode == Move) {
            moveBy(delta, 0);
            return true;
        }
        break;
    case Qt::Key_7:
        if (d_mode == Move) {
            moveBy(-delta, -delta);
            return true;
        }
        break;
    case Qt::Key_8:
        if (d_mode == Move) {
            moveBy(0, -delta);
            return true;
        }
        break;
    case Qt::Key_9:
        if (d_mode == Move) {
            moveBy(delta, -delta);
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

void DataPickerTool::removePoint()
{
    if (!d_selected_curve || !d_graph || d_graph->curveIndex(d_selected_curve) < 0) {
        d_selected_curve = NULL;
        d_selection_marker.detach();
        return;
    }
    const PlotCurve *pc = dynamic_cast<const PlotCurve *>(d_selected_curve);
    if (pc && pc->type() == Graph::Function) {
        if (!ApplicationWindow::isNonInteractiveContext(d_graph)) {
            QMessageBox::critical(const_cast<Graph *>(d_graph), tr("Remove point error"),
                                  tr("Sorry, but removing points of a function is not possible."));
        }
        return;
    }

    DataCurve *dc = dynamic_cast<DataCurve *>(d_selected_curve);
    Table *t = dc ? dc->table() : nullptr;
    if (!dc || !t)
        return;

    int col = t->colIndex(d_selected_curve->title().text());
    int row = dc->tableRow(d_selected_point);
    if (row < 0) {
        emit statusText(tr("This data point does not correspond to a single table row and "
                           "cannot be edited."));
        return;
    }
    if (col >= 0 && t->column(col) && row >= 0 && row < t->numRows()
        && t->columnType(col) == SciDAVis::ColumnMode::Numeric) {
        QUndoStack *undoStack = resolveProjectUndoStack(d_app, t);
        if (undoStack)
            undoStack->beginMacro(tr("Remove Data Point"));
        t->column(col)->setValueAt(row, 0.0);
        t->column(col)->setInvalid(row, true);
        if (undoStack)
            undoStack->endMacro();
    } else if (!ApplicationWindow::isNonInteractiveContext(d_graph)) {
        QMessageBox::warning(const_cast<Graph *>(d_graph), tr("Warning"),
                             tr("This operation cannot be performed on curves plotted from columns "
                                "having a non-numerical format."));
    }

    d_selection_marker.detach();
    d_graph->plotWidget()->replot();
    d_graph->setFocus();
    d_selected_curve = NULL;
}

void DataPickerTool::move(const QPoint &point)
{
    if (d_selected_curve && (!d_graph || d_graph->curveIndex(d_selected_curve) < 0)) {
        d_selected_curve = NULL;
        d_selection_marker.detach();
    }
    if (d_mode == Move && d_selected_curve) {
        switch (d_move_mode) {
        case Free:
            d_move_target_pos = point;
            break;
        case Vertical:
            d_move_target_pos.setY(point.y());
            break;
        case Horizontal:
            d_move_target_pos.setX(point.x());
            break;
        }
        double new_x_val = d_graph->plotWidget()->invTransform(d_selected_curve->xAxis(),
                                                               d_move_target_pos.x());
        double new_y_val = d_graph->plotWidget()->invTransform(d_selected_curve->yAxis(),
                                                               d_move_target_pos.y());
        d_selection_marker.setValue(new_x_val, new_y_val);
        if (d_selection_marker.plot() == NULL)
            d_selection_marker.attach(d_graph->plotWidget());
        d_graph->replot();

        DataCurve *dc = dynamic_cast<DataCurve *>(d_selected_curve);
        int row = dc ? dc->tableRow(d_selected_point) : -1;
        if (row < 0)
            row = d_selected_point;
        const int decDigits = d_app ? d_app->d_decimal_digits : 6;
        emit statusText(QString("%1[%2]: x=%3; y=%4")
                                .arg(d_selected_curve->title().text())
                                .arg(row + 1)
                                .arg(QLocale().toString(new_x_val, 'G', decDigits))
                                .arg(QLocale().toString(new_y_val, 'G', decDigits)));
    }

    QwtPlotPicker::move(d_move_target_pos);
}

bool DataPickerTool::end(bool ok)
{
    if (d_selected_curve && (!d_graph || d_graph->curveIndex(d_selected_curve) < 0)) {
        d_selected_curve = NULL;
        d_selection_marker.detach();
    }
    if (!ok) {
        if (d_mode == Move && d_selected_curve && d_graph && d_graph->plotWidget()
            && d_selected_point >= 0 && d_selected_point < d_selected_curve->dataSize()) {
            const double origX = d_selected_curve->x(d_selected_point);
            const double origY = d_selected_curve->y(d_selected_point);
            d_move_target_pos = QPoint(
                    d_graph->plotWidget()->transform(d_selected_curve->xAxis(), origX),
                    d_graph->plotWidget()->transform(d_selected_curve->yAxis(), origY));
            d_selection_marker.setValue(origX, origY);
            d_graph->replot();
        }
        return QwtPlotPicker::end(false);
    }
    if (d_mode == Move && d_selected_curve && d_selected_point >= 0
        && d_selected_point < d_selected_curve->dataSize()) {
        Plot *pw = d_graph->plotWidget();
        const double origX = d_selected_curve->x(d_selected_point);
        const double origY = d_selected_curve->y(d_selected_point);
        // The target is held in whole pixels: a coordinate that did not move (plain click,
        // the fixed axis of a vertical / horizontal move, keys 2/8/4/6) keeps its exact value
        // instead of being rewritten with the pixel-rounded one.
        const bool xSame = (d_move_target_pos.x() == pw->transform(d_selected_curve->xAxis(), origX));
        const bool ySame = (d_move_target_pos.y() == pw->transform(d_selected_curve->yAxis(), origY));
        if (!(xSame && ySame)) {
            const double new_x_val = xSame
                    ? origX
                    : pw->invTransform(d_selected_curve->xAxis(), d_move_target_pos.x());
            const double new_y_val = ySame
                    ? origY
                    : pw->invTransform(d_selected_curve->yAxis(), d_move_target_pos.y());
            movePointTo(new_x_val, new_y_val);
        }
    }
    return QwtPlotPicker::end(ok);
}

void DataPickerTool::selectPoint(QwtPlotCurve *curve, int point_index)
{
    setSelection(curve, point_index);
}

bool DataPickerTool::movePointTo(double new_x_val, double new_y_val)
{
    if (!d_selected_curve || !d_graph || d_graph->curveIndex(d_selected_curve) < 0)
        return false;
    const PlotCurve *pc = dynamic_cast<const PlotCurve *>(d_selected_curve);
    if (pc && pc->type() == Graph::Function) {
        if (!ApplicationWindow::isNonInteractiveContext(d_graph)) {
            QMessageBox::critical(d_graph, tr("Move point error"),
                                  tr("Sorry, but moving points of a function is not possible."));
        }
        return false;
    }
    DataCurve *dc = dynamic_cast<DataCurve *>(d_selected_curve);
    Table *t = dc ? dc->table() : nullptr;
    if (!dc || !t)
        return false;
    int row = dc->tableRow(d_selected_point);
    if (row < 0) {
        // Box plots, histograms...: the point is not one table row, nothing to write back.
        emit statusText(tr("This data point does not correspond to a single table row and "
                           "cannot be edited."));
        return false;
    }
    // The curve shows its data with the stack offset (and possibly 0-1 normalisation) applied;
    // the table holds the original values.
    double raw_x = 0.0;
    double raw_y = 0.0;
    if (!dc->displayToRaw(new_x_val, new_y_val, &raw_x, &raw_y)) {
        emit statusText(tr("This data point cannot be moved: the original values of the 0-1 "
                           "normalized curve cannot be recovered."));
        return false;
    }
    // Horizontal bars plot the Y column along the x axis and the X column along the y axis.
    const bool swapped = (dc->type() == Graph::HorizontalBars);
    const double xColValue = swapped ? raw_y : raw_x;
    const double yColValue = swapped ? raw_x : raw_y;
    int xcol = t->colIndex(dc->xColumnName());
    int ycol = t->colIndex(d_selected_curve->title().text());
    if (row < t->numRows() && xcol >= 0 && ycol >= 0 && t->column(xcol) && t->column(ycol)
        && t->columnType(xcol) == SciDAVis::ColumnMode::Numeric
        && t->columnType(ycol) == SciDAVis::ColumnMode::Numeric) {
        QUndoStack *undoStack = resolveProjectUndoStack(d_app, t);
        if (undoStack)
            undoStack->beginMacro(tr("Move Data Point"));
        t->column(xcol)->setValueAt(row, xColValue);
        t->column(ycol)->setValueAt(row, yColValue);
        if (undoStack)
            undoStack->endMacro();
        if (d_app) {
            d_app->updateCurves(t, d_selected_curve->title().text());
            d_app->modifiedProject();
        }
        return true;
    }
    if (!ApplicationWindow::isNonInteractiveContext(d_graph)) {
        QMessageBox::warning(d_graph, tr("Warning"),
                             tr("This operation cannot be performed on curves plotted from "
                                "columns having a non-numerical format."));
    }
    return false;
}

void DataPickerTool::moveBy(int dx, int dy)
{
    if (!d_selected_curve || !d_graph || d_graph->curveIndex(d_selected_curve) < 0)
        return;
    move(d_move_target_pos + QPoint(dx, dy));
    end(true);
}

QwtText DataPickerTool::trackerText(const QwtDoublePoint &point) const
{
    if (!plot() || !plot()->axisScaleDraw(xAxis()) || !plot()->axisScaleDraw(yAxis()))
        return QwtText();
    return plot()->axisScaleDraw(xAxis())->label(point.x()).text() + ", "
            + plot()->axisScaleDraw(yAxis())->label(point.y()).text();
}

#include "ole_test_common.h"
#include "FormatPainter.h"
#include "ModernRibbonAndHud.h"
#include "Note.h"
#include "ScalePicker.h"
#include "UndoHistoryDock.h"
#include "future/core/Project.h"

#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// Suite 134: Format Painter (item 7) and the docked Undo history (item 9).
// Every step goes through the entry point a user reaches: the button (ribbon / menu action /
// mini toolbar), a click on the target, Esc, a click on a history row.
namespace {
int failures134 = 0;
#define CHECK134(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 134: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures134;                                                                         \
        }                                                                                         \
    } while (0)

void pump134(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

void click134(QWidget *target, const QPoint &pos)
{
    QMouseEvent press(QEvent::MouseButtonPress, pos, target->mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, target->mapToGlobal(pos), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &release);
}

void escape134(QWidget *target)
{
    QKeyEvent ev(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &ev);
}

double pt134(const QFont &f)
{
    return f.pointSizeF() > 0.0 ? f.pointSizeF() : double(f.pointSize());
}

//! A graph of two curves (X, 2X+1 and 20-3X) with error bars on curve \a errOn.
MultiLayer *graph134(ApplicationWindow *window, const QString &name, int errOn)
{
    Table *t = window->newTable(name, 6, 4);
    if (!t)
        return nullptr;
    t->setColPlotDesignation(3, SciDAVis::yErr);
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, 2.0 * r + 1.0);
        t->setCell(r, 2, 20.0 - 3.0 * r);
        t->setCell(r, 3, 0.5);
    }
    MultiLayer *ml = window->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                            Graph::LineSymbols);
    if (ml && ml->activeGraph())
        ml->activeGraph()->addErrorBars(t->colName(errOn), t, t->colName(3),
                                        QwtErrorPlotCurve::Vertical);
    return ml;
}

//! The canvas point of data point (x, y) of graph \a g.
QPoint at134(Graph *g, double x, double y)
{
    Plot *p = g->plotWidget();
    return QPoint(p->canvasMap(QwtPlot::xBottom).transform(x),
                  p->canvasMap(QwtPlot::yLeft).transform(y));
}

QColor errorColor134(Graph *g, int master)
{
    QwtPlotCurve *m = g->curve(master);
    for (int i = 0; i < g->curves(); ++i) {
        auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(i));
        if (er && er->masterCurve() == m)
            return er->color();
    }
    return QColor();
}

void focus134(ApplicationWindow *window, MyWidget *w)
{
    window->activateSubWindow(w);
    pump134();
}

bool cursorIsBrush134()
{
    const QCursor *c = QApplication::overrideCursor();
    return c && c->shape() == Qt::BitmapCursor;
}
} // namespace

int runSuite134FormatPainterAndUndoHistory(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 134: Format Painter and the Undo history panel...\n";
    failures134 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->confirmCloseNotes = false;
    window->resize(1280, 900);
    window->show();
    pump134();

    FormatPainter *painter = FormatPainter::instance();
    QAction *painterAction = window->findChild<QAction *>(QStringLiteral("actionFormatPainter"));
    CHECK134(painter && painterAction && painterAction->isCheckable(),
             "Format Painter action missing");

    MultiLayer *mlA = graph134(window, QStringLiteral("PaintA134"), 1);
    MultiLayer *mlB = graph134(window, QStringLiteral("PaintB134"), 2);
    Graph *gA = mlA ? mlA->activeGraph() : nullptr;
    Graph *gB = mlB ? mlB->activeGraph() : nullptr;
    CHECK134(gA && gB && gA->curves() == 3 && gB->curves() == 3, "test graphs missing");
    if (!painter || !painterAction || !gA || !gB) {
        delete window;
        qApp->setProperty("torigraph_noninteractive", previousInteractive);
        QApplication::setQuitOnLastWindowClosed(previousQuit);
        return 1;
    }
    Plot *pA = gA->plotWidget();
    Plot *pB = gB->plotWidget();
    int beforeCurvePaste = -1; // B's history position before the curve paste (134a)
    // Undo / Redo restore a snapshot that rebuilds the layers: look them up again.
    auto relink = [&]() {
        gA = mlA->activeGraph();
        gB = mlB->activeGraph();
        pA = gA ? gA->plotWidget() : nullptr;
        pB = gB ? gB->plotWidget() : nullptr;
    };
    gB->setAxisTitle(QwtPlot::xBottom, QStringLiteral("X134"));
    gB->setAxisTitle(QwtPlot::yLeft, QStringLiteral("Y134"));
    gB->replot();
    pump134(120);

    // -------------------------------------------------------------------------------------
    // 134a: curve -> curve from the ribbon / menu action. Colour, line width and style,
    // symbol shape, size and fill, error bar colour; not the data, not the axis range.
    {
        QPen pen(QColor(200, 30, 30), 3.0, Qt::DashLine);
        gA->setCurvePen(0, pen);
        QwtSymbol sym(QwtSymbol::Rect, QBrush(QColor(20, 60, 220)), QPen(QColor(200, 30, 30), 1.5),
                      QSize(11, 11));
        gA->setCurveSymbol(0, sym);
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(gA->curve(2)))
            er->setColor(QColor(0, 150, 60));
        gA->replot();
        focus134(window, mlA);
        click134(pA->canvas(), at134(gA, 2.0, 5.0));
        pump134();
        relink();
        CHECK134(gA->currentSelection().kind == Graph::GraphSelection::Curve
                         && gA->currentSelection().primaryId == 0,
                 "134a: clicking the source curve did not select it");

        const double yBefore = gB->curve(1)->y(0);
        const int nBefore = gB->curve(1)->dataSize();
        const double xLo = pB->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
        const double xHi = pB->axisScaleDiv(QwtPlot::xBottom)->upperBound();
        const QRect frameB = MultiLayer::layerFrameRect(gB);
        const QColor oldColor = gB->curve(1)->pen().color();
        const int stepsB = mlB->undoStack()->count();
        beforeCurvePaste = mlB->undoStack()->index();

        painterAction->trigger();
        CHECK134(painter->isArmed() && painter->kind() == FormatPainter::Kind::Curve,
                 "134a: the button did not take the curve format");
        CHECK134(painterAction->isChecked(), "134a: the button is not shown pressed");
        CHECK134(cursorIsBrush134(), "134a: the cursor did not turn into a brush");

        focus134(window, mlB);
        click134(pB->canvas(), at134(gB, 1.0, 17.0));
        pump134();
        relink();
        QwtPlotCurve *c = gB->curve(1);
        CHECK134(c->pen().color() == QColor(200, 30, 30) && std::fabs(c->pen().widthF() - 3.0) < 1e-9
                         && c->pen().style() == Qt::DashLine,
                 "134a: colour / width / line style not copied");
        CHECK134(c->symbol().style() == QwtSymbol::Rect && c->symbol().size() == QSize(11, 11)
                         && c->symbol().brush().color() == QColor(20, 60, 220),
                 "134a: symbol shape / size / fill not copied");
        CHECK134(errorColor134(gB, 1) == QColor(0, 150, 60), "134a: error bar colour not copied");
        CHECK134(gB->curve(0)->pen().color() != QColor(200, 30, 30),
                 "134a: the other curve was changed too");
        CHECK134(c->dataSize() == nBefore && std::fabs(c->y(0) - yBefore) < 1e-12,
                 "134a: the data changed");
        CHECK134(std::fabs(pB->axisScaleDiv(QwtPlot::xBottom)->lowerBound() - xLo) < 1e-12
                         && std::fabs(pB->axisScaleDiv(QwtPlot::xBottom)->upperBound() - xHi) < 1e-12,
                 "134a: the axis range changed");
        CHECK134(MultiLayer::layerFrameRect(gB) == frameB, "134a: the plot frame moved");
        CHECK134(!painter->isArmed() && !painterAction->isChecked() && !cursorIsBrush134(),
                 "134a: one paste did not end the mode");
        CHECK134(mlB->undoStack()->count() == stepsB + 1, "134a: the paste is not one Undo step: "
                                                                  << stepsB << " -> "
                                                                  << mlB->undoStack()->count());
        window->undo();
        pump134();
        relink();
        CHECK134(gB->curve(1)->pen().color() == oldColor, "134a: Undo did not restore the curve");
        window->redo();
        pump134();
        relink();
        CHECK134(gB->curve(1)->pen().color() == QColor(200, 30, 30),
                 "134a: Redo did not paste the curve format again");
        gB->deselect();
        gA->deselect();
    }

    // -------------------------------------------------------------------------------------
    // 134b: graph -> graph from the mini toolbar of the canvas. Axis title / tick number fonts
    // and colours, tick length and direction, frame, legend format, background; the plot frame
    // keeps its size and the axis ranges stay.
    {
        QFont titleFont(QStringLiteral("Arial"), 19);
        titleFont.setBold(true);
        gA->setAxisTitleFont(QwtPlot::xBottom, titleFont);
        gA->setAxisTitleColor(QwtPlot::xBottom, QColor(0, 110, 40));
        gA->setAxisFont(QwtPlot::yLeft, QFont(QStringLiteral("Arial"), 15));
        QList<int> ticks = gB->plotWidget()->getMajorTicksType();
        const int inward = ticks.value(0) == 3 ? 1 : 3;
        gA->setMajorTicksType(QList<int>{ inward, inward, inward, inward });
        gA->setTicksLength(4, 13);
        gA->drawCanvasFrame(true, 3, QColor(180, 0, 0));
        gA->setCanvasBackground(QColor(255, 250, 220));
        if (Legend *leg = gA->legend()) {
            leg->setFont(QFont(QStringLiteral("Arial"), 16));
            leg->setTextColor(QColor(10, 80, 160));
        }
        gA->replot();
        pump134();
        relink();

        const QRect frameB = MultiLayer::layerFrameRect(gB);
        const double yLo = pB->axisScaleDiv(QwtPlot::yLeft)->lowerBound();
        const double yHi = pB->axisScaleDiv(QwtPlot::yLeft)->upperBound();
        const int stepsB = mlB->undoStack()->count();
        const double oldTitlePt = pt134(gB->axisTitleFont(QwtPlot::xBottom));

        GraphMiniToolbar *bar = GraphMiniToolbar::instance();
        CHECK134(bar, "134b: mini toolbar missing");
        if (bar) {
            // the mini toolbar shows only in an interactive session (as in Suite 127)
            qApp->setProperty("torigraph_noninteractive", QVariant());
            const bool previousMini = GraphMiniToolbar::isMiniToolbarEnabled();
            GraphMiniToolbar::setMiniToolbarEnabled(true);
            focus134(window, mlA);
            bar->popupForCanvas(gA, pA->canvas()->mapToGlobal(QPoint(20, 20)));
            QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
            QToolButton *mini = nullptr;
            for (QToolButton *b : bar->findChildren<QToolButton *>(QStringLiteral("MiniFormatPainter"))) {
                if (!b->isHidden())
                    mini = b;
            }
            CHECK134(mini, "134b: the canvas mini toolbar has no Format Painter button");
            if (mini)
                mini->click();
            CHECK134(painter->isArmed() && painter->kind() == FormatPainter::Kind::Layer,
                     "134b: the mini toolbar button did not take the graph format");
            GraphMiniToolbar::setMiniToolbarEnabled(previousMini);
            qApp->setProperty("torigraph_noninteractive", true);
        }
        focus134(window, mlB);
        click134(pB->canvas(), QPoint(pB->canvas()->width() / 2, pB->canvas()->height() / 2));
        pump134();
        relink();
        CHECK134(!painter->isArmed(), "134b: the paste did not end the mode");
        const QFont bt = gB->axisTitleFont(QwtPlot::xBottom);
        CHECK134(std::fabs(pt134(bt) - 19.0) < 1e-6 && bt.bold(),
                 "134b: axis title font not copied: " << pt134(bt));
        CHECK134(gB->axisTitleColor(QwtPlot::xBottom) == QColor(0, 110, 40),
                 "134b: axis title colour not copied");
        CHECK134(std::fabs(pt134(gB->axisFont(QwtPlot::yLeft)) - 15.0) < 1e-6,
                 "134b: tick number font not copied");
        CHECK134(pB->getMajorTicksType().value(0) == inward, "134b: tick direction not copied");
        CHECK134(gB->majorTickLength() == 13 && gB->minorTickLength() == 4,
                 "134b: tick length not copied");
        CHECK134(gB->framed() && gB->canvasFrameWidth() == 3
                         && gB->canvasFrameColor() == QColor(180, 0, 0),
                 "134b: frame not copied");
        CHECK134(pB->canvasBackground() == QColor(255, 250, 220), "134b: background not copied");
        if (gB->legend()) {
            CHECK134(std::fabs(pt134(gB->legend()->font()) - 16.0) < 1e-6
                             && gB->legend()->textColor() == QColor(10, 80, 160),
                     "134b: legend format not copied");
        }
        CHECK134(MultiLayer::layerFrameRect(gB) == frameB,
                 "134b: the plot frame changed size: " << frameB.width() << "x" << frameB.height()
                                                       << " -> "
                                                       << MultiLayer::layerFrameRect(gB).width()
                                                       << "x"
                                                       << MultiLayer::layerFrameRect(gB).height());
        CHECK134(std::fabs(pB->axisScaleDiv(QwtPlot::yLeft)->lowerBound() - yLo) < 1e-12
                         && std::fabs(pB->axisScaleDiv(QwtPlot::yLeft)->upperBound() - yHi) < 1e-12,
                 "134b: the axis range changed");
        CHECK134(gB->curve(1)->pen().color() == QColor(200, 30, 30),
                 "134b: a graph format changed the curves");
        CHECK134(mlB->undoStack()->count() == stepsB + 1, "134b: the paste is not one Undo step");
        window->undo();
        pump134();
        relink();
        CHECK134(std::fabs(pt134(gB->axisTitleFont(QwtPlot::xBottom)) - oldTitlePt) < 1e-6,
                 "134b: Undo did not restore the axis title");
        window->redo();
        pump134();
        relink();
        gB->deselect();
    }

    // -------------------------------------------------------------------------------------
    // 134c: text -> text from the ribbon button. Font, size, colour, bold; double-click keeps
    // the painter on for several targets; Esc ends it.
    {
        gA->setTitle(QStringLiteral("Title A134"));
        QFont tf(QStringLiteral("Times New Roman"), 22);
        tf.setBold(true);
        gA->setTitleFont(tf);
        gA->setTitleColor(QColor(220, 120, 0));
        gA->replot();
        focus134(window, mlA);
        QWidget *titleLabel = pA->titleLabel();
        CHECK134(titleLabel && titleLabel->isVisible(), "134c: graph title missing");
        if (titleLabel)
            click134(titleLabel, titleLabel->rect().center());
        pump134();
        relink();
        CHECK134(gA->currentSelection().kind == Graph::GraphSelection::PlotTitle,
                 "134c: clicking the title did not select it");

        auto *ribbonBtn = window->findChild<QToolButton *>(QStringLiteral("RibbonHomeFormatPainterBtn"));
        CHECK134(ribbonBtn, "134c: ribbon Format Painter button missing");
        if (ribbonBtn) {
            ribbonBtn->click();
            ribbonBtn->click(); // a double-click: paste several times
        }
        CHECK134(painter->isArmed() && painter->isSticky()
                         && painter->kind() == FormatPainter::Kind::Text,
                 "134c: double-clicking the button did not keep the painter on");

        const QRect frameB = MultiLayer::layerFrameRect(gB);
        focus134(window, mlB);
        QwtScaleWidget *yAxisW = pB->axisWidget(QwtPlot::yLeft);
        if (yAxisW && gB->scalePicker)
            click134(yAxisW, gB->scalePicker->titleRect(yAxisW).center());
        pump134();
        relink();
        const QFont yt = gB->axisTitleFont(QwtPlot::yLeft);
        CHECK134(yt.family() == QLatin1String("Times New Roman") && std::fabs(pt134(yt) - 22.0) < 1e-6
                         && yt.bold() && gB->axisTitleColor(QwtPlot::yLeft) == QColor(220, 120, 0),
                 "134c: title format not pasted onto the axis title: " << yt.family().toStdString()
                                                                         << " " << pt134(yt));
        CHECK134(painter->isArmed(), "134c: the painter stopped after one paste in sticky mode");
        if (Legend *legB = gB->legend()) {
            click134(pB->canvas(), legB->rect().center());
            pump134();
            relink();
            CHECK134(legB->font().family() == QLatin1String("Times New Roman")
                             && std::fabs(pt134(legB->font()) - 22.0) < 1e-6
                             && legB->textColor() == QColor(220, 120, 0),
                     "134c: title format not pasted onto the legend");
        }
        CHECK134(MultiLayer::layerFrameRect(gB) == frameB, "134c: the plot frame changed size");
        escape134(pB->canvas());
        CHECK134(!painter->isArmed() && !cursorIsBrush134() && !painterAction->isChecked(),
                 "134c: Esc did not end the painter");
        gB->deselect();
    }

    // -------------------------------------------------------------------------------------
    // 134d: Esc right after the button cancels: the next click pastes nothing.
    {
        focus134(window, mlA);
        gA->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
        painterAction->trigger();
        CHECK134(painter->isArmed(), "134d: painter not armed");
        escape134(pA->canvas());
        CHECK134(!painter->isArmed() && !cursorIsBrush134(), "134d: Esc did not cancel");
        const QColor before = gB->curve(0)->pen().color();
        const int stepsB = mlB->undoStack()->count();
        focus134(window, mlB);
        click134(pB->canvas(), at134(gB, 1.0, 3.0));
        pump134();
        relink();
        CHECK134(gB->curve(0)->pen().color() == before && mlB->undoStack()->count() == stepsB,
                 "134d: a click after Esc still pasted");
        gB->deselect();
    }

    // -------------------------------------------------------------------------------------
    // 134e: a curve format does not go onto a text: nothing changes, the painter waits.
    {
        focus134(window, mlA);
        gA->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
        painterAction->trigger();
        focus134(window, mlB);
        const QFont before = gB->axisTitleFont(QwtPlot::xBottom);
        const int stepsB = mlB->undoStack()->count();
        QwtScaleWidget *xAxisW = pB->axisWidget(QwtPlot::xBottom);
        if (xAxisW && gB->scalePicker)
            click134(xAxisW, gB->scalePicker->titleRect(xAxisW).center());
        pump134();
        relink();
        CHECK134(gB->axisTitleFont(QwtPlot::xBottom) == before && mlB->undoStack()->count() == stepsB,
                 "134e: a curve format was pasted onto an axis title");
        CHECK134(painter->isArmed(), "134e: the painter stopped on a target that does not fit");
        painterAction->trigger(); // the button again ends it (a click happened in between)
        CHECK134(!painter->isArmed(), "134e: the button did not end the painter");
        gB->deselect();
    }

    // -------------------------------------------------------------------------------------
    // 134f: the Undo history panel: closed by default, opened from the View menu, follows the
    // active window.
    UndoHistoryDock *dock = window->undoHistoryDock();
    QAction *panelAction = window->findChild<QAction *>(QStringLiteral("actionShowUndoHistoryPanel"));
    CHECK134(dock && panelAction, "134f: Undo history panel or its action missing");
    if (dock && panelAction) {
        CHECK134(dock->isHidden() && !panelAction->isChecked(), "134f: the panel is not closed by default");
        int menus = 0;
        for (QWidget *w : panelAction->associatedWidgets()) {
            if (qobject_cast<QMenu *>(w))
                ++menus;
        }
        CHECK134(menus >= 2, "134f: the panel is not in both the View menu and the ribbon: " << menus);
        panelAction->trigger();
        pump134();
        relink();
        CHECK134(!dock->isHidden() && panelAction->isChecked(), "134f: the action did not open the panel");

        focus134(window, mlA);
        pump134();
        relink();
        CHECK134(dock->shownStack() == mlA->undoStack(), "134f: the panel does not show graph A");
        CHECK134(dock->historyList()->count() == mlA->undoStack()->count() + 1,
                 "134f: rows do not match the history of A");
        focus134(window, mlB);
        pump134();
        relink();
        CHECK134(dock->shownStack() == mlB->undoStack(), "134f: the panel did not follow graph B");
        CHECK134(dock->historyList()->count() == mlB->undoStack()->count() + 1,
                 "134f: rows do not match the history of B");
        CHECK134(dock->historyList()->currentRow() == mlB->undoStack()->index(),
                 "134f: the current step is not marked");
        if (Table *tA = window->table(QStringLiteral("PaintA134"))) {
            focus134(window, tA);
            pump134();
            relink();
            CHECK134(dock->shownStack() == window->project()->undoStack(),
                     "134f: worksheets do not show the shared history");
        }
        if (Note *note = window->newNote(QStringLiteral("Note134"))) {
            focus134(window, note);
            pump134();
            relink();
            CHECK134(!dock->shownStack() && !dock->historyList()->isEnabled(),
                     "134f: a note shows a history it does not keep");
        }

        // 134g: clicking a row goes back to that step, clicking the last row goes forward.
        focus134(window, mlB);
        pump134();
        relink();
        QUndoStack *us = mlB->undoStack();
        const int top = us->index();
        CHECK134(beforeCurvePaste >= 0 && top > beforeCurvePaste,
                 "134g: graph B has no pasted steps");
        if (beforeCurvePaste >= 0 && top > beforeCurvePaste) {
            const QColor pasted = gB->curve(1)->pen().color();
            QListWidget *list = dock->historyList();
            const int target = beforeCurvePaste; // the row before the curve paste
            QListWidgetItem *row = list->item(target);
            CHECK134(row, "134g: row missing");
            if (row) {
                list->scrollToItem(row);
                click134(list->viewport(), list->visualItemRect(row).center());
                pump134();
                relink();
                CHECK134(us->index() == target, "134g: clicking a row did not go back: "
                                                         << us->index() << " / " << target);
                CHECK134(gB->curve(1)->pen().color() != pasted,
                         "134g: going back did not restore the curve");
                CHECK134(list->currentRow() == target, "134g: the panel does not mark the step");
            }
            QListWidgetItem *last = list->item(list->count() - 1);
            if (last) {
                list->scrollToItem(last);
                click134(list->viewport(), list->visualItemRect(last).center());
                pump134();
                relink();
                CHECK134(us->index() == us->count(), "134g: clicking the last row did not go forward");
                CHECK134(gB->curve(1)->pen().color() == pasted,
                         "134g: going forward did not paste the curve again");
            }
        }

        // 134h: after deleting a graph the panel says the next Undo restores it.
        MultiLayer *victim = graph134(window, QStringLiteral("Del134"), 1);
        CHECK134(victim, "134h: graph to delete missing");
        if (victim) {
            const QString victimName = victim->name();
            focus134(window, victim);
            window->closeActiveWindow();
            pump134();
            relink();
            focus134(window, mlB);
            pump134();
            relink();
            CHECK134(dock->isDeletionNoticeShown(),
                     "134h: no notice that the next Undo restores the deleted graph");
            CHECK134(dock->deletionNotice()->text().contains(victimName),
                     "134h: the notice does not name the graph: "
                             << dock->deletionNotice()->text().toStdString());
            CHECK134(dock->shownStack() == mlB->undoStack(),
                     "134h: the panel stopped showing the active graph");
            auto *btn = dock->findChild<QToolButton *>(QStringLiteral("undoHistoryDeletionButton"));
            CHECK134(btn && btn->isVisible(), "134h: the notice has no Undo button");
            if (btn)
                btn->click();
            pump134();
            relink();
            CHECK134(qobject_cast<MultiLayer *>(window->window(victimName)),
                     "134h: the notice button did not restore the graph");
            focus134(window, mlB);
            pump134();
            relink();
            CHECK134(!window->windowDeletionUndoIsNext()
                             && (!dock->isDeletionNoticeShown() || window->windowDeletionRedoIsNext()),
                     "134h: the notice still offers the Undo of the deletion");
            if (dock->isDeletionNoticeShown())
                CHECK134(btn && btn->text() == UndoHistoryDock::tr("Redo"),
                         "134h: after the Undo the notice does not offer the Redo");
        }

        // 134i: the open panel is kept in the window state (saved to the settings).
        const QByteArray state = window->saveState();
        dock->hide();
        pump134();
        relink();
        CHECK134(dock->isHidden(), "134i: panel did not close");
        window->restoreState(state);
        pump134();
        relink();
        CHECK134(!dock->isHidden(), "134i: the saved window state does not reopen the panel");
        panelAction->trigger();
        pump134();
        relink();
        CHECK134(dock->isHidden(), "134i: the action did not close the panel");
    }

    painter->cancel();
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    pump134();
    relink();
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures134 == 0)
        std::cout << "[PASS] Suite 134: Format Painter and Undo history panel passed.\n";
    return failures134 == 0 ? 0 : 1;
}

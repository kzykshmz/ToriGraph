#include "ole_test_common.h"
#include "ColorHistory.h"
#include "CurveStyleOps.h"
#include "FormatPainter.h"
#include "GraphInspectorDock.h"

#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QMenu>
#include <QMouseEvent>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUndoStack>
#include <QWidgetAction>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 142: curve operations from the right-click menu, the inspector and the format painter
//   142a "Change Plot Type" in the curve menu keeps the colour, width and symbol (audit item 2)
//   142b with curves on top of each other, a right click keeps the curve picked there (item 3)
//   142c no edit leaves a curve with neither line nor symbol (item 4)
//   142d "Edit all curves together" turns off on another curve or graph (item 5)
//   142e the curve menu's colours are the mini toolbar's rows; error bars follow (item 16)
//   142f "Error Bar Format..." in the menu of a curve with error bars (item 17)
//   142g the inspector's symbol / line style fields always show the current curve (item 18)
// =============================================================================

namespace {
int failures142 = 0;
#define CHECK142(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 142: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures142;                                                                         \
        }                                                                                         \
    } while (0)

constexpr int kRoleSelKind142 = Qt::UserRole + 1;
constexpr int kRolePrimaryId142 = Qt::UserRole + 2;
constexpr int kRoleLayerIndex142 = Qt::UserRole + 4;
constexpr int kRoleIsGroupHeader142 = Qt::UserRole + 5;

void pump142(int ms = 80)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

Table *table142(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 6, 5);
    if (!t)
        return nullptr;
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r * r);
        t->setCell(r, 2, r * r + 0.15); // drawn on top of column 2 (a pixel or two apart)
        t->setCell(r, 3, 0.5);
        t->setCell(r, 4, 30.0 - r);
    }
    return t;
}

MultiLayer *graph142(ApplicationWindow *w, Table *t, const QStringList &cols, int style)
{
    if (!t)
        return nullptr;
    QStringList names;
    for (const QString &c : cols)
        names << t->name() + QStringLiteral("_") + c;
    MultiLayer *ml = w->multilayerPlot(t, names, style);
    if (ml) {
        w->activateSubWindow(ml);
        ml->show();
        pump142();
    }
    return ml;
}

QMenu *subMenu142(QMenu *menu, const char *objectName)
{
    if (!menu)
        return nullptr;
    for (QAction *a : menu->actions()) {
        if (a->menu() && a->menu()->objectName() == QLatin1String(objectName))
            return a->menu();
    }
    return nullptr;
}

QAction *actionWithData142(QMenu *menu, const QVariant &data)
{
    if (!menu)
        return nullptr;
    for (QAction *a : menu->actions())
        if (a->data() == data)
            return a;
    return nullptr;
}

QAction *actionNamed142(QMenu *menu, const char *objectName)
{
    if (!menu)
        return nullptr;
    for (QAction *a : menu->actions())
        if (a->objectName() == QLatin1String(objectName))
            return a;
    return nullptr;
}

bool drawsLine142(QwtPlotCurve *c)
{
    return c && c->style() != QwtPlotCurve::NoCurve && c->pen().style() != Qt::NoPen;
}

bool visible142(QwtPlotCurve *c)
{
    return c && (drawsLine142(c) || c->symbol().style() != QwtSymbol::NoSymbol);
}

QPoint canvasPoint142(Graph *g, int curveIdx, int pt)
{
    QwtPlotCurve *c = g->curve(curveIdx);
    Plot *p = g->plotWidget();
    return QPoint(p->transform(c->xAxis(), c->x(pt)),
                  p->transform(c->yAxis(), c->y(pt)));
}

bool clickCurveRow142(GraphInspectorDock *dock, int layerOneBased, int curveIdx)
{
    QTreeWidget *tree = dock ? dock->objectTree() : nullptr;
    if (!tree)
        return false;
    QTreeWidgetItem *item = nullptr;
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        QTreeWidgetItem *x = *it;
        if (!x->data(0, kRoleIsGroupHeader142).toBool()
            && x->data(0, kRoleSelKind142).toInt() == int(Graph::GraphSelection::Curve)
            && x->data(0, kRoleLayerIndex142).toInt() == layerOneBased
            && x->data(0, kRolePrimaryId142).toInt() == curveIdx) {
            item = x;
            break;
        }
    }
    if (!item)
        return false;
    tree->expandAll();
    tree->scrollToItem(item);
    pump142(30);
    const QRect r = tree->visualItemRect(item);
    if (!r.isValid() || r.isEmpty())
        return false;
    QMouseEvent press(QEvent::MouseButtonPress, r.center(), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(tree->viewport(), &press);
    QMouseEvent release(QEvent::MouseButtonRelease, r.center(), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(tree->viewport(), &release);
    pump142(120);
    return true;
}

void selectCurve142(GraphInspectorDock *dock, MultiLayer *ml, Graph *g, int idx)
{
    g->setCurrentSelection({ Graph::GraphSelection::Curve, idx, -1 });
    dock->setTargetMultiLayer(ml, true);
    dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
    pump142();
}
} // namespace

int runSuite142CurveContextAndInspector(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 142: curve menu, inspector and format painter...\n";
    failures142 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);
    const QList<QColor> savedRecent = ColorHistory::recent(ColorHistory::kMaxColors);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 900);
    window->show();
    GraphInspectorDock *dock = window->graphInspectorDock();
    CHECK142(dock, "inspector missing");
    if (dock) {
        dock->setCollapsedRail(false);
        dock->show();
    }

    const QColor red(200, 30, 30);
    const QColor blue(20, 60, 220);

    // ---- 142a: Change Plot Type keeps the style (item 2) --------------------------------------
    {
        Table *t = table142(window, QStringLiteral("Type142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2") }, Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK142(g && g->curves() == 1, "142a: graph missing");
        if (g && g->curves() == 1) {
            QPen pen(red, 3.0, Qt::DashLine);
            g->curve(0)->setPen(pen);
            g->curve(0)->setSymbol(
                    QwtSymbol(QwtSymbol::Rect, QBrush(blue), QPen(blue, 1), QSize(11, 11)));
            auto trigger = [&](Graph::CurveType type) {
                QMenu *menu = window->showCurveContextMenuImpl(g->curveKey(0));
                QMenu *types = subMenu142(menu, "CurvePlotTypeMenu");
                QAction *a = actionWithData142(types, int(type));
                CHECK142(a, "142a: plot type action " << int(type) << " missing");
                if (a)
                    a->trigger();
                pump142();
                delete menu;
            };
            const int undo0 = ml->undoStack()->count();
            trigger(Graph::Scatter);
            QwtPlotCurve *c = g->curve(0);
            CHECK142(g->curveType(0) == Graph::Scatter && !drawsLine142(c),
                     "142a: not a scatter curve");
            CHECK142(c->symbol().style() == QwtSymbol::Rect && c->symbol().size() == QSize(11, 11)
                             && c->symbol().brush().color() == blue,
                     "142a: line+symbol -> scatter lost the symbol");
            CHECK142(ml->undoStack()->count() == undo0 + 1, "142a: one Undo step expected");
            trigger(Graph::LineSymbols);
            c = g->curve(0);
            CHECK142(c->pen().color() == red && std::fabs(c->pen().widthF() - 3.0) < 1e-9
                             && c->pen().style() == Qt::DashLine,
                     "142a: scatter -> line+symbol reset the line ("
                             << c->pen().color().name().toStdString() << ", "
                             << c->pen().widthF() << ")");
            CHECK142(c->symbol().style() == QwtSymbol::Rect && c->symbol().brush().color() == blue,
                     "142a: scatter -> line+symbol reset the symbol");
            trigger(Graph::Line);
            c = g->curve(0);
            CHECK142(drawsLine142(c) && c->pen().color() == red
                             && std::fabs(c->pen().widthF() - 3.0) < 1e-9
                             && c->symbol().style() == QwtSymbol::NoSymbol,
                     "142a: line+symbol -> line reset the line");
            trigger(Graph::Scatter);
            c = g->curve(0);
            CHECK142(c->symbol().style() != QwtSymbol::NoSymbol && c->symbol().pen().color() == red,
                     "142a: line -> scatter must draw symbols in the line colour");
        }
    }

    // ---- 142b: right click on overlapping curves keeps the picked one (item 3) ----------------
    {
        Table *t = table142(window, QStringLiteral("Over142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2"), QStringLiteral("3") },
                                  Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK142(g && g->curves() == 2, "142b: graph missing");
        if (g && g->curves() == 2) {
            g->replot();
            pump142();
            const QPoint at = canvasPoint142(g, 0, 3);
            Plot *p = g->plotWidget();
            QWidget *canvas = p->canvas();
            // The nearest curve at that point is curve 0; curve 1 passes within the tolerance.
            int dist = 0, pt = 0;
            const int nearest = p->closestCurveInteractive(at, dist, pt);
            CHECK142(nearest == g->curveKey(0), "142b: setup: curve 0 must be the nearest");
            bool both = false;
            int hits = 0;
            for (const auto &h : p->curvesNearInteractive(at, 10))
                if (h.first == g->curveKey(0) || h.first == g->curveKey(1))
                    ++hits;
            both = hits == 2;
            CHECK142(both, "142b: setup: both curves must pass under the cursor");

            g->setCurrentSelection({ Graph::GraphSelection::Curve, 1, -1 });
            QMouseEvent press(QEvent::MouseButtonPress, at, canvas->mapToGlobal(at),
                              Qt::RightButton, Qt::RightButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, at, canvas->mapToGlobal(at),
                                Qt::RightButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &release);
            pump142();
            CHECK142(g->currentSelection().kind == Graph::GraphSelection::Curve
                             && g->currentSelection().primaryId == 1,
                     "142b: the right button press picked another curve: "
                             << g->currentSelection().primaryId);

            // The menu goes to the picked curve, not the nearest one.
            g->setCurrentSelection({ Graph::GraphSelection::Curve, 1, -1 });
            QObject::disconnect(g, SIGNAL(showCurveContextMenu(int)), nullptr, nullptr);
            QObject::disconnect(g, SIGNAL(showContextMenu()), nullptr, nullptr);
            int menuKey = -2;
            QObject::connect(g, &Graph::showCurveContextMenu, [&menuKey](int k) { menuKey = k; });
            QObject::connect(g, &Graph::showContextMenu, [&menuKey]() { menuKey = -1; });
            const QPoint plotPos = canvas->mapTo(p, at);
            QContextMenuEvent ev(QContextMenuEvent::Mouse, plotPos, canvas->mapToGlobal(at));
            g->contextMenuEvent(&ev);
            CHECK142(menuKey == g->curveKey(1), "142b: the menu is for curve key "
                                                        << menuKey << ", not the picked "
                                                        << g->curveKey(1));
            // Nothing picked: the nearest curve, as before.
            g->setCurrentSelection(Graph::GraphSelection());
            menuKey = -2;
            g->contextMenuEvent(&ev);
            CHECK142(menuKey == g->curveKey(0), "142b: without a pick the nearest curve is meant");
        }
    }

    // ---- 142c: no edit leaves a curve that draws nothing (item 4) -----------------------------
    {
        Table *t = table142(window, QStringLiteral("Vis142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2") }, Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        const bool ok = g && g->insertCurve(t, t->name() + QStringLiteral("_5"), Graph::Line);
        CHECK142(ok && g->curves() == 2, "142c: graph missing");
        if (ok && g->curves() == 2 && dock) {
            g->updatePlot();
            // (1) inspector: scatter curve, symbol "none"
            selectCurve142(dock, ml, g, 0);
            auto *shape = dock->findChild<QComboBox *>(QStringLiteral("InspectorCurveSymbolShape"));
            CHECK142(shape && shape->isEnabled(), "142c: symbol field missing or off");
            if (shape) {
                shape->setCurrentIndex(shape->findData(int(QwtSymbol::NoSymbol)));
                pump142();
                CHECK142(visible142(g->curve(0)) && drawsLine142(g->curve(0)),
                         "142c: scatter without symbols must draw its line");
                CHECK142(g->curveType(0) == Graph::Line, "142c: the type must follow (line)");
                ml->undoStack()->undo();
                pump142(150);
                g = ml->activeGraph();
            }
            // (2) curve menu: line-only curve, line style "none"
            QMenu *menu = window->showCurveContextMenuImpl(g->curveKey(1));
            QAction *noLine =
                    actionWithData142(subMenu142(menu, "CurveQuickLineStyleMenu"), int(Qt::NoPen));
            CHECK142(noLine, "142c: no-line action missing");
            if (noLine) {
                noLine->trigger();
                pump142();
                CHECK142(visible142(g->curve(1))
                                 && g->curve(1)->symbol().style() != QwtSymbol::NoSymbol,
                         "142c: a line curve without its line must draw symbols");
                ml->undoStack()->undo();
                pump142(150);
                g = ml->activeGraph();
            }
            delete menu;
            // (3) curve menu: scatter curve, no marker symbol
            menu = window->showCurveContextMenuImpl(g->curveKey(0));
            QAction *noSym = actionWithData142(subMenu142(menu, "CurveQuickSymbolMenu"),
                                               int(QwtSymbol::NoSymbol));
            CHECK142(noSym, "142c: no-symbol action missing");
            if (noSym) {
                noSym->trigger();
                pump142();
                CHECK142(drawsLine142(g->curve(0)),
                         "142c: scatter without its symbols (menu) must draw its line");
                ml->undoStack()->undo();
                pump142(150);
                g = ml->activeGraph();
            }
            delete menu;
            // (4) format painter: line-only format onto the scatter curve
            FormatPainter *painter = FormatPainter::instance();
            const bool took = painter->pickUp(g, { Graph::GraphSelection::Curve, 1, -1 });
            const bool put = took && painter->applyTo(g, { Graph::GraphSelection::Curve, 0, -1 });
            painter->cancel();
            pump142();
            CHECK142(put, "142c: format painter did not paste");
            CHECK142(visible142(g->curve(0)) && drawsLine142(g->curve(0)),
                     "142c: a line-only format on a scatter curve must draw the line");
            CHECK142(g->curve(0)->pen().color() == g->curve(1)->pen().color(),
                     "142c: the pasted line colour must stay");
        }
    }

    // ---- 142d: "Edit all curves together" does not stay on (item 5) ---------------------------
    {
        Table *t = table142(window, QStringLiteral("All142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2"), QStringLiteral("5") },
                                  Graph::LineSymbols);
        MultiLayer *ml2 = graph142(window, t, { QStringLiteral("3") }, Graph::LineSymbols);
        auto *applyAll = dock ? dock->findChild<QCheckBox *>(QStringLiteral("InspectorCurveApplyAll"))
                              : nullptr;
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK142(g && ml2 && applyAll, "142d: setup failed");
        if (g && ml2 && applyAll) {
            window->activateSubWindow(ml);
            dock->setTargetMultiLayer(ml, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
            pump142();
            CHECK142(clickCurveRow142(dock, 1, 0), "142d: could not pick curve 1 in the list");
            applyAll->click();
            pump142();
            CHECK142(applyAll->isChecked(), "142d: could not tick edit-all");
            CHECK142(clickCurveRow142(dock, 1, 0), "142d: could not pick curve 1 again");
            CHECK142(applyAll->isChecked(), "142d: picking the same curve must keep edit-all");
            CHECK142(clickCurveRow142(dock, 1, 1), "142d: could not pick curve 2 in the list");
            CHECK142(!applyAll->isChecked(), "142d: picking another curve (list) must untick");

            applyAll->click();
            pump142();
            g = ml->activeGraph();
            g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
            pump142();
            CHECK142(!applyAll->isChecked(), "142d: picking another curve (graph) must untick");

            applyAll->click();
            pump142();
            CHECK142(applyAll->isChecked(), "142d: could not tick edit-all again");
            window->activateSubWindow(ml2);
            dock->setTargetMultiLayer(ml2);
            pump142();
            CHECK142(!applyAll->isChecked(), "142d: going to another graph must untick");
        }
    }

    // ---- 142e: the colour submenu = the mini toolbar's rows; error bars follow (item 16) -------
    {
        Table *t = table142(window, QStringLiteral("Col142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2") }, Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        const bool eb = g && g->addErrorBars(t->name() + QStringLiteral("_2"), t,
                                             t->name() + QStringLiteral("_4"));
        CHECK142(eb, "142e: setup failed");
        if (eb) {
            QMenu *menu = window->showCurveContextMenuImpl(g->curveKey(0));
            QMenu *colors = subMenu142(menu, "CurveQuickColorMenu");
            CHECK142(colors, "142e: colour submenu missing");
            QList<QToolButton *> swatches;
            if (colors)
                swatches = colors->findChildren<QToolButton *>(
                        QStringLiteral("CurveQuickColorSwatch"));
            QList<QColor> expected;
            for (const auto &grp : CurveStyleOps::seriesColorGroups())
                expected << grp.colors;
            CHECK142(!swatches.isEmpty() && swatches.size() == expected.size(),
                     "142e: " << swatches.size() << " swatches, the rows have " << expected.size());
            bool same = swatches.size() == expected.size();
            for (int i = 0; same && i < swatches.size(); ++i)
                same = swatches[i]->property("swatchColor").value<QColor>() == expected[i];
            CHECK142(same, "142e: swatches differ from the mini toolbar rows");
            bool oldGreen = false;
            for (QToolButton *sw : swatches) {
                const QColor c = sw->property("swatchColor").value<QColor>();
                if (c == QColor(0, 255, 0) || c == QColor(255, 255, 0))
                    oldGreen = true;
            }
            CHECK142(!oldGreen, "142e: the old pure green / yellow are still offered");
            CHECK142(actionNamed142(colors, "CurveQuickMoreColors"), "142e: More Colors missing");
            // Pick a colour that is not the current one.
            QToolButton *pick = nullptr;
            for (QToolButton *sw : swatches) {
                if (sw->property("swatchColor").value<QColor>().rgb()
                    != g->curve(0)->pen().color().rgb()) {
                    pick = sw;
                    break;
                }
            }
            if (pick) {
                const QColor col = pick->property("swatchColor").value<QColor>();
                const int undo0 = ml->undoStack()->count();
                pick->click();
                pump142();
                QwtPlotCurve *c = g->curve(0);
                QwtErrorPlotCurve *er = nullptr;
                for (int k = 0; k < g->curves(); ++k)
                    if (!er)
                        er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(k));
                CHECK142(c->pen().color().rgb() == col.rgb()
                                 && c->symbol().pen().color().rgb() == col.rgb(),
                         "142e: line / symbol did not take the colour");
                CHECK142(er && er->color().rgb() == col.rgb(),
                         "142e: the error bars did not follow the colour");
                CHECK142(ml->undoStack()->count() == undo0 + 1, "142e: one Undo step expected");
                const QList<QColor> rec = ColorHistory::recent(1);
                CHECK142(!rec.isEmpty() && rec.first().rgb() == col.rgb(),
                         "142e: the colour is not in the recent colours");
            }
            delete menu;
        }
    }

    // ---- 142f: Error Bar Format... (item 17) --------------------------------------------------
    {
        Table *t = table142(window, QStringLiteral("Err142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2"), QStringLiteral("5") },
                                  Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        const bool eb = g && g->addErrorBars(t->name() + QStringLiteral("_2"), t,
                                             t->name() + QStringLiteral("_4"));
        CHECK142(eb, "142f: setup failed");
        if (eb) {
            const int c0 = g->curveIndex(t->name() + QStringLiteral("_2"));
            const int c1 = g->curveIndex(t->name() + QStringLiteral("_5"));
            int ebIdx = -1;
            for (int k = 0; k < g->curves(); ++k)
                if (g->curveType(k) == Graph::ErrorBars)
                    ebIdx = k;
            QMenu *menu = window->showCurveContextMenuImpl(g->curveKey(c0 >= 0 ? c0 : 0));
            QAction *a = actionNamed142(menu, "CurveContextErrorBarFormat");
            CHECK142(a && ebIdx >= 0 && a->data().toInt() == int(g->curveKey(ebIdx)),
                     "142f: Error Bar Format missing or not for the error bars");
            delete menu;
            menu = window->showCurveContextMenuImpl(g->curveKey(c1 >= 0 ? c1 : 1));
            CHECK142(!actionNamed142(menu, "CurveContextErrorBarFormat"),
                     "142f: a curve without error bars must not offer the format");
            delete menu;
        }
    }

    // ---- 142g: the symbol / line style fields show the current curve (item 18) ----------------
    {
        Table *t = table142(window, QStringLiteral("Sym142"));
        MultiLayer *ml = graph142(window, t, { QStringLiteral("2"), QStringLiteral("5") },
                                  Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        auto *shape = dock ? dock->findChild<QComboBox *>(QStringLiteral("InspectorCurveSymbolShape"))
                           : nullptr;
        auto *pen = dock ? dock->findChild<QComboBox *>(QStringLiteral("InspectorCurveLineStyle"))
                         : nullptr;
        CHECK142(g && g->curves() == 2 && shape && pen, "142g: setup failed");
        if (g && g->curves() == 2 && shape && pen) {
            window->activateSubWindow(ml);
            QwtSymbol s0 = g->curve(0)->symbol();
            s0.setStyle(QwtSymbol::Ellipse);
            g->curve(0)->setSymbol(s0);
            QwtSymbol s1 = g->curve(1)->symbol();
            s1.setStyle(QwtSymbol::Star2);
            g->curve(1)->setSymbol(s1);
            QPen p1 = g->curve(1)->pen();
            p1.setStyle(Qt::CustomDashLine);
            p1.setDashPattern({ 3.0, 1.0, 1.0, 1.0 });
            g->curve(1)->setPen(p1);

            selectCurve142(dock, ml, g, 0);
            CHECK142(shape->currentData().toInt() == int(QwtSymbol::Ellipse),
                     "142g: curve 1 symbol not shown");
            selectCurve142(dock, ml, g, 1);
            CHECK142(shape->currentData().toInt() == int(QwtSymbol::Star2),
                     "142g: a symbol not in the list kept the previous curve's value");
            CHECK142(pen->currentData().toInt() == int(Qt::CustomDashLine),
                     "142g: a custom dash kept the previous curve's line style");
            selectCurve142(dock, ml, g, 0);
            CHECK142(shape->count() == 12 && pen->count() == 6,
                     "142g: the extra 'other' entries must go when not needed");
            // Qwt's plain triangle (old right-click menu) shows as the up triangle of the list.
            s0.setStyle(QwtSymbol::Triangle);
            g->curve(0)->setSymbol(s0);
            selectCurve142(dock, ml, g, 0);
            CHECK142(shape->currentData().toInt() == int(QwtSymbol::UTriangle),
                     "142g: a triangle must show as the up triangle");
            QMenu *menu = window->showCurveContextMenuImpl(g->curveKey(0));
            QAction *up = actionWithData142(subMenu142(menu, "CurveQuickSymbolMenu"),
                                            int(QwtSymbol::UTriangle));
            CHECK142(up && up->isChecked(), "142g: the menu must offer and tick the up triangle");
            CHECK142(!actionWithData142(subMenu142(menu, "CurveQuickSymbolMenu"),
                                        int(QwtSymbol::Triangle)),
                     "142g: the menu must not add a second kind of triangle");
            delete menu;
        }
    }

    // Put the user's recent colours back.
    ColorHistory::clear();
    for (int i = savedRecent.size() - 1; i >= 0; --i)
        ColorHistory::add(savedRecent.at(i));

    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);

    if (failures142 == 0)
        std::cout << "[PASS] Suite 142 curve menu, inspector and format painter passed\n";
    return failures142 == 0 ? 0 : 1;
}

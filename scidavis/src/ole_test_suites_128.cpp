#include "ole_test_common.h"
#include "GraphInspectorDock.h"
#include "ModernRibbonAndHud.h"
#include "QwtErrorPlotCurve.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUndoStack>

#include <cmath>
#include <functional>
#include <iostream>

// Suite 128: inspector editing (graph operation improvements, docs/ToriGraph_グラフ操作改善候補_2026-12-07.md).
// Each block follows what a user does: pick objects in the object list or on the graph, then
// change a field in the inspector.

namespace {
int failures128 = 0;
#define CHECK128(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 128: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures128;                                                                         \
        }                                                                                         \
    } while (0)

// The object list stores these roles on every row (GraphInspectorDock_Tree.cpp).
constexpr int kRoleSelKind128 = Qt::UserRole + 1;
constexpr int kRolePrimaryId128 = Qt::UserRole + 2;
constexpr int kRoleLayerIndex128 = Qt::UserRole + 4;
constexpr int kRoleIsGroupHeader128 = Qt::UserRole + 5;

void pump128(int ms = 80)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

QString tr128(const char *source)
{
    return QCoreApplication::translate("GraphInspectorDock", source);
}

QTreeWidgetItem *findTreeItem128(QTreeWidget *tree, Graph::GraphSelection::Kind kind,
                                 int layerOneBased, int primaryId = -999)
{
    if (!tree)
        return nullptr;
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        QTreeWidgetItem *item = *it;
        if (item->data(0, kRoleIsGroupHeader128).toBool())
            continue;
        if (item->data(0, kRoleSelKind128).toInt() != int(kind)
            || item->data(0, kRoleLayerIndex128).toInt() != layerOneBased)
            continue;
        if (primaryId != -999 && item->data(0, kRolePrimaryId128).toInt() != primaryId)
            continue;
        return item;
    }
    return nullptr;
}

// Watches the object list for rebuilds. GraphInspectorDock::refreshObjectTree() clears the list
// (QTreeWidget::clear() resets the model) and deletes every QTreeWidgetItem, so a row pointer
// must never be kept across event processing. The model's reset signal is not blocked by the
// dock's QSignalBlocker on the tree widget, so it reports every rebuild.
class TreeRebuildWatch128
{
public:
    explicit TreeRebuildWatch128(QTreeWidget *tree)
    {
        d_quiet.start();
        if (tree && tree->model()) {
            d_conn = QObject::connect(tree->model(), &QAbstractItemModel::modelReset,
                                      [this]() {
                                          d_quiet.restart();
                                          ++d_count;
                                      });
        }
    }
    ~TreeRebuildWatch128() { QObject::disconnect(d_conn); }
    TreeRebuildWatch128(const TreeRebuildWatch128 &) = delete;
    TreeRebuildWatch128 &operator=(const TreeRebuildWatch128 &) = delete;
    qint64 quietMs() const { return d_quiet.elapsed(); }
    int count() const { return d_count; }

private:
    QElapsedTimer d_quiet;
    QMetaObject::Connection d_conn;
    int d_count = 0;
};

// A real mouse click (press + release) on an object list row, with Ctrl / Shift if asked.
// `findRow` looks the row up afresh; `done` says whether the click took effect (normally: the
// re-found row is selected). The old helper took a row pointer, waited 30 ms and then read the
// row's rectangle: a rebuild in that wait had already deleted the row (use after free, not seen
// by ASan because Qt itself is not instrumented). So, within a time limit: wait until the list
// has not been rebuilt for 200 ms, look the row up, click it with no event processing between
// the lookup and the click, then wait for `done` with the list settled; if it does not come,
// click again.
bool clickRow128(QTreeWidget *tree, const std::function<QTreeWidgetItem *()> &findRow,
                 const std::function<bool()> &done, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    if (!tree)
        return false;
    const qint64 limitMs = 5000LL * kTestTimingScale;
    const qint64 quietNeededMs = 200;
    const qint64 settleMs = 1000LL * kTestTimingScale;
    TreeRebuildWatch128 watch(tree);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < limitMs) {
        if (watch.quietMs() < quietNeededMs) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            continue;
        }
        // No events are processed from the lookup until the rectangle is read, so the row
        // pointer is valid there; it is not used after that.
        QRect r;
        if (QTreeWidgetItem *item = findRow()) {
            tree->expandAll();
            tree->scrollToItem(item);
            r = tree->visualItemRect(item);
        }
        if (!r.isValid() || r.isEmpty()) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            continue;
        }
        const QPoint pos = r.center();
        QMouseEvent press(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, mods);
        QApplication::sendEvent(tree->viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton, mods);
        QApplication::sendEvent(tree->viewport(), &release);

        QElapsedTimer settle;
        settle.start();
        while (settle.elapsed() < settleMs && timer.elapsed() < limitMs) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            if (watch.quietMs() >= quietNeededMs && done())
                return true;
        }
        // The list never settled, but the click may still have taken effect: do not click
        // again then (a second Ctrl-click would drop the row from the selection).
        if (done())
            return true;
    }
    return done();
}

bool rowSelected128(QTreeWidget *tree, Graph::GraphSelection::Kind kind, int layerOneBased,
                    int primaryId = -999)
{
    QTreeWidgetItem *now = findTreeItem128(tree, kind, layerOneBased, primaryId);
    return now && now->isSelected();
}

// Clicks an object list row (see clickRow128) and waits until it shows selected.
bool clickTreeRow128(QTreeWidget *tree, Graph::GraphSelection::Kind kind, int layerOneBased,
                     int primaryId = -999)
{
    return clickRow128(
            tree, [=]() { return findTreeItem128(tree, kind, layerOneBased, primaryId); },
            [=]() { return rowSelected128(tree, kind, layerOneBased, primaryId); });
}

// Clicks a curve row. A plain click must also make that curve the graph's current selection.
bool clickCurve128(GraphInspectorDock *dock, int layerOneBased, int curveIndex,
                   Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QTreeWidget *tree = dock ? dock->objectTree() : nullptr;
    if (!tree)
        return false;
    const auto kind = Graph::GraphSelection::Curve;
    auto done = [=]() {
        if (!rowSelected128(tree, kind, layerOneBased, curveIndex))
            return false;
        if (mods & (Qt::ControlModifier | Qt::ShiftModifier))
            return true;
        MultiLayer *ml = dock->targetMultiLayer();
        Graph *g = ml ? ml->layer(layerOneBased) : nullptr;
        return g && g->currentSelection().kind == kind
                && g->currentSelection().primaryId == curveIndex;
    };
    return clickRow128(
            tree, [=]() { return findTreeItem128(tree, kind, layerOneBased, curveIndex); }, done,
            mods);
}

void typeText128(QWidget *w, const QString &text)
{
    for (const QChar ch : text) {
        QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(w, &press);
        QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(w, &release);
    }
}

void pressKey128(QWidget *w, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QKeyEvent press(QEvent::KeyPress, key, mods);
    QApplication::sendEvent(w, &press);
    QKeyEvent release(QEvent::KeyRelease, key, mods);
    QApplication::sendEvent(w, &release);
}

bool sameFrame128(const QRect &a, const QRect &b)
{
    return std::abs(a.x() - b.x()) <= 1 && std::abs(a.y() - b.y()) <= 1
            && std::abs(a.width() - b.width()) <= 1 && std::abs(a.height() - b.height()) <= 1;
}

int dataCurveCount128(Graph *g)
{
    int n = 0;
    for (int k = 0; g && k < g->curves(); ++k)
        if (g->curve(k) && g->curveType(k) != Graph::ErrorBars)
            ++n;
    return n;
}

QwtErrorPlotCurve *errorBars128(Graph *g)
{
    for (int k = 0; g && k < g->curves(); ++k)
        if (g->curveType(k) == Graph::ErrorBars)
            return dynamic_cast<QwtErrorPlotCurve *>(g->curve(k));
    return nullptr;
}

Table *table128(ApplicationWindow *window, const QString &name)
{
    Table *table = window->newTable(name, 6, 4);
    if (!table)
        return nullptr;
    for (int row = 0; row < 6; ++row) {
        table->setCell(row, 0, row);
        table->setCell(row, 1, row * row);
        table->setCell(row, 2, 2.0 * row + 1.0);
        table->setCell(row, 3, 0.5);
    }
    return table;
}

QToolButton *richButton128(QWidget *scope, const QString &role)
{
    for (QToolButton *b : scope->findChildren<QToolButton *>())
        if (b->property("tgRichRole").toString() == role)
            return b;
    return nullptr;
}

bool labelShown128(GraphInspectorDock *dock, const QString &text)
{
    for (QLabel *lbl : dock->findChildren<QLabel *>())
        if (lbl->isVisibleTo(dock) && lbl->text() == text)
            return true;
    return false;
}
} // namespace

int runSuite128InspectorEditing(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 128: inspector editing...\n";
    failures128 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 900);
    window->show();

    Table *table = table128(window, QStringLiteral("Edit128"));
    MultiLayer *page = table
            ? window->multilayerPlot(table,
                                     QStringList() << table->colName(1)
                                                   << table->colName(2),
                                     Graph::LineSymbols)
            : nullptr;
    GraphInspectorDock *dock = window->graphInspectorDock();
    ModernRibbonBar *ribbon = window->modernRibbonBar();
    const bool ready = table && page && dock && page->activeGraph();
    CHECK128(ready, "test graph or inspector missing");
    if (ready) {
        window->activateSubWindow(page);
        page->show();
        dock->setTargetMultiLayer(page, true);
        dock->setCollapsedRail(false);
        dock->show();
        pump128();
    }

    auto *lineWidth = ready ? dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorCurveLineWidth"))
                            : nullptr;
    auto *lineStyle = ready ? dock->findChild<QComboBox *>(QStringLiteral("InspectorCurveLineStyle"))
                            : nullptr;
    auto *symSize = ready ? dock->findChild<QSpinBox *>(QStringLiteral("InspectorCurveSymbolSize"))
                          : nullptr;
    auto *applyAll = ready ? dock->findChild<QCheckBox *>(QStringLiteral("InspectorCurveApplyAll"))
                           : nullptr;
    auto *linkColor = ready ? dock->findChild<QCheckBox *>(QStringLiteral("InspectorCurveLinkColor"))
                            : nullptr;
    const bool curveControls = lineWidth && lineStyle && symSize && applyAll && linkColor;
    CHECK128(!ready || curveControls, "curve page controls missing");

    // ---------------------------------------------------------------------------------------
    // Item 15: with two curves and nothing picked, the ribbon "line & symbol" button opens the
    // curve page without editing the first curve, and says how to pick one.  Item 11: six
    // line styles.
    // ---------------------------------------------------------------------------------------
    if (ready && curveControls) {
        Graph *g = page->activeGraph();
        CHECK128(dataCurveCount128(g) == 2, "setup needs two curves");
        g->setCurrentSelection(Graph::GraphSelection());
        pump128();
        auto *curveBtn = ribbon ? ribbon->findChild<QToolButton *>(QStringLiteral("RibbonFormatCurveBtn"))
                                : nullptr;
        if (curveBtn) {
            ribbon->setCurrentTabIndex(3);
            curveBtn->click();
        } else {
            dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
        }
        pump128(150);
        CHECK128(dock->currentInspectorPage() == GraphInspectorDock::PageTabCurve,
                 "ribbon line & symbol did not open the curve page");
        const double w0 = g->curve(0)->pen().widthF();
        const double w1 = g->curve(1)->pen().widthF();
        CHECK128(!lineWidth->isEnabled(), "line width must be disabled while no curve is picked");
        lineWidth->setValue(w0 + 2.0);
        pump128();
        CHECK128(std::fabs(g->curve(0)->pen().widthF() - w0) < 0.01
                         && std::fabs(g->curve(1)->pen().widthF() - w1) < 0.01,
                 "curve page edited a curve although none was picked");
        bool hintShown = false;
        for (QLabel *lbl : dock->findChildren<QLabel *>())
            if (lbl->isVisibleTo(dock) && lbl->text().contains(QStringLiteral("Ctrl / Shift")))
                hintShown = true;
        CHECK128(hintShown, "no hint says how to pick a curve");

        CHECK128(lineStyle->count() == 6, "line style list must have six entries");
        if (lineStyle->count() == 6) {
            CHECK128(lineStyle->itemData(4).toInt() == int(Qt::DashDotDotLine)
                             && lineStyle->itemData(5).toInt() == int(Qt::NoPen),
                     "dash-dot-dot / none missing from the line style list");
            CHECK128(lineStyle->itemText(4) == tr128("Dash-Dot-Dot"), "line style label mismatch");
        }
    }

    // ---------------------------------------------------------------------------------------
    // Item 8: Ctrl-click two curves in the object list; line width and line style go to both,
    // one Undo step each.  "Edit all curves together" does the same for every curve.
    // ---------------------------------------------------------------------------------------
    if (ready && curveControls) {
        Graph *g = page->activeGraph();
        CHECK128(clickCurve128(dock, 1, 0), "could not click the first curve row");
        CHECK128(g->currentSelection().kind == Graph::GraphSelection::Curve
                         && g->currentSelection().primaryId == 0,
                 "clicking a curve row did not select the curve");
        CHECK128(lineWidth->isEnabled(), "line width disabled with a curve picked");
        CHECK128(clickCurve128(dock, 1, 1, Qt::ControlModifier),
                 "could not Ctrl-click the second curve row");
        int selectedCurves = 0;
        for (QTreeWidgetItem *it : dock->objectTree()->selectedItems())
            if (it->data(0, kRoleSelKind128).toInt() == int(Graph::GraphSelection::Curve))
                ++selectedCurves;
        CHECK128(selectedCurves == 2, "Ctrl-click did not keep both curve rows selected");
        const QString multiPrefix = tr128("Editing %1 curves: %2").arg(2).section(QStringLiteral("%2"), 0, 0);
        bool multiLabel = false;
        for (QLabel *lbl : dock->findChildren<QLabel *>())
            if (lbl->isVisibleTo(dock) && lbl->text().startsWith(multiPrefix))
                multiLabel = true;
        CHECK128(multiLabel, "the curve page does not say that two curves are being edited");

        const int undoBefore = page->undoStack()->index();
        const double w0 = g->curve(0)->pen().widthF();
        const double w1 = g->curve(1)->pen().widthF();
        const double target = (std::fabs(w0 - 3.5) < 0.01) ? 4.0 : 3.5;
        int rebuilds = 0;
        {
            TreeRebuildWatch128 watch(dock->objectTree());
            lineWidth->setValue(target);
            pump128(qMax<qint64>(300, 30LL * kTestTimingScale));
            rebuilds = watch.count();
        }
        // R4T-01: the edit rebuilds the object list once; the coalesced refresh that the
        // page's modifiedPlot starts must not rebuild it again (that second rebuild deleted the
        // rows a click was about to use).
        CHECK128(rebuilds == 1, "one line width edit rebuilt the object list "
                                        << rebuilds << " times (expected once)");
        g = page->activeGraph();
        CHECK128(std::fabs(g->curve(0)->pen().widthF() - target) < 0.01
                         && std::fabs(g->curve(1)->pen().widthF() - target) < 0.01,
                 "line width did not go to both picked curves");
        CHECK128(page->undoStack()->index() == undoBefore + 1,
                 "line width on two curves must be one Undo step");
        lineStyle->setCurrentIndex(lineStyle->findData(int(Qt::DashLine)));
        pump128();
        g = page->activeGraph();
        CHECK128(g->curve(0)->pen().style() == Qt::DashLine
                         && g->curve(1)->pen().style() == Qt::DashLine,
                 "line style did not go to both picked curves");
        CHECK128(page->undoStack()->index() == undoBefore + 2,
                 "line style on two curves must be one Undo step");
        page->undoStack()->undo();
        page->undoStack()->undo();
        pump128(150);
        g = page->activeGraph();
        CHECK128(std::fabs(g->curve(0)->pen().widthF() - w0) < 0.01
                         && std::fabs(g->curve(1)->pen().widthF() - w1) < 0.01
                         && g->curve(1)->pen().style() != Qt::DashLine,
                 "Undo did not restore both curves");

        // A plain click on one curve ends the multi-pick: only that curve changes.
        CHECK128(clickCurve128(dock, 1, 1), "could not click the second curve row");
        g = page->activeGraph();
        const double keep0 = g->curve(0)->pen().widthF();
        const double keep1 = g->curve(1)->pen().widthF();
        lineWidth->setValue(keep1 + 1.0);
        pump128();
        g = page->activeGraph();
        CHECK128(std::fabs(g->curve(1)->pen().widthF() - keep1 - 1.0) < 0.01
                         && std::fabs(g->curve(0)->pen().widthF() - keep0) < 0.01,
                 "after a plain click only the picked curve may change");
        page->undoStack()->undo();
        pump128(150);

        CHECK128(!applyAll->isChecked(), "edit-all must start off");
        CHECK128(applyAll->text() == tr128("Edit All Curves Together"), "edit-all label mismatch");
        CHECK128(clickCurve128(dock, 1, 0), "could not click the first curve row");
        applyAll->click();
        pump128();
        const int undoAll = page->undoStack()->index();
        const int size = symSize->value() == 13 ? 14 : 13;
        symSize->setValue(size);
        pump128();
        g = page->activeGraph();
        CHECK128(g->curve(0)->symbol().size().width() == size
                         && g->curve(1)->symbol().size().width() == size,
                 "edit-all did not resize the symbols of every curve");
        CHECK128(page->undoStack()->index() == undoAll + 1,
                 "edit-all symbol size must be one Undo step");
        page->undoStack()->undo();
        pump128(150);
        applyAll->click();
        pump128();
        CHECK128(!applyAll->isChecked(), "edit-all did not turn off");
    }

    // ---------------------------------------------------------------------------------------
    // Item 7: one series colour; line, symbol and error bars change together.
    // ---------------------------------------------------------------------------------------
    if (ready && curveControls) {
        Graph *g = page->activeGraph();
        const bool added = g->addErrorBars(table->colName(2), table,
                                           table->colName(3));
        CHECK128(added && errorBars128(g), "error bars could not be added");
        dock->refreshObjectTree();
        pump128();
        CHECK128(clickCurve128(dock, 1, 1), "could not click the curve with error bars");
        CHECK128(linkColor->isChecked(), "series colour link must be on by default");
        CHECK128(linkColor->text() == tr128("One Series Color for Line, Symbol and Error Bars"),
                 "series colour link label mismatch");
        QPushButton *colorBtn = nullptr;
        for (QPushButton *b : dock->findChildren<QPushButton *>())
            if (b->property("tgInspectorRole").toString() == QLatin1String("CurveSeriesColor"))
                colorBtn = b;
        CHECK128(colorBtn && colorBtn->isEnabled(), "series colour button missing or disabled");
        if (colorBtn && colorBtn->isEnabled() && errorBars128(g)) {
            const QString initHex = g->curve(1)->pen().color().name(QColor::HexRgb).toUpper();
            qApp->setProperty("torigraph_noninteractive", false);
            QString pickedHex;
            QTimer popupTimer;
            popupTimer.setInterval(15);
            QObject::connect(&popupTimer, &QTimer::timeout, [&]() {
                auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                if (!popup || !pickedHex.isEmpty())
                    return;
                for (QToolButton *sw : popup->findChildren<QToolButton *>()) {
                    const QString tip = sw->toolTip().toUpper();
                    if (tip.startsWith(QLatin1Char('#')) && tip != initHex
                        && tip != QLatin1String("#000000")) {
                        pickedHex = tip;
                        sw->click();
                        return;
                    }
                }
                popup->close();
            });
            popupTimer.start();
            colorBtn->click();
            popupTimer.stop();
            qApp->setProperty("torigraph_noninteractive", true);
            pump128();
            g = page->activeGraph();
            QwtErrorPlotCurve *eb = errorBars128(g);
            CHECK128(!pickedHex.isEmpty(), "colour popup did not offer a swatch");
            CHECK128(g->curve(1)->pen().color().name(QColor::HexRgb).toUpper() == pickedHex,
                     "series colour did not reach the line");
            CHECK128(g->curve(1)->symbol().pen().color().name(QColor::HexRgb).toUpper() == pickedHex,
                     "series colour did not reach the symbol outline");
            CHECK128(eb && eb->color().name(QColor::HexRgb).toUpper() == pickedHex,
                     "series colour did not reach the error bars");
            page->undoStack()->undo();
            pump128(150);
        }
    }

    // ---------------------------------------------------------------------------------------
    // Items 27 / 28: shape cycling starts off; "cycle line styles" gives each curve a dash.
    // ---------------------------------------------------------------------------------------
    if (ready && curveControls) {
        auto *cycleShapes = dock->findChild<QCheckBox *>(QStringLiteral("InspectorSchemeCycleShapes"));
        auto *cycleLines = dock->findChild<QCheckBox *>(QStringLiteral("InspectorSchemeCycleLineStyles"));
        auto *applyScheme = dock->findChild<QPushButton *>(QStringLiteral("InspectorSchemeApplyAll"));
        CHECK128(cycleShapes && cycleLines && applyScheme, "colour scheme controls missing");
        if (cycleShapes && cycleLines && applyScheme) {
            CHECK128(!cycleShapes->isChecked(), "symbol shape cycling must start off");
            CHECK128(!cycleLines->isChecked(), "line style cycling must start off");
            CHECK128(clickCurve128(dock, 1, 0), "could not click the first curve row");
            Graph *g = page->activeGraph();
            const int shape0 = int(g->curve(0)->symbol().style());
            const int shape1 = int(g->curve(1)->symbol().style());
            cycleLines->setChecked(true);
            applyScheme->click();
            pump128();
            g = page->activeGraph();
            CHECK128(g->curve(0)->pen().style() == Qt::SolidLine
                             && g->curve(1)->pen().style() == Qt::DashLine,
                     "cycle line styles did not give the second curve a dashed line");
            CHECK128(int(g->curve(0)->symbol().style()) == shape0
                             && int(g->curve(1)->symbol().style()) == shape1,
                     "with shape cycling off the symbol shapes must stay the same");
            page->undoStack()->undo();
            pump128(150);
            cycleLines->setChecked(false);
        }
    }

    // ---------------------------------------------------------------------------------------
    // Item 26: after typing an axis title the panel says it no longer follows the column, and
    // "use column name" brings it back.  Item 24: bold button.  Item 31: template labels.
    // ---------------------------------------------------------------------------------------
    if (ready) {
        Graph *g = page->activeGraph();
        g->setCurrentSelection(
                Graph::GraphSelection { Graph::GraphSelection::Axis, QwtPlot::xBottom, -1 });
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        pump128();
        auto *titleEdit = dock->findChild<QLineEdit *>(QStringLiteral("InspectorAxisTitleEdit"));
        auto *autoState = dock->findChild<QLabel *>(QStringLiteral("InspectorAxisTitleAutoState"));
        auto *reset = dock->findChild<QPushButton *>(QStringLiteral("InspectorAxisTitleResetBtn"));
        CHECK128(titleEdit && autoState && reset, "axis title source controls missing");
        if (titleEdit && autoState && reset) {
            CHECK128(!g->columnAxisTitle(QwtPlot::xBottom).trimmed().isEmpty(),
                     "x axis should take its title from a column");
            CHECK128(g->isAxisTitleAuto(QwtPlot::xBottom)
                             && autoState->text() == tr128("From the column name (follows renames)"),
                     "fresh axis title should say it follows the column name");
            CHECK128(!reset->isEnabled(), "reset should be off while the title follows the column");
            titleEdit->setFocus();
            titleEdit->selectAll();
            typeText128(titleEdit, QStringLiteral("Strain"));
            pressKey128(titleEdit, Qt::Key_Return);
            pump128(150);
            g = page->activeGraph();
            CHECK128(g->axisTitle(QwtPlot::xBottom).contains(QStringLiteral("Strain")),
                     "typed axis title did not apply");
            CHECK128(!g->isAxisTitleAuto(QwtPlot::xBottom)
                             && autoState->text()
                                     == tr128("Typed title: no longer follows the column name"),
                     "panel does not say the typed title stopped following the column");
            CHECK128(reset->isEnabled(), "use-column-name button must be on after a typed title");

            QWidget *axisPage = dock->propertyStack()->widget(GraphInspectorDock::PageTabAxis);
            QToolButton *bold = axisPage ? richButton128(axisPage, QStringLiteral("bold")) : nullptr;
            CHECK128(bold && bold->text() == QLatin1String("B"), "axis title bold button missing");
            if (bold) {
                titleEdit->selectAll();
                bold->click();
                pump128(150);
                g = page->activeGraph();
                CHECK128(g->axisTitle(QwtPlot::xBottom).contains(QStringLiteral("<b>Strain</b>")),
                         "bold button did not wrap the selection in <b>");
            }

            QToolButton *units = axisPage ? richButton128(axisPage, QStringLiteral("units")) : nullptr;
            CHECK128(units && units->menu(), "axis title units menu missing");
            if (units && units->menu()) {
                titleEdit->deselect();
                QMetaObject::invokeMethod(units->menu(), "aboutToShow", Qt::DirectConnection);
                int replaceLabels = 0;
                for (QAction *a : units->menu()->actions()) {
                    const QString disp = a->property("_tg_template_disp").toString();
                    if (disp.isEmpty())
                        continue;
                    const bool unitOnly = a->property("_tg_template_unit").toBool();
                    const QString expected = unitOnly ? tr128("Add at Cursor: %1").arg(disp)
                                                      : tr128("Replace: %1").arg(disp);
                    CHECK128(a->text() == expected, "template label does not state its action");
                    if (!unitOnly)
                        ++replaceLabels;
                }
                CHECK128(replaceLabels >= 5, "journal templates missing");
                titleEdit->setSelection(0, 3);
                QMetaObject::invokeMethod(units->menu(), "aboutToShow", Qt::DirectConnection);
                for (QAction *a : units->menu()->actions()) {
                    const QString disp = a->property("_tg_template_disp").toString();
                    if (!disp.isEmpty())
                        CHECK128(a->text() == tr128("Replace Selection: %1").arg(disp),
                                 "template label must say it replaces the selection");
                }
                titleEdit->deselect();
            }

            reset->click();
            pump128(150);
            g = page->activeGraph();
            CHECK128(g->isAxisTitleAuto(QwtPlot::xBottom)
                             && g->axisTitle(QwtPlot::xBottom) == g->columnAxisTitle(QwtPlot::xBottom),
                     "use-column-name did not bring the column title back");
            CHECK128(autoState->text() == tr128("From the column name (follows renames)"),
                     "panel still says the title is typed");
        }

        // Item 1: the "all 4 axes" tooltip describes what happens.
        auto *lock = dock->findChild<QCheckBox *>(QStringLiteral("InspectorLockAllAxesFont"));
        CHECK128(lock
                         && lock->toolTip()
                                 == tr128("Apply each size to all four axes at once. The axis "
                                          "title size and the tick number size stay separate "
                                          "(changing one leaves the other), and the plot frame "
                                          "keeps its size and place."),
                 "all-axes tooltip not updated");
    }

    // ---------------------------------------------------------------------------------------
    // Item 9: journal typefaces first; the typeface changes without moving the frame, the
    // heading shows the real typeface, and "axes only" leaves the plot title alone.
    // ---------------------------------------------------------------------------------------
    if (ready) {
        Graph *g = page->activeGraph();
        g->setTitle(QStringLiteral("Typeface128"));
        g->setCurrentSelection(
                Graph::GraphSelection { Graph::GraphSelection::Axis, QwtPlot::yLeft, -1 });
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        pump128();
        auto *family = dock->findChild<QComboBox *>(QStringLiteral("InspectorFontFamily"));
        auto *scope = dock->findChild<QComboBox *>(QStringLiteral("InspectorFontScope"));
        CHECK128(family && scope, "typeface controls missing");
        if (family && scope) {
            const int tnr = family->findData(QStringLiteral("Times New Roman"));
            CHECK128(tnr >= 0 && tnr < 6 && family->findData(QStringLiteral("Arial")) >= 0,
                     "journal typefaces must be at the top of the list");
            CHECK128(scope->count() == 2 && scope->currentData().toInt() == 0,
                     "typeface scope must offer all text / axes only, all text first");
            const QRect frameBefore = MultiLayer::layerFrameRect(g);
            // A choice in the list is "activated" (the typeface applies even when it is the one
            // already shown, audit item 9).
            family->setCurrentIndex(tnr);
            emit family->activated(tnr);
            pump128(250);
            g = page->activeGraph();
            CHECK128(g->axisTitleFont(QwtPlot::xBottom).family() == QLatin1String("Times New Roman")
                             && g->axisFont(QwtPlot::yLeft).family() == QLatin1String("Times New Roman")
                             && g->plotWidget()->title().font().family()
                                     == QLatin1String("Times New Roman"),
                     "typeface did not reach the axis titles, tick numbers and plot title");
            CHECK128(sameFrame128(MultiLayer::layerFrameRect(g), frameBefore),
                     "changing the typeface moved the plot frame");
            CHECK128(labelShown128(dock, tr128("Axis Title & Font (%1)")
                                                 .arg(QStringLiteral("Times New Roman"))),
                     "axis heading does not show the real typeface");
            page->undoStack()->undo();
            pump128(150);

            scope->setCurrentIndex(scope->findData(1));
            g = page->activeGraph();
            const QString titleFamily = g->plotWidget()->title().font().family();
            family->setCurrentIndex(family->findData(QStringLiteral("Times New Roman")));
            emit family->activated(family->currentIndex());
            pump128(250);
            g = page->activeGraph();
            CHECK128(g->axisTitleFont(QwtPlot::xBottom).family() == QLatin1String("Times New Roman")
                             && g->plotWidget()->title().font().family() == titleFamily,
                     "axes-only typeface changed the plot title");
            page->undoStack()->undo();
            pump128(150);
            scope->setCurrentIndex(scope->findData(0));
        }
    }

    // ---------------------------------------------------------------------------------------
    // Item 1: plot title pt and legend pt keep every frame and follow the "all panels" scope.
    // Item 20: plot title typing shows after a short pause and Enter confirms at once.
    // ---------------------------------------------------------------------------------------
    MultiLayer *two = ready ? window->multilayerPlot(table, QStringList() << QStringLiteral("Edit128_2"),
                                                     Graph::LineSymbols)
                            : nullptr;
    CHECK128(!ready || (two && two->activeGraph()), "two-panel page missing");
    if (two && two->activeGraph()) {
        Graph *gA = two->activeGraph();
        Graph *gB = two->addLayer(520, 60, 360, 300);
        CHECK128(gB != nullptr, "second panel missing");
        if (gB) {
            gB->insertCurve(table, QStringLiteral("Edit128_3"), Graph::LineSymbols);
            if (!gB->hasLegend())
                gB->newLegend();
            if (!gA->hasLegend())
                gA->newLegend();
            gA->setTitle(QStringLiteral("Panel A"));
            gB->setTitle(QStringLiteral("Panel B"));
            two->setActiveGraph(gA);
            window->activateSubWindow(two);
            dock->setTargetMultiLayer(two, true);
            pump128(150);
            const auto pills = dock->findChildren<QToolButton *>(QStringLiteral("InspectorScopePillBtn"));
            CHECK128(pills.size() >= 2, "all-panels scope button missing");
            if (pills.size() >= 2)
                pills.at(1)->click();
            pump128();

            auto frames = [two]() {
                QVector<QRect> out;
                for (Graph *lg : two->layersList())
                    out.append(MultiLayer::layerFrameRect(lg));
                return out;
            };

            CHECK128(clickTreeRow128(dock->objectTree(), Graph::GraphSelection::LegendBox, 1),
                     "could not click the legend row");
            auto *legendPt = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorLegendFontSize"));
            CHECK128(legendPt != nullptr, "legend size field missing");
            CHECK128(labelShown128(dock, tr128("Legend / Note Size:")), "legend pt label missing");
            if (legendPt && two->layersList().size() == 2) {
                const QVector<QRect> before = frames();
                const double pt = legendPt->value() + 5.0;
                legendPt->setValue(pt);
                pump128(250);
                const auto layers = two->layersList();
                CHECK128(layers.at(0)->legend() && layers.at(1)->legend()
                                 && std::fabs(layers.at(0)->legend()->font().pointSizeF() - pt) < 0.01
                                 && std::fabs(layers.at(1)->legend()->font().pointSizeF() - pt) < 0.01,
                         "legend pt did not follow the all-panels scope");
                const QVector<QRect> after = frames();
                for (int i = 0; i < before.size() && i < after.size(); ++i)
                    CHECK128(sameFrame128(before[i], after[i]), "legend pt moved a plot frame");
                two->undoStack()->undo();
                pump128(150);
            }

            // Item 20: the legend header follows typing after a short pause.
            CHECK128(clickTreeRow128(dock->objectTree(), Graph::GraphSelection::LegendBox, 1),
                     "could not click the legend row again");
            auto *legHeader = dock->findChild<QLineEdit *>(QStringLiteral("InspectorLegendHeaderEdit"));
            if (legHeader && legHeader->isVisibleTo(dock) && two->layersList().value(0)) {
                const QString legBefore = two->layersList().value(0)->legend()->text();
                legHeader->setFocus();
                legHeader->end(false);
                typeText128(legHeader, QStringLiteral("Hdr"));
                QApplication::processEvents();
                CHECK128(two->layersList().value(0)->legend()->text() == legBefore,
                         "legend header changed before the typing pause");
                pump128(600);
                CHECK128(two->layersList().value(0)->legend()->text().contains(QStringLiteral("Hdr")),
                         "legend header did not follow typing after the pause");
                two->undoStack()->undo();
                pump128(150);
            } else {
                CHECK128(false, "legend header field not shown");
            }

            Graph *ga = two->layersList().value(0);
            if (ga)
                ga->setCurrentSelection(
                        Graph::GraphSelection { Graph::GraphSelection::PlotTitle, -1, -1 });
            pump128(150);
            auto *titlePt = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorPlotTitleSize"));
            CHECK128(titlePt && titlePt->isVisibleTo(dock), "plot title size field not shown");
            CHECK128(labelShown128(dock, tr128("Plot Title Size:")), "plot title pt label missing");
            if (titlePt && two->layersList().size() == 2) {
                const QVector<QRect> before = frames();
                const double pt = titlePt->value() + 6.0;
                titlePt->setValue(pt);
                pump128(250);
                const auto layers = two->layersList();
                CHECK128(std::fabs(layers.at(0)->plotWidget()->title().font().pointSizeF() - pt) < 0.01
                                 && std::fabs(layers.at(1)->plotWidget()->title().font().pointSizeF()
                                              - pt)
                                         < 0.01,
                         "plot title pt did not follow the all-panels scope");
                CHECK128(layers.at(1)->plotWidget()->title().text() == QLatin1String("Panel B"),
                         "all-panels scope must not copy the title text");
                const QVector<QRect> after = frames();
                for (int i = 0; i < before.size() && i < after.size(); ++i)
                    CHECK128(sameFrame128(before[i], after[i]), "plot title pt moved a plot frame");
                two->undoStack()->undo();
                pump128(150);
            }

            ga = two->layersList().value(0);
            if (ga)
                ga->setCurrentSelection(
                        Graph::GraphSelection { Graph::GraphSelection::PlotTitle, -1, -1 });
            pump128(150);
            auto *titleEdit = dock->findChild<QLineEdit *>(QStringLiteral("InspectorPlotTitleEdit"));
            CHECK128(titleEdit && titleEdit->isVisibleTo(dock), "plot title field not shown");
            if (titleEdit && ga) {
                CHECK128(labelShown128(dock, tr128("Typing shows on the graph after a short pause; "
                                                   "Enter confirms.")),
                         "plot title typing hint not shown");
                titleEdit->setFocus();
                titleEdit->end(false);
                typeText128(titleEdit, QStringLiteral("X"));
                QApplication::processEvents();
                ga = two->layersList().value(0);
                CHECK128(ga->plotWidget()->title().text() == QLatin1String("Panel A"),
                         "plot title changed before the typing pause");
                pump128(600);
                ga = two->layersList().value(0);
                CHECK128(ga->plotWidget()->title().text() == QLatin1String("Panel AX"),
                         "plot title did not follow typing after the pause");
                typeText128(titleEdit, QStringLiteral("Y"));
                pressKey128(titleEdit, Qt::Key_Return);
                QApplication::processEvents();
                ga = two->layersList().value(0);
                CHECK128(ga->plotWidget()->title().text() == QLatin1String("Panel AXY"),
                         "Enter did not confirm the plot title at once");
            }
        }
    }

    // ---------------------------------------------------------------------------------------
    // Item 20: in a note, Enter confirms and Shift+Enter starts a new line.
    // ---------------------------------------------------------------------------------------
    if (ready) {
        MultiLayer *notePage = window->newGraph(QStringLiteral("Note128"));
        Graph *gn = notePage ? notePage->activeGraph() : nullptr;
        CHECK128(gn != nullptr, "note page missing");
        if (gn) {
            Legend proto(gn->plotWidget());
            proto.setText(QStringLiteral("Note"));
            const long key = gn->insertTextMarker(&proto);
            window->activateSubWindow(notePage);
            dock->setTargetMultiLayer(notePage, true);
            pump128();
            gn->setCurrentSelection(
                    Graph::GraphSelection { Graph::GraphSelection::TextAnnotation, int(key), -1 });
            pump128(150);
            auto *noteEdit = dock->findChild<QPlainTextEdit *>(QStringLiteral("InspectorAnnotationTextEdit"));
            CHECK128(noteEdit && noteEdit->isVisibleTo(dock), "note text field not shown");
            if (noteEdit) {
                CHECK128(labelShown128(dock, tr128("Typing shows on the graph after a short pause; "
                                                   "Enter confirms. In a note, Shift+Enter starts a "
                                                   "new line.")),
                         "note typing hint not shown");
                noteEdit->setFocus();
                noteEdit->moveCursor(QTextCursor::End);
                pressKey128(noteEdit, Qt::Key_Return, Qt::ShiftModifier);
                typeText128(noteEdit, QStringLiteral("B"));
                pressKey128(noteEdit, Qt::Key_Return);
                QApplication::processEvents();
                gn = notePage->activeGraph();
                Legend *note = gn ? gn->textMarker(key) : nullptr;
                CHECK128(note && note->text() == QLatin1String("Note\nB"),
                         "Shift+Enter then Enter did not give a two-line note at once");
                CHECK128(noteEdit->toPlainText() == QLatin1String("Note\nB"),
                         "Enter must not add a line in the note field");
            }
        }
    }

    // ---------------------------------------------------------------------------------------
    // Item 35: inset position and size in mm.
    // ---------------------------------------------------------------------------------------
    if (ready) {
        MultiLayer *insetPage = window->multilayerPlot(
                table, QStringList() << QStringLiteral("Edit128_2"), Graph::LineSymbols);
        Graph *host = insetPage ? insetPage->activeGraph() : nullptr;
        Graph *inset = (insetPage && host) ? insetPage->addInsetLayer(host) : nullptr;
        CHECK128(inset != nullptr, "inset could not be added");
        if (inset) {
            window->activateSubWindow(insetPage);
            insetPage->setActiveGraph(inset);
            dock->setTargetMultiLayer(insetPage, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabPageLayer);
            pump128(150);
            auto *left = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorInsetLeftMm"));
            auto *width = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorInsetWidthMm"));
            CHECK128(left && width, "inset mm fields missing");
            if (left && width) {
                CHECK128(width->isVisibleTo(dock), "inset mm fields hidden for an inset");
                const double zoom = insetPage->pageZoom() > 0.01 ? insetPage->pageZoom() : 1.0;
                const double mmPerPx = 25.4 / (96.0 * zoom);
                const QRect frame = MultiLayer::layerFrameRect(inset);
                CHECK128(std::fabs(width->value() - frame.width() * mmPerPx) < 0.11,
                         "inset width in mm does not match the frame");
                const int undoBefore = insetPage->undoStack()->index();
                width->setValue(width->value() + 10.0);
                left->setValue(left->value() + 5.0);
                pump128(150);
                const QRect moved = MultiLayer::layerFrameRect(insetPage->activeGraph());
                CHECK128(std::abs(moved.width() - frame.width() - qRound(10.0 / mmPerPx)) <= 2,
                         "inset width in mm did not resize the frame");
                CHECK128(std::abs(moved.x() - frame.x() - qRound(5.0 / mmPerPx)) <= 2,
                         "inset left in mm did not move the frame");
                CHECK128(insetPage->undoStack()->index() == undoBefore + 1,
                         "inset mm edits should merge into one Undo step");
            }
        }
    }

    // ---------------------------------------------------------------------------------------
    // R6T-01: with the graph in front, renaming a column, changing its Long Name or editing a
    // cell updates the curve rows of the object list (they kept the old name until the user
    // switched windows), also when the legend and axis titles were typed by hand so that the
    // graph itself does not change. Edits to a table the graph does not use leave the list
    // alone, and none of it adds a graph Undo step.
    // ---------------------------------------------------------------------------------------
    if (ready) {
        Table *src = table128(window, QStringLiteral("Src128"));
        Table *other = table128(window, QStringLiteral("Other128"));
        MultiLayer *srcPage = src ? window->multilayerPlot(src,
                                                           QStringList() << src->colName(1)
                                                                         << src->colName(2),
                                                           Graph::LineSymbols)
                                  : nullptr;
        Graph *gs = srcPage ? srcPage->activeGraph() : nullptr;
        CHECK128(other && gs && dataCurveCount128(gs) == 2, "R6T-01: source graph missing");
        if (other && gs && dataCurveCount128(gs) == 2) {
            window->activateSubWindow(srcPage);
            srcPage->show();
            dock->setTargetMultiLayer(srcPage, true);
            pump128(150);
            QTreeWidget *tree = dock->objectTree();
            // Read the row text at once: a rebuild deletes the row items.
            auto rowText = [tree](int ci) {
                QTreeWidgetItem *it = findTreeItem128(tree, Graph::GraphSelection::Curve, 1, ci);
                return it ? it->text(0) : QStringLiteral("<no row>");
            };
            // Long enough for the 16 ms coalesced refresh, short of any window switch.
            const int waitMs = int(qMax<qint64>(300, 30LL * kTestTimingScale));
            CHECK128(rowText(0) == src->column(1)->name() && rowText(1) == src->column(2)->name(),
                     "R6T-01: curve rows should start as the column names, got '"
                             << rowText(0).toStdString() << "' / '" << rowText(1).toStdString()
                             << "'");

            src->setColName(1, QStringLiteral("Cnew"));
            pump128(waitMs);
            CHECK128(rowText(0) == QLatin1String("Cnew"),
                     "R6T-01: renamed column, curve row still shows '" << rowText(0).toStdString()
                                                                       << "'");

            // Legend and axis titles typed by hand: the graph no longer changes with the table.
            gs = srcPage->activeGraph();
            gs->setAxisTitle(QwtPlot::xBottom, QStringLiteral("Typed X"));
            gs->setAxisTitle(QwtPlot::yLeft, QStringLiteral("Typed Y"));
            if (!gs->legend())
                gs->newLegend();
            CHECK128(gs->legend() != nullptr, "R6T-01: legend missing");
            if (gs->legend())
                gs->legend()->setText(QStringLiteral("\\l(1) Hand A\n\\l(2) Hand B"));
            pump128(150);
            const int undoBefore = srcPage->undoStack()->index();

            src->setColName(2, QStringLiteral("Dnew"));
            pump128(waitMs);
            CHECK128(rowText(1) == QLatin1String("Dnew"),
                     "R6T-01: renamed column under a typed legend, curve row still shows '"
                             << rowText(1).toStdString() << "'");

            src->setColLongName(1, QStringLiteral("Stress"));
            pump128(waitMs);
            CHECK128(rowText(0) == QLatin1String("Stress"),
                     "R6T-01: Long Name under a typed legend, curve row still shows '"
                             << rowText(0).toStdString() << "'");
            CHECK128(gs->legend()
                             && gs->legend()->text()
                                     == QLatin1String("\\l(1) Hand A\n\\l(2) Hand B"),
                     "R6T-01: the typed legend must stay as typed");

            int cellRebuilds = 0;
            {
                TreeRebuildWatch128 watch(tree);
                src->setCell(0, 2, 42.0);
                pump128(waitMs);
                cellRebuilds = watch.count();
            }
            CHECK128(cellRebuilds == 1, "R6T-01: a cell edit rebuilt the object list "
                                                << cellRebuilds << " times (expected once)");
            CHECK128(rowText(0) == QLatin1String("Stress") && rowText(1) == QLatin1String("Dnew"),
                     "R6T-01: curve rows wrong after a cell edit: '"
                             << rowText(0).toStdString() << "' / '" << rowText(1).toStdString()
                             << "'");

            int otherRebuilds = 0;
            {
                TreeRebuildWatch128 watch(tree);
                other->setCell(0, 1, 7.0);
                other->setColName(3, QStringLiteral("Zz"));
                other->setColLongName(2, QStringLiteral("Unrelated"));
                pump128(waitMs);
                otherRebuilds = watch.count();
            }
            CHECK128(otherRebuilds == 0, "R6T-01: edits to a table the graph does not use "
                                         "rebuilt the object list "
                                                 << otherRebuilds << " times");
            CHECK128(srcPage->undoStack()->index() == undoBefore,
                     "R6T-01: table edits added graph Undo steps ("
                             << undoBefore << " -> " << srcPage->undoStack()->index() << ")");
        }
    }

    qApp->setProperty("torigraph_noninteractive", true);
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures128 == 0)
        std::cout << "[PASS] Suite 128 inspector editing passed\n";
    return failures128 == 0 ? 0 : 1;
}

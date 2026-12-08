#include "ole_test_common.h"

#include "ConfigDialog.h"
#include "GraphInspectorDock.h"
#include "IconLoader.h"
#include "ModernRibbonAndHud.h"
#include "OriginStyleSideRail.h"
#include "OriginStyleUiManager.h"
#include "PlotCurve.h"
#include "PythonAutomationServer.h"
#include "future/table/TableView.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QItemSelectionModel>
#include <QJsonObject>
#include <QLabel>
#include <QMdiArea>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QTableView>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QUndoStack>

#include <iostream>

// =============================================================================
// Suite 149: OriginPro-Compatible GUI Mode & Dual UI Switching
//   149a: Default startup is ToriGraph UI; ribbon visible, Origin toolbars hidden
//   149b: Live bidirectional switching ToriGraph <-> OriginPro with open Table + Graph
//   149c: Context-sensitive OriginPro menu bar (Worksheet vs Graph2D), non-empty menus, zero unresolved icons
//   149d: All 6 OriginPro toolbars + OriginLeftSideRail visibility, objectName, accessibleName
//   149e: Live wiring (Column role, Bottom 2D Graph plot, Format bar w/ Undo, Worksheet quick bar/stats, Object Manager)
//   149f: ConfigDialog ConfigUiStyleCombo, QSettings /General/UiStyle + dock states, JSON-RPC app.get_ui_style / app.set_ui_style
// =============================================================================

namespace {

int g149Failures = 0;

#define CHECK149(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 149" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g149Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard149
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard149()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard149()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard149
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard149(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1400, 880);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppWinGuard149()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

void pump149(int ms = 60)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 15);
}

QStringList topLevelMenuObjectNames(const QMainWindow *mw)
{
    QStringList out;
    if (!mw || !mw->menuBar())
        return out;
    for (QAction *a : mw->menuBar()->actions()) {
        if (a && a->menu())
            out << a->menu()->objectName();
    }
    return out;
}

} // namespace

int runSuite149OriginProUiStyle(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 149: OriginPro-compatible GUI mode & dual UI switching...\n";
    g149Failures = 0;
    NonInteractiveGuard149 niGuard;

    QSettings &st = ApplicationWindow::getSettings();
    const QVariant prevUiStyleSetting = st.value(QStringLiteral("/General/UiStyle"));
    const QVariant prevDockSetting = st.value(QStringLiteral("/General/DockWindows"));
    const QVariant prevOriginDockSetting =
            st.value(QStringLiteral("/General/OriginStyleDockWindows"));
    st.remove(QStringLiteral("/General/UiStyle"));
    st.sync();

    IconLoader::clearUnresolvedIconNames();

    {
        AppWinGuard149 w(new ApplicationWindow());
        CHECK149(w->modernRibbonBar() != nullptr, "a: modern ribbon missing");

        // 149a: Default startup is ToriGraph UI
        CHECK149(!w->isOriginProUiStyle(), "a: default UI style should be ToriGraph");
        CHECK149(w->uiStyleName() == QLatin1String("torigraph"), "a: uiStyleName != torigraph");
        CHECK149(w->modernRibbonToolBar() && w->modernRibbonToolBar()->isVisible(),
                 "a: ModernRibbonToolBar not visible at default startup");
        CHECK149(w->originStyleUiManager() == nullptr || !w->originStyleUiManager()->isActive(),
                 "a: OriginStyleUiManager active at default startup");

        // Create Table + Graph
        Table *tbl = w->newTable(QStringLiteral("Book149"), 6, 3);
        CHECK149(tbl != nullptr, "a: failed to create Table");
        if (tbl) {
            for (int r = 0; r < 6; ++r) {
                tbl->setCell(r, 0, double(r));
                tbl->setCell(r, 1, double(r * 2 + 1));
                tbl->setCell(r, 2, double(r * 1.5 + 2));
            }
            tbl->setColPlotDesignation(0, SciDAVis::X);
            tbl->setColPlotDesignation(1, SciDAVis::Y);
            tbl->setColPlotDesignation(2, SciDAVis::Y);
        }
        MultiLayer *ml = tbl ? w->multilayerPlot(tbl, QStringList() << tbl->colName(1),
                                                 Graph::LineSymbols)
                             : nullptr;
        CHECK149(ml != nullptr, "a: failed to create MultiLayer");
        pump149();

        // 149b: Live bidirectional switching ToriGraph -> OriginPro -> ToriGraph -> OriginPro
        w->modernRibbonBar()->setWorkspaceLayoutMode(ModernRibbonBar::LayoutTabbed);
        pump149();
        CHECK149(w->d_workspace.viewMode() == QMdiArea::TabbedView,
                 "b: expected TabbedView in ToriGraph mode");

        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump149(100);
        CHECK149(w->isOriginProUiStyle(), "b: failed to switch to OriginPro");
        CHECK149(w->modernRibbonToolBar() && !w->modernRibbonToolBar()->isVisible(),
                 "b: ModernRibbonToolBar still visible in OriginPro mode");
        CHECK149(w->d_workspace.viewMode() == QMdiArea::SubWindowView,
                 "b: workspace not in SubWindowView (MDI) in OriginPro mode");
        for (QToolBar *legacyTb :
             { w->file_tools, w->edit_tools, w->table_tools, w->plot_tools, w->graph_tools,
               w->matrix_plot_tools, w->graph_3D_tools }) {
            CHECK149(!legacyTb || !legacyTb->isVisible(),
                     "b: legacy classic toolbar visible in OriginPro mode");
        }

        // Switch back to ToriGraph
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump149(100);
        CHECK149(!w->isOriginProUiStyle(), "b: failed to restore ToriGraph UI");
        CHECK149(w->modernRibbonToolBar() && w->modernRibbonToolBar()->isVisible(),
                 "b: ModernRibbonToolBar not restored in ToriGraph mode");
        CHECK149(w->d_workspace.viewMode() == QMdiArea::TabbedView,
                 "b: TabbedView layout mode not restored in ToriGraph mode");
        if (OriginStyleUiManager *om = w->originStyleUiManager()) {
            for (QToolBar *otb : om->originToolBars())
                CHECK149(!otb || !otb->isVisible(), "b: Origin toolbar visible in ToriGraph mode");
            if (om->sideRail())
                CHECK149(!om->sideRail()->isVisible(), "b: OriginLeftSideRail visible in ToriGraph");
        }

        // Switch to OriginPro again for detailed checks
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump149(100);

        // 149c: Context-sensitive menus (Worksheet vs Graph2D) & icons
        w->activateSubWindow(tbl);
        pump149();
        const QStringList wsMenus = topLevelMenuObjectNames(w);
        const QStringList expectedWs = {
            "OriginMenu_File",       "OriginMenu_Edit",       "OriginMenu_View",
            "OriginMenu_Data",       "OriginMenu_Plot",       "OriginMenu_Column",
            "OriginMenu_Worksheet",  "OriginMenu_Format",     "OriginMenu_Analysis",
            "OriginMenu_Statistics", "OriginMenu_Tools",      "OriginMenu_Preferences",
            "OriginMenu_Window",     "OriginMenu_Help"
        };
        CHECK149(wsMenus == expectedWs,
                 "c: Worksheet menu order mismatch: " << wsMenus.join(",").toStdString());

        w->activateSubWindow(ml);
        pump149();
        const QStringList gMenus = topLevelMenuObjectNames(w);
        const QStringList expectedGraph = {
            "OriginMenu_File",     "OriginMenu_Edit",        "OriginMenu_View",
            "OriginMenu_Graph",    "OriginMenu_Format",      "OriginMenu_Insert",
            "OriginMenu_Data",     "OriginMenu_Analysis",    "OriginMenu_Gadgets",
            "OriginMenu_Tools",    "OriginMenu_Preferences", "OriginMenu_Window",
            "OriginMenu_Help"
        };
        CHECK149(gMenus == expectedGraph,
                 "c: Graph2D menu order mismatch: " << gMenus.join(",").toStdString());

        for (QAction *topAct : w->menuBar()->actions()) {
            QMenu *sub = topAct ? topAct->menu() : nullptr;
            CHECK149(sub && !sub->actions().isEmpty(),
                     "c: empty top-level menu "
                             << (sub ? sub->objectName().toStdString() : "<null>"));
        }
        CHECK149(IconLoader::unresolvedIconNames().isEmpty(),
                 "c: unresolved icon names: "
                         << IconLoader::unresolvedIconNames().join(", ").toStdString());

        // 149d: All 6 Origin toolbars + OriginLeftSideRail
        OriginStyleUiManager *om = w->originStyleUiManager();
        CHECK149(om != nullptr && om->isActive(), "d: OriginStyleUiManager not active");
        if (om) {
            const QList<QToolBar *> tbs = om->originToolBars();
            CHECK149(tbs.size() == 6, "d: expected 6 Origin toolbars, got " << tbs.size());
            QSet<QString> seenNames;
            for (QToolBar *tb : tbs) {
                CHECK149(tb != nullptr, "d: null toolbar");
                if (!tb)
                    continue;
                CHECK149(tb->isVisible(),
                         "d: toolbar not visible: " << tb->objectName().toStdString());
                CHECK149(!tb->objectName().isEmpty() && !seenNames.contains(tb->objectName()),
                         "d: duplicate/empty objectName: " << tb->objectName().toStdString());
                seenNames.insert(tb->objectName());
                CHECK149(!tb->accessibleName().isEmpty(),
                         "d: empty accessibleName on " << tb->objectName().toStdString());
            }
            OriginStyleSideRail *rail = om->sideRail();
            CHECK149(rail && rail->isVisible() && !rail->objectName().isEmpty()
                             && !rail->accessibleName().isEmpty(),
                     "d: OriginLeftSideRail missing/hidden/unnamed");
        }

        // 149e: Live interactive controls (Worksheet, Column role, 2D Graph plot, Format + Undo, Object Manager)
        w->activateSubWindow(tbl);
        pump149();
        if (tbl) {
            QFrame *qb = tbl->findChild<QFrame *>(QStringLiteral("WorksheetQuickBar"));
            CHECK149(!qb || !qb->isVisible(),
                     "e: WorksheetQuickBar should be hidden in OriginPro mode");
            if (GraphInspectorDock *insp = w->graphInspectorDock()) {
                CHECK149(insp->isOriginProObjectManagerMode(),
                         "e: Inspector not in ObjectManagerMode");
                CHECK149(insp->objectTree() && insp->objectTree()->topLevelItemCount() >= 1,
                         "e: Object Manager tree empty for active Table");
            }
            if (QTableView *tv = tbl->findChild<QTableView *>()) {
                tv->selectColumn(2);
                QApplication::processEvents();
                if (QToolButton *setXBtn =
                            w->findChild<QToolButton *>(QStringLiteral("OriginTbCol_SetXBtn"))) {
                    setXBtn->click();
                    QApplication::processEvents();
                    CHECK149(tbl->colPlotDesignation(2) == SciDAVis::X,
                             "e: OriginTbCol_SetXBtn did not set col 2 to X");
                    // Restore to Y for plotting
                    if (QToolButton *setYBtn = w->findChild<QToolButton *>(
                                QStringLiteral("OriginTbCol_SetYBtn"))) {
                        setYBtn->click();
                        QApplication::processEvents();
                    }
                    CHECK149(tbl->colPlotDesignation(2) == SciDAVis::Y,
                             "e: OriginTbCol_SetYBtn did not restore col 2 to Y");
                }
                if (QItemSelectionModel *sm = tv->selectionModel()) {
                    if (QAbstractItemModel *m = tv->model()) {
                        sm->select(QItemSelection(m->index(0, 1), m->index(5, 1)),
                                   QItemSelectionModel::ClearAndSelect);
                        QApplication::processEvents();
                    }
                }
                if (QLabel *statsLbl =
                            w->statusBar()->findChild<QLabel *>(QStringLiteral("OriginStatusStatsLabel"))) {
                    const QString stTxt = statsLbl->text();
                    CHECK149(stTxt.contains(QLatin1String("Mean"))
                                     || stTxt.contains(QString::fromUtf8("平均")),
                             "e: status stats missing Mean: " << stTxt.toStdString());
                }
                // Click bottom 2D Graphs Line+Symbol button
                const int beforeGraphs = w->windowsList().size();
                if (QToolButton *lpBtn = w->findChild<QToolButton *>(
                            QStringLiteral("OriginTb2D_LineSymbolBtn"))) {
                    lpBtn->click();
                    pump149(80);
                    CHECK149(w->windowsList().size() > beforeGraphs,
                             "e: OriginTb2D_LineSymbolBtn did not create a new graph");
                }
            }
        }

        // Format bar live mutation + Undo on active MultiLayer
        w->activateSubWindow(ml);
        pump149();
        if (ml && ml->activeGraph()) {
            CHECK149(ml->isOriginProStyle(), "e: MultiLayer not in OriginPro style");
            if (QFrame *pill = ml->findChild<QFrame *>(QStringLiteral("MultiLayerPillContainer"))) {
                for (QToolButton *tb : pill->findChildren<QToolButton *>()) {
                    CHECK149(!tb->isVisible(),
                             "e: MultiLayer pill button should be hidden in OriginPro mode: "
                                     << tb->text().toStdString());
                }
            }
            Graph *g = ml->activeGraph();
            if (g->curves() > 0) {
                Graph::GraphSelection sel;
                sel.kind = Graph::GraphSelection::Curve;
                sel.primaryId = 0;
                g->setCurrentSelection(sel);
                QApplication::processEvents();
                const int undoBefore = ml->undoStack() ? ml->undoStack()->count() : 0;
                if (QComboBox *lwCombo = w->findChild<QComboBox *>(
                            QStringLiteral("OriginTbFmt_LineWidthCombo"))) {
                    const int idx4 = lwCombo->findData(4.0);
                    CHECK149(idx4 >= 0, "e: LineWidthCombo missing 4.0");
                    if (idx4 >= 0) {
                        lwCombo->setCurrentIndex(idx4);
                        QApplication::processEvents();
                        if (QwtPlotCurve *c = g->curve(0)) {
                            CHECK149(qAbs(c->pen().widthF() - 4.0) < 0.05,
                                     "e: curve pen width did not update to 4.0");
                        }
                        if (ml->undoStack()) {
                            CHECK149(ml->undoStack()->count() > undoBefore,
                                     "e: Format toolbar edit did not push Undo step");
                            ml->undoStack()->undo();
                            QApplication::processEvents();
                        }
                    }
                }
            }
            if (GraphInspectorDock *insp = w->graphInspectorDock()) {
                CHECK149(insp->objectTree() && insp->objectTree()->topLevelItemCount() >= 1,
                         "e: Object Manager tree empty for active Graph");
            }
        }

        // 149f: ConfigDialog + JSON-RPC app.get_ui_style / app.set_ui_style
        PythonAutomationServer *srv = w->pythonAutomationServer();
        CHECK149(srv != nullptr, "f: pythonAutomationServer null");
        if (srv) {
            int rpcId = 14900;
            auto rpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
                QJsonObject req;
                req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                req[QStringLiteral("id")] = ++rpcId;
                req[QStringLiteral("method")] = method;
                req[QStringLiteral("params")] = params;
                const QJsonObject resp = srv->handleRpcRequest(req);
                QApplication::processEvents();
                return resp;
            };
            const QJsonObject r1 = rpc(QStringLiteral("app.get_ui_style"), QJsonObject());
            CHECK149(r1.value(QStringLiteral("result")).toObject().value(QStringLiteral("style")).toString()
                             == QLatin1String("origin"),
                     "f: app.get_ui_style != origin");

            const QJsonObject r2 = rpc(
                    QStringLiteral("app.set_ui_style"),
                    QJsonObject { { "style", QStringLiteral("torigraph") }, { "persist", false } });
            CHECK149(r2.value(QStringLiteral("result")).toObject().value(QStringLiteral("style")).toString()
                             == QLatin1String("torigraph")
                             && !w->isOriginProUiStyle(),
                     "f: app.set_ui_style('torigraph') failed");
        }

        // ConfigDialog switching
        {
            ConfigDialog dlg(w);
            QComboBox *uiCombo = dlg.findChild<QComboBox *>(QStringLiteral("ConfigUiStyleCombo"));
            CHECK149(uiCombo != nullptr && uiCombo->count() == 2,
                     "f: ConfigUiStyleCombo missing or invalid count");
            if (uiCombo) {
                const int idxOrigin = uiCombo->findData(QStringLiteral("origin"));
                CHECK149(idxOrigin >= 0, "f: ConfigUiStyleCombo missing 'origin' item");
                uiCombo->setCurrentIndex(idxOrigin);
                dlg.apply();
                pump149();
                CHECK149(w->isOriginProUiStyle(),
                         "f: ConfigDialog::apply() did not switch to OriginPro");
            }
        }
        // Save settings in OriginPro mode and verify separate keys
        w->setOleEmbeddedMode(false);
        qApp->setProperty("torigraph_noninteractive", niGuard.prevNonInteractive);
        w->saveSettings();
        qApp->setProperty("torigraph_noninteractive", true);
        CHECK149(st.value(QStringLiteral("/General/UiStyle")).toString()
                         == QLatin1String("origin"),
                 "f: /General/UiStyle not persisted as 'origin'");
        CHECK149(!st.value(QStringLiteral("/General/OriginStyleDockWindows")).toByteArray().isEmpty(),
                 "f: /General/OriginStyleDockWindows empty after saveSettings");
    }

    // Verify cold-start restoration into OriginPro mode from QSettings
    {
        AppWinGuard149 w2(new ApplicationWindow());
        pump149(100);
        CHECK149(w2->isOriginProUiStyle(),
                 "f: cold start did not restore OriginPro mode from QSettings");
        w2->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, true);
    }

    // Restore prior QSettings keys cleanly
    auto restoreKey = [&](const QString &key, const QVariant &val) {
        if (val.isValid())
            st.setValue(key, val);
        else
            st.remove(key);
    };
    restoreKey(QStringLiteral("/General/UiStyle"), prevUiStyleSetting);
    restoreKey(QStringLiteral("/General/DockWindows"), prevDockSetting);
    restoreKey(QStringLiteral("/General/OriginStyleDockWindows"), prevOriginDockSetting);
    st.sync();

    if (g149Failures == 0)
        std::cout << "[PASS] Suite 149 (OriginPro GUI mode & dual UI switching) passed.\n";
    else
        std::cout << "[FAIL] Suite 149 finished with " << g149Failures << " failure(s).\n";
    return g149Failures;
}

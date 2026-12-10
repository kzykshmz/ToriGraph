#include "ole_test_common.h"

#include "AxesDialog.h"
#include "CanvasInlineTextEditor.h"
#include "ConfigDialog.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "IconLoader.h"
#include "ModernRibbonAndHud.h"
#include "OriginStyleSideRail.h"
#include "OriginStyleUiManager.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PlotDialog.h"
#include "PythonAutomationServer.h"
#include "UxNavigation.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <qwt_plot_canvas.h>
#include <qwt_scale_widget.h>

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
#include <QScreen>
#include <QScrollArea>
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
//   149a: Default startup is OriginPro UI; Origin toolbars active, ModernRibbon hidden
//   149b: Live bidirectional switching OriginPro <-> ToriGraph with open Table + Graph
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

        // 149a: Default startup is OriginPro UI
        CHECK149(w->isOriginProUiStyle(), "a: default UI style should be OriginPro");
        CHECK149(w->uiStyleName() == QLatin1String("origin"), "a: uiStyleName != origin");
        CHECK149(w->modernRibbonToolBar() && !w->modernRibbonToolBar()->isVisible(),
                 "a: ModernRibbonToolBar must be hidden at default OriginPro startup");
        CHECK149(w->originStyleUiManager() != nullptr && w->originStyleUiManager()->isActive(),
                 "a: OriginStyleUiManager not active at default startup");
        CHECK149(w->d_workspace.viewMode() == QMdiArea::SubWindowView,
                 "a: workspace not in SubWindowView (MDI) at default OriginPro startup");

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
        if (ml) {
            ml->applyStylePresetById(QStringLiteral("isij_85mm"));
            pump149(100);
            QWidget *ph = ml->findChild<QWidget *>(QStringLiteral("MultiLayerPageHost"));
            const int phW = ph ? ph->width() : 0;
            const int phH = ph ? ph->height() : 0;
            CHECK149(phW > 100 && phH > 100 && ml->width() <= phW + 70
                             && ml->height() <= phH + 120 && ml->width() < 700
                             && ml->height() < 680,
                     "a: Origin graph MDI window must fit snugly around isij_85mm page (got "
                             << ml->width() << "x" << ml->height() << ", pageHost " << phW << "x"
                             << phH << ")");
        }

        // 149b: Live bidirectional switching OriginPro -> ToriGraph -> OriginPro
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump149(100);
        CHECK149(!w->isOriginProUiStyle(), "b: failed to switch to ToriGraph UI");
        CHECK149(w->modernRibbonToolBar() && w->modernRibbonToolBar()->isVisible(),
                 "b: ModernRibbonToolBar not visible in ToriGraph mode");
        w->modernRibbonBar()->setWorkspaceLayoutMode(ModernRibbonBar::LayoutTabbed);
        pump149();
        CHECK149(w->d_workspace.viewMode() == QMdiArea::TabbedView,
                 "b: expected TabbedView in ToriGraph mode");
        if (OriginStyleUiManager *om = w->originStyleUiManager()) {
            for (QToolBar *otb : om->originToolBars())
                CHECK149(!otb || !otb->isVisible(), "b: Origin toolbar visible in ToriGraph mode");
            if (om->sideRail())
                CHECK149(!om->sideRail()->isVisible(), "b: OriginLeftSideRail visible in ToriGraph");
        }

        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump149(100);
        CHECK149(w->isOriginProUiStyle(), "b: failed to switch back to OriginPro");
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

        // Also confirm round-trip preserves TabbedView when returning to ToriGraph once more
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump149(100);
        CHECK149(w->d_workspace.viewMode() == QMdiArea::TabbedView,
                 "b: TabbedView layout mode not restored in ToriGraph mode");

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
            "OriginMenu_Worksheet",  "OriginMenu_Analysis",   "OriginMenu_Statistics",
            "OriginMenu_Tools",      "OriginMenu_Format",     "OriginMenu_Connectivity",
            "OriginMenu_Preferences","OriginMenu_Window",     "OriginMenu_Help"
        };
        CHECK149(wsMenus == expectedWs,
                 "c: Worksheet menu order mismatch: " << wsMenus.join(",").toStdString());

        w->activateSubWindow(ml);
        pump149();
        const QStringList gMenus = topLevelMenuObjectNames(w);
        const QStringList expectedGraph = {
            "OriginMenu_File",       "OriginMenu_Edit",        "OriginMenu_View",
            "OriginMenu_Insert",     "OriginMenu_Graph",       "OriginMenu_Format",
            "OriginMenu_Data",       "OriginMenu_Analysis",    "OriginMenu_Statistics",
            "OriginMenu_Gadgets",    "OriginMenu_Tools",       "OriginMenu_Connectivity",
            "OriginMenu_Preferences","OriginMenu_Window",      "OriginMenu_Help"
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

        // 149d: 8 Origin toolbars (ToriGraph extras hidden by default) + OriginLeftSideRail
        OriginStyleUiManager *om = w->originStyleUiManager();
        CHECK149(om != nullptr && om->isActive(), "d: OriginStyleUiManager not active");
        if (om) {
            const QList<QToolBar *> tbs = om->originToolBars();
            CHECK149(tbs.size() == 8, "d: expected 8 Origin toolbars, got " << tbs.size());
            QSet<QString> seenNames;
            for (QToolBar *tb : tbs) {
                CHECK149(tb != nullptr, "d: null toolbar");
                if (!tb)
                    continue;
                if (tb->objectName() == QLatin1String("OriginToolbar_ToriGraph")) {
                    CHECK149(!tb->isVisible(),
                             "d: OriginToolbar_ToriGraph must be hidden by default");
                    tb->toggleViewAction()->trigger();
                    pump149();
                    CHECK149(tb->isVisible(),
                             "d: OriginToolbar_ToriGraph failed to toggle visible");
                    tb->toggleViewAction()->trigger();
                    pump149();
                    CHECK149(!tb->isVisible(),
                             "d: OriginToolbar_ToriGraph failed to toggle hidden");
                } else {
                    CHECK149(tb->isVisible(),
                             "d: toolbar not visible: " << tb->objectName().toStdString());
                }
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
        for (int waitIdx = 0; waitIdx < 10 && w->activeWindow() != tbl; ++waitIdx)
            pump149(30);
        pump149(80);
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
                tv->setFocus();
                pump149(40);
                if (QItemSelectionModel *sm = tv->selectionModel()) {
                    if (QAbstractItemModel *m = tv->model()) {
                        sm->select(QItemSelection(m->index(0, 2),
                                                  m->index(qMax(0, m->rowCount() - 1), 2)),
                                   QItemSelectionModel::ClearAndSelect
                                           | QItemSelectionModel::Columns);
                        sm->setCurrentIndex(m->index(0, 2), QItemSelectionModel::NoUpdate);
                    }
                }
                pump149(40);
                if (QToolButton *setXBtn =
                            w->findChild<QToolButton *>(QStringLiteral("OriginTbCol_SetXBtn"))) {
                    setXBtn->click();
                    pump149(40);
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

        // 149g: Regression checks for Wave 1 fixes
        {
            // Tab bar reflects Origin Sheet1 display label & supports right-click menu
            if (QPushButton *tabBtn =
                        tbl ? tbl->findChild<QPushButton *>(QStringLiteral("OriginSheetTabBtn"))
                            : nullptr) {
                CHECK149(tabBtn->text() == QLatin1String("Sheet1"),
                         "g: OriginSheetTabBtn text mismatch: " << tabBtn->text().toStdString());
                CHECK149(tabBtn->contextMenuPolicy() == Qt::CustomContextMenu,
                         "g: OriginSheetTabBtn missing CustomContextMenu");
            }
            if (QToolButton *prevBtn =
                        tbl ? tbl->findChild<QToolButton *>(QStringLiteral("OriginSheetPrevBtn"))
                            : nullptr) {
                CHECK149(!prevBtn->isEnabled(),
                         "g2: OriginSheetPrevBtn should be disabled on single-sheet table");
            }
            if (QToolButton *nextBtn =
                        tbl ? tbl->findChild<QToolButton *>(QStringLiteral("OriginSheetNextBtn"))
                            : nullptr) {
                CHECK149(!nextBtn->isEnabled(),
                         "g2: OriginSheetNextBtn should be disabled on single-sheet table");
            }

            // Status stats clear when 0 or 1 cell is selected
            w->activateSubWindow(tbl);
            pump149();
            if (QToolButton *subBtn =
                        w->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_SubBtn"))) {
                CHECK149(!subBtn->isEnabled(),
                         "g2: OriginTbFmt_SubBtn should be disabled when no inline text editor is active on Table");
            }
            if (QToolButton *supBtn =
                        w->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_SupBtn"))) {
                CHECK149(!supBtn->isEnabled(),
                         "g2: OriginTbFmt_SupBtn should be disabled when no inline text editor is active on Table");
            }
            if (QToolButton *boldBtn =
                        w->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_BoldBtn"))) {
                const bool wasBold = boldBtn->isChecked();
                boldBtn->click();
                QApplication::processEvents();
                CHECK149(boldBtn->isChecked() != wasBold,
                         "g2: Table Bold toggle did not update OriginTbFmt_BoldBtn");
                if (tbl && tbl->d_future_table && tbl->d_future_table->undoStack()) {
                    tbl->d_future_table->undoStack()->undo();
                    QApplication::processEvents();
                    CHECK149(boldBtn->isChecked() == wasBold,
                             "g2: Table Bold Undo did not resync OriginTbFmt_BoldBtn");
                }
            }
            if (QTableView *tv = tbl ? tbl->findChild<QTableView *>() : nullptr) {
                if (QItemSelectionModel *sm = tv->selectionModel()) {
                    sm->clearSelection();
                    QApplication::processEvents();
                    if (QLabel *statsLbl = w->statusBar()->findChild<QLabel *>(
                                QStringLiteral("OriginStatusStatsLabel"))) {
                        CHECK149(statsLbl->text().isEmpty(),
                                 "g: status stats should clear with 0 cells selected: "
                                         << statsLbl->text().toStdString());
                    }
                    if (QAbstractItemModel *m = tv->model()) {
                        sm->select(m->index(0, 1), QItemSelectionModel::ClearAndSelect);
                        QApplication::processEvents();
                        if (QLabel *statsLbl = w->statusBar()->findChild<QLabel *>(
                                    QStringLiteral("OriginStatusStatsLabel"))) {
                            CHECK149(statsLbl->text().isEmpty(),
                                     "g: status stats should clear with 1 cell selected: "
                                             << statsLbl->text().toStdString());
                        }
                    }
                }
            }

            // Preferences menu exposes Options... & Manage Dialog Themes, unique Ctrl+W, Ctrl+Q, Ctrl+J
            QAction *actThemes =
                    w->findChild<QAction *>(QStringLiteral("actionManageDialogThemes"));
            if (QMenu *prefMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Preferences"))) {
                bool hasOptions = false;
                bool hasThemes = false;
                for (QAction *a : prefMenu->actions()) {
                    if (a && a->objectName() == QLatin1String("OriginActOptions"))
                        hasOptions = true;
                    if (a && actThemes && a == actThemes && a->isVisible())
                        hasThemes = true;
                }
                CHECK149(hasOptions, "g: Preferences menu missing OriginActOptions");
                CHECK149(hasThemes, "g: Preferences menu missing visible actionManageDialogThemes");
            }

            // Unique Ctrl+F4 shared by File and Window menus (Ctrl+W is Whole Page in Origin A-02); Ctrl+Q routed to Column Properties
            QAction *actCloseWin = w->findChild<QAction *>(QStringLiteral("actionCloseWindow"));
            if (QMenu *winMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Window"))) {
                int closeWindowMatches = 0;
                for (QAction *a : winMenu->actions()) {
                    if (a && a->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_F4))
                        ++closeWindowMatches;
                }
                CHECK149(closeWindowMatches == 1 && actCloseWin
                                 && winMenu->actions().contains(actCloseWin),
                         "g: Window menu should reuse actionCloseWindow for Ctrl+F4");
            }
            QAction *actCloseAll =
                    w->findChild<QAction *>(QStringLiteral("actionCloseAllWindows"));
            CHECK149(actCloseAll && actCloseAll->shortcut().isEmpty(),
                     "g: actionCloseAllWindows should not steal Ctrl+Q in Origin mode");
            if (QAction *colPropsAct =
                        w->findChild<QAction *>(QStringLiteral("OriginActColProperties"))) {
                CHECK149(colPropsAct->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                         "g: OriginActColProperties missing Ctrl+Q shortcut");
            }

            // Graph2D: Ctrl+J on CopyGraphOle (A-02), Format Toolbar Axis/Layer/Curve guards, MiniToolbar Frame width
            w->activateSubWindow(ml);
            pump149();
            if (QAction *actCopyOle =
                        w->findChild<QAction *>(QStringLiteral("actionCopyGraphOle"))) {
                CHECK149(actCopyOle->shortcuts().contains(QKeySequence(Qt::CTRL | Qt::Key_J)),
                         "g: Graph2D actionCopyGraphOle missing Ctrl+J shortcut");
            }
            if (Graph *g = ml ? ml->activeGraph() : nullptr) {
                QComboBox *fontCombo =
                        w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_FontCombo"));
                QComboBox *lsCombo =
                        w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_LineStyleCombo"));
                QComboBox *lwCombo =
                        w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_LineWidthCombo"));

                g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
                QApplication::processEvents();
                CHECK149(fontCombo && !fontCombo->isEnabled(),
                         "g: FontCombo should be disabled when Curve is selected");

                g->setCurrentSelection({ Graph::GraphSelection::Axis, QwtPlot::xBottom, -1 });
                QApplication::processEvents();
                CHECK149(lsCombo && !lsCombo->isEnabled(),
                         "g: LineStyleCombo should be disabled when Axis is selected");
                CHECK149(fontCombo && fontCombo->isEnabled(),
                         "g: FontCombo should be enabled when Axis is selected");

                g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
                QApplication::processEvents();
                if (lwCombo && g->plotWidget()) {
                    const int lwBefore = g->plotWidget()->axesLinewidth();
                    const int idx3 = lwCombo->findData(3.0);
                    if (idx3 >= 0) {
                        lwCombo->setCurrentIndex(idx3);
                        QApplication::processEvents();
                        CHECK149(g->plotWidget()->axesLinewidth() == 3,
                                 "g: Format LineWidth on Layer did not set axesLinewidth to 3");
                        if (ml->undoStack()) {
                            ml->undoStack()->undo();
                            QApplication::processEvents();
                            g = ml->activeGraph();
                            CHECK149(g && g->plotWidget()
                                             && g->plotWidget()->axesLinewidth() == lwBefore,
                                     "g: Layer axesLinewidth did not undo");
                        }
                    }
                }

                // GraphMiniToolbar Canvas frame line width + Undo
                if (g) {
                    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance()) {
                        qApp->setProperty("torigraph_noninteractive", false);
                        const int lwBefore =
                                g->plotWidget() ? g->plotWidget()->axesLinewidth() : 1;
                        bar->popupForCanvas(g, g->mapToGlobal(g->rect().center()));
                        pump149(250);
                        if (QToolButton *incBtn = bar->findChild<QToolButton *>(
                                    QStringLiteral("MiniCanvasFrameWidthInc"))) {
                            incBtn->click();
                            pump149(60);
                            CHECK149(g->plotWidget()
                                             && g->plotWidget()->axesLinewidth() == lwBefore + 1,
                                     "g: MiniCanvasFrameWidthInc did not increment axesLinewidth");
                            if (ml->undoStack()) {
                                ml->undoStack()->undo();
                                QApplication::processEvents();
                                g = ml->activeGraph();
                                CHECK149(g && g->plotWidget()
                                                 && g->plotWidget()->axesLinewidth() == lwBefore,
                                         "g: MiniCanvasFrameWidthInc did not undo");
                            }
                        } else {
                            CHECK149(false, "g: MiniCanvasFrameWidthInc button missing on Canvas MiniToolbar");
                        }
                        bar->cancelScheduledAndHide();
                        if (g && g->curves() > 0) {
                            bar->popupForCurve(g, 0, g->mapToGlobal(g->rect().center()));
                            pump149(250);
                            CHECK149(bar->findChild<QToolButton *>(QStringLiteral("MiniCurveColor"))
                                             != nullptr,
                                     "g2: MiniCurveColor objectName missing on Curve MiniToolbar");
                            bar->cancelScheduledAndHide();
                        }
                        // Q5-2: After a 2-row Axis/Curve bar wraps, subsequent 1-row Legend & Canvas
                        // bars must keep full button widths without collapsing to QSS min-width.
                        if (g) {
                            bar->popupForAxis(g, QwtPlot::xBottom,
                                              g->mapToGlobal(g->rect().center()));
                            pump149(250);
                            bar->cancelScheduledAndHide();
                        }
                        if (g && g->legend()) {
                            bar->popupForLegend(g, g->legend(),
                                                g->mapToGlobal(g->rect().center()));
                            pump149(250);
                            for (const char *legBtnName :
                                 { "MiniLegendTextColor", "MiniLegendFontSize",
                                   "MiniMoreActions", "MiniLegendDetails" }) {
                                if (QToolButton *b = bar->findChild<QToolButton *>(
                                            QString::fromLatin1(legBtnName))) {
                                    const int needTextW =
                                            b->fontMetrics().horizontalAdvance(b->text());
                                    CHECK149(b->width() >= needTextW + 12,
                                             "g3: Legend MiniToolbar button collapsed after 2-row wrap: "
                                                     << legBtnName << " w=" << b->width()
                                                     << " textW=" << needTextW);
                                }
                            }
                            bar->cancelScheduledAndHide();
                        }
                        if (g) {
                            bar->popupForCanvas(g, g->mapToGlobal(g->rect().center()));
                            pump149(250);
                            for (const char *canBtnName :
                                 { "MiniCanvasFrameWidth", "MiniToolbarLockAspectBtn",
                                   "MiniCanvasDetailsBtn" }) {
                                if (QToolButton *b = bar->findChild<QToolButton *>(
                                            QString::fromLatin1(canBtnName))) {
                                    const int needTextW =
                                            b->fontMetrics().horizontalAdvance(b->text());
                                    CHECK149(b->width() >= needTextW + 12,
                                             "g3: Canvas MiniToolbar button collapsed after 2-row wrap: "
                                                     << canBtnName << " w=" << b->width()
                                                     << " textW=" << needTextW);
                                }
                            }
                            bar->cancelScheduledAndHide();
                        }
                        qApp->setProperty("torigraph_noninteractive", true);
                    }
                }
            }

            // Toolbar visibility stays hidden across subwindow switches
            if (QToolBar *colTb =
                        w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Column"))) {
                colTb->hide();
                QApplication::processEvents();
                w->activateSubWindow(tbl);
                pump149();
                CHECK149(!colTb->isVisible(),
                         "g: User-hidden OriginToolbar_Column popped back on activateSubWindow");
                colTb->show();
                QApplication::processEvents();
            }

            // 1200x760 layout check: no menubar or OriginToolbar_Standard/Column/Format overflow
            // at ToriGraph-matched 10.5pt font + 26x26 icons across all 15 Origin top-level menus.
            w->resize(1200, 760);
            for (MyWidget *targetWin : { static_cast<MyWidget *>(tbl), static_cast<MyWidget *>(ml) }) {
                w->activateSubWindow(targetWin);
                pump149(120);
                if (QToolButton *mbExt = w->menuBar()->findChild<QToolButton *>(
                            QStringLiteral("qt_menubar_ext_button"))) {
                    CHECK149(!mbExt->isVisible(),
                             "g: MenuBar overflow chevron visible at 1200x760");
                }
                for (const char *tbName :
                     { "OriginToolbar_Standard", "OriginToolbar_Column", "OriginToolbar_Format" }) {
                    if (QToolBar *tb = w->findChild<QToolBar *>(QString::fromLatin1(tbName))) {
                        QToolButton *ext =
                                tb->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
                        CHECK149(!ext || !ext->isVisible(),
                                 "g: " << tbName << " overflow chevron visible at 1200x760");
                    }
                }
            }
            w->resize(1400, 880);
            pump149();

            // 149h: Non-overlapping popups/menus/editors/dialogs + UX & shortcut parity regressions
            {
                w->activateSubWindow(ml);
                pump149(100);
                Graph *g = ml ? ml->activeGraph() : nullptr;
                const QRect canvasRect = ToriUx::graphCanvasRectGlobal(g);
                CHECK149(g && canvasRect.isValid() && !canvasRect.isEmpty(),
                         "h: active Graph canvasRect invalid");

                if (g && canvasRect.isValid()) {
                    qApp->setProperty("torigraph_noninteractive", false);
                    if (GraphMiniToolbar *bar = GraphMiniToolbar::instance()) {
                        const QPoint centerG = canvasRect.center();

                        if (g->curves() > 0) {
                            bar->popupForCurve(g, 0, centerG);
                            pump149(250);
                            CHECK149(bar->isVisible()
                                             && !bar->geometry().intersects(canvasRect),
                                     "h: Curve MiniToolbar overlapped canvas rect");
                            bar->cancelScheduledAndHide();
                        }

                        bar->popupForAxis(g, QwtPlot::xBottom, centerG);
                        pump149(250);
                        CHECK149(bar->isVisible() && !bar->geometry().intersects(canvasRect),
                                 "h: Bottom Axis MiniToolbar overlapped canvas rect");
                        bar->cancelScheduledAndHide();

                        bar->popupForAxis(g, QwtPlot::yLeft, centerG);
                        pump149(250);
                        CHECK149(bar->isVisible() && !bar->geometry().intersects(canvasRect),
                                 "h: Left Axis MiniToolbar overlapped canvas rect");
                        bar->cancelScheduledAndHide();

                        if (g->legend()) {
                            bar->popupForLegend(g, g->legend(), centerG);
                            pump149(250);
                            CHECK149(bar->isVisible() && !bar->geometry().intersects(canvasRect),
                                     "h: Legend MiniToolbar overlapped canvas rect");
                            bar->cancelScheduledAndHide();
                        }

                        bar->popupForCanvas(g, centerG);
                        pump149(250);
                        CHECK149(bar->isVisible() && !bar->geometry().intersects(canvasRect),
                                 "h: Canvas MiniToolbar overlapped canvas rect");
                        CHECK149(bar->findChild<QToolButton *>(
                                         QStringLiteral("MiniCanvasCurvesBtn"))
                                         != nullptr,
                                 "h: MiniCanvasCurvesBtn missing on Canvas MiniToolbar");
                        CHECK149(bar->findChild<QToolButton *>(
                                         QStringLiteral("MiniCanvasLegendBtn"))
                                         != nullptr,
                                 "h: MiniCanvasLegendBtn missing on Canvas MiniToolbar");
                        CHECK149(bar->findChild<QToolButton *>(QStringLiteral("MiniCanvasTextBtn"))
                                         != nullptr,
                                 "h: MiniCanvasTextBtn missing on Canvas MiniToolbar");
                        bar->cancelScheduledAndHide();
                    }

                    // Context menu placement helper: cursor-anchored in GUI 1.0.0, non-overlap in Ribbon
                    QMenu testCtx(w.w);
                    for (int mi = 0; mi < 8; ++mi)
                        testCtx.addAction(QStringLiteral("Action %1").arg(mi + 1));
                    testCtx.ensurePolished();
                    const QSize ctxSz = testCtx.sizeHint();
                    const QPoint ctxPosGui100 =
                            ToriUx::menuPosOutsideGraph(&testCtx, canvasRect.center(), g, ml);
                    CHECK149((ctxPosGui100 - canvasRect.center()).manhattanLength() <= 200,
                             "h: menuPosOutsideGraph in GUI 1.0.0 should stay near cursor");
                    w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
                    pump149(60);
                    QRect canvasRectTg = canvasRect;
                    if (g->plotWidget() && g->plotWidget()->canvas()) {
                        QWidget *cvTg = g->plotWidget()->canvas();
                        canvasRectTg = QRect(cvTg->mapToGlobal(QPoint(0, 0)), cvTg->size());
                    }
                    const QPoint ctxPos =
                            ToriUx::menuPosOutsideGraph(&testCtx, canvasRectTg.center(), g, ml);
                    CHECK149(!QRect(ctxPos, ctxSz).intersects(canvasRectTg),
                             "h: menuPosOutsideGraph overlapped canvas rect in ToriGraph mode");
                    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
                    if (w->layout())
                        w->layout()->activate();
                    w->activateSubWindow(ml);
                    pump149(150);
                    auto settledCanvasRect = [&]() -> QRect {
                        const QRect r = ToriUx::graphCanvasRectGlobal(g);
                        if (r.isValid() && !r.isEmpty())
                            return r;
                        if (g->plotWidget() && g->plotWidget()->canvas()) {
                            QWidget *cvRestored = g->plotWidget()->canvas();
                            return QRect(cvRestored->mapToGlobal(QPoint(0, 0)),
                                         cvRestored->size());
                        }
                        return canvasRect;
                    };
                    QRect canvasRectAfter = settledCanvasRect();

                    // CanvasInlineTextEditor non-overlap for xBottom and yLeft axis titles
                    if (g->plotWidget()) {
                        if (QwtScaleWidget *bx = g->plotWidget()->axisWidget(QwtPlot::xBottom)) {
                            const QRect bxG(bx->mapToGlobal(QPoint(0, 0)), bx->size());
                            if (CanvasInlineTextEditor *ed =
                                        CanvasInlineTextEditor::openForAxisTitle(
                                                g, QwtPlot::xBottom, bxG)) {
                                pump149(60);
                                canvasRectAfter = settledCanvasRect();
                                CHECK149(!ed->geometry().intersects(canvasRectAfter),
                                         "h: xBottom inline editor overlapped canvas");
                                CanvasInlineTextEditor::cancelActiveForGraph(g);
                                pump149(40);
                            }
                        }
                        if (QwtScaleWidget *ly = g->plotWidget()->axisWidget(QwtPlot::yLeft)) {
                            if (w->layout())
                                w->layout()->activate();
                            const QRect lyG(ly->mapToGlobal(QPoint(0, 0)), ly->size());
                            if (CanvasInlineTextEditor *ed =
                                        CanvasInlineTextEditor::openForAxisTitle(
                                                g, QwtPlot::yLeft, lyG)) {
                                pump149(60);
                                canvasRectAfter = settledCanvasRect();
                                CHECK149(!ed->geometry().intersects(canvasRectAfter),
                                         "h: yLeft inline editor overlapped canvas");
                                CanvasInlineTextEditor::cancelActiveForGraph(g);
                            }
                        }
                    }

                    // PlotDialog compact width + OriginPro modal centered placement (A-28)
                    {
                        PlotDialog *pd = new PlotDialog(true, w.w);
                        pd->setAttribute(Qt::WA_DeleteOnClose);
                        pd->setProperty("targetMultiLayerPtr",
                                        QVariant::fromValue(static_cast<QObject *>(ml)));
                        pd->setMultiLayer(ml);
                        pd->showAll(true);
                        pd->show();
                        pump149(80);
                        QScreen *scr = pd->screen() ? pd->screen() : QGuiApplication::primaryScreen();
                        CHECK149(!scr || pd->width() <= scr->availableGeometry().width(),
                                 "h: PlotDialog width exceeds screen (" << pd->width() << " px)");
                        CHECK149(!scr || pd->height() <= scr->availableGeometry().height(),
                                 "h: PlotDialog height exceeds screen (" << pd->height() << " px)");
                        if (w.w->isOriginProUiStyle()) {
                            CHECK149(pd->windowModality() == Qt::ApplicationModal,
                                     "h: Origin mode PlotDialog should be ApplicationModal");
                            const QRect winRect = w.w->frameGeometry();
                            const QPoint dc = pd->frameGeometry().center();
                            const QPoint wc = winRect.center();
                            CHECK149(winRect.contains(dc),
                                     "h: Origin mode PlotDialog center (" << dc.x() << "," << dc.y()
                                     << ") outside parent window (" << winRect.x() << ","
                                     << winRect.y() << " " << winRect.width() << "x"
                                     << winRect.height() << ")");
                            CHECK149(qAbs(dc.x() - wc.x()) <= 160 && qAbs(dc.y() - wc.y()) <= 160,
                                     "h: Origin mode PlotDialog not centered on parent window");
                        } else if (scr
                                   && scr->availableGeometry().width()
                                              >= canvasRect.width() + pd->width() + 60) {
                            CHECK149(!pd->geometry().intersects(canvasRect),
                                     "h: PlotDialog overlapped canvas despite free screen space");
                        }
                        pd->close();
                        pump149(40);
                    }

                    // AxesDialog beside-graph positioning helper
                    {
                        AxesDialog axDlg;
                        axDlg.setProperty("targetMultiLayerPtr",
                                          QVariant::fromValue(static_cast<QObject *>(ml)));
                        axDlg.setGraph(g);
                        axDlg.showAxesPage();
                        axDlg.resize(axDlg.sizeHint());
                        CHECK149(ToriUx::positionDialogBesideGraph(&axDlg, ml, w.w),
                                 "h: positionDialogBesideGraph failed for AxesDialog");
                        QScreen *scr = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
                        if (scr && scr->availableGeometry().width()
                                           >= canvasRect.width() + axDlg.width() + 60) {
                            CHECK149(!QRect(axDlg.pos(), axDlg.size()).intersects(canvasRect),
                                     "h: AxesDialog overlapped canvas despite free screen space");
                        }
                    }
                    qApp->setProperty("torigraph_noninteractive", true);
                }

                // Menu & shortcut parity checks ([M-6], [M-7], [M-8], [I-5])
                if (QAction *findAct =
                            w->findChild<QAction *>(QStringLiteral("OriginActFindReplace"))) {
                    CHECK149(findAct->shortcut() == QKeySequence(QKeySequence::Find),
                             "h: OriginActFindReplace missing Ctrl+F shortcut");
                }
                if (QMenu *recalc =
                            w->findChild<QMenu *>(QStringLiteral("OriginMenu_Recalculation"))) {
                    QAction *themesAct =
                            w->findChild<QAction *>(QStringLiteral("actionManageDialogThemes"));
                    CHECK149(!themesAct || !recalc->actions().contains(themesAct),
                             "h: OriginMenu_Recalculation still contains actionManageDialogThemes");
                } else {
                    CHECK149(false, "h: OriginMenu_Recalculation missing");
                }
                if (OriginStyleSideRail *rail =
                            w->findChild<OriginStyleSideRail *>(QStringLiteral("OriginLeftSideRail"))) {
                    QToolButton *conBtn =
                            rail->findChild<QToolButton *>(QStringLiteral("OriginRailConsoleBtn"));
                    CHECK149(conBtn != nullptr, "h: OriginRailConsoleBtn missing");
                    if (conBtn) {
                        CHECK149(conBtn->toolTip().contains(QLatin1String("Alt+3")),
                                 "h: OriginRailConsoleBtn tooltip missing Alt+3");
                    }
                }
                w->activateSubWindow(tbl);
                pump149(60);
                if (QMenu *colMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Column"))) {
                    int colPropCount = 0;
                    QAction *dupColPropsAct = tbl->d_future_table
                            ? tbl->d_future_table->editColumnLabelsFormulaAction()
                            : nullptr;
                    for (QAction *a : colMenu->actions()) {
                        if (a && (a->objectName() == QLatin1String("OriginActColProperties")
                                  || (dupColPropsAct && a == dupColPropsAct))) {
                            ++colPropCount;
                        }
                    }
                    CHECK149(colPropCount == 1,
                             "h: OriginMenu_Column duplicate column properties count="
                                     << colPropCount);
                }
                if (QMenu *wsMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet"))) {
                    int reimportCount = 0;
                    QAction *appReimpAct =
                            w->findChild<QAction *>(QStringLiteral("actionReimportData"));
                    QAction *tblReimpAct = tbl->d_future_table
                            ? tbl->d_future_table->reimportSourceAction()
                            : nullptr;
                    for (QAction *a : wsMenu->actions()) {
                        if (a && ((appReimpAct && a == appReimpAct)
                                  || (tblReimpAct && a == tblReimpAct))) {
                            ++reimportCount;
                        }
                    }
                    CHECK149(reimportCount == 1,
                             "h: OriginMenu_Worksheet duplicate reimport count=" << reimportCount);
                }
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
            QAction *actCloseAllAfter =
                    w->findChild<QAction *>(QStringLiteral("actionCloseAllWindows"));
            CHECK149(actCloseAllAfter
                             && actCloseAllAfter->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                     "f: Ctrl+Q not restored on actionCloseAllWindows after switching back to Ribbon");

            // Open-window switch back to origin keeps active Worksheet menus & enabled Window menu
            w->activateSubWindow(tbl);
            pump149();
            const QJsonObject r3 = rpc(
                    QStringLiteral("app.set_ui_style"),
                    QJsonObject { { "style", QStringLiteral("origin") }, { "persist", false } });
            CHECK149(r3.value(QStringLiteral("result")).toObject().value(QStringLiteral("style")).toString()
                             == QLatin1String("origin")
                             && w->isOriginProUiStyle(),
                     "f: app.set_ui_style('origin') with open Table failed");
            const QStringList wsAfterSwitch = topLevelMenuObjectNames(w);
            CHECK149(wsAfterSwitch == expectedWs,
                     "f: Worksheet menus lost after set_ui_style('origin'): "
                             << wsAfterSwitch.join(",").toStdString());
            if (QMenu *winMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Window"))) {
                CHECK149(winMenu->isEnabled(),
                         "f: OriginMenu_Window disabled after set_ui_style('origin') with open Table");
            }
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

    // Verify cold-start restoration into OriginPro mode (and round-trip to ToriGraph) from QSettings
    {
        AppWinGuard149 w2(new ApplicationWindow());
        pump149(100);
        CHECK149(w2->isOriginProUiStyle(),
                 "f: cold start did not restore OriginPro mode from QSettings");
        w2->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, true);
        pump149(50);
    }
    {
        AppWinGuard149 w3(new ApplicationWindow());
        pump149(100);
        CHECK149(!w3->isOriginProUiStyle(),
                 "f: cold start did not restore persisted ToriGraph mode from QSettings");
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

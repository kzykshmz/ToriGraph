#include "ole_test_common.h"

#include "Matrix.h"
#include "MultiLayer.h"
#include "ModernUiTheme.h"
#include "OriginStyleTheme.h"
#include "OriginStyleUiManager.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "UxNavigation.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <iostream>

// =============================================================================
// Suite 155: Wave 4 OriginPro keys, hierarchical menus, flyouts, Plot Setup
//   g  app.trigger_action plot/window commands work while the main window was never shown
//      (QMdiArea::activeSubWindow() is null) and report ok:false when nothing happened
// =============================================================================

namespace {

int g155Failures = 0;

#define CHECK155(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 155" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g155Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump155(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct NonInteractiveGuard155
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard155()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard155()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct InteractiveModalScope155
{
    ApplicationWindow *app = nullptr;
    QVariant prevProp;
    bool prevHeadless = true;
    explicit InteractiveModalScope155(ApplicationWindow *w)
        : app(w), prevProp(qApp->property("torigraph_noninteractive")),
          prevHeadless(w ? w->isNonInteractive() : true)
    {
        qApp->setProperty("torigraph_noninteractive", false);
        if (app)
            app->setHeadlessMode(false);
    }
    ~InteractiveModalScope155()
    {
        if (app)
            app->setHeadlessMode(prevHeadless);
        qApp->setProperty("torigraph_noninteractive", prevProp);
    }
};

struct AppWinGuard155
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard155(ApplicationWindow *ptr, bool runApplySettings = true) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            if (runApplySettings)
                w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 860);
            w->show();
            pump155(40);
        }
    }
    ~AppWinGuard155()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        pump155(30);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
    ApplicationWindow *get() const { return w; }
};

int indexOfWidgetInToolbar(QToolBar *tb, QWidget *w)
{
    if (!tb || !w)
        return -1;
    const QList<QAction *> acts = tb->actions();
    for (int i = 0; i < acts.size(); ++i) {
        if (tb->widgetForAction(acts.at(i)) == w)
            return i;
    }
    return -1;
}

} // namespace

int runSuite155OriginKeysMenusWave4(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g155Failures = 0;
    std::cout << "\n=== Running Suite 155: Wave 4 Keys, Hierarchical Menus, Flyouts & Plot Setup ==="
              << std::endl;

    NonInteractiveGuard155 niGuard;
    AppWinGuard155 w(new ApplicationWindow());
    w->switchToEnglish();
    w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
    pump155(50);

    // Save QSettings value to restore at end
    QSettings &settings = ApplicationWindow::getSettings();
    const bool hadAutoPlotKey =
            settings.contains(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));
    const QVariant prevAutoPlotVal =
            settings.value(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));
    settings.setValue(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"), false);

    // Create sample Table (X, Y1, Y2, Z)
    Table *tbl = w->newTable(QStringLiteral("S155_Data"), 9, 4);
    CHECK155(tbl != nullptr, ": create sample table");
    if (!tbl)
        return 1;
    tbl->setColPlotDesignation(0, SciDAVis::X);
    tbl->setColPlotDesignation(1, SciDAVis::Y);
    tbl->setColPlotDesignation(2, SciDAVis::Y);
    tbl->setColPlotDesignation(3, SciDAVis::Z);
    for (int r = 0; r < 9; ++r) {
        const double x = double(r % 3);
        const double y = double(r / 3);
        const double z = 2.0 * x + 3.0 * y + 1.0;
        tbl->setCell(r, 0, x);
        tbl->setCell(r, 1, y);
        tbl->setCell(r, 2, z);
        tbl->setCell(r, 3, z);
    }

    w->activateSubWindow(tbl);
    pump155();
    if (QTableView *tv = tbl->findChild<QTableView *>())
        tv->clearSelection();

    auto findAct = [&w](const char *name) -> QAction * {
        return w->findChild<QAction *>(QString::fromLatin1(name));
    };

    QAction *actCloseWin = findAct("actionCloseWindow");
    QAction *actCloseAll = findAct("actionCloseAllWindows");
    QAction *actNextWin = findAct("actionNextWindow");
    QAction *actPrevWin = findAct("actionPrevWindow");
    QAction *actCmdPal = findAct("actionCommandPalette");
    QAction *actLoad = findAct("actionLoad");
    QAction *actReimport = findAct("actionReimportData");
    QAction *actThemes = findAct("actionManageDialogThemes");
    QAction *actFitDlg = findAct("actionShowFitDialog");
    QAction *actSampleGal = findAct("actionSampleGallery");
    QAction *actCurvesDlg = findAct("actionShowCurvesDialog");
    QAction *actColorMgr = findAct("actionColorPaletteEditor");
    QAction *actObjMgr = findAct("actionToggleGraphInspector");
    QAction *actBtnPicker = findAct("btnPicker");
    QAction *actBtnCursor = findAct("btnCursor");
    QAction *actBtnSelect = findAct("btnSelect");
    QAction *actAddText = findAct("actionAddText");
    QAction *actExportGraph = findAct("actionExportGraph");
    QAction *actCopyFmt = findAct("actionCopyGraphFormat");
    QAction *actPasteFmt = findAct("actionPasteGraphFormat");
    QAction *actCopyOle = findAct("actionCopyGraphOle");
    QAction *actCopyPageImg = findAct("actionCopyPageImage");
    QAction *actMaskRoi = findAct("actionMaskRegionROI");
    QAction *actUnmaskRoi = findAct("actionUnmaskRegionROI");

    // Verify ToriGraph classic baseline before switching
    CHECK155(actCloseWin && actCloseWin->shortcut() == QKeySequence(QStringLiteral("Ctrl+W")),
             "a-base: classic Ctrl+W closes window");
    CHECK155(actCloseAll && actCloseAll->shortcut() == QKeySequence(QStringLiteral("Ctrl+Q")),
             "a-base: classic Ctrl+Q quits");
    CHECK155(actCmdPal && actCmdPal->shortcut() == QKeySequence(QStringLiteral("Ctrl+K")),
             "a-base: classic Ctrl+K opens Command Palette");

    // Switch to OriginPro mode
    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
    w->activateSubWindow(tbl);
    pump155(60);

    // -------------------------------------------------------------------------
    // 155a: A-02 Origin keymap on Table & Graph2D + Tooltip sync + round-trip
    // -------------------------------------------------------------------------
    QAction *actColProps = findAct("OriginActColProperties");
    QAction *actGoToCell = findAct("OriginActGoToCell");
    QAction *actAddCol = findAct("OriginActAddColumn");
    QAction *actCustomizeTb = findAct("OriginActCustomizeToolbars");
    QAction *actPasteTransposed = findAct("OriginActPasteTransposed");
    QAction *actImportWiz = findAct("OriginActImportWizard");
    QAction *actWsProps = findAct("OriginActWorksheetProperties");
    QAction *actReplot = findAct("OriginActReplot");
    QAction *actWholePage = findAct("OriginActWholePage");
    QAction *actPageZoomIn = findAct("OriginActPageZoomIn");
    QAction *actPageZoomOut = findAct("OriginActPageZoomOut");
    QAction *actOptions = findAct("OriginActOptions");

    CHECK155(actCloseWin && actCloseWin->shortcut() == QKeySequence(QStringLiteral("Ctrl+F4")),
             "a: Origin Ctrl+F4 closes window");
    CHECK155(actWholePage && actWholePage->shortcut() == QKeySequence(QStringLiteral("Ctrl+W")),
             "a: Origin Ctrl+W is Whole Page");
    CHECK155(actNextWin
                     && actNextWin->shortcut()
                             == QKeySequence(Qt::CTRL | Qt::Key_Tab),
             "a: Origin Next Window moved off F5 onto Ctrl+Tab");
    CHECK155(actPrevWin
                     && actPrevWin->shortcut()
                             == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab),
             "a: Origin Previous Window moved off F6 onto Ctrl+Shift+Tab");
    CHECK155(actCloseAll && actCloseAll->shortcut().isEmpty(),
             "a: Quit Ctrl+Q unbound in Origin mode");
    CHECK155(actColProps && actColProps->shortcut() == QKeySequence(QStringLiteral("Ctrl+Q")),
             "a: Ctrl+Q is Column Properties & F(x)=");
    CHECK155(actLoad && actLoad->shortcut() == QKeySequence(QStringLiteral("Ctrl+K")),
             "a: Ctrl+K is Import Single ASCII");
    CHECK155(actLoad && actLoad->toolTip().contains(QLatin1String("Ctrl+K")),
             "a: actionLoad tooltip reflects Ctrl+K: "
                     << (actLoad ? actLoad->toolTip().toStdString() : ""));
    CHECK155(actCmdPal && actCmdPal->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+K"))
                     && !actCmdPal->toolTip().contains(QLatin1String("(Ctrl+K)")),
             "a: displaced Command Palette has Ctrl+Alt+K and updated tooltip");
    CHECK155(actImportWiz && actImportWiz->shortcut() == QKeySequence(QStringLiteral("Ctrl+3")),
             "a: Ctrl+3 is Import Wizard");
    CHECK155(actReimport && actReimport->shortcut() == QKeySequence(QStringLiteral("Ctrl+4")),
             "a: Ctrl+4 is Re-Import Directly");
    CHECK155(actOptions && actOptions->shortcut() == QKeySequence(QStringLiteral("Ctrl+U")),
             "a: Ctrl+U is Options");
    CHECK155(actCustomizeTb && actCustomizeTb->shortcut() == QKeySequence(QStringLiteral("Ctrl+T")),
             "a: Ctrl+T global shortcut is Customize Toolbars");
    CHECK155(actPasteTransposed && actPasteTransposed->shortcut().isEmpty()
                     && actPasteTransposed->toolTip().contains(QLatin1String("Ctrl+T")),
             "a: Paste Transposed leaves QAction shortcut empty (uses eventFilter) with Ctrl+T tooltip");
    CHECK155(actGoToCell && actGoToCell->shortcut() == QKeySequence(QStringLiteral("Ctrl+G")),
             "a: Ctrl+G on Table is Go to Cell");
    CHECK155(actAddCol && actAddCol->shortcut() == QKeySequence(QStringLiteral("Ctrl+D")),
             "a: Ctrl+D on Table is Add Column");
    CHECK155(actWsProps && actWsProps->shortcut() == QKeySequence(Qt::Key_F4),
             "a: F4 on Table is Worksheet Properties");
    CHECK155(actThemes && actThemes->shortcut() == QKeySequence(Qt::Key_F7),
             "a: F7 is Theme Organizer");
    CHECK155(actFitDlg && actFitDlg->shortcut() == QKeySequence(QStringLiteral("Ctrl+Y")),
             "a: Ctrl+Y is Nonlinear Curve Fit");
    QAction *actRedo = findAct("actionRedo");
    CHECK155(actRedo && actRedo->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+Z")),
             "a: Ctrl+Shift+Z is Redo in GUI 1.0.0");
    CHECK155(actSampleGal && actSampleGal->shortcut() == QKeySequence(Qt::Key_F11),
             "a: F11 is Learning Center");
    CHECK155(actCurvesDlg && actCurvesDlg->shortcut() == QKeySequence(Qt::Key_F12),
             "a: F12 is Layer Contents");
    CHECK155(actColorMgr && actColorMgr->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+O")),
             "a: Ctrl+Shift+O is Color Manager");
    CHECK155(actObjMgr && actObjMgr->shortcut() == QKeySequence(QStringLiteral("Alt+8")),
             "a: Alt+8 is Object Manager");
    bool hasCmdWinAlt3 = false;
    if (QMenu *viewMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_View"))) {
        for (QAction *a : viewMenu->actions()) {
            if (a && a->shortcut() == QKeySequence(QStringLiteral("Alt+3"))
                && a->text().contains(QLatin1String("Command"))) {
                hasCmdWinAlt3 = true;
                break;
            }
        }
    }
    CHECK155(hasCmdWinAlt3, "a: Alt+3 is Command Window");
    CHECK155(actBtnPicker && actBtnPicker->shortcut().isEmpty()
                     && actBtnCursor && actBtnCursor->shortcut().isEmpty()
                     && actBtnSelect && actBtnSelect->shortcut().isEmpty()
                     && actAddText && actAddText->shortcut().isEmpty(),
             "a: single-key graph tools 2/3/4/6 are disabled while Table is active");

    // Check contextual Ctrl+T ShortcutOverride and Ctrl+D Add Column on Table cell view
    if (QTableView *tv = tbl->findChild<QTableView *>()) {
        tv->setFocus();
        pump155(10);
        QKeyEvent ov(QEvent::ShortcutOverride, Qt::Key_T, Qt::ControlModifier);
        QApplication::sendEvent(tv, &ov);
        CHECK155(ov.isAccepted(),
                 "a: Ctrl+T inside Table accepts ShortcutOverride for transpose paste");

        const int colsBefore = tbl->numCols();
        QWidget *target = tv->viewport() ? static_cast<QWidget *>(tv->viewport())
                                         : static_cast<QWidget *>(tv);
        QKeyEvent ovD(QEvent::ShortcutOverride, Qt::Key_D, Qt::ControlModifier);
        QApplication::sendEvent(target, &ovD);
        QKeyEvent kpD(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier);
        QApplication::sendEvent(target, &kpD);
        pump155(10);
        CHECK155(ovD.isAccepted() && kpD.isAccepted() && tbl->numCols() == colsBefore + 1,
                 "a: Ctrl+D inside Table triggers Add Column instead of Table::fillSelectionDown");
        tbl->setNumCols(colsBefore);
        pump155(10);
    }

    // Create Graph2D and verify graph-contextual shortcuts + single-keys 2/3/4/6 + spinbox safety
    QStringList yCols { tbl->colName(1) };
    MultiLayer *ml = w->multilayerPlot(tbl, yCols, Graph::LineSymbols, 0, -1, tbl->colName(0));
    CHECK155(ml != nullptr, "a: create Graph2D");
    if (ml) {
        w->activateSubWindow(ml);
        pump155(50);
        CHECK155(actExportGraph
                         && actExportGraph->shortcut() == QKeySequence(QStringLiteral("Ctrl+G")),
                 "a: Ctrl+G on Graph2D is Export Graph");
        CHECK155(actGoToCell && actGoToCell->shortcut().isEmpty(),
                 "a: Go to Cell Ctrl+G cleared on Graph2D");
        CHECK155(actAddCol && actAddCol->shortcut().isEmpty(),
                 "a: Add Column Ctrl+D cleared on Graph2D");
        CHECK155(actReplot && actReplot->shortcut() == QKeySequence(Qt::Key_F5),
                 "a: F5 on Graph2D is Replot");
        CHECK155(actPageZoomIn
                         && actPageZoomIn->shortcut() == QKeySequence(QStringLiteral("Ctrl+I")),
                 "a: Ctrl+I on Graph2D is Page Zoom In");
        CHECK155(actPageZoomOut
                         && actPageZoomOut->shortcut() == QKeySequence(QStringLiteral("Ctrl+M")),
                 "a: Ctrl+M on Graph2D is Page Zoom Out");
        CHECK155(actCopyFmt && actCopyFmt->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+C"))
                         && actPasteFmt
                         && actPasteFmt->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+V")),
                 "a: Ctrl+Alt+C/V are Copy/Paste Format");
        CHECK155(actCopyOle && actCopyOle->shortcut() == QKeySequence(QStringLiteral("Ctrl+J")),
                 "a: Ctrl+J on Graph2D is Copy Page (OLE)");
        int ctrlJCount = 0;
        const QKeySequence ctrlJSeq(Qt::CTRL | Qt::Key_J);
        for (QAction *a : w->findChildren<QAction *>()) {
            if (a && a->isEnabled() && a->shortcut() == ctrlJSeq)
                ++ctrlJCount;
        }
        CHECK155(ctrlJCount == 1,
                 "a: Ctrl+J on Graph2D is unique (found " << ctrlJCount << " enabled Ctrl+J actions)");
        CHECK155(actCopyPageImg
                         && actCopyPageImg->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+O")),
                 "a: Ctrl+Alt+O on Graph2D is displaced Copy Page Image");
        CHECK155(actBtnPicker && actBtnPicker->shortcut() == QKeySequence(Qt::Key_2)
                         && actBtnCursor && actBtnCursor->shortcut() == QKeySequence(Qt::Key_3)
                         && actBtnSelect && actBtnSelect->shortcut() == QKeySequence(Qt::Key_4)
                         && actAddText && actAddText->shortcut() == QKeySequence(Qt::Key_6),
                 "a: Graph2D single-key 2/3/4/6 shortcuts active");

        if (QToolButton *srBtn =
                    w->findChild<QToolButton *>(QStringLiteral("OriginTbTools_ScreenReaderBtn"))) {
            CHECK155(srBtn->toolTip().contains(QLatin1String("(2)")),
                     "a: ScreenReader toolbar tooltip includes (2): "
                             << srBtn->toolTip().toStdString());
        }
        if (QToolButton *selBtn =
                    w->findChild<QToolButton *>(QStringLiteral("OriginTbTools_DataSelectorBtn"))) {
            CHECK155(selBtn->toolTip().contains(QLatin1String("(4)")),
                     "a: DataSelector toolbar tooltip includes (4): "
                             << selBtn->toolTip().toStdString());
        }

        QLineEdit probeEdit(w.get());
        probeEdit.show();
        probeEdit.setFocus();
        pump155(10);
        QKeyEvent digitOv(QEvent::ShortcutOverride, Qt::Key_2, Qt::NoModifier);
        QApplication::sendEvent(&probeEdit, &digitOv);
        CHECK155(digitOv.isAccepted(),
                 "a: bare digit '2' in QLineEdit accepts ShortcutOverride");
    }

    // Verify JA language switch preserves Origin shortcuts
    w->switchToJapanese();
    pump155(50);
    CHECK155(actCloseWin && actCloseWin->shortcut() == QKeySequence(QStringLiteral("Ctrl+F4")),
             "a: Origin Ctrl+F4 preserved after JA switch");
    CHECK155(actColProps && actColProps->shortcut() == QKeySequence(QStringLiteral("Ctrl+Q")),
             "a: Origin Ctrl+Q preserved after JA switch");
    CHECK155(actFitDlg && actFitDlg->shortcut() == QKeySequence(QStringLiteral("Ctrl+Y")),
             "a: Origin Ctrl+Y preserved after JA switch");
    w->switchToEnglish();
    pump155(50);

    // General active-shortcut duplicate detector across Table, Graph2D, Matrix, Note windows (A-02)
    auto verifyNoDuplicateShortcuts = [&](const char *kindLabel) {
        QHash<QKeySequence, QString> seen;
        const QList<QAction *> allActs = w->findChildren<QAction *>();
        for (QAction *a : allActs) {
            if (!a || !a->isEnabled())
                continue;
            if (QMenu *pm = qobject_cast<QMenu *>(a->parent())) {
                if (qobject_cast<QMdiSubWindow *>(pm->parent()))
                    continue;
            }
            const auto ctx = a->shortcutContext();
            if (ctx != Qt::WindowShortcut && ctx != Qt::ApplicationShortcut)
                continue;
            for (const QKeySequence &seq : a->shortcuts()) {
                if (seq.isEmpty())
                    continue;
                const QString nm = a->objectName().isEmpty() ? a->text() : a->objectName();
                CHECK155(!seen.contains(seq) || seen.value(seq) == nm,
                         "a: duplicate active shortcut " << seq.toString().toStdString()
                                 << " on " << kindLabel << ": '" << seen.value(seq).toStdString()
                                 << "' vs '" << nm.toStdString() << "'");
                seen.insert(seq, nm);
            }
        }
    };
    w->activateSubWindow(tbl);
    pump155(30);
    verifyNoDuplicateShortcuts("Table");
    if (ml) {
        w->activateSubWindow(ml);
        pump155(30);
        verifyNoDuplicateShortcuts("Graph2D");
    }
    if (Note *noteWin = w->newNote(QStringLiteral("Note155"))) {
        w->activateSubWindow(noteWin);
        pump155(30);
        verifyNoDuplicateShortcuts("Note");
        noteWin->close();
        pump155(20);
    }

    // -------------------------------------------------------------------------
    // 155b: A-03 & A-42 Hierarchical Plot Menu + XYZ Gridding Contour/Heatmap
    // -------------------------------------------------------------------------
    w->activateSubWindow(tbl);
    pump155(40);
    QMenu *plotMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Plot"));
    CHECK155(plotMenu != nullptr, "b: OriginMenu_Plot exists");
    for (const char *subName : { "OriginMenu_Plot_Basic2D", "OriginMenu_Plot_BarPieArea",
                                 "OriginMenu_Plot_MultiPanel", "OriginMenu_Plot_Statistical",
                                 "OriginMenu_Plot_Contour", "OriginMenu_Plot_Specialized2D",
                                 "OriginMenu_Plot_3D", "OriginMenu_Plot_TemplateLibrary" }) {
        QMenu *sub = w->findChild<QMenu *>(QString::fromLatin1(subName));
        CHECK155(sub != nullptr && !sub->actions().isEmpty(),
                 "b: Plot category submenu exists and populated: " << subName);
    }

    const int winsBeforeXyz = w->windowsList().size();
    QAction *xyzContour = findAct("OriginActPlotXyzContour");
    QAction *xyzHeatmap = findAct("OriginActPlotXyzHeatmap");
    CHECK155(xyzContour != nullptr && xyzHeatmap != nullptr,
             "b: XYZ Contour & Heatmap actions present");
    if (xyzContour) {
        w->activateSubWindow(tbl);
        pump155();
        xyzContour->trigger();
        pump155(50);
        CHECK155(w->windowsList().size() >= winsBeforeXyz + 2,
                 "b: XYZ Contour grids Matrix + creates Contour graph");
    }
    if (xyzHeatmap) {
        w->activateSubWindow(tbl);
        pump155();
        const int beforeHm = w->windowsList().size();
        xyzHeatmap->trigger();
        pump155(50);
        CHECK155(w->windowsList().size() >= beforeHm + 2,
                 "b: XYZ Heatmap grids Matrix + creates Heatmap graph");
    }

    // -------------------------------------------------------------------------
    // 155c: A-04 Statistics, A-25 Graph New Layer/Extract, A-35 Align, C-25 Order
    // -------------------------------------------------------------------------
    w->activateSubWindow(tbl);
    pump155(40);
    for (const char *subName : { "OriginMenu_Statistics_Descriptive",
                                 "OriginMenu_Statistics_Hypothesis",
                                 "OriginMenu_Statistics_ANOVA",
                                 "OriginMenu_Statistics_Nonparametric",
                                 "OriginMenu_Statistics_Multivariate" }) {
        QMenu *sub = w->findChild<QMenu *>(QString::fromLatin1(subName));
        CHECK155(sub != nullptr && !sub->actions().isEmpty(),
                 "c: Statistics category submenu populated: " << subName);
    }
    if (QMenu *hypSub = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Statistics_Hypothesis"))) {
        const QList<QAction *> hypActs = hypSub->actions();
        QAction *act1T = findAct("actionOneSampleTTest");
        QAction *act2T = findAct("actionTwoSampleTTest");
        QAction *actPT = findAct("actionPairedTTest");
        CHECK155(act1T && act2T && actPT && hypActs.contains(act1T) && hypActs.contains(act2T)
                         && hypActs.contains(actPT),
                 "c: Hypothesis Tests submenu contains 1-Sample, 2-Sample, Paired t-Tests");
    }

    {
        QStringList mbNames;
        for (QAction *a : w->menuBar()->actions()) {
            if (a && a->menu())
                mbNames << a->menu()->objectName();
        }
        const int idxTools = mbNames.indexOf(QStringLiteral("OriginMenu_Tools"));
        const int idxFormat = mbNames.indexOf(QStringLiteral("OriginMenu_Format"));
        const int idxConn = mbNames.indexOf(QStringLiteral("OriginMenu_Connectivity"));
        CHECK155(idxTools >= 0 && idxFormat > idxTools,
                 "c: C-25 Worksheet Format menu placed after Tools");
        CHECK155(idxConn > idxFormat, "c: Connectivity menu present in Worksheet menu bar");
    }

    if (QMenu *newSub = w->findChild<QMenu *>(QStringLiteral("OriginMenu_File_New"))) {
        int workbookLike = 0;
        for (QAction *a : newSub->actions()) {
            if (!a || a->isSeparator())
                continue;
            const QString t = a->text().remove(QLatin1Char('&')).toLower();
            if (t.contains(QLatin1String("workbook")) || t.contains(QLatin1String("worksheet")))
                ++workbookLike;
        }
        CHECK155(workbookLike == 1,
                 "c: A-13 File->New has single Workbook entry, got " << workbookLike);
    }

    if (ml) {
        w->activateSubWindow(ml);
        pump155(40);
        QStringList gMbNames;
        for (QAction *a : w->menuBar()->actions()) {
            if (a && a->menu())
                gMbNames << a->menu()->objectName();
        }
        const int idxIns = gMbNames.indexOf(QStringLiteral("OriginMenu_Insert"));
        const int idxGraph = gMbNames.indexOf(QStringLiteral("OriginMenu_Graph"));
        const int idxFmt = gMbNames.indexOf(QStringLiteral("OriginMenu_Format"));
        CHECK155(idxIns >= 0 && idxGraph > idxIns && idxFmt > idxGraph,
                 "c: A-13 Graph2D menu bar order Insert -> Graph -> Format");
        CHECK155(w->findChild<QMenu *>(QStringLiteral("OriginMenu_Graph_NewLayer")) != nullptr
                         && findAct("OriginActExtractToGraph") != nullptr
                         && findAct("OriginActExtractToLayers") != nullptr,
                 "c: A-25 New Layer (Axes) submenu and Extract actions exist");
        QMenu *alignMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Format_AlignOrder"));
        CHECK155(alignMenu != nullptr && alignMenu->actions().size() >= 13,
                 "c: A-35 Format -> Align & Order submenu populated");
    }

    QToolBar *objEditTb = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_ObjectEdit"));
    CHECK155(objEditTb != nullptr && objEditTb->findChildren<QToolButton *>().size() >= 13,
             "c: A-35 OriginToolbar_ObjectEdit exists with 13 alignment/order buttons");

    // -------------------------------------------------------------------------
    // 155d: A-15 Plot Setup dialog when no columns selected
    // -------------------------------------------------------------------------
    w->activateSubWindow(tbl);
    pump155();
    if (QTableView *tv = tbl->findChild<QTableView *>())
        tv->clearSelection();
    pump155(20);

    {
        InteractiveModalScope155 modalScope(w.get());
        bool sawPlotSetupCancel = false;
        const int winsBeforeCancel = w->windowsList().size();
        QTimer::singleShot(80, [&sawPlotSetupCancel]() {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (tlw && tlw->objectName() == QLatin1String("OriginPlotSetupDialog")) {
                    sawPlotSetupCancel = true;
                    if (QDialog *dlg = qobject_cast<QDialog *>(tlw))
                        dlg->reject();
                    break;
                }
            }
        });
        MultiLayer *resCancel = w->plotColumnsFromTable(tbl, Graph::LineSymbols);
        CHECK155(sawPlotSetupCancel && resCancel == nullptr
                         && w->windowsList().size() == winsBeforeCancel,
                 "d: A-15 Plot Setup opened when unselected and Cancel created no graph");

        bool sawPlotSetupOk = false;
        const int winsBeforeOk = w->windowsList().size();
        QTimer::singleShot(80, [&sawPlotSetupOk]() {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (tlw && tlw->objectName() == QLatin1String("OriginPlotSetupDialog")) {
                    sawPlotSetupOk = true;
                    if (auto *chk = tlw->findChild<QCheckBox *>(
                                QStringLiteral("OriginPlotSetup_AutoPlotAllYCheck"))) {
                        chk->setChecked(true);
                    }
                    if (QDialog *dlg = qobject_cast<QDialog *>(tlw))
                        dlg->accept();
                    break;
                }
            }
        });
        MultiLayer *resOk = w->plotColumnsFromTable(tbl, Graph::LineSymbols);
        CHECK155(sawPlotSetupOk && resOk != nullptr && w->windowsList().size() > winsBeforeOk,
                 "d: A-15 Plot Setup Accept created graph and stored AutoPlotAllYWhenUnselected");
        if (resOk)
            resOk->close();
    }

    // AutoPlotAllYWhenUnselected = true -> creates graph directly without dialog
    w->activateSubWindow(tbl);
    pump155();
    if (QTableView *tv = tbl->findChild<QTableView *>())
        tv->clearSelection();
    {
        const int winsBeforeAuto = w->windowsList().size();
        MultiLayer *resAuto = w->plotColumnsFromTable(tbl, Graph::Line);
        CHECK155(resAuto != nullptr && w->windowsList().size() > winsBeforeAuto,
                 "d: AutoPlotAllYWhenUnselected=true bypasses Plot Setup dialog");
        if (resAuto)
            resAuto->close();
    }

    // -------------------------------------------------------------------------
    // 155e: A-17 Tools toolbar MenuButtonPopup flyouts & Customize Toolbars
    // -------------------------------------------------------------------------
    if (QToolBar *toolsTb = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Tools"))) {
        auto *ptrBtn =
                toolsTb->findChild<QToolButton *>(QStringLiteral("OriginTbTools_PointerBtn"));
        auto *rdrBtn =
                toolsTb->findChild<QToolButton *>(QStringLiteral("OriginTbTools_ScreenReaderBtn"));
        auto *selBtn =
                toolsTb->findChild<QToolButton *>(QStringLiteral("OriginTbTools_DataSelectorBtn"));
        CHECK155(ptrBtn && rdrBtn && selBtn, "e: Tools toolbar Reader/Selector buttons exist");
        if (rdrBtn && selBtn) {
            CHECK155(rdrBtn->popupMode() == QToolButton::MenuButtonPopup
                             && selBtn->popupMode() == QToolButton::MenuButtonPopup,
                     "e: Reader and Selector use MenuButtonPopup");
            const int idxPtr = indexOfWidgetInToolbar(toolsTb, ptrBtn);
            const int idxRdr = indexOfWidgetInToolbar(toolsTb, rdrBtn);
            const int idxSel = indexOfWidgetInToolbar(toolsTb, selBtn);
            CHECK155(idxPtr >= 0 && idxRdr > idxPtr && idxSel == idxRdr + 1,
                     "e: Data Selector placed immediately after Screen Reader flyout");
            QMenu *rdrMenu = rdrBtn->menu();
            QMenu *selMenu = selBtn->menu();
            CHECK155(rdrMenu && rdrMenu->actions().contains(actBtnPicker)
                             && rdrMenu->actions().contains(actBtnCursor),
                     "e: Reader flyout menu contains Screen Reader and Data Reader");
            CHECK155(selMenu && selMenu->actions().contains(actBtnSelect)
                             && selMenu->actions().contains(actMaskRoi)
                             && selMenu->actions().contains(actUnmaskRoi),
                     "e: Selector flyout menu contains Data Selector and Mask/Unmask ROI");
        }
    }

    if (actCustomizeTb && objEditTb) {
        InteractiveModalScope155 modalScope(w.get());
        bool sawCustDlg = false;
        QTimer::singleShot(80, [&sawCustDlg]() {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (tlw && tlw->objectName() == QLatin1String("OriginCustomizeToolbarsDialog")) {
                    sawCustDlg = true;
                    if (auto *lw = tlw->findChild<QListWidget *>(
                                QStringLiteral("OriginCustomizeToolbars_List"))) {
                        for (int i = 0; i < lw->count(); ++i) {
                            QListWidgetItem *it = lw->item(i);
                            if (it
                                && it->data(Qt::UserRole).toString()
                                        == QLatin1String("OriginToolbar_ObjectEdit")) {
                                it->setCheckState(Qt::Unchecked);
                            }
                        }
                    }
                    if (QDialog *dlg = qobject_cast<QDialog *>(tlw))
                        dlg->accept();
                    break;
                }
            }
        });
        actCustomizeTb->trigger();
        pump155(60);
        CHECK155(sawCustDlg && !objEditTb->isVisible(),
                 "e: Customize Toolbars hid Object Edit toolbar on Accept");

        QTimer::singleShot(80, []() {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (tlw && tlw->objectName() == QLatin1String("OriginCustomizeToolbarsDialog")) {
                    if (auto *rst = tlw->findChild<QPushButton *>(
                                QStringLiteral("OriginCustomizeToolbars_ResetBtn"))) {
                        rst->click();
                    }
                    if (QDialog *dlg = qobject_cast<QDialog *>(tlw))
                        dlg->accept();
                    break;
                }
            }
        });
        actCustomizeTb->trigger();
        pump155(60);
        CHECK155(objEditTb->isVisible(),
                 "e: Customize Toolbars Reset restored Object Edit toolbar");
    }

    // -------------------------------------------------------------------------
    // 155f: Recursive gui.ui_lint EN/JA across Origin and ToriGraph modes + Round-trip
    // -------------------------------------------------------------------------
    Matrix *mat = w->newMatrix(QStringLiteral("S155_Mat"), 8, 8);
    CHECK155(mat != nullptr, "f: create sample matrix");
    PythonAutomationServer *srv = w->pythonAutomationServer();
    CHECK155(srv != nullptr, "f: PythonAutomationServer null");

    auto runUiLint = [&srv, &w](const char *tag) {
        if (!srv)
            return;
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = 15501;
        req[QStringLiteral("method")] = QStringLiteral("gui.ui_lint");
        req[QStringLiteral("params")] = QJsonObject {};
        const QJsonObject resp = srv->handleRpcRequest(req);
        const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
        const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
        if (!probs.isEmpty()) {
            for (const QJsonValue &v : probs) {
                std::cerr << "[ui_lint " << tag << "] "
                          << v.toObject().value(QStringLiteral("kind")).toString().toStdString()
                          << ": "
                          << v.toObject().value(QStringLiteral("message")).toString().toStdString()
                          << std::endl;
            }
            for (QToolBar *tb : w->findChildren<QToolBar *>()) {
                if (tb && tb->isVisible()) {
                    std::cerr << "  [tb] " << tb->objectName().toStdString()
                              << " geom=" << tb->geometry().x() << "," << tb->geometry().y() << " "
                              << tb->geometry().width() << "x" << tb->geometry().height()
                              << " hint=" << tb->sizeHint().width() << " winW=" << w->width()
                              << std::endl;
                }
            }
        }
        CHECK155(res.value(QStringLiteral("ok")).toBool(false) && probs.isEmpty(),
                 "f: gui.ui_lint [" << tag << "] found " << probs.size() << " problem(s)");
    };

    for (const char *langTag : { "EN", "JA" }) {
        if (std::string(langTag) == "JA") {
            w->switchToJapanese();
            pump155(50);
            const QString dependsJa = ApplicationWindow::tr("Depend&s on");
            CHECK155(dependsJa.contains(QLatin1String("(&M)"))
                             && !dependsJa.contains(QLatin1String("(&S)"))
                             && !dependsJa.contains(QLatin1String("(&E)")),
                     "f: JA Depend&s on uses (&M) to avoid Re&size (&S) and Duplicat&e (&E) clashes: "
                             << dependsJa.toStdString());
        } else {
            w->switchToEnglish();
            pump155(50);
        }

        w->activateSubWindow(tbl);
        pump155();
        runUiLint((std::string("Origin-") + langTag + "-Table").c_str());

        if (ml) {
            w->activateSubWindow(ml);
            pump155();
            runUiLint((std::string("Origin-") + langTag + "-Graph2D").c_str());
        }
        if (mat) {
            w->activateSubWindow(mat);
            pump155();
            runUiLint((std::string("Origin-") + langTag + "-Matrix").c_str());
        }
    }

    // Verify Origin GUI icons (~1.3x -> 26x26), chrome font sizes (10.5pt/11.5pt),
    // and Japanese GUI default font (Arial).
    for (const char *tbName :
         { "OriginToolbar_Standard", "OriginToolbar_Column", "OriginToolbar_Format",
           "OriginToolbar_ToriGraph", "OriginToolbar_Tools", "OriginToolbar_2DGraphs",
           "OriginToolbar_Graph", "OriginToolbar_ObjectEdit" }) {
        QToolBar *tb = w->findChild<QToolBar *>(QString::fromLatin1(tbName));
        CHECK155(tb && tb->iconSize() == QSize(26, 26),
                 "f: " << tbName << " iconSize must be 26x26 (got "
                       << (tb ? tb->iconSize().width() : -1) << ")");
        if (tb) {
            for (QToolButton *btn : tb->findChildren<QToolButton *>()) {
                if (!btn || btn->objectName() == QLatin1String("qt_toolbar_ext_button"))
                    continue;
                if (!btn->icon().isNull()) {
                    CHECK155(btn->iconSize() == QSize(26, 26),
                             "f: " << btn->objectName().toStdString()
                                   << " button iconSize must be 26x26");
                }
            }
        }
    }
    w->switchToJapanese();
    w->activateSubWindow(tbl);
    pump155(50);
    if (QComboBox *fontCb = w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_FontCombo"))) {
        CHECK155(fontCb->currentText() == QLatin1String("Arial"),
                 "f: Japanese GUI default table font combo must show Arial (got "
                         << fontCb->currentText().toStdString() << ")");
    }
    const QString originQss = OriginStyleTheme::originStyleSheet();
    const QString modernQss = ModernUiTheme::modernStyleSheet();
    CHECK155(modernQss.contains(QLatin1String("font-size: 10.5pt;"))
                     && originQss.contains(QLatin1String("QMenuBar {"))
                     && originQss.contains(QLatin1String("'Arial', 'BIZ UDPGothic', 'Yu Gothic UI'"))
                     && originQss.contains(QLatin1String("font-size: 10.5pt;"))
                     && originQss.contains(QLatin1String("font-size: 11.5pt;"))
                     && !originQss.contains(QLatin1String("font-size: 9pt;")),
             "f: OriginStyleTheme chrome font sizes match ToriGraph 10.5pt/11.5pt baseline and Arial default");

    w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
    w->switchToEnglish();
    pump155(50);
    w->activateSubWindow(tbl);
    pump155(50);
    runUiLint("ToriGraph-EN-Table");
    if (ml) {
        w->activateSubWindow(ml);
        pump155();
        runUiLint("ToriGraph-EN-Graph2D");
    }

    CHECK155(actCloseWin && actCloseWin->shortcut() == QKeySequence(QStringLiteral("Ctrl+W")),
             "a-roundtrip: ToriGraph Ctrl+W restored");
    CHECK155(actCloseAll && actCloseAll->shortcut() == QKeySequence(QStringLiteral("Ctrl+Q")),
             "a-roundtrip: ToriGraph Ctrl+Q restored");
    CHECK155(actCmdPal && actCmdPal->shortcut() == QKeySequence(QStringLiteral("Ctrl+K"))
                     && actCmdPal->toolTip().contains(QLatin1String("Ctrl+K")),
             "a-roundtrip: ToriGraph Command Palette Ctrl+K & tooltip restored");
    CHECK155(actLoad && actLoad->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+I")),
             "a-roundtrip: ToriGraph actionLoad Ctrl+Alt+I restored");
    CHECK155(actBtnCursor && actBtnCursor->shortcut() == QKeySequence(QStringLiteral("CTRL+D")),
             "a-roundtrip: ToriGraph Data Reader Ctrl+D restored");
    CHECK155(actAddText && actAddText->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+T")),
             "a-roundtrip: ToriGraph actionAddText Ctrl+Shift+T restored");
    CHECK155(actFitDlg && actFitDlg->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+Y")),
             "a-roundtrip: ToriGraph Fit Wizard Ctrl+Shift+Y restored");
    CHECK155(actNextWin
                     && actNextWin->shortcut()
                             == QKeySequence(ApplicationWindow::tr("F5", "next window shortcut")),
             "a-roundtrip: ToriGraph Next Window F5 restored");
    CHECK155(actPrevWin
                     && actPrevWin->shortcut()
                             == QKeySequence(ApplicationWindow::tr("F6", "previous window shortcut")),
             "a-roundtrip: ToriGraph Previous Window F6 restored");

    // -------------------------------------------------------------------------
    // 155g: R3C-02 app.trigger_action from a script: the main window has never been shown,
    // so QMdiArea::activeSubWindow() is null. The plot and window commands must still find
    // the current worksheet, and report ok:false when they had nothing to act on.
    // -------------------------------------------------------------------------
    {
        ApplicationWindow *hw = new ApplicationWindow();
        hw->setHeadlessMode(true);
        hw->switchToEnglish();
        hw->confirmCloseTable = false;
        hw->confirmCloseMatrix = false;
        hw->confirmClosePlot2D = false;
        hw->confirmClosePlot3D = false;
        hw->confirmCloseFolder = false;
        hw->confirmCloseNotes = false;
        PythonAutomationServer *hs = hw->pythonAutomationServer();
        CHECK155(hs != nullptr, "g: PythonAutomationServer null");
        int reqId = 15570;
        auto trig = [&](const char *name) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = ++reqId;
            req[QStringLiteral("method")] = QStringLiteral("app.trigger_action");
            req[QStringLiteral("params")] =
                    QJsonObject { { QStringLiteral("name"), QString::fromLatin1(name) } };
            const QJsonObject resp = hs ? hs->handleRpcRequest(req) : QJsonObject();
            pump155(20);
            return resp;
        };
        auto compact = [](const QJsonObject &o) {
            return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)).toStdString();
        };
        auto countGraphs = [hw]() {
            int n = 0;
            for (MyWidget *mw2 : hw->windowsList()) {
                if (qobject_cast<MultiLayer *>(mw2))
                    ++n;
            }
            return n;
        };

        if (hs) {
            // Nothing to plot from: the command must not claim success.
            if (hw->windowsList().isEmpty()) {
                const QJsonObject r0 = trig("actionPlotPie");
                const QJsonObject res0 = r0.value(QStringLiteral("result")).toObject();
                CHECK155(!r0.contains(QStringLiteral("error"))
                                 && !res0.value(QStringLiteral("ok")).toBool(true)
                                 && !res0.value(QStringLiteral("reason")).toString().isEmpty(),
                         "g: actionPlotPie without any window must return ok:false with a reason: "
                                 << compact(r0));
                CHECK155(countGraphs() == 0, "g: actionPlotPie without a window made a graph");
            }

            Table *ht = hw->newTable(QStringLiteral("S155g_Data"), 6, 2);
            CHECK155(ht != nullptr, "g: create table");
            if (ht) {
                ht->setColPlotDesignation(0, SciDAVis::X);
                ht->setColPlotDesignation(1, SciDAVis::Y);
                for (int r = 0; r < 6; ++r) {
                    ht->setCell(r, 0, double(r + 1));
                    ht->setCell(r, 1, double(2 * r + 3));
                }
                hw->activateSubWindow(ht);
                pump155(20);
                CHECK155(!hw->isVisible() && hw->d_workspace.activeSubWindow() == nullptr
                                 && hw->activeWindow() == ht,
                         "g: precondition: hidden main window, no active MDI sub-window, the "
                         "table is current (visible="
                                 << hw->isVisible() << ", activeSubWindow="
                                 << (hw->d_workspace.activeSubWindow() ? "set" : "null") << ")");

                const int before = countGraphs();
                const QJsonObject r1 = trig("actionPlotPie");
                const QJsonObject res1 = r1.value(QStringLiteral("result")).toObject();
                CHECK155(res1.value(QStringLiteral("ok")).toBool(false) && countGraphs() == before + 1,
                         "g: actionPlotPie on the current table must make a pie graph (graphs "
                                 << before << " -> " << countGraphs() << "): " << compact(r1));

                hw->activateSubWindow(ht);
                pump155(20);
                CHECK155(hw->activeWindow() == ht,
                         "g: activateSubWindow(table) with a hidden main window must make the table "
                         "the active window again (got "
                                 << (hw->activeWindow() ? hw->activeWindow()->name().toStdString()
                                                        : std::string("null"))
                                 << ")");
                // ... so a second plot is made from the table, not from the pie graph.
                const int before2 = countGraphs();
                const QJsonObject r1b = trig("actionPlotPie");
                CHECK155(r1b.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(false)
                                 && countGraphs() == before2 + 1,
                         "g: second actionPlotPie after activating the table again (graphs "
                                 << before2 << " -> " << countGraphs() << "): " << compact(r1b));
                hw->activateSubWindow(ht);
                pump155(20);
                // The workspace may restore the window right away (tabbed view), so record
                // that the table was minimized at all.
                bool sawMinimized = false;
                const QMetaObject::Connection minConn = QObject::connect(
                        ht, &MyWidget::statusChanged, ht, [&sawMinimized](MyWidget *sw) {
                            if (sw && sw->status() == MyWidget::Minimized)
                                sawMinimized = true;
                        });
                const QJsonObject r2 = trig("actionMinimizeWindow");
                QObject::disconnect(minConn);
                CHECK155(r2.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(false)
                                 && sawMinimized,
                         "g: actionMinimizeWindow must minimize the current table: "
                                 << compact(r2));

                hw->activateSubWindow(ht);
                pump155(20);
                const QJsonObject r3 = trig("hideActiveWindow");
                CHECK155(r3.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(false)
                                 && ht->isHidden(),
                         "g: hideActiveWindow must hide the current table (status "
                                 << int(ht->status()) << "): " << compact(r3));
            }
        }
        hw->savedProject();
        hw->setOleEmbeddedMode(true);
        delete hw;
        pump155(30);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    // Restore QSettings state
    if (hadAutoPlotKey)
        settings.setValue(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"), prevAutoPlotVal);
    else
        settings.remove(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));

    if (g155Failures == 0)
        std::cout << "[PASS] Suite 155: Wave 4 OriginPro keys, menus, flyouts & Plot Setup"
                  << std::endl;
    else
        std::cerr << "[FAIL] Suite 155: " << g155Failures << " failure(s)" << std::endl;
    return g155Failures == 0 ? 0 : 1;
}

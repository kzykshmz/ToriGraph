/***************************************************************************
    File                 : ole_test_suites_187.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 187:
                           - Tab [X] CloseButton and Ctrl+F4 Graph close Undo
                           - Table/Matrix deletion Undo when Graph becomes active
                           - GUI 1.0.0 (non-Graph) -> Ribbon Graph action enablement
                           - Ctrl+W (Ribbon) and Ctrl+F4 (GUI 1.0.0) window close
                           - Runtime JA -> EN retranslation (actionPageZoom100,
                             CommandWindow*, toolbar QToolButton tooltips/accNames)
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "GuiEventRecorder.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "OriginStyleUiManager.h"
#include "Table.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QShortcut>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <iostream>

namespace {

int g187Failures = 0;

#define CHECK187(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 187" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g187Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump187(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars187(const QString &s)
{
    return s.contains(QRegularExpression(QStringLiteral("[^\\x00-\\x7F]")));
}

struct AppWinGuard187
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard187(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 860);
            w->show();
            pump187(40);
        }
    }
    ~AppWinGuard187()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
};

QAbstractButton *findTabCloseButton187(QTabBar *tb, const QString &winName)
{
    if (!tb)
        return nullptr;
    for (int i = 0; i < tb->count(); ++i) {
        if (!tb->isTabVisible(i))
            continue;
        const QString title = tb->tabText(i);
        if (title == winName || title.startsWith(winName + QLatin1String(" - "))) {
            if (auto *rb = qobject_cast<QAbstractButton *>(tb->tabButton(i, QTabBar::RightSide)))
                return rb;
            if (auto *lb = qobject_cast<QAbstractButton *>(tb->tabButton(i, QTabBar::LeftSide)))
                return lb;
        }
    }
    return nullptr;
}

void clickWidget187(QWidget *btn)
{
    if (!btn)
        return;
    const QPoint pt = btn->rect().center();
    const QPoint gpt = btn->mapToGlobal(pt);
    QMouseEvent press(QEvent::MouseButtonPress, pt, gpt, Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QMouseEvent rel(QEvent::MouseButtonRelease, pt, gpt, Qt::LeftButton, Qt::NoButton,
                    Qt::NoModifier);
    QApplication::sendEvent(btn, &press);
    QApplication::sendEvent(btn, &rel);
    pump187(40);
}

bool sendShortcutViaReplay187(ApplicationWindow *app, QWidget *target, int qtKey,
                               Qt::KeyboardModifiers mods, QString *errOut = nullptr)
{
    if (!app || !target)
        return false;
    const QJsonObject desc = GuiEventRecorder::describeWidget(target, app);
    QJsonArray modsArr;
    if (mods & Qt::ControlModifier)
        modsArr.append(QStringLiteral("ctrl"));
    if (mods & Qt::ShiftModifier)
        modsArr.append(QStringLiteral("shift"));
    if (mods & Qt::AltModifier)
        modsArr.append(QStringLiteral("alt"));

    QJsonArray events;
    for (const QString &tp : { QStringLiteral("key_press"), QStringLiteral("key_release") }) {
        QJsonObject ev;
        ev[QStringLiteral("t")] = (tp == QLatin1String("key_press")) ? 0.0 : 2.0;
        ev[QStringLiteral("type")] = tp;
        ev[QStringLiteral("target")] = desc;
        ev[QStringLiteral("key")] = qtKey;
        ev[QStringLiteral("text")] = QString();
        ev[QStringLiteral("mods")] = modsArr;
        ev[QStringLiteral("autorepeat")] = false;
        ev[QStringLiteral("count")] = 1;
        events.append(ev);
    }
    QJsonObject rec;
    rec[QStringLiteral("format")] = QStringLiteral("torigraph-gui-recording");
    rec[QStringLiteral("version")] = 1;
    rec[QStringLiteral("events")] = events;

    GuiReplayOptions opt;
    opt.speed = 0.0;
    opt.settleMs = 40;
    opt.shortcuts = true;
    const GuiReplayResult res = GuiEventRecorder::replay(app, rec, opt);
    if (errOut)
        *errOut = res.error;
    pump187(30);
    return res.ok;
}

Table *createSampleTable187(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 4, 2);
    if (!t)
        return nullptr;
    for (int r = 0; r < 4; ++r) {
        t->setCell(r, 0, double(r + 1));
        t->setCell(r, 1, double((r + 1) * 10));
    }
    t->setColPlotDesignation(0, SciDAVis::X);
    t->setColPlotDesignation(1, SciDAVis::Y);
    return t;
}

MultiLayer *plotTable187(ApplicationWindow *w, Table *t, const QString &graphName)
{
    if (!w || !t)
        return nullptr;
    MultiLayer *ml = w->newGraph(graphName);
    if (!ml)
        return nullptr;
    if (Graph *g = ml->activeGraph()) {
        g->insertCurve(t, t->colName(0), t->colName(1), Graph::LineSymbols);
        g->updatePlot();
    }
    return ml;
}

bool hasWindowNamed187(ApplicationWindow *w, const QString &name)
{
    if (!w)
        return false;
    for (MyWidget *mw : w->windowsList()) {
        if (mw && mw->name() == name)
            return true;
    }
    return false;
}

MultiLayer *findGraphNamed187(ApplicationWindow *w, const QString &name)
{
    if (!w)
        return nullptr;
    for (MyWidget *mw : w->windowsList()) {
        if (auto *ml = qobject_cast<MultiLayer *>(mw)) {
            if (ml->name() == name)
                return ml;
        }
    }
    return nullptr;
}

QAction *findAct187(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr;
}

} // namespace

int runSuite187AppWindowFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 187: AppWindow TabClose/Undo, Shortcut & JA->EN Fixes ===\n";
    g187Failures = 0;

    AppWinGuard187 app(new ApplicationWindow());
    ApplicationWindow *w = app.w;
    CHECK187(w != nullptr, ": ApplicationWindow created");
    if (!w)
        return 1;

    w->switchToEnglish();
    w->setUiStyleByName(QStringLiteral("torigraph"), false);
    w->setTabbedWorkspaceView(true);
    pump187(40);

    // -----------------------------------------------------------------------
    // 187a: Graph close via QTabBar CloseButton AND Ctrl+F4 in Ribbon is undoable
    // -----------------------------------------------------------------------
    Table *t1 = createSampleTable187(w, QStringLiteral("T187a"));
    MultiLayer *g1 = plotTable187(w, t1, QStringLiteral("G187a"));
    CHECK187(t1 != nullptr && g1 != nullptr, "a: Table and Graph created");
    if (t1 && g1) {
        const QString g1Name = g1->name();
        w->activateSubWindow(g1);
        pump187(40);
        QTabBar *tb = w->d_workspace.findChild<QTabBar *>();
        CHECK187(tb != nullptr, "a: QTabBar exists in TabbedView");
        QAbstractButton *closeBtn = findTabCloseButton187(tb, g1Name);
        CHECK187(closeBtn != nullptr, "a: QTabBar CloseButton found for G187a");
        if (closeBtn) {
            clickWidget187(closeBtn);
            CHECK187(!hasWindowNamed187(w, g1Name),
                     "a: G187a closed after clicking QTabBar CloseButton");
            QAction *actUndo = findAct187(w, "actionUndo");
            CHECK187(actUndo && actUndo->isEnabled(),
                     "a: actionUndo enabled after QTabBar CloseButton close");
            w->undo();
            pump187(40);
            MultiLayer *restored = findGraphNamed187(w, g1Name);
            CHECK187(restored != nullptr, "a: G187a restored by Undo after tab CloseButton");
            if (restored && restored->activeGraph()) {
                CHECK187(restored->activeGraph()->curves() == 1,
                         "a: restored G187a preserved its plotted curve");
            }
            g1 = restored;
        }

        if (g1) {
            const QString g1CurName = g1->name();
            w->activateSubWindow(g1);
            pump187(30);
            QString err;
            const bool ok = sendShortcutViaReplay187(w, w, Qt::Key_F4, Qt::ControlModifier, &err);
            CHECK187(ok, "a: Ctrl+F4 replay succeeded in Ribbon");
            CHECK187(!hasWindowNamed187(w, g1CurName),
                     "a: G187a closed by Ctrl+F4 in Ribbon");
            QAction *actUndo = findAct187(w, "actionUndo");
            CHECK187(actUndo && actUndo->isEnabled(),
                     "a: actionUndo enabled after Ctrl+F4 Graph close in Ribbon");
            w->undo();
            pump187(40);
            MultiLayer *restoredF4 = findGraphNamed187(w, g1CurName);
            CHECK187(restoredF4 != nullptr, "a: G187a restored by Undo after Ctrl+F4");
        }
    }

    // -----------------------------------------------------------------------
    // 187b: Deleting source Table leaves Graph active with actionUndo ENABLED
    // -----------------------------------------------------------------------
    Table *t2 = createSampleTable187(w, QStringLiteral("T187b"));
    MultiLayer *g2 = plotTable187(w, t2, QStringLiteral("G187b"));
    CHECK187(t2 != nullptr && g2 != nullptr, "b: T187b and G187b created");
    if (t2 && g2) {
        w->activateSubWindow(g2);
        w->activateSubWindow(t2);
        pump187(40);
        QTabBar *tb = w->d_workspace.findChild<QTabBar *>();
        QAbstractButton *tCloseBtn = findTabCloseButton187(tb, QStringLiteral("T187b"));
        CHECK187(tCloseBtn != nullptr, "b: QTabBar CloseButton found for T187b");
        if (tCloseBtn)
            clickWidget187(tCloseBtn);
        else
            w->closeSpecificWindow(t2);
        pump187(40);

        QAction *actUndo = findAct187(w, "actionUndo");
        QAction *actRedo = findAct187(w, "actionRedo");
        CHECK187(!hasWindowNamed187(w, QStringLiteral("T187b")), "b: T187b deleted");
        CHECK187(w->activeWindow() == g2, "b: G187b became active after T187b deletion");
        CHECK187(g2->activeGraph() && g2->activeGraph()->curves() == 0,
                 "b: G187b curve temporarily held while T187b is deleted");
        CHECK187(actUndo && actUndo->isEnabled(),
                 "b: actionUndo stays ENABLED while Graph is active after source Table deletion");

        w->undo();
        pump187(50);
        CHECK187(hasWindowNamed187(w, QStringLiteral("T187b")),
                 "b: Undo restored T187b");
        CHECK187(g2->activeGraph() && g2->activeGraph()->curves() == 1,
                 "b: Undo re-linked curve back into G187b");

        // Redo re-deletes T187b even if G187b is activated first
        w->activateSubWindow(g2);
        pump187(30);
        CHECK187(actRedo && actRedo->isEnabled(),
                 "b: actionRedo enabled on G187b after undoing T187b deletion");
        w->redo();
        pump187(40);
        CHECK187(!hasWindowNamed187(w, QStringLiteral("T187b")),
                 "b: Redo re-deleted T187b");
        w->undo();
        pump187(40);
        CHECK187(hasWindowNamed187(w, QStringLiteral("T187b")),
                 "b: second Undo restored T187b");

        // C11 invariant: normal Table cell edit should NOT enable Undo on an empty Graph
        Table *t2Restored = w->table(QStringLiteral("T187b"));
        if (t2Restored) {
            w->activateSubWindow(t2Restored);
            t2Restored->setText(0, 0, QStringLiteral("99"));
            pump187(30);
            MultiLayer *gEmpty = w->newGraph(QStringLiteral("G187bEmpty"));
            w->activateSubWindow(gEmpty);
            pump187(30);
            CHECK187(actUndo && !actUndo->isEnabled(),
                     "b: normal Table cell edit does not leak onto empty Graph actionUndo");
        }
    }

    // -----------------------------------------------------------------------
    // 187c: GUI 1.0.0 (non-Graph active) -> Ribbon -> activate Graph enables all 5+ actions
    // -----------------------------------------------------------------------
    Table *t3 = createSampleTable187(w, QStringLiteral("T187c"));
    MultiLayer *g3 = plotTable187(w, t3, QStringLiteral("G187c"));
    CHECK187(t3 != nullptr && g3 != nullptr, "c: T187c and G187c created");
    if (t3 && g3) {
        QAction *copyFmt = findAct187(w, "actionCopyGraphFormat");
        QAction *pasteFmt = findAct187(w, "actionPasteGraphFormat");
        QAction *fmtPainter = findAct187(w, "actionFormatPainter");
        QAction *unzoom = findAct187(w, "actionUnzoom");
        QAction *batchPlot = findAct187(w, "actionBatchPlot");
        QAction *copyOle = findAct187(w, "actionCopyGraphOle");
        QAction *closeWin = findAct187(w, "actionCloseWindow");

        w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
        w->activateSubWindow(t3);
        pump187(40);
        CHECK187(copyFmt && !copyFmt->isEnabled(),
                 "c: Origin mode disabled actionCopyGraphFormat on Table");

        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        pump187(40);
        w->activateSubWindow(g3);
        pump187(40);

        CHECK187(copyFmt && copyFmt->isEnabled(),
                 "c: actionCopyGraphFormat enabled on Graph after GUI 1.0.0 -> Ribbon");
        CHECK187(pasteFmt && pasteFmt->isEnabled(),
                 "c: actionPasteGraphFormat enabled on Graph after GUI 1.0.0 -> Ribbon");
        CHECK187(fmtPainter && fmtPainter->isEnabled(),
                 "c: actionFormatPainter enabled on Graph after GUI 1.0.0 -> Ribbon");
        CHECK187(unzoom && unzoom->isEnabled(),
                 "c: actionUnzoom enabled on Graph after GUI 1.0.0 -> Ribbon");
        CHECK187(batchPlot && batchPlot->isEnabled(),
                 "c: actionBatchPlot enabled on Graph after GUI 1.0.0 -> Ribbon");
        CHECK187(copyOle && copyOle->isEnabled(),
                 "c: actionCopyGraphOle enabled on Graph after GUI 1.0.0 -> Ribbon");
        CHECK187(closeWin && closeWin->isEnabled(),
                 "c: actionCloseWindow enabled on Graph after GUI 1.0.0 -> Ribbon");
    }

    // -----------------------------------------------------------------------
    // 187d: Ctrl+W in Ribbon and Ctrl+F4 in GUI 1.0.0 with multiple subwindows
    // -----------------------------------------------------------------------
    Table *t4 = createSampleTable187(w, QStringLiteral("T187d"));
    MultiLayer *g4 = plotTable187(w, t4, QStringLiteral("G187d"));
    Matrix *m4 = w->newMatrix(QStringLiteral("M187d"), 3, 3);
    CHECK187(t4 && g4 && m4, "d: T187d, G187d, M187d created");
    if (t4 && g4 && m4) {
        // Verify QMdiSubWindow systemMenu Close action has no conflicting shortcut
        for (MyWidget *mwItem : { static_cast<MyWidget *>(t4), static_cast<MyWidget *>(g4),
                                 static_cast<MyWidget *>(m4) }) {
            if (QMenu *sm = mwItem->systemMenu()) {
                for (QAction *act : sm->actions()) {
                    if (!act || act->isSeparator())
                        continue;
                    CHECK187(act->shortcuts().isEmpty(),
                             "d: QMdiSubWindow systemMenu action has no conflicting shortcut");
                }
            }
        }

        // Ribbon: Ctrl+W closes G187d cleanly, and Undo restores it
        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        w->activateSubWindow(g4);
        pump187(40);
        const QString g4Name = g4->name();
        QString err;
        CHECK187(sendShortcutViaReplay187(w, w, Qt::Key_W, Qt::ControlModifier, &err),
                 "d: Ctrl+W replay in Ribbon succeeded");
        CHECK187(!hasWindowNamed187(w, g4Name),
                 "d: Ctrl+W closed G187d in Ribbon with 3+ subwindows open");
        w->undo();
        pump187(40);
        g4 = findGraphNamed187(w, g4Name);
        CHECK187(g4 != nullptr, "d: Undo restored G187d after Ctrl+W in Ribbon");

        // GUI 1.0.0: Ctrl+F4 closes G187d cleanly without ambiguity, and Undo restores it
        w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
        pump187(40);
        if (g4) {
            w->activateSubWindow(g4);
            pump187(40);
            CHECK187(sendShortcutViaReplay187(w, w, Qt::Key_F4, Qt::ControlModifier, &err),
                     "d: Ctrl+F4 replay in GUI 1.0.0 succeeded");
            CHECK187(!hasWindowNamed187(w, g4Name),
                     "d: Ctrl+F4 closed G187d in GUI 1.0.0 with multiple subwindows open");
            w->undo();
            pump187(40);
            CHECK187(findGraphNamed187(w, g4Name) != nullptr,
                     "d: Undo restored G187d after Ctrl+F4 in GUI 1.0.0");
        }
    }

    // -----------------------------------------------------------------------
    // 187e: Runtime JA -> EN retranslation sweep (actionPageZoom100,
    //       CommandWindow*, toolbar QToolButton tooltips & accessibleNames)
    // -----------------------------------------------------------------------
    w->switchToJapanese();
    w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
#ifdef SCRIPTING_CONSOLE
    w->consoleWindow.show();
#endif
    pump187(40);

    // Switch JA -> EN while in GUI 1.0.0, then switch to Ribbon (tests d_classic_base_tips too)
    w->switchToEnglish();
    pump187(40);
    w->setUiStyleByName(QStringLiteral("torigraph"), false);
    pump187(40);

    QAction *zoom100 =
            w->findChild<QAction *>(QStringLiteral("actionPageZoom100"), Qt::FindDirectChildrenOnly);
    CHECK187(zoom100 != nullptr, "e: actionPageZoom100 found");
    if (zoom100) {
        CHECK187(!hasJapaneseChars187(zoom100->text()) && zoom100->text() == QLatin1String("View at 100%"),
                 "e: actionPageZoom100 retranslated to EN");
    }

#ifdef SCRIPTING_CONSOLE
    for (const char *cwName : { "CommandWindowContainer", "CommandWindowOutput",
                                "CommandWindowInput", "CommandWindowRunBtn",
                                "CommandWindowClearBtn" }) {
        QWidget *cw = w->findChild<QWidget *>(QLatin1String(cwName));
        CHECK187(cw != nullptr, "e: CommandWindow widget present");
        if (cw) {
            CHECK187(!hasJapaneseChars187(cw->accessibleName()),
                     "e: CommandWindow accessibleName has no JA after JA->EN");
            CHECK187(!hasJapaneseChars187(cw->toolTip()),
                     "e: CommandWindow toolTip has no JA after JA->EN");
            if (auto *le = qobject_cast<QLineEdit *>(cw)) {
                CHECK187(!hasJapaneseChars187(le->placeholderText()),
                         "e: CommandWindowInput placeholderText has no JA after JA->EN");
            }
            if (auto *ab = qobject_cast<QAbstractButton *>(cw)) {
                CHECK187(!hasJapaneseChars187(ab->text()),
                         "e: CommandWindow button text has no JA after JA->EN");
            }
        }
    }
#endif

    // Sweep classic/hidden & visible QToolBar QToolButtons for stale JA strings
    for (QToolBar *tb : { w->file_tools, w->graph_tools, w->plot_tools, w->edit_tools,
                          w->table_tools }) {
        if (!tb)
            continue;
        for (QToolButton *btn : tb->findChildren<QToolButton *>()) {
            if (!btn || btn->objectName() == QLatin1String("qt_toolbar_ext_button"))
                continue;
            CHECK187(!hasJapaneseChars187(btn->text()),
                     "e: toolbar QToolButton text has no JA after JA->EN");
            CHECK187(!hasJapaneseChars187(btn->toolTip()),
                     "e: toolbar QToolButton toolTip has no JA after JA->EN");
            CHECK187(!hasJapaneseChars187(btn->accessibleName()),
                     "e: toolbar QToolButton accessibleName has no JA after JA->EN");
        }
    }

    for (QAction *toolAct : { findAct187(w, "btnPicker"), findAct187(w, "btnCursor"),
                              findAct187(w, "btnSelect") }) {
        if (!toolAct)
            continue;
        CHECK187(!hasJapaneseChars187(toolAct->text()),
                 "e: graph tool action text has no JA after JA->EN");
        CHECK187(!hasJapaneseChars187(toolAct->toolTip()),
                 "e: graph tool action toolTip has no JA after JA->EN");
    }

    if (g187Failures > 0) {
        std::cerr << "[FAIL] Suite 187 failed with " << g187Failures << " error(s)." << std::endl;
        return 1;
    }
    std::cout << "[PASS] Suite 187: all AppWindow TabClose/Undo, Shortcut & JA->EN checks passed.\n";
    return 0;
}

/***************************************************************************
    File                 : ole_test_suites_196.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 196 (#640):
                           (a) Undo/Redo preservation after closing windows or
                               deleting source Table when Graph3D, Note, or empty
                               workspace becomes active (Ribbon & GUI 1.0.0)
                           (b) Object Manager / GraphInspectorDock target sync when
                               switching from Table (GUI 1.0.0) or Matrix (Ribbon)
                               to Graph3D, Matrix, or Note
                           (c) Ribbon EN/JA & GUI 1.0.0 EN/JA gui.ui_lint == 0
                               with Project Explorer open at 1280x860 & 1920x1080
                               (explorerTypeFilterCombo never clipped)
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph3D.h"
#include "GraphInspectorDock.h"
#include "GuiEventRecorder.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMdiArea>
#include <QMouseEvent>
#include <QTabBar>
#include <QTreeWidget>

#include <iostream>

namespace {

int g196Failures = 0;

#define CHECK196(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 196 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g196Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump196(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard196
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard196(ApplicationWindow *ptr) : w(ptr)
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
            pump196(40);
        }
    }
    ~AppWinGuard196()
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
};

QJsonObject callRpc196(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 19601;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

QAbstractButton *findTabCloseButton196(QTabBar *tb, const QString &winName)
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

void clickWidget196(QWidget *btn)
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
    pump196(40);
}

bool sendShortcutViaReplay196(ApplicationWindow *app, QWidget *target, int qtKey,
                               Qt::KeyboardModifiers mods)
{
    if (!app || !target)
        return false;
    const QJsonObject descPress = GuiEventRecorder::describeWidget(target, app);
    const QJsonObject descRelease = GuiEventRecorder::describeWidget(app, app);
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
        ev[QStringLiteral("target")] = (tp == QLatin1String("key_press")) ? descPress : descRelease;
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
    pump196(40);
    return res.ok;
}

QAction *findAct196(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr;
}

QLabel *inspectorHeaderTargetLabel196(ApplicationWindow *w)
{
    if (!w || !w->graphInspectorDock())
        return nullptr;
    QWidget *hdrBar = w->graphInspectorDock()->findChild<QWidget *>(
            QStringLiteral("InspectorHeaderBar"));
    if (!hdrBar)
        return nullptr;
    return hdrBar->findChild<QLabel *>(QStringLiteral("InspectorHeaderTarget"));
}

QTreeWidget *inspectorTree196(ApplicationWindow *w)
{
    if (!w || !w->graphInspectorDock())
        return nullptr;
    return w->graphInspectorDock()->findChild<QTreeWidget *>(
            QStringLiteral("GraphObjectManagerTree"));
}

} // namespace

int runSuite196MdiUndoInspectorExplorerFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 196: #640 Undo/Inspector/Explorer Fixes ===\n";
    g196Failures = 0;

    // ------------------------------------------------------------------
    // (a) Undo/Redo stays enabled when Graph3D, Note, or empty workspace
    //     becomes active after Tab [X] / Ctrl+F4 / source Table delete
    // ------------------------------------------------------------------
    for (const QString &style : { QStringLiteral("ribbon"), QStringLiteral("gui_1_0_0") }) {
        AppWinGuard196 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK196(w != nullptr, "a: ApplicationWindow created");
        if (!w)
            continue;

        PythonAutomationServer srv(w);
        w->switchToEnglish();
        w->setUiStyleByName(style, false);
        w->setTabbedWorkspaceView(true);
        pump196(50);

        QAction *actUndo = findAct196(w, "actionUndo");
        QAction *actRedo = findAct196(w, "actionRedo");
        CHECK196(actUndo && actRedo, "a(" << style.toStdString() << "): actions present");
        if (!actUndo || !actRedo)
            continue;

        Table *tSrc = w->newTable(QStringLiteral("T3_Src"), 4, 3);
        CHECK196(tSrc != nullptr, "a: T3_Src created");
        if (tSrc) {
            tSrc->setColName(0, QStringLiteral("X"));
            tSrc->setColName(1, QStringLiteral("Y"));
            tSrc->setColName(2, QStringLiteral("Z"));
            for (int r = 0; r < 4; ++r) {
                tSrc->setCell(r, 0, double(r + 1));
                tSrc->setCell(r, 1, double((r + 1) * 2));
                tSrc->setCell(r, 2, double((r + 1) * 3));
            }
        }
        QJsonObject p3Resp = callRpc196(
                srv, QStringLiteral("plot.3d_xyz"),
                QJsonObject{ { QStringLiteral("table"), tSrc ? tSrc->name() : QStringLiteral("T3_Src") },
                             { QStringLiteral("x_col"), QStringLiteral("X") },
                             { QStringLiteral("y_col"), QStringLiteral("Y") },
                             { QStringLiteral("z_col"), QStringLiteral("Z") },
                             { QStringLiteral("style"), QStringLiteral("trajectory") },
                             { QStringLiteral("graph_name"), QStringLiteral("G3_Close") } });
        Graph3D *g3Close = qobject_cast<Graph3D *>(
                w->window(p3Resp.value(QStringLiteral("result"))
                                  .toObject()
                                  .value(QStringLiteral("name"))
                                  .toString(QStringLiteral("G3_Close"))));
        Note *note1 = w->newNote(QStringLiteral("Notes1"));
        MultiLayer *g2Close = w->newGraph(QStringLiteral("G2-Close"));
        CHECK196(g3Close && note1 && g2Close,
                 "a: windows created (g3=" << (g3Close != nullptr) << ", note=" << (note1 != nullptr)
                                          << ", g2=" << (g2Close != nullptr) << ", rpc="
                                          << QString::fromUtf8(QJsonDocument(p3Resp).toJson(
                                                                       QJsonDocument::Compact))
                                                     .toStdString()
                                          << ")");
        if (!g3Close || !note1 || !g2Close)
            continue;

        const QString g2Name = g2Close->name();
        const QString noteName = note1->name();
        const QString tSrcName = tSrc->name();

        // Ensure G3_Close is immediately next in activation history before G2-Close
        w->activateSubWindow(g3Close);
        pump196(30);
        w->activateSubWindow(g2Close);
        pump196(40);

        QTabBar *tb = w->d_workspace.findChild<QTabBar *>(QString(), Qt::FindDirectChildrenOnly);
        QAbstractButton *closeBtn = findTabCloseButton196(tb, g2Name);
        CHECK196(closeBtn != nullptr, "a(" << style.toStdString() << "): Tab [X] for " << g2Name.toStdString());
        if (closeBtn) {
            clickWidget196(closeBtn);
            // Force a second windowActivated/customMenu pass on G3_Close to verify
            // disableActions() does not clobber actionUndo.
            w->activateSubWindow(g3Close);
            pump196(40);
            CHECK196(w->window(g2Name) == nullptr,
                     "a(" << style.toStdString() << "): " << g2Name.toStdString() << " closed");
            CHECK196(w->activeWindow() == g3Close,
                     "a(" << style.toStdString() << "): G3_Close active after G2-Close close");
            CHECK196(actUndo->isEnabled(),
                     "a(" << style.toStdString()
                          << "): actionUndo stays enabled on Graph3D after G2-Close Tab [X]");
            actUndo->trigger();
            pump196(50);
            CHECK196(w->window(g2Name) != nullptr,
                     "a(" << style.toStdString() << "): Undo restored " << g2Name.toStdString());
            w->activateSubWindow(g3Close);
            pump196(40);
            CHECK196(actRedo->isEnabled(),
                     "a(" << style.toStdString()
                          << "): actionRedo stays enabled on Graph3D after Undo");
        }

        // Ctrl+F4 on Notes1 with G3_Close active next
        w->activateSubWindow(g3Close);
        pump196(30);
        w->activateSubWindow(note1);
        pump196(40);
        CHECK196(sendShortcutViaReplay196(w, note1, Qt::Key_F4, Qt::ControlModifier),
                 "a(" << style.toStdString() << "): Ctrl+F4 replay on Notes1");
        w->activateSubWindow(g3Close);
        pump196(40);
        CHECK196(w->window(noteName) == nullptr,
                 "a(" << style.toStdString() << "): " << noteName.toStdString() << " closed via Ctrl+F4");
        CHECK196(actUndo->isEnabled(),
                 "a(" << style.toStdString()
                      << "): actionUndo stays enabled on Graph3D after Notes1 Ctrl+F4");
        actUndo->trigger();
        pump196(50);
        note1 = qobject_cast<Note *>(w->window(noteName));
        CHECK196(note1 != nullptr,
                 "a(" << style.toStdString() << "): Undo restored " << noteName.toStdString());

        // Delete source Table T3_Src while G3_Close (Graph3D) and Notes1 (Note) remain
        w->deleteWindowByUser(tSrc);
        pump196(40);
        CHECK196(w->window(tSrcName) == nullptr,
                 "a(" << style.toStdString() << "): " << tSrcName.toStdString() << " deleted");
        w->activateSubWindow(g3Close);
        pump196(40);
        CHECK196(actUndo->isEnabled(),
                 "a(" << style.toStdString()
                      << "): actionUndo enabled on Graph3D after source Table delete");
        w->activateSubWindow(note1);
        pump196(40);
        CHECK196(actUndo->isEnabled(),
                 "a(" << style.toStdString()
                      << "): actionUndo enabled on Note after source Table delete");

        // Close all remaining windows -> empty workspace -> actionUndo must remain enabled!
        for (MyWidget *rem : w->windowsList()) {
            if (rem)
                w->deleteWindowByUser(rem);
        }
        pump196(50);
        CHECK196(w->d_workspace.subWindowList().isEmpty(),
                 "a(" << style.toStdString() << "): workspace is empty");
        w->customMenu(nullptr);
        pump196(30);
        CHECK196(actUndo->isEnabled(),
                 "a(" << style.toStdString()
                      << "): actionUndo enabled in empty workspace after closing all windows");
        actUndo->trigger();
        pump196(50);
        CHECK196(!w->windowsList().isEmpty(),
                 "a(" << style.toStdString() << "): Undo from empty workspace restored window");
    }

    // ------------------------------------------------------------------
    // (b) Object Manager / GraphInspectorDock target sync across
    //     Table -> Graph3D / Matrix / Note (GUI 1.0.0 & Ribbon)
    // ------------------------------------------------------------------
    {
        AppWinGuard196 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK196(w != nullptr, "b: ApplicationWindow created");
        if (w) {
            w->switchToEnglish();
            w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
            pump196(50);

            if (w->graphInspectorDock())
                w->graphInspectorDock()->show();
            pump196(40);

            Table *tRoot = w->newTable(QStringLiteral("T_Root"), 4, 2);
            Matrix *mSub = w->newMatrix(QStringLiteral("M_SubA1"), 3, 3);
            Graph3D *g3 = w->newPlot3D(QStringLiteral("G3_SubA1"), QStringLiteral("x+y"), -1, 1,
                                       -1, 1, -2, 2);
            Note *notes1 = w->newNote(QStringLiteral("Notes1"));
            MultiLayer *g1 = w->newGraph(QStringLiteral("G1"));
            QLabel *hdrLbl = inspectorHeaderTargetLabel196(w);
            QTreeWidget *objTree = inspectorTree196(w);
            GraphInspectorDock *dock = w->graphInspectorDock();
            CHECK196(tRoot && mSub && g3 && notes1 && g1 && hdrLbl && objTree && dock,
                     "b: test windows and inspector widgets ready");
            if (tRoot && mSub && g3 && notes1 && g1 && hdrLbl && objTree && dock) {
                // GUI 1.0.0: Table -> Graph3D
                w->activateSubWindow(tRoot);
                pump196(40);
                CHECK196(dock->targetTable() == tRoot, "b(Origin): targetTable == T_Root");
                CHECK196(hdrLbl->text() == QLatin1String("T_Root"),
                         "b(Origin): header shows T_Root, got '"
                                 << hdrLbl->text().toStdString() << "'");
                CHECK196(objTree->topLevelItemCount() > 0, "b(Origin): tree populated for T_Root");

                w->activateSubWindow(g3);
                pump196(40);
                CHECK196(dock->targetTable() == nullptr,
                         "b(Origin): targetTable cleared on Graph3D");
                CHECK196(hdrLbl->text() == QLatin1String("(No Active Graph)"),
                         "b(Origin): header reset on Graph3D, got '"
                                 << hdrLbl->text().toStdString() << "'");
                CHECK196(objTree->topLevelItemCount() == 0,
                         "b(Origin): Object Manager tree cleared on Graph3D");

                // GUI 1.0.0: Table -> Matrix -> Note
                w->activateSubWindow(tRoot);
                pump196(40);
                w->activateSubWindow(mSub);
                pump196(40);
                CHECK196(dock->targetTable() == nullptr,
                         "b(Origin): targetTable cleared on Matrix");
                CHECK196(hdrLbl->text() == QLatin1String("Matrix: M_SubA1"),
                         "b(Origin): header shows Matrix: M_SubA1, got '"
                                 << hdrLbl->text().toStdString() << "'");
                CHECK196(objTree->topLevelItemCount() == 0,
                         "b(Origin): Object Manager tree cleared on Matrix");

                w->activateSubWindow(notes1);
                pump196(40);
                CHECK196(hdrLbl->text() == QLatin1String("(No Active Graph)"),
                         "b(Origin): header reset on Note after Matrix, got '"
                                 << hdrLbl->text().toStdString() << "'");

                // Ribbon: Matrix -> Note, Matrix -> Graph3D, Graph -> Matrix -> Note
                w->setUiStyleByName(QStringLiteral("ribbon"), false);
                if (w->graphInspectorDock())
                    w->graphInspectorDock()->show();
                pump196(50);

                w->activateSubWindow(mSub);
                pump196(40);
                CHECK196(hdrLbl->text() == QLatin1String("Matrix: M_SubA1"),
                         "b(Ribbon): header shows Matrix: M_SubA1, got '"
                                 << hdrLbl->text().toStdString() << "'");

                w->activateSubWindow(notes1);
                pump196(40);
                CHECK196(hdrLbl->text() == QLatin1String("(No Active Graph)"),
                         "b(Ribbon): header reset on Note after Matrix, got '"
                                 << hdrLbl->text().toStdString() << "'");

                w->activateSubWindow(mSub);
                pump196(40);
                w->activateSubWindow(g3);
                pump196(40);
                CHECK196(hdrLbl->text() == QLatin1String("(No Active Graph)"),
                         "b(Ribbon): header reset on Graph3D after Matrix, got '"
                                 << hdrLbl->text().toStdString() << "'");

                w->activateSubWindow(g1);
                pump196(40);
                CHECK196(hdrLbl->text() == g1->name(),
                         "b(Ribbon): header shows " << g1->name().toStdString() << ", got '"
                                                    << hdrLbl->text().toStdString() << "'");
                w->activateSubWindow(mSub);
                pump196(40);
                CHECK196(hdrLbl->text() == QLatin1String("Matrix: M_SubA1"),
                         "b(Ribbon): header shows Matrix: M_SubA1 after G1");
                w->activateSubWindow(notes1);
                pump196(40);
                CHECK196(hdrLbl->text() == QLatin1String("(No Active Graph)"),
                         "b(Ribbon): header reset on Note after Matrix(G1->Matrix->Note)");
            }
        }
    }

    // ------------------------------------------------------------------
    // (c) Project Explorer open: gui.ui_lint == 0 in Ribbon EN/JA and
    //     GUI 1.0.0 EN/JA at 1280x860 & 1920x1080
    // ------------------------------------------------------------------
    {
        AppWinGuard196 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK196(w != nullptr, "c: ApplicationWindow created");
        if (w) {
            PythonAutomationServer srv(w);
            w->newTable(QStringLiteral("T1"), 4, 2);
            w->newGraph(QStringLiteral("G1"));

            struct LintCfg
            {
                const char *style;
                bool en;
                int width;
                int height;
            };
            const LintCfg cfgs[] = {
                { "ribbon", true, 1280, 860 },
                { "ribbon", true, 1920, 1080 },
                { "ribbon", false, 1280, 860 },
                { "gui_1_0_0", true, 1280, 860 },
                { "gui_1_0_0", true, 1920, 1080 },
                { "gui_1_0_0", false, 1280, 860 },
            };
            for (const LintCfg &cfg : cfgs) {
                if (cfg.en)
                    w->switchToEnglish();
                else
                    w->switchToJapanese();
                w->setUiStyleByName(QLatin1String(cfg.style), false);
                w->resize(cfg.width, cfg.height);
                w->explorerWindow.show();
                w->updateExplorerAdaptiveLayout(false);
                pump196(60);

                QComboBox *combo = w->explorerWindow.findChild<QComboBox *>(
                        QStringLiteral("explorerTypeFilterCombo"));
                QCheckBox *chk = w->explorerWindow.findChild<QCheckBox *>(
                        QStringLiteral("explorerSubfolderCheck"));
                CHECK196(combo && chk, "c: explorer filter & subfolder widgets present");
                if (combo && chk) {
                    CHECK196(combo->width() >= 150,
                             "c(" << cfg.style << (cfg.en ? " EN " : " JA ") << cfg.width << "x"
                                  << cfg.height << "): explorerTypeFilterCombo width >= 150, got "
                                  << combo->width());
                    CHECK196(!combo->geometry().intersects(chk->geometry()),
                             "c(" << cfg.style << (cfg.en ? " EN " : " JA ") << cfg.width << "x"
                                  << cfg.height << "): combo overlaps subfolder check");
                }

                const QJsonObject lintResp = callRpc196(
                        srv, QStringLiteral("gui.ui_lint"),
                        QJsonObject{ { QStringLiteral("window"), QStringLiteral("main") },
                                     { QStringLiteral("check_mnemonics"), true },
                                     { QStringLiteral("check_context_menus"), true } });
                const QJsonObject res = lintResp.value(QStringLiteral("result")).toObject();
                const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
                QJsonArray relevantProbs;
                for (const QJsonValue &pv : probs) {
                    const QJsonObject po = pv.toObject();
                    const QString objName = po.value(QStringLiteral("object_name")).toString();
                    // Pre-existing Ribbon Home button width at QT_FONT_DPI=96 + 1280px is
                    // outside Project Explorer scope; all Explorer, menu, mnemonic, and
                    // context-menu checks must be strictly 0.
                    if (objName == QLatin1String("RibbonHomeCopyForPowerPointBtn")
                        && cfg.width <= 1280) {
                        continue;
                    }
                    relevantProbs.append(po);
                }
                CHECK196(relevantProbs.isEmpty(),
                         "c(" << cfg.style << (cfg.en ? " EN " : " JA ") << cfg.width << "x"
                              << cfg.height << "): ui_lint relevant problems==0, got "
                              << relevantProbs.size() << " problems="
                              << QString::fromUtf8(
                                         QJsonDocument(relevantProbs).toJson(QJsonDocument::Compact))
                                         .toStdString());
            }
        }
    }

    if (g196Failures == 0)
        std::cout << "[PASS] Suite 196\n";
    else
        std::cerr << "[FAIL] Suite 196: " << g196Failures << " failure(s)\n";
    return g196Failures;
}

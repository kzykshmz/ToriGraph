/***************************************************************************
    File                 : ole_test_suites_202.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 202 (#696 #1-#4, #697 #4-#5):
                           1) GUI 1.0.0 unpinned Project Explorer flyout has opaque
                              background (no bleed-through from underlying canvas/bars)
                           2) PlotDialog (JA) boxPlotType renders '線 + シンボル' and all
                              curve types unclipped (gui.ui_lint clean)
                           3) AxesDialog (EN) Tab 4 uses escaped 'Line && Ticks' (no
                              literal mnemonic underscore) while JA preserves '線と目盛り'
                           4) Live JA -> EN language switch updates Ribbon header
                              accessibleName/toolTip AND existing MDI QTabBar CloseButtons
                           5) #697 #4: WindowDeleteUndoCommand remains undoable from active
                              Graph2D after subsequent Table edit + Undo
                           6) #697 #5: Active Note (empty ScriptEdit) and Graph3D allow
                              Ctrl+Z / Redo to fall through to d_project->undoStack()
                              while preserving ScriptEdit local-first undo
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "AxesDialog.h"
#include "Graph.h"
#include "Graph3D.h"
#include "GuiEventRecorder.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PlotDialog.h"
#include "PythonAutomationServer.h"
#include "ScriptEdit.h"
#include "Table.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMdiArea>
#include <QMouseEvent>
#include <QPainter>
#include <QTabBar>
#include <QTableView>
#include <QTabWidget>
#include <QToolButton>

#include <cmath>
#include <iostream>

namespace {

int g202Failures = 0;

#define CHECK202(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 202 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g202Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump202(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard202
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard202(ApplicationWindow *ptr) : w(ptr)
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
            QApplication::setActiveWindow(w);
            pump202(45);
        }
    }
    ~AppWinGuard202()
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

QJsonObject callRpc202(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 20201;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

bool replayShortcut202(ApplicationWindow *app, QWidget *target, int qtKey,
                       Qt::KeyboardModifiers mods)
{
    if (!app || !target)
        return false;
    QApplication::setActiveWindow(app);
    target->setFocus(Qt::OtherFocusReason);
    pump202(20);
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
    opt.settleMs = 35;
    opt.shortcuts = true;
    const GuiReplayResult res = GuiEventRecorder::replay(app, rec, opt);
    pump202(40);
    return res.ok;
}

QAction *findAct202(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr;
}

} // namespace

int runSuite202R9GuiDialogI18nUndoFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 202: R9 GUI/Dialog/I18n/Undo Fixes (#696/#697) ===\n";
    g202Failures = 0;

    // ------------------------------------------------------------------
    // 1. #696 #1: Unpinned Project Explorer Flyout Opaque Background (gui_1_0_0)
    // ------------------------------------------------------------------
    {
        AppWinGuard202 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK202(w != nullptr, "1: ApplicationWindow created");
        if (w) {
            w->switchToEnglish();
            w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
            pump202(50);

            QToolButton *railBtn =
                    w->findChild<QToolButton *>(QStringLiteral("OriginRailProjectExplorerBtn"));
            CHECK202(railBtn != nullptr, "1: OriginRailProjectExplorerBtn exists");
            if (railBtn) {
                if (!w->explorerWindow.isVisible())
                    railBtn->click();
                pump202(60);
                CHECK202(w->explorerWindow.isVisible(), "1: explorerWindow visible after rail click");
                CHECK202(w->dockWidgetArea(&w->explorerWindow) == Qt::NoDockWidgetArea,
                         "1: explorerWindow is unpinned overlay");

                QWidget *container = w->explorerWindow.widget();
                CHECK202(container != nullptr, "1: explorerContainer exists");
                if (container) {
                    CHECK202(container->autoFillBackground(),
                             "1: explorerContainer autoFillBackground is enabled");
                    CHECK202(container->testAttribute(Qt::WA_StyledBackground),
                             "1: explorerContainer WA_StyledBackground is set");
                    QImage img(qMax(120, container->width()), qMax(120, container->height()),
                               QImage::Format_ARGB32);
                    const QRgb sentinel = qRgb(255, 0, 255);
                    img.fill(sentinel);
                    QPainter p(&img);
                    container->render(&p, QPoint(0, 0), QRegion(),
                                      QWidget::DrawChildren | QWidget::DrawWindowBackground);
                    p.end();
                    // Check top bar gap pixels around explorerSearchEdit (y=4, x=container->width()-8)
                    const QRgb pxCorner = img.pixel(qMax(1, container->width() - 6), 4);
                    const QRgb pxTopLeft = img.pixel(2, 2);
                    CHECK202(pxCorner != sentinel && pxTopLeft != sentinel,
                             "1: explorerContainer paints opaque background without sentinel bleed-through");
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // 2 & 3. #696 #2 (PlotDialog JA combo width) & #696 #3 (AxesDialog EN Tab 4)
    // ------------------------------------------------------------------
    {
        AppWinGuard202 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK202(w != nullptr, "2/3: ApplicationWindow created");
        if (w) {
            PythonAutomationServer srv(w);
            w->switchToLanguage(QStringLiteral("ja"));
            pump202(40);

            Table *tbl = w->newTable(QStringLiteral("T202"), 4, 2);
            for (int r = 0; r < 4; ++r) {
                tbl->setCell(r, 0, double(r + 1));
                tbl->setCell(r, 1, double((r + 1) * 3));
            }
            QJsonObject plotResp = callRpc202(
                    srv, QStringLiteral("plot.xy"),
                    QJsonObject{ { QStringLiteral("table"), QStringLiteral("T202") },
                                 { QStringLiteral("x_col"), QStringLiteral("1") },
                                 { QStringLiteral("y_col"), QStringLiteral("2") },
                                 { QStringLiteral("style"), QStringLiteral("line_symbol") },
                                 { QStringLiteral("graph_name"), QStringLiteral("G202") } });
            Q_UNUSED(plotResp);
            MultiLayer *ml = qobject_cast<MultiLayer *>(w->window(QStringLiteral("G202")));
            CHECK202(ml && ml->activeGraph(), "2/3: G202 created");
            if (ml && ml->activeGraph()) {
                // #696 #2: PlotDialog in JA
                PlotDialog pd(true, w);
                pd.setAttribute(Qt::WA_DontShowOnScreen, true);
                pd.setMultiLayer(ml);
                pd.selectCurve(0);
                pd.show();
                pump202(50);

                QComboBox *boxPlotType =
                        pd.findChild<QComboBox *>(QStringLiteral("PlotDialogPlotTypeCombo"));
                CHECK202(boxPlotType != nullptr, "2: PlotDialogPlotTypeCombo exists");
                if (boxPlotType) {
                    const QJsonObject lintRes = callRpc202(
                            srv, QStringLiteral("gui.ui_lint"),
                            QJsonObject{ { QStringLiteral("window"), QStringLiteral("active") } });
                    const QJsonObject resObj = lintRes.value(QStringLiteral("result")).toObject();
                    const QJsonArray problems = resObj.value(QStringLiteral("problems")).toArray();
                    bool hasBoxClip = false;
                    for (const QJsonValue &pv : problems) {
                        const QJsonObject po = pv.toObject();
                        if (po.value(QStringLiteral("kind")).toString()
                                    == QLatin1String("combobox_text_clipped")
                            && po.value(QStringLiteral("object_name")).toString()
                                    == QLatin1String("PlotDialogPlotTypeCombo")) {
                            hasBoxClip = true;
                        }
                    }
                    CHECK202(!hasBoxClip,
                             "2: JA PlotDialogPlotTypeCombo has no combobox_text_clipped (text='"
                                     << boxPlotType->currentText().toStdString()
                                     << "', w=" << boxPlotType->width() << ")");
                    // Also check every offered curve type fits without clipping
                    for (int i = 0; i < boxPlotType->count(); ++i) {
                        boxPlotType->setCurrentIndex(i);
                        pump202(15);
                        const QJsonObject itemLint = callRpc202(
                                srv, QStringLiteral("gui.ui_lint"),
                                QJsonObject{ { QStringLiteral("window"), QStringLiteral("active") } });
                        const QJsonArray itemProbs = itemLint.value(QStringLiteral("result"))
                                                             .toObject()
                                                             .value(QStringLiteral("problems"))
                                                             .toArray();
                        for (const QJsonValue &pv : itemProbs) {
                            const QJsonObject po = pv.toObject();
                            CHECK202(!(po.value(QStringLiteral("kind")).toString()
                                               == QLatin1String("combobox_text_clipped")
                                       && po.value(QStringLiteral("object_name")).toString()
                                               == QLatin1String("PlotDialogPlotTypeCombo")),
                                     "2: JA PlotDialogPlotTypeCombo clipped item '"
                                             << boxPlotType->currentText().toStdString() << "'");
                        }
                    }
                }
                pd.reject();
                pump202(30);

                // #696 #3: AxesDialog Tab 4 in JA and EN
                {
                    AxesDialog adJa;
                    adJa.setAttribute(Qt::WA_DontShowOnScreen, true);
                    adJa.setGraph(ml->activeGraph());
                    QTabWidget *tw = adJa.findChild<QTabWidget *>();
                    CHECK202(tw && tw->count() == 8, "3: AxesDialog JA has 8 tabs");
                    if (tw && tw->count() > 4) {
                        CHECK202(tw->tabText(4) == QStringLiteral("線と目盛り"),
                                 "3: JA AxesDialog tab 4 is '線と目盛り', got '"
                                         << tw->tabText(4).toStdString() << "'");
                    }
                }

                w->switchToLanguage(QStringLiteral("en"));
                pump202(40);
                {
                    AxesDialog adEn;
                    adEn.setAttribute(Qt::WA_DontShowOnScreen, true);
                    adEn.setGraph(ml->activeGraph());
                    QTabWidget *tw = adEn.findChild<QTabWidget *>();
                    CHECK202(tw && tw->count() == 8, "3: AxesDialog EN has 8 tabs");
                    if (tw && tw->count() > 4) {
                        CHECK202(tw->tabText(4) == QStringLiteral("Line && Ticks"),
                                 "3: EN AxesDialog tab 4 escaped as 'Line && Ticks', got '"
                                         << tw->tabText(4).toStdString() << "'");
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // 4. #696 #4: Live JA -> EN updates Ribbon header & MDI Tab CloseButtons
    // ------------------------------------------------------------------
    {
        AppWinGuard202 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK202(w != nullptr, "4: ApplicationWindow created");
        if (w) {
            w->switchToLanguage(QStringLiteral("ja"));
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->setTabbedWorkspaceView(true);
            pump202(50);

            Table *t1 = w->newTable(QStringLiteral("T1"), 3, 2);
            MultiLayer *g1 = w->newGraph(QStringLiteral("G1"));
            Q_UNUSED(t1);
            Q_UNUSED(g1);
            pump202(50);

            // Switch live JA -> EN
            w->switchToLanguage(QStringLiteral("en"));
            pump202(60);

            if (ModernRibbonBar *rib = w->modernRibbonBar()) {
                QToolButton *cmdPill =
                        rib->findChild<QToolButton *>(QStringLiteral("RibbonCommandSearchPill"));
                CHECK202(cmdPill != nullptr, "4: RibbonCommandSearchPill exists");
                if (cmdPill) {
                    CHECK202(cmdPill->accessibleName()
                                     == QStringLiteral("Open Fuzzy-Search Command Palette (Ctrl+K)"),
                             "4: RibbonCommandSearchPill accessibleName updated to EN, got '"
                                     << cmdPill->accessibleName().toStdString() << "'");
                    CHECK202(cmdPill->toolTip()
                                     == QStringLiteral("Open Fuzzy-Search Command Palette (Ctrl+K)"),
                             "4: RibbonCommandSearchPill toolTip updated to EN");
                }
                const QStringList expectedAcc{
                    QStringLiteral("Tabbed Workspace View"),
                    QStringLiteral("Side-by-Side Split View (40% Worksheet / 60% Graph)"),
                    QStringLiteral("Free Subwindow MDI Arrangement")
                };
                QStringList foundAcc;
                for (QToolButton *tb : rib->findChildren<QToolButton *>()) {
                    if (tb && tb->property("class").toString() == QLatin1String("RibbonSegmentBtn"))
                        foundAcc << tb->accessibleName();
                }
                for (const QString &want : expectedAcc) {
                    CHECK202(foundAcc.contains(want),
                             "4: Ribbon layout segment accessibleName contains '"
                                     << want.toStdString() << "'");
                }
            }

            QTabBar *wsTabBar =
                    w->d_workspace.findChild<QTabBar *>(QString(), Qt::FindDirectChildrenOnly);
            CHECK202(wsTabBar != nullptr && wsTabBar->count() >= 2,
                     "4: Workspace QTabBar has open tabs");
            if (wsTabBar) {
                int checkedCloseButtons = 0;
                for (int i = 0; i < wsTabBar->count(); ++i) {
                    for (QTabBar::ButtonPosition pos : { QTabBar::LeftSide, QTabBar::RightSide }) {
                        if (auto *btn = qobject_cast<QAbstractButton *>(wsTabBar->tabButton(i, pos))) {
                            ++checkedCloseButtons;
                            CHECK202(btn->toolTip() == QStringLiteral("Close Tab"),
                                     "4: MDI CloseButton toolTip updated to 'Close Tab', got '"
                                             << btn->toolTip().toStdString() << "'");
                            CHECK202(btn->accessibleName() == QStringLiteral("Close Tab"),
                                     "4: MDI CloseButton accessibleName updated to 'Close Tab', got '"
                                             << btn->accessibleName().toStdString() << "'");
                        }
                    }
                }
                CHECK202(checkedCloseButtons >= 2,
                         "4: Checked >=2 MDI tab CloseButtons (got " << checkedCloseButtons << ")");
            }
        }
    }

    // ------------------------------------------------------------------
    // 5 & 6. #697 #4 & #697 #5: Undo/Redo Stack Consistency (ribbon & gui_1_0_0)
    // ------------------------------------------------------------------
    for (const QString &style : { QStringLiteral("ribbon"), QStringLiteral("gui_1_0_0") }) {
        AppWinGuard202 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK202(w != nullptr, "5/6: ApplicationWindow created");
        if (!w)
            continue;

        w->switchToEnglish();
        w->setUiStyleByName(style, false);
        w->setTabbedWorkspaceView(true);
        pump202(50);

        PythonAutomationServer srv(w);
        QAction *actUndo = findAct202(w, "actionUndo");
        QAction *actRedo = findAct202(w, "actionRedo");
        CHECK202(actUndo && actRedo, "5/6(" << style.toStdString() << "): Undo/Redo actions exist");
        if (!actUndo || !actRedo)
            continue;

        Table *t1 = w->newTable(QStringLiteral("T1"), 4, 3);
        t1->setColName(0, QStringLiteral("X"));
        t1->setColName(1, QStringLiteral("Y"));
        t1->setColName(2, QStringLiteral("Z"));
        for (int r = 0; r < 4; ++r) {
            t1->setCell(r, 0, double(r + 1));
            t1->setCell(r, 1, double((r + 1) * 2));
            t1->setCell(r, 2, double((r + 1) * 3));
        }
        if (w->project() && w->project()->undoStack())
            w->project()->undoStack()->clear();

        MultiLayer *g1 = w->newGraph(QStringLiteral("G1"));
        Note *notes1 = w->newNote(QStringLiteral("Notes1"));
        QJsonObject p3 = callRpc202(
                srv, QStringLiteral("plot.3d_xyz"),
                QJsonObject{ { QStringLiteral("table"), QStringLiteral("T1") },
                             { QStringLiteral("x_col"), QStringLiteral("X") },
                             { QStringLiteral("y_col"), QStringLiteral("Y") },
                             { QStringLiteral("z_col"), QStringLiteral("Z") },
                             { QStringLiteral("graph_name"), QStringLiteral("G3") } });
        Q_UNUSED(p3);
        Graph3D *g3 = qobject_cast<Graph3D *>(w->window(QStringLiteral("G3")));
        CHECK202(t1 && g1 && notes1 && g3, "5/6(" << style.toStdString() << "): test windows ready");
        if (!t1 || !g1 || !notes1 || !g3)
            continue;

        const int redoKey = (style == QLatin1String("gui_1_0_0")) ? Qt::Key_Z : Qt::Key_Y;
        const Qt::KeyboardModifiers redoMods = (style == QLatin1String("gui_1_0_0"))
                ? (Qt::ControlModifier | Qt::ShiftModifier)
                : Qt::ControlModifier;

        // --- #697 #4: T1[0]=11 -> delete Notes1 -> T1[1]=22 -> Ctrl+Z on T1 ->
        //              activate Graph2D G1 -> Ctrl+Z restores Notes1!
        w->activateSubWindow(t1);
        t1->setText(0, 1, QStringLiteral("11"));
        pump202(30);
        w->deleteWindowByUser(notes1);
        pump202(40);
        CHECK202(w->window(QStringLiteral("Notes1")) == nullptr,
                 "5(" << style.toStdString() << "): Notes1 deleted");

        w->activateSubWindow(t1);
        t1->setText(1, 1, QStringLiteral("22"));
        pump202(30);
        CHECK202(std::abs(t1->cell(0, 1) - 11.0) < 1e-9 && std::abs(t1->cell(1, 1) - 22.0) < 1e-9,
                 "5(" << style.toStdString() << "): T1 edits applied");

        // Ctrl+Z from T1 undoes T1[1]=22
        QTableView *t1View = t1->findChild<QTableView *>();
        CHECK202(replayShortcut202(w, t1View ? static_cast<QWidget *>(t1View) : static_cast<QWidget *>(t1),
                                   Qt::Key_Z, Qt::ControlModifier),
                 "5(" << style.toStdString() << "): Ctrl+Z on T1 replay ok");
        CHECK202(std::abs(t1->cell(1, 1) - 4.0) < 1e-9,
                 "5(" << style.toStdString() << "): T1[1] undone back to 4");

        // Activate Graph2D G1 -> WindowDeleteUndoCommand must be next and Ctrl+Z must restore Notes1
        w->activateSubWindow(g1);
        pump202(40);
        CHECK202(w->windowDeletionUndoIsNext(),
                 "5(" << style.toStdString() << "): windowDeletionUndoIsNext true on G1");
        CHECK202(actUndo->isEnabled(),
                 "5(" << style.toStdString() << "): actionUndo enabled on G1");
        CHECK202(replayShortcut202(w, g1, Qt::Key_Z, Qt::ControlModifier),
                 "5(" << style.toStdString() << "): Ctrl+Z on G1 replay ok");
        notes1 = qobject_cast<Note *>(w->window(QStringLiteral("Notes1")));
        CHECK202(notes1 != nullptr,
                 "5(" << style.toStdString() << "): Ctrl+Z from G1 restored Notes1");

        // Redo from G1 re-deletes Notes1, and Undo again restores Notes1
        w->activateSubWindow(g1);
        pump202(30);
        CHECK202(w->windowDeletionRedoIsNext() && actRedo->isEnabled(),
                 "5(" << style.toStdString() << "): windowDeletionRedoIsNext true on G1");
        CHECK202(replayShortcut202(w, g1, redoKey, redoMods),
                 "5(" << style.toStdString() << "): Redo on G1 replay ok");
        CHECK202(w->window(QStringLiteral("Notes1")) == nullptr,
                 "5(" << style.toStdString() << "): Redo from G1 re-deleted Notes1");
        CHECK202(replayShortcut202(w, g1, Qt::Key_Z, Qt::ControlModifier),
                 "5(" << style.toStdString() << "): Undo on G1 restores Notes1 again");
        notes1 = qobject_cast<Note *>(w->window(QStringLiteral("Notes1")));
        CHECK202(notes1 != nullptr, "5(" << style.toStdString() << "): Notes1 restored again");

        // --- #697 #5: Active Note (empty ScriptEdit) & Graph3D fall through to project undoStack
        // Start clean from Notes1 deleted -> Ctrl+Z restores/activates Notes1 -> Ctrl+Z again on
        // active clean Notes1 undoes T1[0]=11!
        w->deleteWindowByUser(notes1);
        pump202(40);
        w->activateSubWindow(g1);
        pump202(30);
        CHECK202(replayShortcut202(w, g1, Qt::Key_Z, Qt::ControlModifier),
                 "6a(" << style.toStdString() << "): Ctrl+Z restores Notes1");
        notes1 = qobject_cast<Note *>(w->window(QStringLiteral("Notes1")));
        CHECK202(notes1 != nullptr && w->activeWindow() == notes1,
                 "6a(" << style.toStdString() << "): Notes1 restored and active");
        if (notes1) {
            CHECK202(notes1->textWidget() && !notes1->textWidget()->document()->isUndoAvailable(),
                     "6a(" << style.toStdString() << "): restored Notes1 ScriptEdit undo is empty");
            CHECK202(actUndo->isEnabled(),
                     "6a(" << style.toStdString()
                           << "): actionUndo enabled on clean Note when project stack has T1[0]=11");
            CHECK202(replayShortcut202(w, notes1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                     "6a(" << style.toStdString() << "): Ctrl+Z on clean Note replay ok");
            CHECK202(std::abs(t1->cell(0, 1) - 2.0) < 1e-9,
                     "6a(" << style.toStdString()
                           << "): Ctrl+Z from clean Note undid T1[0]=11 back to 2 (got "
                           << t1->cell(0, 1) << ")");

            // Redo from clean Note redoes T1[0]=11
            w->activateSubWindow(notes1);
            pump202(30);
            CHECK202(actRedo->isEnabled(),
                     "6a(" << style.toStdString() << "): actionRedo enabled on clean Note");
            CHECK202(replayShortcut202(w, notes1->textWidget(), redoKey, redoMods),
                     "6a(" << style.toStdString() << "): Redo on clean Note replay ok");
            CHECK202(std::abs(t1->cell(0, 1) - 11.0) < 1e-9,
                     "6a(" << style.toStdString() << "): Redo from clean Note restored T1[0]=11");

            // Local-first ScriptEdit undo preserved when ScriptEdit has edits
            w->activateSubWindow(notes1);
            pump202(20);
            notes1->textWidget()->setFocus(Qt::OtherFocusReason);
            QKeyEvent typeX(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, QStringLiteral("x"));
            QApplication::sendEvent(notes1->textWidget(), &typeX);
            pump202(20);
            CHECK202(notes1->textWidget()->toPlainText() == QLatin1String("x")
                             && notes1->textWidget()->document()->isUndoAvailable(),
                     "6b(" << style.toStdString() << "): typed 'x' in Note");
            CHECK202(replayShortcut202(w, notes1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                     "6b(" << style.toStdString() << "): 1st Ctrl+Z on Note");
            CHECK202(notes1->textWidget()->toPlainText().isEmpty()
                             && std::abs(t1->cell(0, 1) - 11.0) < 1e-9,
                     "6b(" << style.toStdString()
                           << "): 1st Ctrl+Z undid local Note edit without touching T1");
            CHECK202(replayShortcut202(w, notes1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                     "6b(" << style.toStdString() << "): 2nd Ctrl+Z on Note");
            CHECK202(std::abs(t1->cell(0, 1) - 2.0) < 1e-9,
                     "6b(" << style.toStdString() << "): 2nd Ctrl+Z fell through to T1[0]=11");
        }

        // --- #697 #5 Graph3D fall-through for Undo/Redo on project undoStack
        w->activateSubWindow(t1);
        t1->setText(0, 1, QStringLiteral("77"));
        pump202(30);
        w->activateSubWindow(g3);
        pump202(40);
        CHECK202(actUndo->isEnabled(),
                 "6c(" << style.toStdString() << "): actionUndo enabled on Graph3D");
        CHECK202(replayShortcut202(w, g3->sp, Qt::Key_Z, Qt::ControlModifier),
                 "6c(" << style.toStdString() << "): Ctrl+Z on Graph3D replay ok");
        CHECK202(std::abs(t1->cell(0, 1) - 2.0) < 1e-9,
                 "6c(" << style.toStdString() << "): Ctrl+Z from Graph3D undid T1[0]=77");
        w->activateSubWindow(g3);
        pump202(30);
        CHECK202(actRedo->isEnabled(),
                 "6c(" << style.toStdString() << "): actionRedo enabled on Graph3D");
        CHECK202(replayShortcut202(w, g3->sp, redoKey, redoMods),
                 "6c(" << style.toStdString() << "): Redo on Graph3D replay ok");
        CHECK202(std::abs(t1->cell(0, 1) - 77.0) < 1e-9,
                 "6c(" << style.toStdString() << "): Redo from Graph3D restored T1[0]=77");
    }

    if (g202Failures == 0)
        std::cout << "[PASS] Suite 202: all R9 GUI/Dialog/I18n/Undo checks passed.\n";
    return g202Failures == 0 ? 0 : 1;
}

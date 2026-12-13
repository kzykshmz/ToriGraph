/***************************************************************************
    File                 : ole_test_suites_208.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 208 (#788):
                           1) Restored MultiLayer + local edit + Undo + Redo must
                              replay the local graph edit instead of re-deleting
                              the active MultiLayer in both gui_1_0_0 (origin,
                              Ctrl+Shift+Z) and ribbon (torigraph, Ctrl+Y).
                           2) Interleaved WindowDeleteUndoCommand and MultiLayer
                              local edits keep Undo/Redo order symmetric across
                              both stacks (including UndoHistoryDock notice).
                           3) Non-regression for #697 #4 (Notes1 deletion after
                              interleaved Table edits) and #758 #1 (Matrix focus
                              Ctrl+Z / Redo).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "GuiEventRecorder.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "UndoHistoryDock.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QTableView>
#include <QUndoStack>
#include <qwt_plot.h>
#include <qwt_text.h>

#include <cmath>
#include <iostream>

namespace {

int g208Failures = 0;

#define CHECK208(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 208 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g208Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump208(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard208
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard208(ApplicationWindow *ptr) : w(ptr)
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
            pump208(50);
        }
    }
    ~AppWinGuard208()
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

QJsonObject callRpc208(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 20801;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

bool replayShortcut208(ApplicationWindow *app, QWidget *target, int qtKey,
                       Qt::KeyboardModifiers mods)
{
    if (!app || !target)
        return false;
    QApplication::setActiveWindow(app);
    target->setFocus(Qt::OtherFocusReason);
    pump208(20);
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
    pump208(45);
    return res.ok;
}

QAction *findAct208(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr;
}

QString graphTitle208(MultiLayer *ml)
{
    if (!ml || !ml->activeGraph() || !ml->activeGraph()->plotWidget())
        return QString();
    return ml->activeGraph()->plotWidget()->title().text();
}

Table *createSampleTable208(ApplicationWindow *w)
{
    Table *t1 = w->newTable(QStringLiteral("T1"), 4, 2);
    if (!t1)
        return nullptr;
    t1->setColName(0, QStringLiteral("X"));
    t1->setColName(1, QStringLiteral("Y"));
    for (int r = 0; r < 4; ++r) {
        t1->setCell(r, 0, double(r + 1));
        t1->setCell(r, 1, double((r + 1) * 2));
    }
    return t1;
}

MultiLayer *createGraphG2_208(ApplicationWindow *w, PythonAutomationServer &srv,
                              const QString &name = QStringLiteral("G2"))
{
    QJsonObject res = callRpc208(srv, QStringLiteral("plot.xy"),
                                 QJsonObject{ { QStringLiteral("table"), QStringLiteral("T1") },
                                              { QStringLiteral("x_col"), QStringLiteral("X") },
                                              { QStringLiteral("y_cols"),
                                                QJsonArray{ QStringLiteral("Y") } },
                                              { QStringLiteral("graph_name"), name } });
    Q_UNUSED(res);
    pump208(40);
    return qobject_cast<MultiLayer *>(w->window(name));
}

} // namespace

int runSuite208R14RestoredGraphRedoFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 208: R14 Restored MultiLayer Undo/Redo Fixes (#788) ===\n";
    g208Failures = 0;

    // ------------------------------------------------------------------
    // 1. #788 exact 6-step repro in gui_1_0_0 (origin, Ctrl+Shift+Z) and
    //    ribbon (torigraph, Ctrl+Y)
    // ------------------------------------------------------------------
    for (const QString &style : { QStringLiteral("gui_1_0_0"), QStringLiteral("ribbon") }) {
        const std::string tag = style.toStdString();
        AppWinGuard208 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK208(w != nullptr, "1(" << tag << "): ApplicationWindow created");
        if (!w)
            continue;

        w->switchToEnglish();
        w->setUiStyleByName(style, false);
        w->setTabbedWorkspaceView(true);
        pump208(50);

        PythonAutomationServer srv(w);
        QAction *actUndo = findAct208(w, "actionUndo");
        QAction *actRedo = findAct208(w, "actionRedo");
        CHECK208(actUndo && actRedo, "1(" << tag << "): Undo/Redo actions exist");
        if (!actUndo || !actRedo)
            continue;

        const int redoKey = (style == QLatin1String("gui_1_0_0")) ? Qt::Key_Z : Qt::Key_Y;
        const Qt::KeyboardModifiers redoMods = (style == QLatin1String("gui_1_0_0"))
                ? (Qt::ControlModifier | Qt::ShiftModifier)
                : Qt::ControlModifier;

        Table *t1 = createSampleTable208(w);
        MultiLayer *g2 = createGraphG2_208(w, srv, QStringLiteral("G2"));
        CHECK208(t1 && g2, "1(" << tag << "): T1 and G2 created");
        if (!t1 || !g2)
            continue;
        if (w->project() && w->project()->undoStack())
            w->project()->undoStack()->clear();

        // Step 2: Delete G2 via Ctrl+F4
        w->activateSubWindow(g2);
        pump208(35);
        CHECK208(replayShortcut208(w, g2, Qt::Key_F4, Qt::ControlModifier),
                 "1(" << tag << "): Ctrl+F4 replay ok");
        CHECK208(w->window(QStringLiteral("G2")) == nullptr,
                 "1(" << tag << "): G2 deleted via Ctrl+F4");
        CHECK208(w->windowDeletionUndoIsNext(),
                 "1(" << tag << "): windowDeletionUndoIsNext true after deleting G2");

        // Step 3: Ctrl+Z restores G2
        CHECK208(replayShortcut208(w, t1, Qt::Key_Z, Qt::ControlModifier),
                 "1(" << tag << "): Ctrl+Z restore replay ok");
        g2 = qobject_cast<MultiLayer *>(w->window(QStringLiteral("G2")));
        CHECK208(g2 != nullptr && w->activeWindow() == g2,
                 "1(" << tag << "): G2 restored and active");
        if (!g2)
            continue;
        CHECK208(w->windowDeletionRedoIsNext(),
                 "1(" << tag << "): windowDeletionRedoIsNext true immediately after restore");

        // Step 4: Edit restored G2
        const QJsonObject titleRes = callRpc208(
                srv, QStringLiteral("graph.set_title"),
                QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G2") },
                             { QStringLiteral("title"), QStringLiteral("AfterRestore") } });
        CHECK208(titleRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok"))
                         .toBool(),
                 "1(" << tag << "): graph.set_title ok");
        pump208(35);
        CHECK208(graphTitle208(g2) == QStringLiteral("AfterRestore"),
                 "1(" << tag << "): G2 title updated to AfterRestore");
        CHECK208(g2->undoStack() && g2->undoStack()->canUndo(),
                 "1(" << tag << "): G2 local undo stack has AfterRestore edit");

        // Step 5: Ctrl+Z on G2 undoes "AfterRestore"
        CHECK208(replayShortcut208(w, g2, Qt::Key_Z, Qt::ControlModifier),
                 "1(" << tag << "): Ctrl+Z on G2 replay ok");
        CHECK208(w->window(QStringLiteral("G2")) == g2,
                 "1(" << tag << "): G2 still open after local Undo");
        CHECK208(graphTitle208(g2) != QStringLiteral("AfterRestore"),
                 "1(" << tag << "): AfterRestore title undone");
        CHECK208(g2->undoStack() && g2->undoStack()->canRedo(),
                 "1(" << tag << "): G2 local redo available");
        CHECK208(!w->windowDeletionRedoIsNext(),
                 "1(" << tag << "): windowDeletionRedoIsNext false while G2 has local Redo");
        CHECK208(actRedo->isEnabled(),
                 "1(" << tag << "): actionRedo enabled while G2 has local Redo");

        // Also verify UndoHistoryDock does not advertise re-deleting G2 next
        if (UndoHistoryDock *dock = w->findChild<UndoHistoryDock *>()) {
            dock->show();
            pump208(40);
            CHECK208(!dock->isDeletionNoticeShown(),
                     "1(" << tag << "): UndoHistoryDock deletion notice hidden when local Redo is next");
            dock->hide();
            pump208(20);
        }

        // Step 6: Redo on G2 must replay "AfterRestore" and NOT delete G2
        CHECK208(replayShortcut208(w, g2, redoKey, redoMods),
                 "1(" << tag << "): Redo on G2 replay ok");
        CHECK208(w->window(QStringLiteral("G2")) == g2,
                 "1(" << tag << "): G2 stayed open after Redo (#788)");
        CHECK208(graphTitle208(g2) == QStringLiteral("AfterRestore"),
                 "1(" << tag << "): Redo restored AfterRestore title (got '"
                         << graphTitle208(g2).toStdString() << "')");

        // Round-trip Undo -> Redo again on G2
        CHECK208(replayShortcut208(w, g2, Qt::Key_Z, Qt::ControlModifier),
                 "1(" << tag << "): second Undo on G2 replay ok");
        CHECK208(w->window(QStringLiteral("G2")) == g2
                         && graphTitle208(g2) != QStringLiteral("AfterRestore"),
                 "1(" << tag << "): second Undo removed AfterRestore without deleting G2");
        CHECK208(replayShortcut208(w, g2, redoKey, redoMods),
                 "1(" << tag << "): second Redo on G2 replay ok");
        CHECK208(w->window(QStringLiteral("G2")) == g2
                         && graphTitle208(g2) == QStringLiteral("AfterRestore"),
                 "1(" << tag << "): second Redo restored AfterRestore again");

        // Once G2 has no more local redo, the next Redo re-deletes G2 (preserving AfterRestore)
        CHECK208(w->windowDeletionRedoIsNext(),
                 "1(" << tag << "): windowDeletionRedoIsNext true after local Redo exhausted");
        CHECK208(replayShortcut208(w, g2, redoKey, redoMods),
                 "1(" << tag << "): Redo after local redo exhausted ok");
        CHECK208(w->window(QStringLiteral("G2")) == nullptr,
                 "1(" << tag << "): subsequent Redo re-deleted G2");

        // And Undo brings G2 back with "AfterRestore" intact
        CHECK208(replayShortcut208(w, t1, Qt::Key_Z, Qt::ControlModifier),
                 "1(" << tag << "): Undo after re-delete replay ok");
        g2 = qobject_cast<MultiLayer *>(w->window(QStringLiteral("G2")));
        CHECK208(g2 != nullptr && graphTitle208(g2) == QStringLiteral("AfterRestore"),
                 "1(" << tag << "): G2 restored with AfterRestore intact");
    }

    // ------------------------------------------------------------------
    // 2. Interleaved window deletions (Notes1) + MultiLayer edits:
    //    Case 2A (Timeline X: delete Notes1 -> Undo -> edit G2 -> Undo -> Redo on G2)
    //    Case 2B (Timeline Y: G2 C0 -> delete Notes1 -> G2 C2 -> Undo C2 -> Undo Notes1
    //             -> Undo C0 -> Redo C0 -> Redo Notes1 -> Redo C2)
    //    Case 2C (Pre-deletion G2 edit undone -> delete G2 -> restore G2 -> edit -> Undo -> Redo)
    // ------------------------------------------------------------------
    {
        AppWinGuard208 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK208(w != nullptr, "2: ApplicationWindow created");
        if (w) {
            w->switchToEnglish();
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->setTabbedWorkspaceView(true);
            pump208(50);

            PythonAutomationServer srv(w);
            Table *t1 = createSampleTable208(w);
            MultiLayer *g2 = createGraphG2_208(w, srv, QStringLiteral("G2"));
            Note *notes1 = w->newNote(QStringLiteral("Notes1"));
            CHECK208(t1 && g2 && notes1, "2: T1, G2, Notes1 created");
            if (t1 && g2 && notes1) {
                if (w->project() && w->project()->undoStack())
                    w->project()->undoStack()->clear();

                // --- Case 2A (Timeline X) ---
                w->deleteWindowByUser(notes1);
                pump208(40);
                CHECK208(w->window(QStringLiteral("Notes1")) == nullptr, "2A: Notes1 deleted");
                w->undo();
                pump208(40);
                notes1 = qobject_cast<Note *>(w->window(QStringLiteral("Notes1")));
                CHECK208(notes1 != nullptr, "2A: Notes1 restored via Undo");

                w->activateSubWindow(g2);
                pump208(30);
                callRpc208(srv, QStringLiteral("graph.set_title"),
                           QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G2") },
                                        { QStringLiteral("title"), QStringLiteral("TimelineX") } });
                pump208(30);
                CHECK208(graphTitle208(g2) == QStringLiteral("TimelineX"), "2A: G2 edited");

                w->undo();
                pump208(30);
                CHECK208(graphTitle208(g2) != QStringLiteral("TimelineX"), "2A: G2 edit undone");
                CHECK208(!w->windowDeletionRedoIsNext(),
                         "2A: windowDeletionRedoIsNext false (G2 edit undone more recently than Notes1 restore)");
                w->redo();
                pump208(30);
                CHECK208(graphTitle208(g2) == QStringLiteral("TimelineX")
                                 && w->window(QStringLiteral("Notes1")) != nullptr,
                         "2A: Redo replayed G2 edit and kept Notes1 open");
                w->redo();
                pump208(40);
                CHECK208(w->window(QStringLiteral("Notes1")) == nullptr,
                         "2A: Second Redo re-deleted Notes1");

                // Restore Notes1 and clear stacks for 2B
                w->undo();
                pump208(40);
                notes1 = qobject_cast<Note *>(w->window(QStringLiteral("Notes1")));
                CHECK208(notes1 != nullptr, "2B prep: Notes1 alive");
                if (w->project() && w->project()->undoStack())
                    w->project()->undoStack()->clear();
                if (g2->undoStack())
                    g2->undoStack()->clear();

                // --- Case 2B (Timeline Y: C0 -> delete Notes1 -> C2 -> Undo C2 -> Undo Notes1 -> Undo C0) ---
                w->activateSubWindow(g2);
                pump208(30);
                callRpc208(srv, QStringLiteral("graph.set_title"),
                           QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G2") },
                                        { QStringLiteral("title"), QStringLiteral("StepC0") } });
                pump208(30);

                w->deleteWindowByUser(notes1);
                pump208(40);
                CHECK208(w->window(QStringLiteral("Notes1")) == nullptr, "2B: Notes1 deleted");

                w->activateSubWindow(g2);
                pump208(30);
                callRpc208(srv, QStringLiteral("graph.set_title"),
                           QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G2") },
                                        { QStringLiteral("title"), QStringLiteral("StepC2") } });
                pump208(30);
                CHECK208(graphTitle208(g2) == QStringLiteral("StepC2"), "2B: C2 applied");

                // Undo C2 (G2 undoSeq > Notes1 undoSeq)
                CHECK208(!w->windowDeletionUndoIsNext(),
                         "2B: Undo takes C2 before Notes1 deletion");
                w->undo();
                pump208(30);
                CHECK208(graphTitle208(g2) == QStringLiteral("StepC0"), "2B: C2 undone back to C0");

                // Undo Notes1 deletion (Notes1 undoSeq > C0 undoSeq)
                CHECK208(w->windowDeletionUndoIsNext(),
                         "2B: Undo takes Notes1 deletion before C0");
                w->undo();
                pump208(40);
                notes1 = qobject_cast<Note *>(w->window(QStringLiteral("Notes1")));
                CHECK208(notes1 != nullptr, "2B: Notes1 restored");

                // Undo C0 on G2
                w->activateSubWindow(g2);
                pump208(30);
                w->undo();
                pump208(30);
                CHECK208(graphTitle208(g2) != QStringLiteral("StepC0"), "2B: C0 undone");

                // Now Redo x3 from G2: exact reverse of Undo (C0 -> Notes1 delete -> C2)
                CHECK208(!w->windowDeletionRedoIsNext(),
                         "2B: Redo 1 takes C0 (most recently undone)");
                w->redo();
                pump208(30);
                CHECK208(graphTitle208(g2) == QStringLiteral("StepC0")
                                 && w->window(QStringLiteral("Notes1")) != nullptr,
                         "2B: Redo 1 replayed C0");

                CHECK208(w->windowDeletionRedoIsNext(),
                         "2B: Redo 2 takes Notes1 deletion before C2");
                w->redo();
                pump208(40);
                CHECK208(w->window(QStringLiteral("Notes1")) == nullptr,
                         "2B: Redo 2 re-deleted Notes1");

                w->activateSubWindow(g2);
                pump208(30);
                CHECK208(!w->windowDeletionRedoIsNext(), "2B: Redo 3 takes C2");
                w->redo();
                pump208(30);
                CHECK208(graphTitle208(g2) == QStringLiteral("StepC2"),
                         "2B: Redo 3 replayed C2");

                // --- Case 2C: G2 has undone local edit S0 before G2 deletion -> restore -> new edit -> Undo -> Redo ---
                callRpc208(srv, QStringLiteral("graph.set_title"),
                           QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G2") },
                                        { QStringLiteral("title"), QStringLiteral("BeforeDel") } });
                pump208(30);
                w->undo(); // S0 undone on G2
                pump208(30);
                w->deleteWindowByUser(g2);
                pump208(40);
                CHECK208(w->window(QStringLiteral("G2")) == nullptr, "2C: G2 deleted");
                w->undo(); // restores G2 (with empty stack)
                pump208(40);
                g2 = qobject_cast<MultiLayer *>(w->window(QStringLiteral("G2")));
                CHECK208(g2 != nullptr, "2C: G2 restored");
                if (g2) {
                    callRpc208(srv, QStringLiteral("graph.set_title"),
                               QJsonObject{ { QStringLiteral("graph"), QStringLiteral("G2") },
                                            { QStringLiteral("title"),
                                              QStringLiteral("AfterRestore2C") } });
                    pump208(30);
                    w->undo();
                    pump208(30);
                    CHECK208(!w->windowDeletionRedoIsNext(),
                             "2C: windowDeletionRedoIsNext false while restored G2 has local Redo");
                    w->redo();
                    pump208(30);
                    CHECK208(w->window(QStringLiteral("G2")) == g2
                                     && graphTitle208(g2) == QStringLiteral("AfterRestore2C"),
                             "2C: Redo replayed AfterRestore2C without deleting G2");
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // 3. Non-regression: #697 #4 (T1[0]=11 -> delete Notes1 -> T1[1]=22 -> Undo -> G1 Undo)
    //    and #758 #1 (Matrix focus Ctrl+Z / Ctrl+Y in ribbon)
    // ------------------------------------------------------------------
    {
        AppWinGuard208 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK208(w != nullptr, "3: ApplicationWindow created");
        if (w) {
            w->switchToEnglish();
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->setTabbedWorkspaceView(true);
            pump208(50);

            PythonAutomationServer srv(w);
            Table *t1 = createSampleTable208(w);
            MultiLayer *g1 = createGraphG2_208(w, srv, QStringLiteral("G1"));
            Note *notes1 = w->newNote(QStringLiteral("Notes1"));
            Matrix *mat1 = w->newMatrix(QStringLiteral("M1"), 3, 3);
            CHECK208(t1 && g1 && notes1 && mat1, "3: windows created");
            if (t1 && g1 && notes1 && mat1) {
                if (w->project() && w->project()->undoStack())
                    w->project()->undoStack()->clear();

                w->activateSubWindow(t1);
                t1->setText(0, 1, QStringLiteral("11"));
                pump208(25);
                w->deleteWindowByUser(notes1);
                pump208(35);
                w->activateSubWindow(t1);
                t1->setText(1, 1, QStringLiteral("22"));
                pump208(25);

                QTableView *t1View = t1->findChild<QTableView *>();
                CHECK208(replayShortcut208(w, t1View ? static_cast<QWidget *>(t1View)
                                                    : static_cast<QWidget *>(t1),
                                           Qt::Key_Z, Qt::ControlModifier),
                         "3: Ctrl+Z on T1 replay ok");
                CHECK208(std::abs(t1->cell(1, 1) - 4.0) < 1e-9,
                         "3: T1[1] undone back to 4");

                w->activateSubWindow(g1);
                pump208(35);
                CHECK208(w->windowDeletionUndoIsNext(),
                         "3: windowDeletionUndoIsNext true on G1");
                CHECK208(replayShortcut208(w, g1, Qt::Key_Z, Qt::ControlModifier),
                         "3: Ctrl+Z on G1 replay ok");
                CHECK208(w->window(QStringLiteral("Notes1")) != nullptr,
                         "3: Notes1 restored from G1");

                // Matrix Tab focus Ctrl+Z / Ctrl+Y in ribbon
                w->activateSubWindow(mat1);
                pump208(35);
                mat1->setCell(0, 0, 77.0);
                pump208(25);
                CHECK208(std::abs(mat1->cell(0, 0) - 77.0) < 1e-9, "3: Matrix cell set to 77");
                CHECK208(replayShortcut208(w, mat1, Qt::Key_Z, Qt::ControlModifier),
                         "3: Ctrl+Z on Matrix replay ok");
                CHECK208(std::abs(mat1->cell(0, 0)) < 1e-9,
                         "3: Ctrl+Z on Matrix undid cell edit");
                CHECK208(replayShortcut208(w, mat1, Qt::Key_Y, Qt::ControlModifier),
                         "3: Ctrl+Y on Matrix replay ok");
                CHECK208(std::abs(mat1->cell(0, 0) - 77.0) < 1e-9,
                         "3: Ctrl+Y on Matrix redid cell edit");
            }
        }
    }

    if (g208Failures == 0)
        std::cout << "[PASS] Suite 208 passed.\n";
    return g208Failures == 0 ? 0 : 1;
}

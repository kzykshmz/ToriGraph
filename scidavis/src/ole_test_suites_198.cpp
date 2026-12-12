/***************************************************************************
    File                 : ole_test_suites_198.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 198 (#663):
                           1) Ctrl+Z Undo after closing active Table (T_Src) via Tab [X]
                              or Ctrl+F4 in Tabbed Workspace across Graph3D, focused
                              clean ScriptEdit (Note), TableView, and QTabBar
                           2) Focused clean ScriptEdit (Note) after closing Graph2D (G2) ->
                              Ctrl+Z restores G2 (and Ctrl+Shift+Z / Ctrl+Y redoes)
                           3) Fresh Language=en startup (TORIGRAPH_SETTINGS_INI) ->
                              close T_Src -> actionUndo->text() and Undo button
                              toolTip/accessibleName contain "untitled" and NOT "無題"
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph3D.h"
#include "GuiEventRecorder.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PythonAutomationServer.h"
#include "ScriptEdit.h"
#include "Table.h"
#include "future/table/TableView.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMdiArea>
#include <QMouseEvent>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QToolButton>

#include <iostream>

namespace {

int g198Failures = 0;

#define CHECK198(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 198 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g198Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump198(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard198
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard198(ApplicationWindow *ptr, bool applySettings = true) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            if (applySettings)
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
            pump198(50);
        }
    }
    ~AppWinGuard198()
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

QAbstractButton *findTabCloseButton198(QTabBar *tb, const QString &winName)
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

void clickWidget198(QWidget *btn)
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
    pump198(45);
}

bool replayShortcut198(ApplicationWindow *app, QWidget *target, int qtKey,
                       Qt::KeyboardModifiers mods)
{
    if (!app || !target)
        return false;
    QApplication::setActiveWindow(app);
    target->setFocus(Qt::OtherFocusReason);
    pump198(20);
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
    pump198(45);
    return res.ok;
}

QToolButton *findUndoToolButton198(ApplicationWindow *w, const QString &style)
{
    if (!w)
        return nullptr;
    if (style == QLatin1String("gui_1_0_0"))
        return w->findChild<QToolButton *>(QStringLiteral("OriginTbStd_UndoBtn"));
    if (ModernRibbonBar *rib = w->modernRibbonBar())
        return rib->actionBoundButton(QStringLiteral("actionUndo"));
    return nullptr;
}

} // namespace

int runSuite198CtrlZUndoAndUntitledProjectFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 198: #663 Ctrl+Z Undo & Fresh-EN Untitled Project Fixes ===\n";
    g198Failures = 0;

    // ------------------------------------------------------------------
    // 1) & 2) Tabbed Workspace Ctrl+Z after closing Table (T_Src) and Graph2D (G2)
    //         across Ribbon & GUI 1.0.0
    // ------------------------------------------------------------------
    for (const QString &style : { QStringLiteral("ribbon"), QStringLiteral("gui_1_0_0") }) {
        AppWinGuard198 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK198(w != nullptr, "198a: ApplicationWindow created");
        if (!w)
            continue;

        w->switchToEnglish();
        w->setUiStyleByName(style, false);
        w->setTabbedWorkspaceView(true);
        pump198(50);

        Table *tSrc = w->newTable(QStringLiteral("T_Src"), 4, 3);
        tSrc->setColName(0, QStringLiteral("X"));
        tSrc->setColName(1, QStringLiteral("Y"));
        tSrc->setColName(2, QStringLiteral("Z"));
        for (int r = 0; r < 4; ++r) {
            tSrc->setCell(r, 0, double(r + 1));
            tSrc->setCell(r, 1, double((r + 1) * 2));
            tSrc->setCell(r, 2, double((r + 1) * 3));
        }
        Table *tKeep = w->newTable(QStringLiteral("T_Keep"), 3, 2);

        PythonAutomationServer srv(w);
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = 19801;
        req[QStringLiteral("method")] = QStringLiteral("plot.3d_xyz");
        req[QStringLiteral("params")] = QJsonObject{
            { QStringLiteral("table"), QStringLiteral("T_Src") },
            { QStringLiteral("x_col"), QStringLiteral("X") },
            { QStringLiteral("y_col"), QStringLiteral("Y") },
            { QStringLiteral("z_col"), QStringLiteral("Z") },
            { QStringLiteral("graph_name"), QStringLiteral("G3") }
        };
        srv.handleRpcRequest(req);
        Graph3D *g3 = qobject_cast<Graph3D *>(w->window(QStringLiteral("G3")));
        MultiLayer *g2 = w->newGraph(QStringLiteral("G2"));
        Note *note1 = w->newNote(QStringLiteral("Notes1"));
        CHECK198(tSrc && tKeep && g3 && g2 && note1,
                 "198a(" << style.toStdString() << "): test windows created");
        if (!tSrc || !tKeep || !g3 || !g2 || !note1)
            continue;

        const QString g2Name = g2->name();
        QTabBar *wsTabBar =
                w->d_workspace.findChild<QTabBar *>(QString(), Qt::FindDirectChildrenOnly);
        CHECK198(wsTabBar != nullptr, "198a(" << style.toStdString() << "): workspace QTabBar exists");

        QTableView *tKeepView = tKeep->findChild<QTableView *>();
        CHECK198(tKeepView != nullptr, "198a: tKeep QTableView exists");
        if (!tKeepView)
            continue;

        // --- Repro A: Close active Table (T_Src) via Tab [X] and Ctrl+F4, then Ctrl+Z
        //              from Graph3D, ScriptEdit (Note), TableView, and QTabBar ---
        auto closeTSrcByTabAndCheckCtrlZ = [&](const char *tag, QWidget *ctrlZTarget,
                                               bool useTabClose) {
            Table *curSrc = qobject_cast<Table *>(w->window(QStringLiteral("T_Src")));
            CHECK198(curSrc != nullptr, "198a(" << style.toStdString() << ", " << tag << "): T_Src present");
            if (!curSrc)
                return;
            w->activateSubWindow(g3);
            pump198(30);
            w->activateSubWindow(curSrc);
            pump198(30);

            if (useTabClose && wsTabBar) {
                QAbstractButton *closeBtn = findTabCloseButton198(wsTabBar, QStringLiteral("T_Src"));
                CHECK198(closeBtn != nullptr,
                         "198a(" << style.toStdString() << ", " << tag << "): Tab [X] found for T_Src");
                if (closeBtn)
                    clickWidget198(closeBtn);
                else
                    w->closeSpecificWindow(curSrc);
            } else {
                replayShortcut198(w, curSrc, Qt::Key_F4, Qt::ControlModifier);
            }
            pump198(60);

            CHECK198(w->window(QStringLiteral("T_Src")) == nullptr,
                     "198a(" << style.toStdString() << ", " << tag << "): T_Src closed");
            CHECK198(QApplication::activeWindow() == w,
                     "198a(" << style.toStdString() << ", " << tag
                             << "): ApplicationWindow stays activeWindow after T_Src close");
            CHECK198(w->d_workspace.activeSubWindow() != nullptr,
                     "198a(" << style.toStdString() << ", " << tag
                             << "): workspace activeSubWindow non-null after T_Src close");

            // If targeting Note/TableView, activate its subwindow so it's visible and focusable
            if (ctrlZTarget == note1->textWidget()) {
                w->activateSubWindow(note1);
                pump198(30);
            } else if (ctrlZTarget == tKeepView) {
                w->activateSubWindow(tKeep);
                pump198(30);
            } else if (ctrlZTarget == g3->sp) {
                w->activateSubWindow(g3);
                pump198(30);
            }

            CHECK198(replayShortcut198(w, ctrlZTarget, Qt::Key_Z, Qt::ControlModifier),
                     "198a(" << style.toStdString() << ", " << tag << "): Ctrl+Z replay ok");
            CHECK198(w->window(QStringLiteral("T_Src")) != nullptr,
                     "198a(" << style.toStdString() << ", " << tag
                             << "): Ctrl+Z restored T_Src");
        };

        closeTSrcByTabAndCheckCtrlZ("tabX_g3d", g3->sp, true);
        closeTSrcByTabAndCheckCtrlZ("ctrlF4_note", note1->textWidget(), false);
        closeTSrcByTabAndCheckCtrlZ("tabX_tableView", tKeepView, true);
        closeTSrcByTabAndCheckCtrlZ("ctrlF4_tabBar", wsTabBar, false);

        // --- Repro B: Focused clean ScriptEdit (Note) after closing G2 -> Ctrl+Z restores G2 ---
        w->activateSubWindow(note1);
        pump198(30);
        w->activateSubWindow(g2);
        pump198(30);
        if (QAbstractButton *g2Close = findTabCloseButton198(wsTabBar, g2Name))
            clickWidget198(g2Close);
        else
            w->closeSpecificWindow(g2);
        pump198(50);
        CHECK198(w->window(g2Name) == nullptr,
                 "198b(" << style.toStdString() << "): G2 closed");
        w->activateSubWindow(note1);
        pump198(30);
        CHECK198(note1->textWidget() && !note1->textWidget()->document()->isUndoAvailable(),
                 "198b(" << style.toStdString() << "): ScriptEdit starts clean (isUndoAvailable==false)");

        CHECK198(replayShortcut198(w, note1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                 "198b(" << style.toStdString() << "): Ctrl+Z on ScriptEdit replay ok");
        CHECK198(w->window(g2Name) != nullptr,
                 "198b(" << style.toStdString() << "): Ctrl+Z on focused clean ScriptEdit restored G2");

        // Redo from focused clean ScriptEdit (Ctrl+Shift+Z in GUI 1.0.0 / Ctrl+Y in Ribbon)
        w->activateSubWindow(note1);
        pump198(30);
        const int redoKey = (style == QLatin1String("gui_1_0_0")) ? Qt::Key_Z : Qt::Key_Y;
        const Qt::KeyboardModifiers redoMods = (style == QLatin1String("gui_1_0_0"))
                ? (Qt::ControlModifier | Qt::ShiftModifier)
                : Qt::ControlModifier;
        CHECK198(replayShortcut198(w, note1->textWidget(), redoKey, redoMods),
                 "198b(" << style.toStdString() << "): Redo shortcut on clean ScriptEdit replay ok");
        CHECK198(w->window(g2Name) == nullptr,
                 "198b(" << style.toStdString() << "): Redo on clean ScriptEdit re-deleted G2");

        // Undo again to restore G2
        CHECK198(replayShortcut198(w, note1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                 "198b(" << style.toStdString() << "): second Ctrl+Z on clean ScriptEdit ok");
        CHECK198(w->window(g2Name) != nullptr,
                 "198b(" << style.toStdString() << "): second Ctrl+Z restored G2");

        // Local text edit in ScriptEdit still undoes text first, then window deletion on 2nd Ctrl+Z
        MyWidget *g2Cur = w->window(g2Name);
        CHECK198(g2Cur != nullptr, "198b(" << style.toStdString() << "): G2 present before local text edit test");
        if (g2Cur) {
            w->activateSubWindow(g2Cur);
            pump198(20);
            w->closeSpecificWindow(g2Cur);
        }
        pump198(40);
        w->activateSubWindow(note1);
        pump198(20);
        note1->textWidget()->setFocus(Qt::OtherFocusReason);
        QKeyEvent typeA(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
        QApplication::sendEvent(note1->textWidget(), &typeA);
        pump198(20);
        CHECK198(note1->textWidget()->toPlainText() == QLatin1String("a")
                         && note1->textWidget()->document()->isUndoAvailable(),
                 "198b(" << style.toStdString() << "): typed 'a' into ScriptEdit");
        CHECK198(replayShortcut198(w, note1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                 "198b(" << style.toStdString() << "): first Ctrl+Z replay ok");
        CHECK198(note1->textWidget()->toPlainText().isEmpty()
                         && !note1->textWidget()->document()->isUndoAvailable()
                         && w->window(g2Name) == nullptr,
                 "198b(" << style.toStdString() << "): first Ctrl+Z undid ScriptEdit text edit");
        CHECK198(replayShortcut198(w, note1->textWidget(), Qt::Key_Z, Qt::ControlModifier),
                 "198b(" << style.toStdString() << "): second Ctrl+Z replay ok");
        CHECK198(w->window(g2Name) != nullptr,
                 "198b(" << style.toStdString() << "): second Ctrl+Z restored G2");
    }

    // ------------------------------------------------------------------
    // 3) Fresh Language=en startup (TORIGRAPH_SETTINGS_INI) -> close T_Src ->
    //    actionUndo->text() and Undo button toolTip/accessibleName contain
    //    "untitled" and NEVER contain Japanese "無題"
    // ------------------------------------------------------------------
    {
        const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
        QTemporaryDir iniDir;
        CHECK198(iniDir.isValid(), "198c: temp dir created");

        for (int iniVariant = 0; iniVariant < 2; ++iniVariant) {
            const QString iniPath = iniDir.filePath(QStringLiteral("fresh_en_%1.ini").arg(iniVariant));
            {
                QFile f(iniPath);
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                    // Variant 0: QSettings-style [%General], Variant 1: plain INI [General]
                    const QByteArray hdr = (iniVariant == 0) ? "[%General]\n" : "[General]\n";
                    f.write(hdr);
                    f.write("Language=en\nTabbedWorkspaceView=true\nWorkspaceLayoutMode=tabbed\n");
                    f.close();
                }
            }
            qputenv("TORIGRAPH_SETTINGS_INI", iniPath.toLocal8Bit());

            for (const QString &style : { QStringLiteral("ribbon"), QStringLiteral("gui_1_0_0") }) {
                AppWinGuard198 app(new ApplicationWindow());
                ApplicationWindow *w = app.w;
                CHECK198(w != nullptr, "198c: ApplicationWindow created");
                if (!w)
                    continue;
                w->setUiStyleByName(style, false);
                pump198(40);

                CHECK198(w->appLanguage == QLatin1String("en"),
                         "198c(var=" << iniVariant << ", " << style.toStdString()
                                     << "): started in EN, got '" << w->appLanguage.toStdString()
                                     << "'");

                Table *tSrc = w->newTable(QStringLiteral("T_Src"), 3, 2);
                CHECK198(tSrc != nullptr, "198c: T_Src created");
                if (tSrc) {
                    w->activateSubWindow(tSrc);
                    pump198(20);
                    w->closeActiveWindow();
                    pump198(50);

                    QAction *actUndo = w->findChild<QAction *>(QStringLiteral("actionUndo"),
                                                               Qt::FindDirectChildrenOnly);
                    CHECK198(actUndo && actUndo->isEnabled(), "198c: actionUndo enabled");
                    if (actUndo) {
                        const QString actText = actUndo->text();
                        const QString actTip = actUndo->toolTip();
                        CHECK198(actText.contains(QStringLiteral("untitled"))
                                         && !actText.contains(QString::fromUtf8("\xE7\x84\xA1\xE9\xA1\x8C")),
                                 "198c(" << style.toStdString()
                                         << "): actionUndo->text() has 'untitled' and no '無題', got '"
                                         << actText.toStdString() << "'");
                        CHECK198(actTip.contains(QStringLiteral("untitled"))
                                         && !actTip.contains(QString::fromUtf8("\xE7\x84\xA1\xE9\xA1\x8C")),
                                 "198c(" << style.toStdString()
                                         << "): actionUndo->toolTip() has 'untitled' and no '無題', got '"
                                         << actTip.toStdString() << "'");
                    }
                    if (QToolButton *undoBtn = findUndoToolButton198(w, style)) {
                        const QString btnTip = undoBtn->toolTip();
                        const QString btnAcc = undoBtn->accessibleName();
                        CHECK198(btnTip.contains(QStringLiteral("untitled"))
                                         && !btnTip.contains(QString::fromUtf8("\xE7\x84\xA1\xE9\xA1\x8C")),
                                 "198c(" << style.toStdString()
                                         << "): UndoBtn toolTip has 'untitled' and no '無題', got '"
                                         << btnTip.toStdString() << "'");
                        CHECK198(btnAcc.contains(QStringLiteral("untitled"))
                                         && !btnAcc.contains(QString::fromUtf8("\xE7\x84\xA1\xE9\xA1\x8C")),
                                 "198c(" << style.toStdString()
                                         << "): UndoBtn accessibleName has 'untitled' and no '無題', got '"
                                         << btnAcc.toStdString() << "'");
                    }
                }
            }
        }
        // Also verify switching JA -> EN updates fresh unmodified project name cleanly
        {
            const QString jaIniPath = iniDir.filePath(QStringLiteral("fresh_ja.ini"));
            {
                QSettings seed(jaIniPath, QSettings::IniFormat);
                seed.setValue(QStringLiteral("/General/Language"), QStringLiteral("ja"));
                seed.sync();
            }
            qputenv("TORIGRAPH_SETTINGS_INI", jaIniPath.toLocal8Bit());
            AppWinGuard198 app(new ApplicationWindow());
            ApplicationWindow *w = app.w;
            if (w) {
                w->switchToEnglish();
                pump198(30);
                Table *tSrc = w->newTable(QStringLiteral("T_Src"), 3, 2);
                if (tSrc) {
                    w->activateSubWindow(tSrc);
                    w->closeActiveWindow();
                    pump198(40);
                    QAction *actUndo = w->findChild<QAction *>(QStringLiteral("actionUndo"),
                                                               Qt::FindDirectChildrenOnly);
                    CHECK198(actUndo && actUndo->text().contains(QStringLiteral("untitled"))
                                     && !actUndo->text().contains(QString::fromUtf8("\xE7\x84\xA1\xE9\xA1\x8C")),
                             "198c(JA->EN): actionUndo->text() updated to 'untitled', got '"
                                     << (actUndo ? actUndo->text().toStdString() : "") << "'");
                }
            }
        }

        if (prevIni.isEmpty())
            qunsetenv("TORIGRAPH_SETTINGS_INI");
        else
            qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
    }

    if (g198Failures == 0)
        std::cout << "[PASS] Suite 198\n";
    else
        std::cerr << "[FAIL] Suite 198: " << g198Failures << " failure(s)\n";
    return g198Failures;
}

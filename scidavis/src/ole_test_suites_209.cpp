/***************************************************************************
    File                 : ole_test_suites_209.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 209 (#815 #1 & #815 #3):
                           1) #815 #1: In torigraph (ribbon) mode, live language
                              switching (JA -> EN -> JA) must NOT invoke
                              populateMatrixMenu(mat) to overwrite Matrix
                              action_set_formula's Alt+Q shortcut with Ctrl+Q,
                              and Alt+Q must keep opening MatrixValuesDialog
                              (including after prior origin-mode visits with
                              multiple Matrix windows).
                           2) #815 #3: In origin (gui_1_0_0) mode, live language
                              switching (JA -> EN -> JA and EN -> JA -> EN) must
                              preserve Graph Ctrl+Y (actionShowFitDialog,
                              Qt::WindowShortcut) opening FitDialog, keep
                              actionRedo on Ctrl+Shift+Z (even when canRedo),
                              keep Table/Matrix Ctrl+Q uncollided across
                              multiple matrices, and keep Ctrl+Alt+G / F12.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "GuiEventRecorder.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "future/matrix/future_Matrix.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeySequence>
#include <QShortcut>
#include <QUndoStack>

#include <iostream>

namespace {

int g209Failures = 0;

#define CHECK209(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 209 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g209Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump209(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard209
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard209(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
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
            pump209(50);
        }
    }
    ~AppWinGuard209()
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

QJsonObject callRpc209(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 20901;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

bool replayShortcut209(ApplicationWindow *app, QWidget *target, int qtKey,
                       Qt::KeyboardModifiers mods)
{
    if (!app || !target)
        return false;
    QApplication::setActiveWindow(app);
    target->setFocus(Qt::OtherFocusReason);
    pump209(20);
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
    opt.settleMs = 45;
    opt.shortcuts = true;
    const GuiReplayResult res = GuiEventRecorder::replay(app, rec, opt);
    pump209(45);
    return res.ok;
}

QAction *findAct209(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name)) : nullptr;
}

int countMatrixActionsWithShortcut209(Matrix *mat, const QKeySequence &seq)
{
    if (!mat || !mat->view())
        return 0;
    int count = 0;
    for (QAction *a : mat->view()->actions()) {
        if (a && a->shortcut() == seq)
            ++count;
    }
    return count;
}

QAction *findMatrixFormulaAction209(Matrix *mat)
{
    if (!mat)
        return nullptr;
    if (QAction *byName = mat->findChild<QAction *>(QStringLiteral("OriginActMatrixFormula")))
        return byName;
    if (mat->view()) {
        for (QAction *a : mat->view()->actions()) {
            if (!a)
                continue;
            if (a->objectName() == QLatin1String("OriginActMatrixFormula")
                || a->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q)
                || a->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q))
                return a;
        }
    }
    return nullptr;
}

void closeVisibleMatrixValuesDialog209(ApplicationWindow *w, Matrix *mat)
{
    if (mat) {
        if (QDialog *dlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"))) {
            dlg->close();
            pump209(30);
        }
    }
    if (w) {
        QApplication::setActiveWindow(w);
        pump209(20);
    }
}

FitDialog *findVisibleFitDialog209(ApplicationWindow *w)
{
    if (w) {
        for (FitDialog *fd : w->findChildren<FitDialog *>()) {
            if (fd && fd->isVisible())
                return fd;
        }
    }
    for (QWidget *tlw : QApplication::topLevelWidgets()) {
        if (FitDialog *fd = qobject_cast<FitDialog *>(tlw)) {
            if (fd->isVisible())
                return fd;
        }
    }
    return nullptr;
}

void closeVisibleFitDialogs209(ApplicationWindow *w)
{
    if (w) {
        for (FitDialog *fd : w->findChildren<FitDialog *>()) {
            if (fd)
                fd->close();
        }
    }
    for (QWidget *tlw : QApplication::topLevelWidgets()) {
        if (FitDialog *fd = qobject_cast<FitDialog *>(tlw))
            fd->close();
    }
    pump209(35);
    if (w) {
        QApplication::setActiveWindow(w);
        pump209(20);
    }
}

Table *createSampleTable209(ApplicationWindow *w)
{
    Table *t1 = w->newTable(QStringLiteral("T1"), 5, 2);
    if (!t1)
        return nullptr;
    t1->setColName(0, QStringLiteral("X"));
    t1->setColName(1, QStringLiteral("Y"));
    for (int r = 0; r < 5; ++r) {
        t1->setCell(r, 0, double(r + 1));
        t1->setCell(r, 1, double((r + 1) * 2));
    }
    return t1;
}

MultiLayer *createGraphWithCurve209(ApplicationWindow *w, PythonAutomationServer &srv,
                                    const QString &name = QStringLiteral("G-UI"))
{
    callRpc209(srv, QStringLiteral("plot.xy"),
               QJsonObject{ { QStringLiteral("table"), QStringLiteral("T1") },
                            { QStringLiteral("x_col"), QStringLiteral("X") },
                            { QStringLiteral("y_cols"), QJsonArray{ QStringLiteral("Y") } },
                            { QStringLiteral("graph_name"), name } });
    pump209(40);
    return qobject_cast<MultiLayer *>(w->window(name));
}

} // namespace

int runSuite209R15LiveI18nShortcutsFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 209: R15 Live JA<->EN Shortcut Fixes (#815 #1, #815 #3) ===\n";
    g209Failures = 0;

    // ------------------------------------------------------------------
    // 1. #815 #1: torigraph (ribbon) mode live JA -> EN -> JA must NOT
    //    overwrite Matrix Alt+Q (action_set_formula) with Ctrl+Q, nor
    //    unhide Origin-only actionManageDialogThemes.
    // ------------------------------------------------------------------
    {
        AppWinGuard209 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK209(w != nullptr, "1: ApplicationWindow created");
        if (w) {
            w->switchToJapanese();
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            pump209(40);

            PythonAutomationServer srv(w);
            Matrix *m1 = w->newMatrix(QStringLiteral("M_UI"), 4, 4);
            Matrix *m2 = w->newMatrix(QStringLiteral("M_UI_2"), 4, 4);
            CHECK209(m1 && m2, "1: Matrices created");
            if (m1 && m2) {
                w->activateSubWindow(m1);
                pump209(35);

                QAction *actCloseAll = findAct209(w, "actionCloseAllWindows");
                QAction *actThemes = findAct209(w, "actionManageDialogThemes");
                QAction *f1 = findMatrixFormulaAction209(m1);
                QAction *f2 = findMatrixFormulaAction209(m2);
                CHECK209(actCloseAll && actCloseAll->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                         "1: actionCloseAllWindows owns Ctrl+Q in torigraph JA");
                CHECK209(!actThemes || !actThemes->isVisible(),
                         "1: actionManageDialogThemes hidden in torigraph JA");
                CHECK209(f1 && f1->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M1 formula has Alt+Q in torigraph JA");
                CHECK209(f2 && f2->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M2 formula has Alt+Q in torigraph JA");

                // Replay Alt+Q in JA -> opens MatrixValuesDialog
                CHECK209(replayShortcut209(w, m1->view() ? m1->view() : static_cast<QWidget *>(m1),
                                           Qt::Key_Q, Qt::AltModifier),
                         "1: Alt+Q replay in torigraph JA ok");
                QDialog *dlgJa = m1->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
                CHECK209(dlgJa && dlgJa->isVisible(),
                         "1: MatrixValuesDialog opened via Alt+Q in torigraph JA");
                closeVisibleMatrixValuesDialog209(w, m1);

                // Live JA -> EN switch via RPC (same path as Python client app.set_language)
                QJsonObject langEn =
                        callRpc209(srv, QStringLiteral("app.set_language"),
                                   QJsonObject{ { QStringLiteral("language"), QStringLiteral("en") } });
                CHECK209(langEn.contains(QStringLiteral("result")),
                         "1: app.set_language('en') succeeded");
                pump209(50);

                f1 = findMatrixFormulaAction209(m1);
                f2 = findMatrixFormulaAction209(m2);
                CHECK209(f1 && f1->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M1 formula STILL has Alt+Q after JA->EN");
                CHECK209(f2 && f2->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M2 formula STILL has Alt+Q after JA->EN");
                CHECK209(countMatrixActionsWithShortcut209(m1, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 0,
                         "1: M1 has no Ctrl+Q action in torigraph EN");
                CHECK209(actCloseAll && actCloseAll->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                         "1: actionCloseAllWindows retains Ctrl+Q in torigraph EN");
                CHECK209(!actThemes || !actThemes->isVisible(),
                         "1: actionManageDialogThemes stays hidden in torigraph EN");

                CHECK209(replayShortcut209(w, m1->view() ? m1->view() : static_cast<QWidget *>(m1),
                                           Qt::Key_Q, Qt::AltModifier),
                         "1: Alt+Q replay in torigraph EN ok");
                QDialog *dlgEn = m1->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
                CHECK209(dlgEn && dlgEn->isVisible(),
                         "1: MatrixValuesDialog opened via Alt+Q in torigraph EN");
                closeVisibleMatrixValuesDialog209(w, m1);

                // Live EN -> JA switch
                w->switchToLanguage(QStringLiteral("ja"));
                pump209(50);
                CHECK209(f1 && f1->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M1 formula retains Alt+Q after EN->JA");
                CHECK209(replayShortcut209(w, m1->view() ? m1->view() : static_cast<QWidget *>(m1),
                                           Qt::Key_Q, Qt::AltModifier),
                         "1: Alt+Q replay after EN->JA ok");
                QDialog *dlgJa2 = m1->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
                CHECK209(dlgJa2 && dlgJa2->isVisible(),
                         "1: MatrixValuesDialog opened via Alt+Q after EN->JA");
                closeVisibleMatrixValuesDialog209(w, m1);

                // Visit origin mode across BOTH matrices, then return to torigraph and switch JA->EN
                w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
                w->activateSubWindow(m1);
                pump209(35);
                w->activateSubWindow(m2);
                pump209(35);
                CHECK209(countMatrixActionsWithShortcut209(m1, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 0,
                         "1: Origin mode cleared Ctrl+Q on non-active M1 when M2 active");
                CHECK209(countMatrixActionsWithShortcut209(m2, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 1,
                         "1: Origin mode gave Ctrl+Q to active M2");

                w->setUiStyleByName(QStringLiteral("ribbon"), false);
                w->activateSubWindow(m1);
                pump209(35);
                w->switchToLanguage(QStringLiteral("en"));
                pump209(40);
                f1 = findMatrixFormulaAction209(m1);
                f2 = findMatrixFormulaAction209(m2);
                CHECK209(f1 && f1->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M1 formula restored to Alt+Q after origin->torigraph + JA->EN");
                CHECK209(f2 && f2->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q),
                         "1: M2 formula restored to Alt+Q after origin->torigraph + JA->EN");
                CHECK209(replayShortcut209(w, m1->view() ? m1->view() : static_cast<QWidget *>(m1),
                                           Qt::Key_Q, Qt::AltModifier),
                         "1: Alt+Q replay on M1 after origin->torigraph ok");
                QDialog *dlgAfterOrigin =
                        m1->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
                CHECK209(dlgAfterOrigin && dlgAfterOrigin->isVisible(),
                         "1: MatrixValuesDialog opened via Alt+Q after origin->torigraph");
                closeVisibleMatrixValuesDialog209(w, m1);
            }
        }
    }

    // ------------------------------------------------------------------
    // 2. #815 #3: origin (gui_1_0_0) mode live JA -> EN -> JA and
    //    EN -> JA -> EN preserves Graph Ctrl+Y (FitDialog), Redo
    //    Ctrl+Shift+Z (including when canRedo == true), Ctrl+Alt+G, F12,
    //    and Table/Matrix Ctrl+Q without ambiguity.
    // ------------------------------------------------------------------
    for (const QString &startLang : { QStringLiteral("ja"), QStringLiteral("en") }) {
        const QString midLang =
                (startLang == QLatin1String("ja")) ? QStringLiteral("en") : QStringLiteral("ja");
        const std::string tag = startLang.toStdString();

        AppWinGuard209 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK209(w != nullptr, "2(" << tag << "): ApplicationWindow created");
        if (!w)
            continue;

        w->switchToLanguage(startLang);
        w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
        pump209(45);

        PythonAutomationServer srv(w);
        Table *t1 = createSampleTable209(w);
        MultiLayer *g1 = createGraphWithCurve209(w, srv, QStringLiteral("G-UI"));
        CHECK209(t1 && g1, "2(" << tag << "): T1 and G-UI created");
        if (!t1 || !g1)
            continue;

        QAction *actFit = findAct209(w, "actionShowFitDialog");
        QAction *actRedo = findAct209(w, "actionRedo");
        QAction *actNewGraph = findAct209(w, "actionNewGraph");
        QAction *actCurves = findAct209(w, "actionShowCurvesDialog");
        QAction *actThemes = findAct209(w, "actionManageDialogThemes");
        QAction *actColProps = findAct209(w, "OriginActColProperties");
        CHECK209(actFit && actRedo && actNewGraph && actCurves,
                 "2(" << tag << "): Core graph/edit actions exist");
        if (!actFit || !actRedo || !actNewGraph || !actCurves)
            continue;

        // Also make an undoable + undone edit on T1 so canRedo == true, verifying
        // actionRedo keeps Ctrl+Shift+Z while actionShowFitDialog owns Ctrl+Y.
        t1->setCell(0, 1, 99.0);
        pump209(25);
        w->undo();
        pump209(25);

        w->activateSubWindow(g1);
        pump209(35);

        auto verifyOriginGraphShortcuts = [&](const char *phase) {
            CHECK209(actFit->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Y),
                     "2(" << tag << ", " << phase << "): actionShowFitDialog has Ctrl+Y");
            CHECK209(actFit->shortcutContext() == Qt::WindowShortcut,
                     "2(" << tag << ", " << phase << "): actionShowFitDialog uses WindowShortcut");
            CHECK209(actFit->isEnabled(),
                     "2(" << tag << ", " << phase << "): actionShowFitDialog is enabled");
            CHECK209(actRedo->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z),
                     "2(" << tag << ", " << phase << "): actionRedo keeps Ctrl+Shift+Z");
            CHECK209(actRedo->shortcutContext() == Qt::WindowShortcut,
                     "2(" << tag << ", " << phase << "): actionRedo uses WindowShortcut");
            CHECK209(actNewGraph->shortcut() == QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_G),
                     "2(" << tag << ", " << phase << "): actionNewGraph keeps Ctrl+Alt+G");
            CHECK209(actCurves->shortcut() == QKeySequence(Qt::Key_F12),
                     "2(" << tag << ", " << phase << "): actionShowCurvesDialog keeps F12");
            CHECK209(!actThemes || actThemes->isVisible(),
                     "2(" << tag << ", " << phase << "): actionManageDialogThemes visible in origin");
            CHECK209(actColProps && actColProps->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                     "2(" << tag << ", " << phase << "): OriginActColProperties retains Ctrl+Q on non-Matrix");

            CHECK209(replayShortcut209(w, g1, Qt::Key_Y, Qt::ControlModifier),
                     "2(" << tag << ", " << phase << "): Ctrl+Y replay on G-UI ok");
            FitDialog *fd = findVisibleFitDialog209(w);
            CHECK209(fd != nullptr && fd->isVisible(),
                     "2(" << tag << ", " << phase << "): FitDialog opened via Ctrl+Y");
            closeVisibleFitDialogs209(w);
            w->activateSubWindow(g1);
            pump209(25);
        };

        verifyOriginGraphShortcuts("initial");

        // First live switch: startLang -> midLang via RPC
        QJsonObject r1 = callRpc209(srv, QStringLiteral("app.set_language"),
                                    QJsonObject{ { QStringLiteral("language"), midLang } });
        CHECK209(r1.contains(QStringLiteral("result")),
                 "2(" << tag << "): switch to midLang succeeded");
        pump209(50);
        verifyOriginGraphShortcuts("after-switch-1");

        // Second live switch: midLang -> startLang via RPC
        QJsonObject r2 = callRpc209(srv, QStringLiteral("app.set_language"),
                                    QJsonObject{ { QStringLiteral("language"), startLang } });
        CHECK209(r2.contains(QStringLiteral("result")),
                 "2(" << tag << "): switch back to startLang succeeded");
        pump209(50);
        verifyOriginGraphShortcuts("after-switch-2");

        // Verify Table vs Matrix Ctrl+Q routing and live language switch in origin mode
        w->activateSubWindow(t1);
        pump209(35);
        CHECK209(actColProps && actColProps->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                 "2(" << tag << "): Table active -> OriginActColProperties owns Ctrl+Q");

        Matrix *m1 = w->newMatrix(QStringLiteral("M_ORIG_1"), 3, 3);
        Matrix *m2 = w->newMatrix(QStringLiteral("M_ORIG_2"), 3, 3);
        CHECK209(m1 && m2, "2(" << tag << "): Origin matrices created");
        if (m1 && m2) {
            w->activateSubWindow(m1);
            pump209(35);
            CHECK209(!actColProps || actColProps->shortcut().isEmpty(),
                     "2(" << tag << "): Matrix active -> OriginActColProperties cleared");
            CHECK209(countMatrixActionsWithShortcut209(m1, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 1,
                     "2(" << tag << "): Active M1 owns Ctrl+Q in origin");
            CHECK209(countMatrixActionsWithShortcut209(m2, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 0,
                     "2(" << tag << "): Inactive M2 has no Ctrl+Q in origin");

            w->switchToLanguage(midLang);
            pump209(45);
            CHECK209(countMatrixActionsWithShortcut209(m1, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 1,
                     "2(" << tag << "): M1 keeps Ctrl+Q after language switch");
            CHECK209(countMatrixActionsWithShortcut209(m2, QKeySequence(Qt::CTRL | Qt::Key_Q)) == 0,
                     "2(" << tag << "): M2 stays without Ctrl+Q after language switch");
            CHECK209(replayShortcut209(w, m1->view() ? m1->view() : static_cast<QWidget *>(m1),
                                       Qt::Key_Q, Qt::ControlModifier),
                     "2(" << tag << "): Ctrl+Q replay on M1 in origin ok");
            QDialog *mdlg = m1->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
            CHECK209(mdlg && mdlg->isVisible(),
                     "2(" << tag << "): MatrixValuesDialog opened via Ctrl+Q in origin");
            closeVisibleMatrixValuesDialog209(w, m1);

            // Switch back to Graph G-UI and confirm Ctrl+Y still opens FitDialog
            w->activateSubWindow(g1);
            pump209(35);
            verifyOriginGraphShortcuts("after-matrix-return");
        }
    }

    std::cout << "=== Suite 209 finished with " << g209Failures << " failure(s) ===\n";
    return g209Failures == 0 ? 0 : 1;
}

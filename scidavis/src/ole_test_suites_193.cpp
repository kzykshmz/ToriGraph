/***************************************************************************
    File                 : ole_test_suites_193.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 193 (#604 / #607):
                           (a) Ribbon Tabbed View Tab [X] CloseButton and Ctrl+F4
                               on freshly plotted Graph route through closeActiveWindow
                               and push WindowDeleteUndoCommand
                           (b) Exhaustive JA -> EN & fresh-EN sweep for TableView,
                               MultiLayer, actionPageZoom100, GuiEventRecorder,
                               LayoutLint, RibbonHeader*Btn, CommandWindow*,
                               OriginToolbar / OriginTb / OriginStatus / OriginWorksheetTabBar,
                               inactive tableMenu, and app.list_actions()
                           (c) Live-open MatrixValuesDialog LanguageChange JA -> EN
                           (d) ContextMenu_Matrix / ClassicMatrixMenu / OriginMenu_Matrix
                               mnemonic uniqueness in EN via gui.ui_lint
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "GuiEventRecorder.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/TableView.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMdiArea>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabBar>
#include <QToolButton>
#include <QWidgetAction>
#include <qwt_plot.h>
#include <qwt_plot_canvas.h>

#include <iostream>
#include <memory>

namespace {

int g193Failures = 0;

#define CHECK193(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 193" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g193Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump193(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars193(const QString &s)
{
    return s.contains(QRegularExpression(
            QStringLiteral("[\\x{3000}-\\x{30FF}\\x{4E00}-\\x{9FFF}\\x{FF00}-\\x{FFEF}]")));
}

struct AppWinGuard193
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard193(ApplicationWindow *ptr) : w(ptr)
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
            pump193(40);
        }
    }
    ~AppWinGuard193()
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

QJsonObject callRpc193(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 19301;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

QAbstractButton *findTabCloseButton193(QTabBar *tb, const QString &winName)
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

void clickWidget193(QWidget *btn)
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
    pump193(40);
}

bool sendShortcutViaReplay193(ApplicationWindow *app, QWidget *target, int qtKey,
                               Qt::KeyboardModifiers mods, QString *errOut = nullptr)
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
    if (errOut)
        *errOut = res.error;
    pump193(30);
    return res.ok;
}

bool hasWindowNamed193(ApplicationWindow *w, const QString &name)
{
    if (!w)
        return false;
    for (MyWidget *mw : w->windowsList()) {
        if (mw && mw->name() == name)
            return true;
    }
    return false;
}

MultiLayer *findGraphNamed193(ApplicationWindow *w, const QString &name)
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

QAction *findAct193(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr;
}

void collectMenuActions193(QMenu *menu, QList<QAction *> &out)
{
    if (!menu)
        return;
    for (QAction *a : menu->actions()) {
        if (!a || a->isSeparator())
            continue;
        out.append(a);
        if (QMenu *sub = a->menu())
            collectMenuActions193(sub, out);
    }
}

void checkOriginWidgetsNoJa193(ApplicationWindow *w, const char *tag)
{
    if (!w)
        return;
    const QList<QWidget *> allW = w->findChildren<QWidget *>();
    for (QWidget *cw : allW) {
        if (!cw)
            continue;
        const QString obj = cw->objectName();
        if (!obj.startsWith(QLatin1String("OriginToolbar"))
            && !obj.startsWith(QLatin1String("OriginTb"))
            && !obj.startsWith(QLatin1String("OriginStatus"))
            && obj != QLatin1String("OriginWorksheetTabBar")) {
            continue;
        }
        if ((obj == QLatin1String("OriginTbStd_UndoBtn")
             || obj == QLatin1String("OriginTbStd_RedoBtn"))
            && (cw->accessibleName().startsWith(QLatin1String("Undo "))
                || cw->accessibleName().startsWith(QLatin1String("Redo ")))) {
            continue;
        }
        CHECK193(!hasJapaneseChars193(cw->windowTitle()) && !hasJapaneseChars193(cw->toolTip())
                         && !hasJapaneseChars193(cw->accessibleName()),
                 tag << ": Origin widget has JA obj='" << obj.toStdString()
                     << "' acc='" << cw->accessibleName().toStdString()
                     << "' tip='" << cw->toolTip().toStdString() << "'");
        for (QAbstractButton *btn : cw->findChildren<QAbstractButton *>()) {
            if (!btn)
                continue;
            const QString bObj = btn->objectName();
            if ((bObj == QLatin1String("OriginTbStd_UndoBtn")
                 || bObj == QLatin1String("OriginTbStd_RedoBtn"))
                && (btn->accessibleName().startsWith(QLatin1String("Undo "))
                    || btn->accessibleName().startsWith(QLatin1String("Redo ")))) {
                continue;
            }
            CHECK193(!hasJapaneseChars193(btn->text()) && !hasJapaneseChars193(btn->toolTip())
                             && !hasJapaneseChars193(btn->accessibleName()),
                     tag << ": Origin button has JA parent='" << obj.toStdString()
                         << "' btn='" << bObj.toStdString()
                         << "' text='" << btn->text().toStdString()
                         << "' acc='" << btn->accessibleName().toStdString()
                         << "' tip='" << btn->toolTip().toStdString() << "'");
        }
        for (QAction *act : cw->findChildren<QAction *>()) {
            if (!act || act->isSeparator())
                continue;
            CHECK193(!hasJapaneseChars193(act->text()) && !hasJapaneseChars193(act->toolTip()),
                     tag << ": Origin QAction has JA parent='" << obj.toStdString()
                         << "' act='" << act->objectName().toStdString()
                         << "' text='" << act->text().toStdString()
                         << "' tip='" << act->toolTip().toStdString() << "'");
        }
        for (QMenu *menu : cw->findChildren<QMenu *>()) {
            QList<QAction *> mActs;
            collectMenuActions193(menu, mActs);
            for (QAction *act : mActs) {
                CHECK193(!hasJapaneseChars193(act->text()) && !hasJapaneseChars193(act->toolTip()),
                         tag << ": Origin menu action has JA parent='" << obj.toStdString()
                             << "' menu='" << menu->objectName().toStdString()
                             << "' text='" << act->text().toStdString() << "'");
            }
        }
    }
}

bool isIntentionalJaAction193(const QString &obj, const QString &text)
{
    if (obj == QLatin1String("actionLangJapanese")
        || obj == QLatin1String("actionLanguageMenu")
        || obj == QLatin1String("actionUndo")
        || obj == QLatin1String("actionRedo")) {
        return true;
    }
    if (obj.isEmpty()
        && (text.startsWith(QLatin1String("Undo ")) || text.startsWith(QLatin1String("Redo ")))) {
        return true;
    }
    if (text.contains(QStringLiteral("日本語 (Japanese)"))
        || text.contains(QStringLiteral("Language (言語)"))) {
        return true;
    }
    return false;
}

} // namespace

int runSuite193R4UiI18nUndoFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 193: R4 TabClose/Ctrl+F4 Undo, JA->EN/Fresh-EN, MatrixDlg & Mnemonics ===\n";
    g193Failures = 0;

    // ------------------------------------------------------------------
    // (a) Ribbon Tabbed View: Tab [X] CloseButton AND Ctrl+F4 Undo on freshly plotted G1
    // ------------------------------------------------------------------
    {
        AppWinGuard193 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK193(w != nullptr, "a: ApplicationWindow created");
        if (w) {
            PythonAutomationServer srv(w);
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->setTabbedWorkspaceView(true);
            w->switchToJapanese();
            pump193(50);

            callRpc193(srv, QStringLiteral("table.create"),
                       QJsonObject{ { QStringLiteral("name"), QStringLiteral("T1") },
                                    { QStringLiteral("rows"), 4 },
                                    { QStringLiteral("cols"), 2 } });
            QJsonObject dataCols;
            dataCols[QStringLiteral("1")] = QJsonArray{ 1.0, 2.0, 3.0, 4.0 };
            dataCols[QStringLiteral("2")] = QJsonArray{ 2.0, 4.0, 6.0, 8.0 };
            callRpc193(srv, QStringLiteral("table.set_data_dict"),
                       QJsonObject{ { QStringLiteral("table"), QStringLiteral("T1") },
                                    { QStringLiteral("data"), dataCols } });
            const QJsonObject plotRes = callRpc193(
                    srv, QStringLiteral("plot.xy"),
                    QJsonObject{ { QStringLiteral("table"), QStringLiteral("T1") },
                                 { QStringLiteral("x_col"), 0 },
                                 { QStringLiteral("y_cols"), QJsonArray{ 1 } },
                                 { QStringLiteral("graph_name"), QStringLiteral("G1") },
                                 { QStringLiteral("style"), QStringLiteral("line_symbol") } });
            CHECK193(!plotRes.contains(QStringLiteral("error")), "a: plot.xy succeeded");
            pump193(60);

            MultiLayer *g1 = findGraphNamed193(w, QStringLiteral("G1"));
            CHECK193(g1 != nullptr, "a: G1 exists after plot.xy");

            // 1) Verify systemMenu + direct actions have NO active QKeySequence::Close shortcut
            if (g1) {
                auto checkNoCloseShortcut = [&](const QList<QAction *> &acts, const char *src) {
                    for (QAction *a : acts) {
                        if (!a || !a->isEnabled())
                            continue;
                        const QKeySequence ks = a->shortcut();
                        const bool isCloseKey =
                                QKeySequence::keyBindings(QKeySequence::Close).contains(ks)
                                || ks == QKeySequence(Qt::CTRL | Qt::Key_F4)
                                || ks == QKeySequence(Qt::CTRL | Qt::Key_W);
                        CHECK193(!isCloseKey,
                                 "a: " << src << " still has enabled close shortcut: "
                                       << a->text().toStdString());
                    }
                };
                if (QMenu *sysMenu = g1->systemMenu())
                    checkNoCloseShortcut(sysMenu->actions(), "systemMenu");
                checkNoCloseShortcut(g1->actions(), "MyWidget::actions");
            }

            // 2) Immediate Tab [X] CloseButton click -> Undo restores G1
            QMdiArea *ws = w->findChild<QMdiArea *>();
            QTabBar *wsTabBar =
                    ws ? ws->findChild<QTabBar *>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
            CHECK193(wsTabBar != nullptr, "a: direct workspace QTabBar found");
            QAbstractButton *closeBtn = findTabCloseButton193(wsTabBar, QStringLiteral("G1"));
            CHECK193(closeBtn != nullptr, "a: G1 Tab [X] CloseButton found");
            if (closeBtn) {
                clickWidget193(closeBtn);
                pump193(60);
                CHECK193(!hasWindowNamed193(w, QStringLiteral("G1")),
                         "a: G1 closed after Tab [X] click");
                QAction *undoAct = findAct193(w, "actionUndo");
                CHECK193(undoAct && undoAct->isEnabled(),
                         "a: Undo enabled after Tab [X] click on G1");
                if (undoAct && undoAct->isEnabled()) {
                    undoAct->trigger();
                    pump193(60);
                }
                CHECK193(hasWindowNamed193(w, QStringLiteral("G1")),
                         "a: G1 restored after Undo of Tab [X]");
            }

            // 3) Ctrl+F4 with focus on child plot canvas inside G1 -> Undo restores G1
            g1 = findGraphNamed193(w, QStringLiteral("G1"));
            if (g1) {
                w->activateSubWindow(g1);
                pump193(40);
                QWidget *focusTarget = g1;
                if (QWidget *canvas = g1->findChild<QwtPlotCanvas *>())
                    focusTarget = canvas;
                focusTarget->setFocus();
                pump193(30);

                QString err;
                const bool sent = sendShortcutViaReplay193(w, focusTarget, Qt::Key_F4,
                                                            Qt::ControlModifier, &err);
                CHECK193(sent, "a: Ctrl+F4 replay succeeded: " << err.toStdString());
                pump193(60);
                CHECK193(!hasWindowNamed193(w, QStringLiteral("G1")),
                         "a: G1 closed after Ctrl+F4");
                QAction *undoAct = findAct193(w, "actionUndo");
                CHECK193(undoAct && undoAct->isEnabled(),
                         "a: Undo enabled after Ctrl+F4 on G1");
                if (undoAct && undoAct->isEnabled()) {
                    undoAct->trigger();
                    pump193(60);
                }
                CHECK193(hasWindowNamed193(w, QStringLiteral("G1")),
                         "a: G1 restored after Undo of Ctrl+F4");
            }
        }
    }

    // ------------------------------------------------------------------
    // (b), (c), (d): Exhaustive JA -> EN sweep, live MatrixValuesDialog,
    //                and ContextMenu_Matrix / ClassicMatrixMenu / OriginMenu_Matrix mnemonics
    // ------------------------------------------------------------------
    {
        AppWinGuard193 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK193(w != nullptr, "b: ApplicationWindow created");
        if (w) {
            PythonAutomationServer srv(w);

            // Start in Ribbon + JA so RibbonHeader*Btn, CommandWindow*, Table, MultiLayer,
            // GuiEventRecorder, LayoutLint, actionPageZoom100 are initialized in JA
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->switchToJapanese();
            pump193(50);

            Table *tbl = w->newTable(QStringLiteral("T1"), 4, 2);
            CHECK193(tbl != nullptr, "b: T1 created");
            if (tbl) {
                for (int r = 0; r < 4; ++r) {
                    tbl->setCell(r, 0, double(r + 1));
                    tbl->setCell(r, 1, double((r + 1) * 5));
                }
                tbl->setColPlotDesignation(0, SciDAVis::X);
                tbl->setColPlotDesignation(1, SciDAVis::Y);
            }
            MultiLayer *ml = w->newGraph(QStringLiteral("G1"));
            CHECK193(ml != nullptr, "b: G1 created");
            if (ml && tbl) {
                if (Graph *g = ml->activeGraph()) {
                    g->insertCurve(tbl, tbl->colName(0), tbl->colName(1), Graph::LineSymbols);
                    g->updatePlot();
                }
            }
            Matrix *mat = w->newMatrix(QStringLiteral("M1"), 3, 3);
            CHECK193(mat != nullptr, "b: M1 created");

            // Also build Origin UI in JA so OriginStyleToolbars / OriginStyleUiManager /
            // OriginWorksheetTabBar have JA strings before switching JA -> EN
            w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
            pump193(50);

            // Switch active window away from Table (to G1), then switch JA -> EN to test
            // inactive tableMenu cleanup & Origin toolbar retranslation
            if (ml) {
                w->activateSubWindow(ml);
                pump193(40);
            }

            // (c) Open MatrixValuesDialog while still in JA, verify JA, then switch JA -> EN live
            if (mat) {
                w->activateSubWindow(mat);
                pump193(40);
                mat->showMatrixValuesDialog();
                pump193(50);
                QDialog *dlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
                CHECK193(dlg != nullptr && dlg->isVisible(),
                         "c: MatrixValuesDialog opened and visible in JA");
                if (dlg) {
                    CHECK193(hasJapaneseChars193(dlg->windowTitle()),
                             "c: MatrixValuesDialog initially has JA title in JA mode: '"
                                     << dlg->windowTitle().toStdString() << "'");

                    // Switch JA -> EN while dialog is open & visible!
                    w->switchToEnglish();
                    pump193(60);

                    CHECK193(!hasJapaneseChars193(dlg->windowTitle())
                                     && !hasJapaneseChars193(dlg->accessibleName()),
                             "c: MatrixValuesDialog title/acc leaked JA after JA->EN: title='"
                                     << dlg->windowTitle().toStdString() << "'");
                    for (QWidget *cw : dlg->findChildren<QWidget *>()) {
                        if (!cw)
                            continue;
                        CHECK193(!hasJapaneseChars193(cw->windowTitle())
                                         && !hasJapaneseChars193(cw->toolTip())
                                         && !hasJapaneseChars193(cw->accessibleName()),
                                 "c: MatrixValuesDialog child leaked JA widget='"
                                         << cw->objectName().toStdString()
                                         << "' acc='" << cw->accessibleName().toStdString()
                                         << "' tip='" << cw->toolTip().toStdString() << "'");
                        if (auto *lbl = qobject_cast<QLabel *>(cw)) {
                            CHECK193(!hasJapaneseChars193(lbl->text()),
                                     "c: MatrixValuesDialog QLabel leaked JA '"
                                             << lbl->objectName().toStdString() << "': '"
                                             << lbl->text().toStdString() << "'");
                        } else if (auto *btn = qobject_cast<QAbstractButton *>(cw)) {
                            CHECK193(!hasJapaneseChars193(btn->text()),
                                     "c: MatrixValuesDialog button leaked JA '"
                                             << btn->objectName().toStdString() << "': '"
                                             << btn->text().toStdString() << "'");
                        } else if (auto *gb = qobject_cast<QGroupBox *>(cw)) {
                            CHECK193(!hasJapaneseChars193(gb->title()),
                                     "c: MatrixValuesDialog QGroupBox leaked JA '"
                                             << gb->objectName().toStdString() << "': '"
                                             << gb->title().toStdString() << "'");
                        }
                    }
                    dlg->close();
                    pump193(40);
                }
            } else {
                w->switchToEnglish();
                pump193(60);
            }

            // (b) Check Origin widgets in EN after JA -> EN
            checkOriginWidgetsNoJa193(w, "b(Origin JA->EN)");

            // Check TableView buttons in EN (Symbol bar + hide button)
            if (tbl) {
                for (QAbstractButton *btn : tbl->findChildren<QAbstractButton *>()) {
                    if (!btn)
                        continue;
                    CHECK193(!hasJapaneseChars193(btn->text())
                                     && !hasJapaneseChars193(btn->toolTip())
                                     && !hasJapaneseChars193(btn->accessibleName()),
                             "b: TableView button leaked JA '"
                                     << btn->objectName().toStdString()
                                     << "' acc='" << btn->accessibleName().toStdString()
                                     << "' tip='" << btn->toolTip().toStdString() << "'");
                }
            }

            // Check MultiLayer buttons & QActions in EN
            if (ml) {
                for (QAbstractButton *btn : ml->findChildren<QAbstractButton *>()) {
                    if (!btn)
                        continue;
                    CHECK193(!hasJapaneseChars193(btn->text())
                                     && !hasJapaneseChars193(btn->toolTip())
                                     && !hasJapaneseChars193(btn->accessibleName()),
                             "b: MultiLayer button leaked JA '"
                                     << btn->objectName().toStdString()
                                     << "' acc='" << btn->accessibleName().toStdString()
                                     << "' tip='" << btn->toolTip().toStdString() << "'");
                    QMenu *bm = nullptr;
                    if (auto *tb = qobject_cast<QToolButton *>(btn))
                        bm = tb->menu();
                    else if (auto *pb = qobject_cast<QPushButton *>(btn))
                        bm = pb->menu();
                    if (bm) {
                        QList<QAction *> bActs;
                        collectMenuActions193(bm, bActs);
                        for (QAction *a : bActs) {
                            CHECK193(!hasJapaneseChars193(a->text())
                                             && !hasJapaneseChars193(a->toolTip()),
                                     "b: MultiLayer menu action leaked JA '"
                                             << a->text().toStdString() << "'");
                        }
                    }
                }
                for (QAction *a : ml->findChildren<QAction *>()) {
                    if (!a || a->isSeparator())
                        continue;
                    CHECK193(!hasJapaneseChars193(a->text()) && !hasJapaneseChars193(a->toolTip()),
                             "b: MultiLayer child QAction leaked JA '"
                                     << a->text().toStdString() << "'");
                }
            }

            // Switch to Ribbon while still checking JA -> EN propagation
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            pump193(50);

            // Check RibbonHeader*Btn & CommandWindow*
            for (const char *wName :
                 { "RibbonHeaderExplorerBtn", "RibbonHeaderInspectorBtn", "RibbonHeaderLogBtn",
                   "CommandWindowContainer", "CommandWindowOutput" }) {
                if (QWidget *rw = w->findChild<QWidget *>(QLatin1String(wName))) {
                    CHECK193(!hasJapaneseChars193(rw->windowTitle())
                                     && !hasJapaneseChars193(rw->toolTip())
                                     && !hasJapaneseChars193(rw->accessibleName()),
                             "b: Widget '" << wName << "' leaked JA acc='"
                                           << rw->accessibleName().toStdString()
                                           << "' tip='" << rw->toolTip().toStdString() << "'");
                }
            }

            // Check specific QActions called out in #604/#607
            for (const char *aName :
                 { "actionPageZoom100", "actionGuiRecordToggle", "actionGuiReplay",
                   "actionLayoutLintOverlay" }) {
                if (QAction *a = w->findChild<QAction *>(QLatin1String(aName))) {
                    CHECK193(!hasJapaneseChars193(a->text()) && !hasJapaneseChars193(a->toolTip()),
                             "b: Action '" << aName << "' leaked JA text='"
                                           << a->text().toStdString()
                                           << "' tip='" << a->toolTip().toStdString() << "'");
                }
            }

            // Check app.list_actions() has 0 JA leaks (excluding intentional language menu & Undo/Redo)
            const QJsonObject actRes = callRpc193(srv, QStringLiteral("app.list_actions"), QJsonObject());
            const QJsonArray actArr =
                    actRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("actions")).toArray();
            CHECK193(!actArr.isEmpty(), "b: app.list_actions returned non-empty list");
            for (const QJsonValue &v : actArr) {
                const QJsonObject ao = v.toObject();
                const QString obj = ao.value(QStringLiteral("objectName")).toString();
                const QString txt = ao.value(QStringLiteral("text")).toString();
                const QString tip = ao.value(QStringLiteral("toolTip")).toString();
                if (isIntentionalJaAction193(obj, txt))
                    continue;
                CHECK193(!hasJapaneseChars193(txt) && !hasJapaneseChars193(tip),
                         "b: app.list_actions JA leak obj='" << obj.toStdString()
                                                             << "' text='" << txt.toStdString()
                                                             << "' tip='" << tip.toStdString() << "'");
            }

            // (d) Check ContextMenu_Matrix + main/Origin Matrix menu mnemonic uniqueness in EN
            if (mat) {
                w->activateSubWindow(mat);
                pump193(40);
                // Verify future::Matrix actions & ContextMenu_Matrix use the resolved mnemonics
                bool foundDispFmt = false;
                bool foundImpImg = false;
                bool foundSetCoord = false;
                if (mat->d_future_matrix) {
                    QList<QAction *> fmActs = mat->d_future_matrix->findChildren<QAction *>();
                    std::unique_ptr<QMenu> ctxMenu(mat->d_future_matrix->createMatrixMenu());
                    collectMenuActions193(ctxMenu.get(), fmActs);
                    for (QAction *a : fmActs) {
                        if (!a)
                            continue;
                        const QString t = a->text();
                        CHECK193(t != QLatin1String("Set Display &Format"),
                                 "d: old colliding mnemonic 'Set Display &Format' still present");
                        if (t == QLatin1String("Set Displa&y Format"))
                            foundDispFmt = true;
                        if (t == QLatin1String("Im&port Image"))
                            foundImpImg = true;
                        if (t == QLatin1String("Set C&oordinates"))
                            foundSetCoord = true;
                    }
                }
                CHECK193(foundDispFmt && foundImpImg && foundSetCoord,
                         "d: Matrix actions carry updated mnemonics (disp="
                                 << foundDispFmt << ", img=" << foundImpImg
                                 << ", coord=" << foundSetCoord << ")");

                const QJsonObject lintRibbon = callRpc193(
                        srv, QStringLiteral("gui.ui_lint"),
                        QJsonObject{ { QStringLiteral("window"), QStringLiteral("main") },
                                     { QStringLiteral("check_mnemonics"), true },
                                     { QStringLiteral("check_context_menus"), true } });
                const QJsonObject lintResR = lintRibbon.value(QStringLiteral("result")).toObject();
                CHECK193(lintResR.value(QStringLiteral("problem_count")).toInt(-1) == 0,
                         "d: Ribbon gui.ui_lint(mnemonics+context_menus) problem_count==0, got "
                                 << lintResR.value(QStringLiteral("problem_count")).toInt(-1));

                w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
                pump193(50);
                w->activateSubWindow(mat);
                pump193(40);
                const QJsonObject lintOrigin = callRpc193(
                        srv, QStringLiteral("gui.ui_lint"),
                        QJsonObject{ { QStringLiteral("window"), QStringLiteral("main") },
                                     { QStringLiteral("check_mnemonics"), true },
                                     { QStringLiteral("check_context_menus"), true } });
                const QJsonObject lintResO = lintOrigin.value(QStringLiteral("result")).toObject();
                CHECK193(lintResO.value(QStringLiteral("problem_count")).toInt(-1) == 0,
                         "d: Origin gui.ui_lint(mnemonics+context_menus) problem_count==0, got "
                                 << lintResO.value(QStringLiteral("problem_count")).toInt(-1));
            }
        }
    }

    // ------------------------------------------------------------------
    // (b2) Fresh-EN Origin startup check (no JA session before Origin UI activation)
    // ------------------------------------------------------------------
    {
        AppWinGuard193 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK193(w != nullptr, "b2: fresh ApplicationWindow created");
        if (w) {
            w->switchToEnglish();
            pump193(40);
            w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
            pump193(50);
            Table *t = w->newTable(QStringLiteral("T1"), 3, 2);
            MultiLayer *g = w->newGraph(QStringLiteral("G1"));
            Q_UNUSED(t);
            Q_UNUSED(g);
            pump193(40);
            checkOriginWidgetsNoJa193(w, "b2(Fresh-EN Origin)");
        }
    }

    if (g193Failures == 0)
        std::cout << "[PASS] Suite 193\n";
    else
        std::cerr << "[FAIL] Suite 193: " << g193Failures << " failure(s)\n";
    return g193Failures;
}

/***************************************************************************
    File                 : ole_test_suites_190.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 190 (#573):
                           (a) Immediate Tab [X] CloseButton on freshly plotted
                               Graph in Ribbon Tabbed View pushes WindowDeleteUndoCommand
                               without requiring extra activate_window
                           (b) Exhaustive runtime JA -> EN sweep for TableView
                               column-role & symbol buttons (visible & collapsed),
                               explorerTabbedViewButton, QTabBar scroll buttons,
                               and MultiLayer popup/status/preset QActions
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "future/table/TableView.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMdiArea>
#include <QMenu>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QTabBar>
#include <QToolButton>
#include <iostream>

namespace {

int g190Failures = 0;

#define CHECK190(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 190" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g190Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump190(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars190(const QString &s)
{
    return s.contains(
            QRegularExpression(QStringLiteral("[\\x{3000}-\\x{30FF}\\x{4E00}-\\x{9FFF}\\x{FF00}-\\x{FFEF}]")));
}

struct AppWinGuard190
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard190(ApplicationWindow *ptr) : w(ptr)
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
            pump190(40);
        }
    }
    ~AppWinGuard190()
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

QJsonObject callRpc190(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 19001;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

QAbstractButton *findTabCloseButton190(QTabBar *tb, const QString &winName)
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

void clickWidget190(QWidget *btn)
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
    pump190(40);
}

bool hasWindowNamed190(ApplicationWindow *w, const QString &name)
{
    if (!w)
        return false;
    for (MyWidget *mw : w->windowsList()) {
        if (mw && mw->name() == name)
            return true;
    }
    return false;
}

MultiLayer *findGraphNamed190(ApplicationWindow *w, const QString &name)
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

QAction *findAct190(ApplicationWindow *w, const char *name)
{
    return w ? w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly) : nullptr;
}

void collectMenuActions190(QMenu *menu, QList<QAction *> &out)
{
    if (!menu)
        return;
    for (QAction *act : menu->actions()) {
        if (!act || act->isSeparator())
            continue;
        out.append(act);
        if (QMenu *sub = act->menu())
            collectMenuActions190(sub, out);
    }
}

} // namespace

int runSuite190AppWinUiFixes(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g190Failures = 0;
    std::cout << "=== Suite 190: Tab-Close Undo & Exhaustive JA->EN Retranslation ===\n";

    // -----------------------------------------------------------------------
    // 190a: Fresh Ribbon Tabbed View -> plot_xy -> immediate Tab [X] CloseButton
    //       WITHOUT extra activate_window must push WindowDeleteUndoCommand
    // -----------------------------------------------------------------------
    {
        AppWinGuard190 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK190(w != nullptr, "a: ApplicationWindow created");
        if (w) {
            w->switchToEnglish();
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->setTabbedWorkspaceView(true);
            pump190(40);

            PythonAutomationServer srv(w);
            QJsonObject newTblRes = callRpc190(
                    srv, QStringLiteral("table.create"),
                    QJsonObject{ { QStringLiteral("name"), QStringLiteral("T190") },
                                 { QStringLiteral("rows"), 5 },
                                 { QStringLiteral("cols"), 2 } });
            CHECK190(!newTblRes.contains(QStringLiteral("error")), "a: table.create succeeded");

            QJsonObject dataObj;
            dataObj[QStringLiteral("1")] = QJsonArray{ 1.0, 2.0, 3.0, 4.0, 5.0 };
            dataObj[QStringLiteral("2")] = QJsonArray{ 10.0, 20.0, 30.0, 40.0, 50.0 };
            QJsonObject setDataRes = callRpc190(
                    srv, QStringLiteral("table.set_data_dict"),
                    QJsonObject{ { QStringLiteral("table"), QStringLiteral("T190") },
                                 { QStringLiteral("data"), dataObj } });
            CHECK190(!setDataRes.contains(QStringLiteral("error")),
                     "a: table.set_data_dict succeeded");

            QJsonObject plotRes = callRpc190(
                    srv, QStringLiteral("plot.xy"),
                    QJsonObject{ { QStringLiteral("table"), QStringLiteral("T190") },
                                 { QStringLiteral("x_col"), 0 },
                                 { QStringLiteral("y_cols"), QJsonArray{ 1 } },
                                 { QStringLiteral("graph_name"), QStringLiteral("G1") },
                                 { QStringLiteral("style"), QStringLiteral("line_symbol") } });
            CHECK190(!plotRes.contains(QStringLiteral("error")), "a: plot.xy G1 succeeded");
            CHECK190(hasWindowNamed190(w, QStringLiteral("G1")), "a: G1 present after plot.xy");

            // Immediately click Tab [X] CloseButton WITHOUT calling activate_window!
            QMdiArea *ws = w->findChild<QMdiArea *>();
            QTabBar *tb = ws ? ws->findChild<QTabBar *>() : nullptr;
            QAbstractButton *closeBtn = findTabCloseButton190(tb, QStringLiteral("G1"));
            CHECK190(closeBtn != nullptr, "a: G1 QTabBar CloseButton found");
            if (closeBtn) {
                clickWidget190(closeBtn);
                CHECK190(!hasWindowNamed190(w, QStringLiteral("G1")),
                         "a: G1 closed after immediate Tab [X] click");

                QAction *actUndo = findAct190(w, "actionUndo");
                CHECK190(actUndo && actUndo->isEnabled(),
                         "a: actionUndo must be enabled after immediate Tab [X] close");
                CHECK190(actUndo && actUndo->text().contains(QStringLiteral("G1")),
                         "a: actionUndo text must reference G1, got '"
                                 << (actUndo ? actUndo->text().toStdString() : "<null>") << "'");
                if (actUndo && actUndo->isEnabled()) {
                    actUndo->trigger();
                    pump190(40);
                    MultiLayer *restored = findGraphNamed190(w, QStringLiteral("G1"));
                    CHECK190(restored != nullptr,
                             "a: Undo restored G1 after immediate Tab [X] close");
                    CHECK190(restored && restored->activeGraph()
                                     && restored->activeGraph()->curves() == 1,
                             "a: Restored G1 retains its plotted curve");
                }
            }

            // Also verify direct multilayerPlot -> immediate Tab [X] close -> Undo
            Table *t1 = qobject_cast<Table *>(w->window(QStringLiteral("T190")));
            MultiLayer *g2 = t1
                    ? w->multilayerPlot(t1, QStringList() << t1->colName(1), Graph::Scatter)
                    : nullptr;
            CHECK190(g2 != nullptr, "a: direct multilayerPlot created G2");
            if (g2) {
                const QString g2Name = g2->name();
                QAbstractButton *closeBtn2 = findTabCloseButton190(tb, g2Name);
                CHECK190(closeBtn2 != nullptr, "a: G2 QTabBar CloseButton found");
                if (closeBtn2) {
                    clickWidget190(closeBtn2);
                    CHECK190(!hasWindowNamed190(w, g2Name), "a: G2 closed via Tab [X]");
                    QAction *actUndo = findAct190(w, "actionUndo");
                    CHECK190(actUndo && actUndo->isEnabled() && actUndo->text().contains(g2Name),
                             "a: actionUndo references G2, got '"
                                     << (actUndo ? actUndo->text().toStdString() : "<null>") << "'");
                    if (actUndo && actUndo->isEnabled()) {
                        actUndo->trigger();
                        pump190(40);
                        CHECK190(findGraphNamed190(w, g2Name) != nullptr,
                                 "a: Undo restored G2 after Tab [X] close");
                    }
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // 190b: Exhaustive runtime JA -> EN sweep across TableView role & symbol
    //       buttons (visible & collapsed), explorerTabbedViewButton, QTabBar
    //       scroll buttons, and MultiLayer popup/status/preset QActions
    // -----------------------------------------------------------------------
    {
        AppWinGuard190 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK190(w != nullptr, "b: ApplicationWindow created");
        if (w) {
            w->switchToJapanese();
            w->setUiStyleByName(QStringLiteral("ribbon"), false);
            w->setTabbedWorkspaceView(true);
            pump190(40);

            Table *tbl = w->newTable(QStringLiteral("T190_Lang"), 4, 2);
            MultiLayer *ml = w->newGraph(QStringLiteral("G190_Lang"));
            // Create extra tabs so QTabBar ScrollLeftButton / ScrollRightButton exist & activate
            for (int i = 0; i < 12; ++i)
                w->newTable(QStringLiteral("T190_Extra_%1").arg(i), 2, 2);
            CHECK190(tbl != nullptr && ml != nullptr, "b: Table and MultiLayer created");
            if (tbl && ml) {
                w->activateSubWindow(tbl);
                pump190(40);

                // Verify JA baseline first
                auto *roleX = tbl->findChild<QToolButton *>(QStringLiteral("WorksheetRoleXBtn"));
                auto *roleY = tbl->findChild<QToolButton *>(QStringLiteral("WorksheetRoleYBtn"));
                auto *roleYErr =
                        tbl->findChild<QToolButton *>(QStringLiteral("WorksheetRoleYErrBtn"));
                auto *symBtn0 = tbl->findChild<QToolButton *>(QStringLiteral("TableDescSymBtn_0"));
                auto *symSub = tbl->findChild<QToolButton *>(QStringLiteral("TableDescSymBtn_9"));
                auto *symSup = tbl->findChild<QToolButton *>(QStringLiteral("TableDescSymBtn_10"));
                auto *explorerTabBtn =
                        w->findChild<QToolButton *>(QStringLiteral("explorerTabbedViewButton"));
                auto *mlAddBtn =
                        ml->findChild<QToolButton *>(QStringLiteral("MultiLayerAddLayerButton"));
                auto *mlStatusPill =
                        ml->findChild<QToolButton *>(QStringLiteral("MultiLayerStatusPill"));

                CHECK190(roleX && hasJapaneseChars190(roleX->toolTip())
                                 && hasJapaneseChars190(roleX->accessibleName()),
                         "b: JA WorksheetRoleXBtn must be Japanese");
                CHECK190(roleY && hasJapaneseChars190(roleY->toolTip())
                                 && hasJapaneseChars190(roleY->accessibleName()),
                         "b: JA WorksheetRoleYBtn must be Japanese");
                CHECK190(roleYErr && hasJapaneseChars190(roleYErr->toolTip())
                                 && hasJapaneseChars190(roleYErr->accessibleName()),
                         "b: JA WorksheetRoleYErrBtn must be Japanese");
                CHECK190(symBtn0 && hasJapaneseChars190(symBtn0->toolTip())
                                 && hasJapaneseChars190(symBtn0->accessibleName()),
                         "b: JA collapsed TableDescSymBtn_0 must be Japanese");
                CHECK190(symSub && hasJapaneseChars190(symSub->toolTip()),
                         "b: JA collapsed TableDescSymBtn_9 (sub) must be Japanese");
                CHECK190(symSup && hasJapaneseChars190(symSup->toolTip()),
                         "b: JA collapsed TableDescSymBtn_10 (sup) must be Japanese");
                CHECK190(explorerTabBtn && hasJapaneseChars190(explorerTabBtn->text())
                                 && hasJapaneseChars190(explorerTabBtn->toolTip()),
                         "b: JA explorerTabbedViewButton must be Japanese");

                QList<QAction *> jaMlActs;
                if (mlAddBtn)
                    collectMenuActions190(mlAddBtn->menu(), jaMlActs);
                if (mlStatusPill)
                    collectMenuActions190(mlStatusPill->menu(), jaMlActs);
                int jaMlCount = 0;
                for (QAction *a : jaMlActs) {
                    if (hasJapaneseChars190(a->text()))
                        ++jaMlCount;
                }
                CHECK190(jaMlActs.size() >= 25 && jaMlCount >= 20,
                         "b: JA MultiLayer popup/status menus must have Japanese actions (total="
                                 << jaMlActs.size() << ", ja=" << jaMlCount << ")");

                // Switch JA -> EN at runtime
                w->switchToEnglish();
                pump190(60);

                // 1) TableView column-role buttons (visible & hidden)
                const char *roleBtnNames[] = {
                    "WorksheetRoleXBtn",    "WorksheetRoleYBtn", "WorksheetRoleYErrBtn",
                    "WorksheetRoleXErrBtn", "WorksheetRoleZBtn", "WorksheetRoleLabelBtn",
                    "WorksheetRoleNoneBtn", "WorksheetQuickFxColBtn", "WorksheetQuickFxFuncBtn",
                    "WorksheetQuickAddColumnBtn", "WorksheetQuickToolsBtn"
                };
                for (const char *bn : roleBtnNames) {
                    auto *b = tbl->findChild<QToolButton *>(QLatin1String(bn));
                    CHECK190(b != nullptr, "b: TableView button '" << bn << "' exists");
                    if (b) {
                        CHECK190(!hasJapaneseChars190(b->text())
                                         && !hasJapaneseChars190(b->toolTip())
                                         && !hasJapaneseChars190(b->accessibleName()),
                                 "b: EN TableView button '" << bn << "' still has JA: text='"
                                         << b->text().toStdString() << "' tip='"
                                         << b->toolTip().toStdString() << "' acc='"
                                         << b->accessibleName().toStdString() << "'");
                    }
                }
                if (auto *fxEdit =
                            tbl->findChild<QLineEdit *>(QStringLiteral("WorksheetQuickFormulaEdit"))) {
                    CHECK190(!hasJapaneseChars190(fxEdit->placeholderText())
                                     && !hasJapaneseChars190(fxEdit->toolTip())
                                     && !hasJapaneseChars190(fxEdit->accessibleName()),
                             "b: EN WorksheetQuickFormulaEdit has JA");
                }

                // 2) TableView formula/symbol helper buttons (both collapsed & expanded)
                for (int si = 0; si < 11; ++si) {
                    auto *sb = tbl->findChild<QToolButton *>(
                            QStringLiteral("TableDescSymBtn_%1").arg(si));
                    CHECK190(sb != nullptr, "b: TableDescSymBtn_" << si << " exists");
                    if (sb) {
                        CHECK190(!hasJapaneseChars190(sb->toolTip())
                                         && !hasJapaneseChars190(sb->accessibleName()),
                                 "b: EN collapsed TableDescSymBtn_" << si << " has JA: tip='"
                                         << sb->toolTip().toStdString() << "' acc='"
                                         << sb->accessibleName().toStdString() << "'");
                    }
                }
                // Expand control tabs and re-verify visible TableDescSymBtn_*
                tbl->toggleControlTabBar();
                pump190(30);
                for (int si = 0; si < 11; ++si) {
                    auto *sb = tbl->findChild<QToolButton *>(
                            QStringLiteral("TableDescSymBtn_%1").arg(si));
                    if (sb) {
                        CHECK190(!hasJapaneseChars190(sb->toolTip())
                                         && !hasJapaneseChars190(sb->accessibleName()),
                                 "b: EN expanded TableDescSymBtn_" << si << " has JA");
                    }
                }

                // 3) explorerTabbedViewButton & explorer action buttons
                const char *expBtnNames[] = { "explorerTabbedViewButton",
                                              "explorerNewFolderButton",
                                              "explorerNewTableButton",
                                              "explorerNewGraphButton" };
                for (const char *eb : expBtnNames) {
                    auto *b = w->findChild<QToolButton *>(QLatin1String(eb));
                    CHECK190(b != nullptr, "b: Explorer button '" << eb << "' exists");
                    if (b) {
                        CHECK190(!hasJapaneseChars190(b->text())
                                         && !hasJapaneseChars190(b->toolTip())
                                         && !hasJapaneseChars190(b->accessibleName()),
                                 "b: EN Explorer button '" << eb << "' has JA: text='"
                                         << b->text().toStdString() << "' tip='"
                                         << b->toolTip().toStdString() << "' acc='"
                                         << b->accessibleName().toStdString() << "'");
                    }
                }

                // 4) QTabBar ScrollLeftButton / ScrollRightButton across ALL QTabBars under w
                const QList<QTabBar *> tabBars = w->findChildren<QTabBar *>();
                CHECK190(!tabBars.isEmpty(), "b: QTabBars found under ApplicationWindow");
                for (QTabBar *tabBar : tabBars) {
                    if (!tabBar)
                        continue;
                    if (auto *lb = tabBar->findChild<QAbstractButton *>(
                                QStringLiteral("ScrollLeftButton"))) {
                        CHECK190(!hasJapaneseChars190(lb->accessibleName())
                                         && !hasJapaneseChars190(lb->toolTip())
                                         && lb->accessibleName() == QStringLiteral("Scroll Left"),
                                 "b: EN QTabBar ScrollLeftButton stale: acc='"
                                         << lb->accessibleName().toStdString() << "' tip='"
                                         << lb->toolTip().toStdString() << "'");
                    }
                    if (auto *rb = tabBar->findChild<QAbstractButton *>(
                                QStringLiteral("ScrollRightButton"))) {
                        CHECK190(!hasJapaneseChars190(rb->accessibleName())
                                         && !hasJapaneseChars190(rb->toolTip())
                                         && rb->accessibleName() == QStringLiteral("Scroll Right"),
                                 "b: EN QTabBar ScrollRightButton stale: acc='"
                                         << rb->accessibleName().toStdString() << "' tip='"
                                         << rb->toolTip().toStdString() << "'");
                    }
                }

                // 5) All MultiLayer QActions (addMenu + statusMenu + moreMenu + direct actions)
                QList<QAction *> enMlActs;
                if (mlAddBtn)
                    collectMenuActions190(mlAddBtn->menu(), enMlActs);
                if (mlStatusPill)
                    collectMenuActions190(mlStatusPill->menu(), enMlActs);
                CHECK190(enMlActs.size() >= 25,
                         "b: EN MultiLayer menu action count >= 25, got " << enMlActs.size());
                for (QAction *a : enMlActs) {
                    CHECK190(!hasJapaneseChars190(a->text())
                                     && !hasJapaneseChars190(a->toolTip()),
                             "b: EN MultiLayer menu QAction still has JA: '"
                                     << a->text().toStdString() << "'");
                }
                for (QAction *a : ml->findChildren<QAction *>()) {
                    if (!a || a->isSeparator())
                        continue;
                    CHECK190(!hasJapaneseChars190(a->text())
                                     && !hasJapaneseChars190(a->toolTip()),
                             "b: EN MultiLayer child QAction still has JA: '"
                                     << a->text().toStdString() << "'");
                }
                if (mlAddBtn) {
                    CHECK190(!hasJapaneseChars190(mlAddBtn->toolTip())
                                     && !hasJapaneseChars190(mlAddBtn->accessibleName()),
                             "b: EN MultiLayerAddLayerButton has JA");
                }

                // Round-trip EN -> JA check
                w->switchToJapanese();
                pump190(40);
                CHECK190(roleX && hasJapaneseChars190(roleX->accessibleName()),
                         "b: EN->JA WorksheetRoleXBtn returns to JA");
                CHECK190(symBtn0 && hasJapaneseChars190(symBtn0->accessibleName()),
                         "b: EN->JA TableDescSymBtn_0 returns to JA");
                CHECK190(explorerTabBtn && hasJapaneseChars190(explorerTabBtn->accessibleName()),
                         "b: EN->JA explorerTabbedViewButton returns to JA");
                QList<QAction *> rtMlActs;
                if (mlStatusPill)
                    collectMenuActions190(mlStatusPill->menu(), rtMlActs);
                int rtJaCount = 0;
                for (QAction *a : rtMlActs) {
                    if (hasJapaneseChars190(a->text()))
                        ++rtJaCount;
                }
                CHECK190(rtJaCount >= 15,
                         "b: EN->JA MultiLayer statusMenu returns to JA (ja=" << rtJaCount << ")");
            }
        }
    }

    if (g190Failures == 0)
        std::cout << "[PASS] Suite 190\n";
    else
        std::cerr << "[FAIL] Suite 190: " << g190Failures << " failure(s)\n";
    return g190Failures;
}

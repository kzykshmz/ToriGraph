/***************************************************************************
    File                 : ole_test_suites_207.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 207 (#787):
                           1) Table cell right-click context menu
                              (Table::showTableViewContextMenu: createSelectionMenu
                              + createTableMenu) has zero duplicate mnemonics in
                              both EN and JA across torigraph and origin UI styles
                              (action_clear_selection Alt+A vs action_add_column
                              Alt+O).
                           2) gui.ui_lint(check_context_menus=True) constructs and
                              lints ContextMenu_Table_Cell (createSelectionMenu +
                              createTableMenu) and catches no duplicates, and live
                              right-click popup QMenu passes gui.ui_lint(window=
                              "active", check_mnemonics=True).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMenu>
#include <QTableView>
#include <QTimer>

#include <iostream>
#include <memory>

namespace {

int g207Failures = 0;

#define CHECK207(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 207 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g207Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump207(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppWinGuard207
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard207(ApplicationWindow *ptr) : w(ptr)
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
            pump207(45);
        }
    }
    ~AppWinGuard207()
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

QJsonObject callRpc207(PythonAutomationServer *srv, int &rpcId, const QString &method,
                       const QJsonObject &params = QJsonObject())
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = ++rpcId;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv->handleRpcRequest(req);
}

QChar extractMnemonic207(const QString &raw)
{
    for (int i = 0; i + 1 < raw.size(); ++i) {
        if (raw.at(i) == QLatin1Char('&')) {
            if (raw.at(i + 1) == QLatin1Char('&')) {
                ++i;
                continue;
            }
            const QChar ch = raw.at(i + 1);
            if (ch.isLetterOrNumber())
                return ch.toUpper();
        }
    }
    return QChar();
}

void checkMenuUniqueMnemonics207(const QMenu *menu, const char *label)
{
    CHECK207(menu != nullptr, label << ": menu is null");
    if (!menu)
        return;
    QHash<QChar, QString> seen;
    for (QAction *act : menu->actions()) {
        if (!act || !act->isVisible() || act->isSeparator())
            continue;
        const QChar key = extractMnemonic207(act->text());
        if (!key.isNull()) {
            CHECK207(!seen.contains(key),
                     label << ": duplicate Alt+" << key.toLatin1() << " between '"
                           << seen.value(key).toStdString() << "' and '"
                           << act->text().toStdString() << "'");
            if (!seen.contains(key))
                seen.insert(key, act->text());
        }
        if (QMenu *sub = act->menu()) {
            const std::string subLabel = std::string(label) + " -> " + act->text().toStdString();
            checkMenuUniqueMnemonics207(sub, subLabel.c_str());
        }
    }
}

void checkLiveTableCellContextMenu207(ApplicationWindow *w, Table *tbl,
                                       PythonAutomationServer *srv, int &rpcId,
                                       bool expectJa, const char *tag)
{
    QTableView *grid = tbl->findChild<QTableView *>();
    CHECK207(grid != nullptr, tag << ": QTableView child missing");
    if (!grid)
        return;

    const QString wantClear =
            expectJa ? QString::fromUtf8("クリア(&A)") : QStringLiteral("Cle&ar");
    const QString wantAddCol =
            expectJa ? QString::fromUtf8("列を追加(&O)") : QStringLiteral("Add C&olumn");
    const QString oldAddCol =
            expectJa ? QString::fromUtf8("列を追加(&A)") : QStringLiteral("&Add Column");

    bool sawPopup = false;
    bool sawClear = false;
    bool sawAddCol = false;
    bool sawOldAddCol = false;
    bool activeLintClean = false;
    int activeProblemCount = -1;
    QString activeLintProblems;

    QTimer::singleShot(25, qApp, [&]() {
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!popup)
            return;
        sawPopup = true;
        for (QAction *act : popup->actions()) {
            if (!act || act->isSeparator())
                continue;
            const QString txt = act->text();
            if (txt == wantClear)
                sawClear = true;
            if (txt == wantAddCol)
                sawAddCol = true;
            if (txt == oldAddCol)
                sawOldAddCol = true;
        }
        checkMenuUniqueMnemonics207(popup, tag);

        const QJsonObject lintResp = callRpc207(
                srv, rpcId, QStringLiteral("gui.ui_lint"),
                QJsonObject { { QStringLiteral("window"), QStringLiteral("active") },
                              { QStringLiteral("check_mnemonics"), true },
                              { QStringLiteral("check_context_menus"), false } });
        const QJsonObject res = lintResp.value(QStringLiteral("result")).toObject();
        activeLintClean = res.value(QStringLiteral("clean")).toBool(false);
        activeProblemCount = res.value(QStringLiteral("problem_count")).toInt(-1);
        const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
        for (const QJsonValue &pv : probs) {
            activeLintProblems +=
                    pv.toObject().value(QStringLiteral("message")).toString() + QLatin1Char('\n');
        }
        popup->close();
    });

    // Safety timeout so a missed popup never blocks the nested QMenu::exec() loop.
    QTimer safetyTimer;
    safetyTimer.setSingleShot(true);
    QObject::connect(&safetyTimer, &QTimer::timeout, qApp, []() {
        if (QWidget *pop = QApplication::activePopupWidget())
            pop->close();
    });
    safetyTimer.start(2000);

    const QPoint localPt(24, 24);
    QContextMenuEvent ev(QContextMenuEvent::Mouse, localPt, grid->mapToGlobal(localPt));
    QApplication::sendEvent(grid, &ev);
    safetyTimer.stop();
    pump207(25);

    CHECK207(sawPopup, tag << ": live Table cell context menu popup did not open");
    CHECK207(sawClear, tag << ": live popup missing '" << wantClear.toStdString() << "'");
    CHECK207(sawAddCol, tag << ": live popup missing '" << wantAddCol.toStdString() << "'");
    CHECK207(!sawOldAddCol, tag << ": live popup still has colliding '"
                                << oldAddCol.toStdString() << "'");
    CHECK207(activeLintClean && activeProblemCount == 0,
             tag << ": active gui.ui_lint failed (clean=" << activeLintClean
                 << ", problem_count=" << activeProblemCount << "): "
                 << activeLintProblems.toStdString());
    Q_UNUSED(w);
}

} // namespace

int runSuite207R14TableContextMenuMnemonics(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g207Failures = 0;
    int rpcId = 20700;

    for (const QString &style : { QStringLiteral("torigraph"), QStringLiteral("origin") }) {
        AppWinGuard207 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.w;
        CHECK207(w != nullptr, "ApplicationWindow created");
        if (!w)
            continue;

        PythonAutomationServer *srv = w->pythonAutomationServer();
        CHECK207(srv != nullptr, "pythonAutomationServer() available");
        if (!srv)
            continue;

        w->setUiStyleByName(style, false);
        Table *tbl = w->newTable(QStringLiteral("Book207"), 4, 3);
        CHECK207(tbl != nullptr && tbl->d_future_table != nullptr,
                 style.toStdString() << ": Book207 created");
        if (!tbl || !tbl->d_future_table)
            continue;
        for (int r = 0; r < 4; ++r) {
            tbl->setCell(r, 0, double(r + 1));
            tbl->setCell(r, 1, double((r + 1) * 2));
        }

        // Also test with an open 2D Graph so populateAddToGraphMenu uses the "Add to <graph>" branch.
        MultiLayer *g1 = w->newGraph(QStringLiteral("Graph207"));
        CHECK207(g1 != nullptr, style.toStdString() << ": Graph207 created");

        w->activateSubWindow(tbl);
        w->customMenu(tbl);
        pump207(40);

        for (bool useJa : { false, true }) {
            const QString lang = useJa ? QStringLiteral("ja") : QStringLiteral("en");
            const QJsonObject langResp = callRpc207(
                    srv, rpcId, QStringLiteral("app.set_language"),
                    QJsonObject { { QStringLiteral("language"), lang } });
            CHECK207(!langResp.contains(QStringLiteral("error")),
                     style.toStdString() << " " << lang.toStdString() << ": set_language failed");
            pump207(45);

            w->activateSubWindow(tbl);
            pump207(30);

            const std::string tag = style.toStdString() + "_" + lang.toStdString();

            // 1. Direct menu APIs: combined cell, table, column, row, selection
            QMenu cellMenu;
            TableView::populateAddToGraphMenu(&cellMenu, tbl, tbl, true);
            cellMenu.addSeparator();
            tbl->d_future_table->createSelectionMenu(&cellMenu);
            cellMenu.addSeparator();
            tbl->d_future_table->createTableMenu(&cellMenu);
            checkMenuUniqueMnemonics207(&cellMenu, (tag + "_combined_cell").c_str());

            std::unique_ptr<QMenu> tblMenu(tbl->d_future_table->createTableMenu());
            std::unique_ptr<QMenu> colMenu(tbl->d_future_table->createColumnMenu());
            std::unique_ptr<QMenu> rowMenu(tbl->d_future_table->createRowMenu());
            std::unique_ptr<QMenu> selMenu(tbl->d_future_table->createSelectionMenu());
            checkMenuUniqueMnemonics207(tblMenu.get(), (tag + "_table").c_str());
            checkMenuUniqueMnemonics207(colMenu.get(), (tag + "_column").c_str());
            checkMenuUniqueMnemonics207(rowMenu.get(), (tag + "_row").c_str());
            checkMenuUniqueMnemonics207(selMenu.get(), (tag + "_selection").c_str());

            // 2. gui.ui_lint(window="main", check_mnemonics=True, check_context_menus=True)
            //    Now includes ContextMenu_Table_Cell (createSelectionMenu + createTableMenu).
            const QJsonObject mainLint = callRpc207(
                    srv, rpcId, QStringLiteral("gui.ui_lint"),
                    QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                                  { QStringLiteral("check_mnemonics"), true },
                                  { QStringLiteral("check_context_menus"), true } });
            const QJsonObject mainRes = mainLint.value(QStringLiteral("result")).toObject();
            const QJsonArray mainProbs = mainRes.value(QStringLiteral("problems")).toArray();
            if (!mainRes.value(QStringLiteral("clean")).toBool(false) || !mainProbs.isEmpty()) {
                for (const QJsonValue &pv : mainProbs) {
                    std::cerr << "  [207 main ui_lint " << tag << "] "
                              << pv.toObject().value(QStringLiteral("message")).toString().toStdString()
                              << std::endl;
                }
            }
            CHECK207(mainRes.value(QStringLiteral("clean")).toBool(false)
                             && mainRes.value(QStringLiteral("problem_count")).toInt(-1) == 0,
                     tag << ": main gui.ui_lint(check_context_menus=true) not clean");

            // 3. Live right-click Table cell context menu popup + gui.ui_lint(window="active")
            checkLiveTableCellContextMenu207(w, tbl, srv, rpcId, useJa, tag.c_str());
        }
    }

    if (g207Failures == 0)
        std::cout << "[PASS] Suite 207\n";
    else
        std::cerr << "[FAIL] Suite 207: " << g207Failures << " failure(s)\n";
    return g207Failures;
}

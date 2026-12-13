/***************************************************************************
    File                 : ole_test_suites_205.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 205 (#739 #1-#2):
                           1) Live JA <-> EN switch updates QDockWidgetTitleButton
                              (qt_dockwidget_floatbutton / qt_dockwidget_closebutton)
                              accessibleName and toolTip across all docks.
                           2) Live JA <-> EN switch updates future::Table project/column/
                              selection/row submenus (S&et Column(s) As, Fi&ll Selection
                              with) and app.list_actions() in both torigraph and origin
                              modes, including when a Graph is active or Table is closed.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "future/table/future_Table.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QMenu>

#include <iostream>
#include <memory>

namespace {

int g205Failures = 0;

#define CHECK205(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 205 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g205Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump205(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars205(const QString &s)
{
    for (const QChar ch : s) {
        const ushort u = ch.unicode();
        if ((u >= 0x3040 && u <= 0x30FF) || (u >= 0x4E00 && u <= 0x9FFF)
            || (u >= 0xFF65 && u <= 0xFF9F)) {
            return true;
        }
    }
    return false;
}

bool isIntentionalLangMenuAction205(const QString &name, const QString &text)
{
    if (name == QLatin1String("actionLangJapanese"))
        return true;
    if (text == QString::fromUtf8("Language (\xE8\xA8\x80\xE8\xAA\x9E)")
        || text == QString::fromUtf8("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E (Japanese)")) {
        return true;
    }
    return false;
}

struct AppWinGuard205
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard205(ApplicationWindow *ptr) : w(ptr)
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
            pump205(45);
        }
    }
    ~AppWinGuard205()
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

QJsonObject callRpc205(PythonAutomationServer *srv, int &rpcId, const QString &method,
                       const QJsonObject &params = QJsonObject())
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = ++rpcId;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    const QJsonObject resp = srv->handleRpcRequest(req);
    pump205(30);
    return resp;
}

void checkDockButtons205(ApplicationWindow *w, bool expectJa, const char *phase)
{
    const QString wantFloat =
            expectJa ? QString::fromUtf8("\xE3\x83\x95\xE3\x83\xAD\xE3\x83\xBC\xE3\x83\x88")
                     : QStringLiteral("Float");
    const QString wantClose =
            expectJa ? QString::fromUtf8("\xE9\x96\x89\xE3\x81\x98\xE3\x82\x8B")
                     : QStringLiteral("Close");

    int checkedFloat = 0;
    int checkedClose = 0;
    bool sawExplorer = false;
    bool sawLog = false;
    bool sawConsole = false;
    for (QDockWidget *dw : w->findChildren<QDockWidget *>()) {
        if (!dw)
            continue;
        const QString dockName = dw->objectName();
        if (dockName == QLatin1String("explorerWindow"))
            sawExplorer = true;
        else if (dockName == QLatin1String("logWindow"))
            sawLog = true;
        else if (dockName == QLatin1String("consoleWindow"))
            sawConsole = true;
        if (auto *floatBtn = dw->findChild<QAbstractButton *>(
                    QStringLiteral("qt_dockwidget_floatbutton"))) {
            ++checkedFloat;
            CHECK205(floatBtn->accessibleName() == wantFloat,
                     phase << ": " << dockName.toStdString() << " floatbutton accessibleName='"
                           << floatBtn->accessibleName().toStdString() << "' expected '"
                           << wantFloat.toStdString() << "'");
            CHECK205(floatBtn->toolTip() == wantFloat,
                     phase << ": " << dockName.toStdString() << " floatbutton toolTip='"
                           << floatBtn->toolTip().toStdString() << "' expected '"
                           << wantFloat.toStdString() << "'");
        }
        if (auto *closeBtn = dw->findChild<QAbstractButton *>(
                    QStringLiteral("qt_dockwidget_closebutton"))) {
            ++checkedClose;
            CHECK205(closeBtn->accessibleName() == wantClose,
                     phase << ": " << dockName.toStdString() << " closebutton accessibleName='"
                           << closeBtn->accessibleName().toStdString() << "' expected '"
                           << wantClose.toStdString() << "'");
            CHECK205(closeBtn->toolTip() == wantClose,
                     phase << ": " << dockName.toStdString() << " closebutton toolTip='"
                           << closeBtn->toolTip().toStdString() << "' expected '"
                           << wantClose.toStdString() << "'");
        }
    }
    CHECK205(sawExplorer && sawLog && sawConsole,
             phase << ": missing core dock widgets (explorer=" << sawExplorer << " log=" << sawLog
                   << " console=" << sawConsole << ")");
    CHECK205(checkedFloat >= 3 && checkedClose >= 3,
             phase << ": expected >=3 float/close dock buttons, checked " << checkedFloat << "/"
                   << checkedClose);
}

void checkSubmenusInMenu205(QMenu *menu, bool expectJa, const char *phase, int expectedCount = -1)
{
    if (!menu)
        return;
    int subCount = 0;
    for (QMenu *sub : menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (!sub)
            continue;
        const QString title = sub->title();
        const QString actText = sub->menuAction() ? sub->menuAction()->text() : QString();
        if (title.contains(QStringLiteral("Set Column"))
            || title.contains(QStringLiteral("Fill Selection"))
            || title.contains(QStringLiteral("et Column"))
            || title.contains(QStringLiteral("ll Selection"))
            || title.contains(QString::fromUtf8("\xE5\x88\x97\xE3\x81\xAE\xE5\xBD\xB9\xE5\x89\xB2"))
            || title.contains(QString::fromUtf8("\xE9\x81\xB8\xE6\x8A\x9E\xE7\xAF\x84\xE5\x9B\xB2"))) {
            ++subCount;
            if (expectJa) {
                CHECK205(hasJapaneseChars205(title) && hasJapaneseChars205(actText),
                         phase << ": submenu expected JA, got title='" << title.toStdString()
                               << "' act='" << actText.toStdString() << "'");
            } else {
                CHECK205(!hasJapaneseChars205(title) && !hasJapaneseChars205(actText),
                         phase << ": submenu leaked JA, got title='" << title.toStdString()
                               << "' act='" << actText.toStdString() << "'");
            }
        }
    }
    if (expectedCount >= 0) {
        CHECK205(subCount == expectedCount,
                 phase << ": expected " << expectedCount << " table submenus, got " << subCount);
    }
}

} // namespace

int runSuite205R11DockButtonAndTableSubmenuI18n(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g205Failures = 0;
    int rpcId = 20500;

    // ------------------------------------------------------------------
    // 1 & 2. Both torigraph and origin UI styles: JA -> EN -> JA
    // ------------------------------------------------------------------
    for (const QString &style : { QStringLiteral("torigraph"), QStringLiteral("origin") }) {
        AppWinGuard205 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.w;
        CHECK205(w != nullptr, "ApplicationWindow created");
        if (!w)
            continue;

        PythonAutomationServer *srv = w->pythonAutomationServer();
        CHECK205(srv != nullptr, "pythonAutomationServer() available");
        if (!srv)
            continue;

        w->switchToLanguage(QStringLiteral("ja"));
        w->setUiStyleByName(style, false);
        w->explorerWindow.show();
        w->logWindow.show();
        w->consoleWindow.show();
        pump205(50);

        Table *book1 = w->newTable(QStringLiteral("Book1"), 4, 2);
        CHECK205(book1 != nullptr && book1->d_future_table != nullptr,
                 style.toStdString() << ": Book1 created");
        if (!book1 || !book1->d_future_table)
            continue;
        book1->setCell(0, 0, 1.0);
        book1->setCell(0, 1, 2.0);
        book1->setCell(1, 0, 2.0);
        book1->setCell(1, 1, 4.0);
        w->activateSubWindow(book1);
        w->customMenu(book1);
        pump205(40);

        // Also create persistent selection / column / row menus to verify direct Table menu APIs
        std::unique_ptr<QMenu> selMenu(book1->d_future_table->createSelectionMenu());
        std::unique_ptr<QMenu> colMenu(book1->d_future_table->createColumnMenu());
        std::unique_ptr<QMenu> rowMenu(book1->d_future_table->createRowMenu());

        checkDockButtons205(w, true, "JA initial");
        checkSubmenusInMenu205(selMenu.get(), true, "JA selMenu", 1);
        checkSubmenusInMenu205(colMenu.get(), true, "JA colMenu", 2);
        checkSubmenusInMenu205(rowMenu.get(), true, "JA rowMenu", 1);

        // Activate a Graph2D so Book1 is NOT the active subwindow during JA -> EN switch
        MultiLayer *g1 = w->newGraph(QStringLiteral("G1"));
        CHECK205(g1 != nullptr, style.toStdString() << ": G1 created");
        if (g1) {
            w->activateSubWindow(g1);
            w->customMenu(g1);
            pump205(40);
        }

        // Live JA -> EN via app.set_language("en")
        const QJsonObject rEn = callRpc205(
                srv, rpcId, QStringLiteral("app.set_language"),
                QJsonObject { { QStringLiteral("language"), QStringLiteral("en") } });
        CHECK205(!rEn.contains(QStringLiteral("error"))
                         && rEn.value(QStringLiteral("result")).toObject().value(QStringLiteral("language")).toString()
                                 == QLatin1String("en"),
                 style.toStdString() << ": app.set_language('en') succeeded");
        pump205(50);

        checkDockButtons205(w, false, "EN after JA->EN");
        checkSubmenusInMenu205(selMenu.get(), false, "EN selMenu", 1);
        checkSubmenusInMenu205(colMenu.get(), false, "EN colMenu", 2);
        checkSubmenusInMenu205(rowMenu.get(), false, "EN rowMenu", 1);

        if (QMenu *classicTbl = w->findChild<QMenu *>(QStringLiteral("ClassicTableMenu")))
            checkSubmenusInMenu205(classicTbl, false, "EN ClassicTableMenu");
        if (QMenu *originCol = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Column")))
            checkSubmenusInMenu205(originCol, false, "EN OriginMenu_Column");
        if (QMenu *originWs = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet")))
            checkSubmenusInMenu205(originWs, false, "EN OriginMenu_Worksheet");

        // Verify app.list_actions() has zero JA action strings (excluding intentional Language entries)
        const QJsonObject listEn = callRpc205(srv, rpcId, QStringLiteral("app.list_actions"));
        const QJsonArray actsEn =
                listEn.value(QStringLiteral("result")).toObject().value(QStringLiteral("actions")).toArray();
        CHECK205(!actsEn.isEmpty(), style.toStdString() << ": app.list_actions() returned actions");
        for (const QJsonValue &v : actsEn) {
            const QJsonObject ao = v.toObject();
            const QString nm = ao.value(QStringLiteral("name")).toString();
            const QString txt = ao.value(QStringLiteral("text")).toString();
            if (isIntentionalLangMenuAction205(nm, txt))
                continue;
            CHECK205(!hasJapaneseChars205(txt),
                     style.toStdString() << ": app.list_actions() leaked JA action name='"
                                         << nm.toStdString() << "' text='" << txt.toStdString()
                                         << "'");
        }

        // Live EN -> JA back
        const QJsonObject rJa = callRpc205(
                srv, rpcId, QStringLiteral("app.set_language"),
                QJsonObject { { QStringLiteral("language"), QStringLiteral("ja") } });
        CHECK205(!rJa.contains(QStringLiteral("error"))
                         && rJa.value(QStringLiteral("result")).toObject().value(QStringLiteral("language")).toString()
                                 == QLatin1String("ja"),
                 style.toStdString() << ": app.set_language('ja') succeeded");
        pump205(50);

        checkDockButtons205(w, true, "JA after EN->JA");
        checkSubmenusInMenu205(selMenu.get(), true, "JA selMenu back", 1);
        checkSubmenusInMenu205(colMenu.get(), true, "JA colMenu back", 2);
        checkSubmenusInMenu205(rowMenu.get(), true, "JA rowMenu back", 1);
        if (style == QLatin1String("origin")) {
            if (QMenu *originCol = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Column")))
                checkSubmenusInMenu205(originCol, true, "JA OriginMenu_Column back", 2);
            if (QMenu *originWs = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet")))
                checkSubmenusInMenu205(originWs, true, "JA OriginMenu_Worksheet back", 2);
        }

        // Delete Book1 while G1 is active (and clear undo stack so Book1 is destroyed),
        // then switch JA -> EN: orphaned Origin/Table menus must also clear
        selMenu.reset();
        colMenu.reset();
        rowMenu.reset();
        w->deleteWindowByUser(book1);
        if (w->project() && w->project()->undoStack())
            w->project()->undoStack()->clear();
        pump205(40);
        callRpc205(srv, rpcId, QStringLiteral("app.set_language"),
                   QJsonObject { { QStringLiteral("language"), QStringLiteral("en") } });
        pump205(50);
        if (QMenu *originCol = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Column")))
            checkSubmenusInMenu205(originCol, false, "EN OriginMenu_Column after Book1 delete", 0);
        if (QMenu *originWs = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet")))
            checkSubmenusInMenu205(originWs, false, "EN OriginMenu_Worksheet after Book1 delete", 0);
        const QJsonObject listAfterDel = callRpc205(srv, rpcId, QStringLiteral("app.list_actions"));
        const QJsonArray actsAfterDel = listAfterDel.value(QStringLiteral("result"))
                                                .toObject()
                                                .value(QStringLiteral("actions"))
                                                .toArray();
        for (const QJsonValue &v : actsAfterDel) {
            const QJsonObject ao = v.toObject();
            const QString nm = ao.value(QStringLiteral("name")).toString();
            const QString txt = ao.value(QStringLiteral("text")).toString();
            if (isIntentionalLangMenuAction205(nm, txt))
                continue;
            CHECK205(!hasJapaneseChars205(txt),
                     style.toStdString()
                             << ": app.list_actions() after Book1 delete leaked JA action name='"
                             << nm.toStdString() << "' text='" << txt.toStdString() << "'");
        }
    }

    if (g205Failures == 0)
        std::cout << "[PASS] Suite 205: all R11 QDockWidget title-button and future::Table submenu i18n checks passed.\n";
    return g205Failures == 0 ? 0 : 1;
}

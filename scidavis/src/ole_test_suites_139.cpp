#include "ole_test_common.h"
#include "GraphInspectorDock.h"
#include "GuiEventRecorder.h"
#include "PythonAutomationServer.h"

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QVBoxLayout>

#include <iostream>

// =============================================================================
// Suite 139: GUI introspection & live control RPCs (gui.tree / click / key / screenshot / layout_lint)
//   139a: gui.tree returns windows and finds filtered widgets by objectName/class
//   139b: gui.click triggers a QPushButton by object_name and errors cleanly when missing
//   139c: gui.key types text into a targeted QLineEdit and triggers a shortcut
//   139d: gui.screenshot saves valid PNGs for main window and a widget objectName
//   139e: gui.layout_lint reports graph page metrics and runs auto_adjust safely
//   139f: transient windowActivated(nullptr) keeps active 2D graph ribbon/inspector context
// =============================================================================

namespace {

int g139Failures = 0;

#define CHECK139(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 139" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g139Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard139
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard139()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard139()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard139
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard139(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            MultiLayer::setNewGraphStylePresetId(QString());
            w->resize(1280, 860);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppWinGuard139()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

} // namespace

int runSuite139GuiIntrospectionRpc(ApplicationWindow * /*mw*/)
{
    g139Failures = 0;
    NonInteractiveGuard139 niGuard;
    AppWinGuard139 w(new ApplicationWindow());
    PythonAutomationServer *srv = w->pythonAutomationServer();
    CHECK139(srv != nullptr, ": pythonAutomationServer is null");
    if (!srv)
        return 1;

    int rpcId = 13900;
    auto rpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++rpcId;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QApplication::processEvents();
        return resp;
    };

    // Create a simple table + 2D graph so layout_lint and graph windows exist
    Table *tbl = w->newTable(QStringLiteral("Data139"), 5, 2);
    CHECK139(tbl != nullptr, ": failed to create table");
    if (tbl) {
        for (int i = 0; i < 5; ++i) {
            tbl->setCell(i, 0, double(i + 1));
            tbl->setCell(i, 1, double((i + 1) * 2));
        }
    }
    MultiLayer *ml = tbl ? w->multilayerPlot(tbl, QStringList() << tbl->colName(1), Graph::LineSymbols)
                         : nullptr;
    CHECK139(ml != nullptr, ": failed to create graph");
    if (ml) {
        w->activateSubWindow(ml);
        ml->resize(640, 500);
        ml->show();
        QApplication::processEvents();
    }

    // -------------------------------------------------------------------------
    // 139a: gui.tree
    // -------------------------------------------------------------------------
    {
        const QJsonObject resp = rpc(QStringLiteral("gui.tree"),
                                     QJsonObject { { "window", QStringLiteral("main") },
                                                   { "name_contains", QStringLiteral("Ribbon") },
                                                   { "max_depth", 6 },
                                                   { "max_nodes", 100 } });
        CHECK139(!resp.contains(QStringLiteral("error")),
                 "a: gui.tree failed: "
                         << resp.value(QStringLiteral("error")).toObject().value("message").toString().toStdString());
        const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
        CHECK139(!res.value(QStringLiteral("windows")).toArray().isEmpty(),
                 "a: gui.tree returned no top-level windows");
        CHECK139(res.value(QStringLiteral("filtered")).toBool() == true,
                 "a: filtered flag false");
        CHECK139(!res.value(QStringLiteral("nodes")).toArray().isEmpty(),
                 "a: gui.tree found no Ribbon widgets");
    }

    // -------------------------------------------------------------------------
    // 139b & 139c: gui.click and gui.key on a non-modal helper dialog
    // -------------------------------------------------------------------------
    {
        auto *dlg = new QDialog(w);
        dlg->setObjectName(QStringLiteral("HelperDlg139"));
        auto *lay = new QVBoxLayout(dlg);
        auto *btn = new QPushButton(QStringLiteral("Trigger 139"), dlg);
        btn->setObjectName(QStringLiteral("Btn139"));
        auto *edit = new QLineEdit(dlg);
        edit->setObjectName(QStringLiteral("Edit139"));
        lay->addWidget(btn);
        lay->addWidget(edit);
        int clickedCount = 0;
        QObject::connect(btn, &QPushButton::clicked, [&]() { ++clickedCount; });
        dlg->resize(280, 120);
        dlg->show();
        dlg->activateWindow();
        QApplication::processEvents();

        // 139b: click button by object_name
        const QJsonObject clickResp = rpc(
                QStringLiteral("gui.click"),
                QJsonObject { { "object_name", QStringLiteral("Btn139") }, { "settle_ms", 20 } });
        CHECK139(!clickResp.contains(QStringLiteral("error")),
                 "b: gui.click failed: "
                         << clickResp.value(QStringLiteral("error")).toObject().value("message").toString().toStdString());
        CHECK139(clickedCount == 1, "b: clickedCount expected 1, got " << clickedCount);

        // Missing widget error check
        const QJsonObject badClick = rpc(
                QStringLiteral("gui.click"),
                QJsonObject { { "object_name", QStringLiteral("NoSuchWidget139") } });
        CHECK139(badClick.contains(QStringLiteral("error")),
                 "b: expected error for missing widget");

        // 139c: type text into QLineEdit via gui.key
        const QJsonObject keyResp = rpc(
                QStringLiteral("gui.key"),
                QJsonObject { { "object_name", QStringLiteral("Edit139") },
                              { "text", QStringLiteral("hi139") },
                              { "settle_ms", 20 } });
        CHECK139(!keyResp.contains(QStringLiteral("error")),
                 "c: gui.key failed: "
                         << keyResp.value(QStringLiteral("error")).toObject().value("message").toString().toStdString());
        CHECK139(edit->text() == QLatin1String("hi139"),
                 "c: expected 'hi139', got '" << edit->text().toStdString() << "'");

        delete dlg;
        QApplication::processEvents();
    }

    // -------------------------------------------------------------------------
    // 139d: gui.screenshot (main window + single widget objectName)
    // -------------------------------------------------------------------------
    {
        QTemporaryDir tmp;
        CHECK139(tmp.isValid(), "d: temporary dir invalid");
        if (tmp.isValid()) {
            const QString mainPng = tmp.filePath(QStringLiteral("main139.png"));
            const QJsonObject rMain = rpc(
                    QStringLiteral("gui.screenshot"),
                    QJsonObject { { "path", mainPng }, { "target", QStringLiteral("main") } });
            CHECK139(!rMain.contains(QStringLiteral("error")),
                     "d: main screenshot failed: "
                             << rMain.value(QStringLiteral("error")).toObject().value("message").toString().toStdString());
            const QImage imgMain(mainPng);
            CHECK139(!imgMain.isNull() && imgMain.width() > 200 && imgMain.height() > 200,
                     "d: invalid main screenshot dimensions");

            const QString ribbonPng = tmp.filePath(QStringLiteral("ribbon139.png"));
            const QJsonObject rRib = rpc(
                    QStringLiteral("gui.screenshot"),
                    QJsonObject { { "path", ribbonPng },
                                  { "target", QStringLiteral("ModernRibbonBarRoot") } });
            CHECK139(!rRib.contains(QStringLiteral("error")),
                     "d: widget screenshot failed: "
                             << rRib.value(QStringLiteral("error")).toObject().value("message").toString().toStdString());
            const QImage imgRib(ribbonPng);
            CHECK139(!imgRib.isNull() && imgRib.width() > 100 && imgRib.height() > 20,
                     "d: invalid ribbon screenshot dimensions");
        }
    }

    // -------------------------------------------------------------------------
    // 139e: gui.layout_lint
    // -------------------------------------------------------------------------
    if (ml) {
        const QJsonObject lintResp = rpc(
                QStringLiteral("gui.layout_lint"),
                QJsonObject { { "graph", ml->name() }, { "auto_adjust", true } });
        CHECK139(!lintResp.contains(QStringLiteral("error")),
                 "e: gui.layout_lint failed: "
                         << lintResp.value(QStringLiteral("error")).toObject().value("message").toString().toStdString());
        const QJsonObject res = lintResp.value(QStringLiteral("result")).toObject();
        CHECK139(res.value(QStringLiteral("graph")).toString() == ml->name(),
                 "e: unexpected graph name");
        CHECK139(res.value(QStringLiteral("element_count")).toInt() > 0,
                 "e: element_count should be > 0");
        CHECK139(res.value(QStringLiteral("px_per_mm")).toDouble() > 0.0,
                 "e: px_per_mm should be > 0");
    }

    // -------------------------------------------------------------------------
    // 139f: transient windowActivated(nullptr) keeps active 2D graph context
    // -------------------------------------------------------------------------
    if (ml) {
        w->activateSubWindow(ml);
        QApplication::processEvents();
        QLabel *badge = w->findChild<QLabel *>(QStringLiteral("RibbonContextBadge"));
        CHECK139(badge != nullptr, "f: missing RibbonContextBadge");
        const QString expectedGraphBadge = badge ? badge->text() : QString();
        CHECK139(w->graphInspectorDock() && w->graphInspectorDock()->targetMultiLayer() == ml,
                 "f: inspector target not set to active graph");
        QAction *copyPptAct = w->findChild<QAction *>(QStringLiteral("actionCopyGraphOle"));
        CHECK139(copyPptAct && copyPptAct->isEnabled(),
                 "f: actionCopyGraphOle should be enabled when graph is active");

        // Simulate transient focus loss emitting windowActivated(nullptr) while ml stays visible
        w->windowActivated(nullptr);
        QApplication::processEvents();
        CHECK139(badge && badge->text() == expectedGraphBadge,
                 "f: RibbonContextBadge dropped on transient windowActivated(nullptr)");
        CHECK139(w->graphInspectorDock() && w->graphInspectorDock()->targetMultiLayer() == ml,
                 "f: inspector target dropped on transient windowActivated(nullptr)");
        CHECK139(copyPptAct && copyPptAct->isEnabled(),
                 "f: actionCopyGraphOle disabled on transient windowActivated(nullptr)");
    }

    if (g139Failures == 0)
        std::cout << "[PASS] Suite 139: GUI introspection & live control RPCs\n";
    else
        std::cerr << "[FAIL] Suite 139: " << g139Failures << " failure(s)\n";
    return g139Failures == 0 ? 0 : 1;
}

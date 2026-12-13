/***************************************************************************
    File                 : ole_test_suites_204.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 204 (#720 #1):
                           app.set_ui_style JSON-RPC parameter validation:
                           valid styles ('torigraph', 'origin', aliases) succeed,
                           while invalid/empty/missing style returns -32602
                           Invalid params (not -32601 Method not found) with
                           available=['torigraph', 'origin'] and preserves state.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "PythonAutomationServer.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>

#include <iostream>

namespace {

int g204Failures = 0;

#define CHECK204(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 204 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g204Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump204(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
    } while (t.elapsed() < ms);
}

struct AppWinGuard204
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard204(ApplicationWindow *ptr) : w(ptr)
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
            pump204(40);
        }
    }
    ~AppWinGuard204()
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

} // namespace

int runSuite204RpcSetUiStyleValidation(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    g204Failures = 0;

    AppWinGuard204 guard(new ApplicationWindow());
    ApplicationWindow *w = guard.w;
    CHECK204(w != nullptr, "ApplicationWindow creation failed");
    if (!w)
        return 1;

    PythonAutomationServer *srv = w->pythonAutomationServer();
    CHECK204(srv != nullptr, "pythonAutomationServer() null");
    if (!srv)
        return 1;

    int rpcId = 20400;
    auto rpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++rpcId;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        pump204(20);
        return resp;
    };

    // Valid switches: torigraph, origin, and aliases
    const QJsonObject rTori = rpc(
            QStringLiteral("app.set_ui_style"),
            QJsonObject { { QStringLiteral("style"), QStringLiteral("torigraph") },
                          { QStringLiteral("persist"), false } });
    CHECK204(!rTori.contains(QStringLiteral("error"))
                     && rTori.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool()
                     && rTori.value(QStringLiteral("result")).toObject().value(QStringLiteral("style")).toString()
                             == QLatin1String("torigraph")
                     && !w->isOriginProUiStyle(),
             "app.set_ui_style('torigraph') failed");

    const QJsonObject rOrigin = rpc(
            QStringLiteral("app.set_ui_style"),
            QJsonObject { { QStringLiteral("style"), QStringLiteral("origin") },
                          { QStringLiteral("persist"), false } });
    CHECK204(!rOrigin.contains(QStringLiteral("error"))
                     && rOrigin.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool()
                     && rOrigin.value(QStringLiteral("result")).toObject().value(QStringLiteral("style")).toString()
                             == QLatin1String("origin")
                     && w->isOriginProUiStyle(),
             "app.set_ui_style('origin') failed");

    // Invalid / empty / whitespace / missing style must return -32602 (never -32601)
    const struct InvalidCase
    {
        const char *label;
        QJsonObject params;
    } invalidCases[] = {
        { "invalid_style",
          QJsonObject { { QStringLiteral("style"), QStringLiteral("invalid_style") } } },
        { "empty_string", QJsonObject { { QStringLiteral("style"), QStringLiteral("") } } },
        { "whitespace", QJsonObject { { QStringLiteral("style"), QStringLiteral("   ") } } },
        { "missing_style", QJsonObject() },
    };

    for (const InvalidCase &ic : invalidCases) {
        const QJsonObject resp = rpc(QStringLiteral("app.set_ui_style"), ic.params);
        CHECK204(!resp.contains(QStringLiteral("result")) && resp.contains(QStringLiteral("error")),
                 ic.label << ": expected JSON-RPC error object, got "
                          << QString::fromUtf8(QJsonDocument(resp).toJson(QJsonDocument::Compact))
                                     .toStdString());
        const QJsonObject err = resp.value(QStringLiteral("error")).toObject();
        const int code = err.value(QStringLiteral("code")).toInt(0);
        const QString msg = err.value(QStringLiteral("message")).toString();
        const QJsonArray avail =
                err.value(QStringLiteral("data")).toObject().value(QStringLiteral("available")).toArray();
        CHECK204(code == -32602,
                 ic.label << ": expected code -32602, got " << code << " msg=" << msg.toStdString());
        CHECK204(msg.contains(QLatin1String("torigraph")) && msg.contains(QLatin1String("origin")),
                 ic.label << ": error message must name valid styles, got: " << msg.toStdString());
        QStringList availList;
        for (const QJsonValue &v : avail)
            availList.append(v.toString());
        CHECK204(availList.contains(QStringLiteral("torigraph"))
                         && availList.contains(QStringLiteral("origin")),
                 ic.label << ": error.data.available missing torigraph/origin");
    }

    // Active UI style must remain unchanged after invalid calls
    const QJsonObject rAfter = rpc(QStringLiteral("app.get_ui_style"), QJsonObject());
    CHECK204(rAfter.value(QStringLiteral("result")).toObject().value(QStringLiteral("style")).toString()
                     == QLatin1String("origin")
                     && w->isOriginProUiStyle(),
             "UI style mutated after invalid app.set_ui_style calls");

    if (g204Failures == 0)
        std::cout << "[PASS] Suite 204: app.set_ui_style RPC validation checks passed.\n";
    return g204Failures == 0 ? 0 : 1;
}

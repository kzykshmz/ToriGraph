/***************************************************************************
    File                 : ole_test_suites_188.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 188:
                           - RPC TCP & LocalPipe socket disconnect during
                             queued/in-flight processEvents() (no UAF)
                           - Table::load cell-product & <column>-count bounds
                             rejection + project rollback
                           - AutoUpdater::compareSemVer / parseSemVerInternal
                             64-bit integer overflow guard
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "AutoUpdater.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "future/lib/XmlStreamReader.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QPointer>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QXmlStreamWriter>

#include <functional>
#include <iostream>
#include <memory>

namespace {

int g188Failures = 0;

#define CHECK188(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 188" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g188Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump188(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool waitFor188(const std::function<bool()> &pred, int timeoutMs = 5000)
{
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < timeoutMs * kTestTimingScale)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
    return pred();
}

struct AppWinGuard188
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard188(ApplicationWindow *ptr) : w(ptr)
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
            w->resize(1024, 720);
            w->show();
            pump188(30);
        }
    }
    ~AppWinGuard188()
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
    operator ApplicationWindow *() const { return w; }
};

QString withAttr188(QString xml, const QString &attr, const QString &val)
{
    const QRegularExpression rx(QStringLiteral("%1=\"[^\"]*\"").arg(attr));
    xml.replace(rx, QStringLiteral("%1=\"%2\"").arg(attr, val));
    return xml;
}

QByteArray makeRpcLine188(int id, const QString &method, const QJsonObject &params = QJsonObject())
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = id;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n";
}

QJsonObject readTcpLine188(QTcpSocket *s, int ms = 5000)
{
    if (!waitFor188([s]() { return s->canReadLine(); }, ms))
        return QJsonObject();
    return QJsonDocument::fromJson(s->readLine().trimmed()).object();
}

QJsonObject readLocalLine188(QLocalSocket *s, int ms = 5000)
{
    if (!waitFor188([s]() { return s->canReadLine(); }, ms))
        return QJsonObject();
    return QJsonDocument::fromJson(s->readLine().trimmed()).object();
}

} // namespace

int runSuite188RpcDisconnectTableBoundsAndSemVer(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 188: RPC Disconnect UAF, Table::load Bounds & SemVer Overflow ===\n";
    g188Failures = 0;

    // -------------------------------------------------------------------------
    // 188a: RPC socket disconnect during queued/in-flight processEvents()
    // -------------------------------------------------------------------------
    {
        AppWinGuard188 w(new ApplicationWindow());
        CHECK188(w != nullptr, "a: ApplicationWindow creation failed");

        PythonAutomationServer srv(w);
        const QString pipeName = QStringLiteral("tg_suite188_%1")
                                         .arg(QCoreApplication::applicationPid());
        CHECK188(srv.startTcp(0, QHostAddress::LocalHost), "a: startTcp failed");
        CHECK188(srv.startLocalPipe(pipeName), "a: startLocalPipe failed");

        const quint16 port = srv.tcpPort();
        const QString token = srv.tcpAuthToken();
        CHECK188(port > 0 && !token.isEmpty(), "a: missing TCP port or token");

        int slowHookCalls = 0;
        std::function<void()> midCallDisconnect;
        srv.setCustomCommandHook(
                [&](const QString &method, const QJsonObject &, bool *handled) -> QJsonObject {
                    if (method != QStringLiteral("test.slow_disconnect"))
                        return QJsonObject();
                    *handled = true;
                    ++slowHookCalls;
                    // Simulate ImportOPJ::setStatusBarText pumping processEvents() while client
                    // drops the connection mid-RPC, followed by further processEvents() passes
                    // that previously triggered DeferredDelete on the live server socket.
                    for (int step = 0; step < 10; ++step) {
                        if (step == 2 && midCallDisconnect) {
                            midCallDisconnect();
                        }
                        w->setStatusBarText(QStringLiteral("Suite 188 step %1").arg(step));
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
                    }
                    return QJsonObject{ { QStringLiteral("ok"), true },
                                        { QStringLiteral("step"), 10 } };
                });

        // 1) LocalPipe: abort client socket mid-call while setStatusBarText pumps processEvents()
        {
            auto ls = std::make_unique<QLocalSocket>();
            ls->connectToServer(pipeName);
            QLocalSocket *rawLs = ls.get();
            CHECK188(waitFor188([rawLs]() { return rawLs->state() == QLocalSocket::ConnectedState; }),
                     "a: QLocalSocket connect failed");

            bool disconnectedMidCall = false;
            midCallDisconnect = [&]() {
                if (rawLs && !disconnectedMidCall) {
                    disconnectedMidCall = true;
                    rawLs->abort();
                }
            };

            rawLs->write(makeRpcLine188(18801, QStringLiteral("test.slow_disconnect")));
            rawLs->flush();
            CHECK188(waitFor188([&]() { return slowHookCalls == 1; }),
                     "a: LocalPipe test.slow_disconnect did not run");
            CHECK188(disconnectedMidCall, "a: LocalPipe client did not disconnect mid-call");
            midCallDisconnect = nullptr;
            ls.reset();
            pump188(40);

            // Follow-up LocalPipe client still works cleanly (including pipelined requests)
            QLocalSocket ls2;
            ls2.connectToServer(pipeName);
            CHECK188(waitFor188([&ls2]() { return ls2.state() == QLocalSocket::ConnectedState; }),
                     "a: follow-up QLocalSocket connect failed");
            ls2.write(makeRpcLine188(18802, QStringLiteral("ping"))
                      + makeRpcLine188(18803, QStringLiteral("ping")));
            ls2.flush();
            const QJsonObject p1 = readLocalLine188(&ls2);
            const QJsonObject p2 = readLocalLine188(&ls2);
            CHECK188(p1.value(QStringLiteral("id")).toInt() == 18802
                             && p1.value(QStringLiteral("result")).toObject().value(QStringLiteral("pong")).toBool(),
                     "a: LocalPipe follow-up ping #1 failed");
            CHECK188(p2.value(QStringLiteral("id")).toInt() == 18803
                             && p2.value(QStringLiteral("result")).toObject().value(QStringLiteral("pong")).toBool(),
                     "a: LocalPipe pipelined ping #2 failed");
            ls2.abort();
            pump188(30);
        }

        // 2) TCP: abort client socket mid-call while setStatusBarText pumps processEvents()
        {
            auto ts = std::make_unique<QTcpSocket>();
            ts->connectToHost(QHostAddress::LocalHost, port);
            QTcpSocket *rawTs = ts.get();
            CHECK188(waitFor188([rawTs]() { return rawTs->state() == QAbstractSocket::ConnectedState; }),
                     "a: QTcpSocket connect failed");

            rawTs->write(makeRpcLine188(18810, QStringLiteral("rpc.auth"),
                                        QJsonObject{ { QStringLiteral("token"), token } }));
            rawTs->flush();
            const QJsonObject authResp = readTcpLine188(rawTs);
            CHECK188(authResp.value(QStringLiteral("result"))
                             .toObject()
                             .value(QStringLiteral("authenticated"))
                             .toBool(),
                     "a: QTcpSocket rpc.auth failed");

            bool disconnectedMidCall = false;
            midCallDisconnect = [&]() {
                if (rawTs && !disconnectedMidCall) {
                    disconnectedMidCall = true;
                    rawTs->abort();
                }
            };

            rawTs->write(makeRpcLine188(18811, QStringLiteral("test.slow_disconnect")));
            rawTs->flush();
            CHECK188(waitFor188([&]() { return slowHookCalls == 2; }),
                     "a: TCP test.slow_disconnect did not run");
            CHECK188(disconnectedMidCall, "a: TCP client did not disconnect mid-call");
            midCallDisconnect = nullptr;
            ts.reset();
            CHECK188(waitFor188([&]() { return srv.tcpConnectionCount() == 0; }),
                     "a: TCP connection count did not drop to 0 after mid-call disconnect");
            pump188(40);

            // Follow-up TCP client authenticates and runs pipelined pings cleanly
            QTcpSocket ts2;
            ts2.connectToHost(QHostAddress::LocalHost, port);
            CHECK188(waitFor188([&ts2]() { return ts2.state() == QAbstractSocket::ConnectedState; }),
                     "a: follow-up QTcpSocket connect failed");
            ts2.write(makeRpcLine188(18812, QStringLiteral("rpc.auth"),
                                     QJsonObject{ { QStringLiteral("token"), token } })
                      + makeRpcLine188(18813, QStringLiteral("ping"))
                      + makeRpcLine188(18814, QStringLiteral("ping")));
            ts2.flush();
            const QJsonObject ar2 = readTcpLine188(&ts2);
            const QJsonObject tp1 = readTcpLine188(&ts2);
            const QJsonObject tp2 = readTcpLine188(&ts2);
            CHECK188(ar2.value(QStringLiteral("result"))
                             .toObject()
                             .value(QStringLiteral("authenticated"))
                             .toBool(),
                     "a: follow-up TCP rpc.auth failed");
            CHECK188(tp1.value(QStringLiteral("id")).toInt() == 18813
                             && tp1.value(QStringLiteral("result")).toObject().value(QStringLiteral("pong")).toBool(),
                     "a: follow-up TCP ping #1 failed");
            CHECK188(tp2.value(QStringLiteral("id")).toInt() == 18814
                             && tp2.value(QStringLiteral("result")).toObject().value(QStringLiteral("pong")).toBool(),
                     "a: follow-up TCP pipelined ping #2 failed");
            ts2.abort();
            CHECK188(waitFor188([&]() { return srv.tcpConnectionCount() == 0; }),
                     "a: follow-up TCP connection count did not drop to 0");
        }

        srv.setCustomCommandHook({});
        srv.stop();
        pump188(30);
    }

    // -------------------------------------------------------------------------
    // 188b: Table::load cell-product & <column>-count bounds + project rollback
    // -------------------------------------------------------------------------
    {
        AppWinGuard188 w(new ApplicationWindow());
        Table *srcTbl = w->newTable(QStringLiteral("Src188"), 3, 2);
        CHECK188(srcTbl && srcTbl->d_future_table, "b: Src188 creation failed");
        srcTbl->setCell(0, 0, 1.5);
        srcTbl->setCell(0, 1, 2.5);

        QString baseXml;
        {
            QXmlStreamWriter writer(&baseXml);
            srcTbl->d_future_table->save(&writer);
        }
        CHECK188(baseXml.contains(QLatin1String("rows=\"3\""))
                         && baseXml.contains(QLatin1String("columns=\"2\"")),
                 "b: saved table XML missing expected attributes");

        // 1) Excess cell-product / row-bound combinations must fail fast
        const QList<QPair<QString, QString>> badDims = {
            { QStringLiteral("67108864"), QStringLiteral("65536") }, // 2^26 * 65536
            { QStringLiteral("67108864"), QStringLiteral("1") },     // 67M > 25M
            { QStringLiteral("25000001"), QStringLiteral("0") },     // > 25M rows even with 0 cols
            { QStringLiteral("10000"), QStringLiteral("3000") },     // 30M > 25M
        };
        for (const auto &dim : badDims) {
            QString xml = withAttr188(withAttr188(baseXml, QStringLiteral("rows"), dim.first),
                                      QStringLiteral("columns"), dim.second);
            Table *probe = w->newTable(QStringLiteral("Probe188"), 1, 1);
            XmlStreamReader reader(xml);
            while (!reader.atEnd() && !reader.isStartElement())
                reader.readNext();
            QElapsedTimer timer;
            timer.start();
            const bool loaded = probe->d_future_table->load(&reader);
            CHECK188(!loaded && reader.hasError(),
                     "b: Table::load accepted rows=" << dim.first.toStdString()
                                                     << " cols=" << dim.second.toStdString());
            CHECK188(probe->d_future_table->rowCount() == 0
                             && probe->d_future_table->columnCount() == 0,
                     "b: Table::load left non-empty state after rejecting "
                             << dim.first.toStdString() << "x" << dim.second.toStdString());
            CHECK188(timer.elapsed() < 1000 * kTestTimingScale,
                     "b: Table::load rejection was slow: " << timer.elapsed() << " ms");
            w->closeWindow(probe);
        }

        // 2) Declared-mismatch abuse: columns="1" with multiple <column> child elements
        {
            const QString oneColXml =
                    withAttr188(withAttr188(baseXml, QStringLiteral("rows"), QStringLiteral("10")),
                                QStringLiteral("columns"), QStringLiteral("1"));
            // baseXml already has 2 <column> elements while columns="1"
            Table *probeMismatch = w->newTable(QStringLiteral("ProbeMismatch188"), 1, 1);
            XmlStreamReader reader(oneColXml);
            while (!reader.atEnd() && !reader.isStartElement())
                reader.readNext();
            const bool loaded = probeMismatch->d_future_table->load(&reader);
            CHECK188(!loaded && reader.hasError(),
                     "b: Table::load accepted 2 <column> elements when columns=\"1\"");
            CHECK188(probeMismatch->d_future_table->columnCount() == 0
                             && probeMismatch->d_future_table->rowCount() == 0,
                     "b: Table::load did not clean up after <column> overflow");
            w->closeWindow(probeMismatch);
        }

        // 3) Full .sciprj openProject check: crafted tables are rejected to 0x0 fast without OOM
        QTemporaryDir tmpDir;
        CHECK188(tmpDir.isValid(), "b: temp dir creation failed");

        auto makeSciprj = [&](const QString &tableXml) -> QByteArray {
            const QByteArray xmlUtf8 = tableXml.toUtf8();
            return QByteArray("SciDAVis 3.0.1 project file\n<scripting-lang>\tmuParser\n"
                              "<windows>\t1\n<table>\n")
                    + QByteArray::number(xmlUtf8.size()) + "\n" + xmlUtf8
                    + "\ngeometry\t0\t0\t400\t300\t\n</table>\n";
        };

        const QString badProdPrj = tmpDir.filePath(QStringLiteral("bad_prod_188.sciprj"));
        {
            const QByteArray payload = makeSciprj(withAttr188(
                    withAttr188(baseXml, QStringLiteral("rows"), QStringLiteral("67108864")),
                    QStringLiteral("columns"), QStringLiteral("1")));
            QFile f(badProdPrj);
            CHECK188(f.open(QIODevice::WriteOnly) && f.write(payload) == payload.size(),
                     "b: write bad_prod_188.sciprj");
        }
        const QString badColsPrj = tmpDir.filePath(QStringLiteral("bad_cols_188.sciprj"));
        {
            const QByteArray payload =
                    makeSciprj(withAttr188(baseXml, QStringLiteral("columns"), QStringLiteral("1")));
            QFile f(badColsPrj);
            CHECK188(f.open(QIODevice::WriteOnly) && f.write(payload) == payload.size(),
                     "b: write bad_cols_188.sciprj");
        }

        for (const QString &badPath : { badProdPrj, badColsPrj }) {
            QElapsedTimer tOpen;
            tOpen.start();
            AppWinGuard188 opened(w->openProject(badPath));
            CHECK188(tOpen.elapsed() < 2000 * kTestTimingScale,
                     "b: openProject on crafted .sciprj was slow: " << tOpen.elapsed() << " ms");
            if (opened.w) {
                for (MyWidget *mw2 : opened->windowsList()) {
                    if (auto *tt = qobject_cast<Table *>(mw2)) {
                        CHECK188(tt->numRows() == 0 && tt->numCols() == 0,
                                 "b: crafted .sciprj table loaded non-empty "
                                         << tt->numRows() << "x" << tt->numCols());
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 188c: AutoUpdater SemVer integer overflow guard
    // -------------------------------------------------------------------------
    {
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("v9999999999999999999999.0.0"),
                                            QStringLiteral("1.0.0"))
                         < 0,
                 "c: overflowed major version should fail parsing (< 1.0.0)");
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("v9999999999999999999999.0.0"),
                                            QStringLiteral("0.0.0"))
                         < 0,
                 "c: overflowed major version wrapped to 0.0.0 instead of failing");
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("1.0.9999999999999999999999"),
                                            QStringLiteral("0.0.1"))
                         < 0,
                 "c: overflowed patch version should fail parsing (< 0.0.1)");
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("1.0.0-9999999999999999999999"),
                                            QStringLiteral("1.0.0-10"))
                         > 0,
                 "c: overflowed numeric prerelease identifier wrapped below 10");
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("1.0.0-rc9999999999999999999999"),
                                            QStringLiteral("1.0.0-rc10"))
                         > 0,
                 "c: overflowed rc prerelease identifier wrapped below rc10");
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("1.0.0-rc2"), QStringLiteral("1.0.0-rc10"))
                         < 0,
                 "c: normal SemVer rc2 < rc10 broken");
        CHECK188(AutoUpdater::compareSemVer(QStringLiteral("2.0.0"), QStringLiteral("1.0.0")) > 0,
                 "c: normal SemVer 2.0.0 > 1.0.0 broken");
    }

    if (g188Failures > 0) {
        std::cerr << "[FAIL] Suite 188 failed with " << g188Failures << " error(s)." << std::endl;
        return 1;
    }
    std::cout << "[PASS] Suite 188: RPC disconnect, Table::load bounds & SemVer overflow checks passed.\n";
    return 0;
}

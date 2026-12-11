/***************************************************************************
    File                 : ole_test_suites_170.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 170: project header schema
                           version (I1-02) and TCP RPC limits before
                           rpc.auth (I1-03).
 ***************************************************************************/

#include "ole_test_common.h"

#include "Graph.h"
#include "Graph3D.h"
#include "MultiLayer.h"
#include "PlotCurve.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "globals.h"

#include <qwt3d_surfaceplot.h>
#include <qwt_symbol.h>

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

// =============================================================================
// Suite 170
//   170a saved projects start with "SciDAVis x.y.z project file" where x.y.z is the schema
//        version (>= 3.0.1), not the release version 1.0.0. SciDAVis 3.0.x decides from that
//        number alone whether a curve line stores the cap / join / custom dash fields
//        (>= 1.24.0) and whether the 3D zoom is relative (>= 3.0.0).
//   170b the saved project reopens with the curve's cap, join, custom dash and symbol size and
//        the 3D relative zoom (base zoom above 10, zoomed in 4.5 times), both as saved and with
//        the ToriGraph-only formula_log_base marker removed from the header (what a reader that
//        knows only the version number, such as SciDAVis 3.0.x, goes by).
//   170c TCP before rpc.auth: a request line over the pre-auth limit is answered with -32600 and
//        the connection is closed; a connection that never authenticates is closed after the
//        auth timeout; the number of unauthenticated connections is capped.
//   170d TCP after rpc.auth: rpc.auth (also pipelined with a request), ping and a request line
//        far above the pre-auth limit work as before, and the auth timeout does not close an
//        authenticated connection.
// Every check is evaluated (failures are counted) so one run reports all regressions.
// =============================================================================
namespace {

int g170Failures = 0;

#define CHECK170(cond, msg)                                                                     \
    do {                                                                                        \
        if (!(cond)) {                                                                          \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g170Failures;                                                                     \
        }                                                                                       \
    } while (0)

struct NonInteractiveGuard170
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard170()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard170()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard170
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard170(ApplicationWindow *w = nullptr) : win(w)
    {
        if (win) {
            win->setHeadlessMode(true);
            win->applyUserSettings();
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard170()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppWinGuard170(const AppWinGuard170 &) = delete;
    AppWinGuard170 &operator=(const AppWinGuard170 &) = delete;
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

void pump170(int ms)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    } while (t.elapsed() < ms);
}

template <typename Pred>
bool waitFor170(Pred pred, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    return pred();
}

MyWidget *findWindow170(ApplicationWindow *app, const QString &name)
{
    if (!app)
        return nullptr;
    for (MyWidget *w : app->windowsList())
        if (w && w->name() == name)
            return w;
    return nullptr;
}

QJsonObject rpc170(ApplicationWindow *app, const QString &method, const QJsonObject &params)
{
    static int id = 17000;
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = ++id;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    const QJsonObject resp = app->pythonAutomationServer()->handleRpcRequest(req);
    QCoreApplication::processEvents();
    if (resp.contains(QStringLiteral("error")))
        std::cerr << "[INFO] 170: " << method.toStdString() << " error: "
                  << QJsonDocument(resp.value(QStringLiteral("error")).toObject())
                             .toJson(QJsonDocument::Compact)
                             .toStdString()
                  << "\n";
    return resp;
}

bool near170(double a, double b, double rel = 1e-6)
{
    return std::fabs(a - b) <= rel * std::max(1.0, std::max(std::fabs(a), std::fabs(b)));
}

// Version code of a "SciDAVis x.y.z project file ..." header; -1 if it does not parse.
int headerVersion170(const QString &header)
{
    static const QRegularExpression rx(
            QStringLiteral("^SciDAVis (\\d+)\\.(\\d+)\\.(\\d+) (project|template) file"));
    const QRegularExpressionMatch m = rx.match(header);
    if (!m.hasMatch())
        return -1;
    return (m.captured(1).toInt() << 16) | (m.captured(2).toInt() << 8) | m.captured(3).toInt();
}

struct CurveState170
{
    int cap = -1;
    int join = -1;
    int style = -1;
    QVector<qreal> dash;
    int symbolSize = -1;
};

bool curveState170(ApplicationWindow *app, const QString &graph, CurveState170 *st)
{
    auto *ml = qobject_cast<MultiLayer *>(findWindow170(app, graph));
    Graph *g = ml ? ml->activeGraph() : nullptr;
    auto *c = (g && g->curves() > 0) ? dynamic_cast<PlotCurve *>(g->curve(0)) : nullptr;
    if (!c)
        return false;
    st->cap = int(c->pen().capStyle());
    st->join = int(c->pen().joinStyle());
    st->style = int(c->pen().style());
    st->dash = c->pen().dashPattern();
    st->symbolSize = c->symbol().size().width();
    return true;
}

QString dashStr170(const QVector<qreal> &d)
{
    QStringList s;
    for (qreal v : d)
        s << QString::number(v);
    return s.join(QLatin1Char(' '));
}

// --- TCP helpers -------------------------------------------------------------------------
std::unique_ptr<QTcpSocket> connect170(quint16 port)
{
    auto s = std::make_unique<QTcpSocket>();
    s->connectToHost(QHostAddress::LocalHost, port);
    QTcpSocket *raw = s.get();
    waitFor170([raw]() { return raw->state() == QAbstractSocket::ConnectedState; }, 3000);
    return s;
}

QJsonObject readLine170(QTcpSocket *s, int ms = 5000)
{
    waitFor170([s]() { return s->canReadLine(); }, ms);
    if (!s->canReadLine())
        return QJsonObject();
    return QJsonDocument::fromJson(s->readLine().trimmed()).object();
}

QByteArray authLine170(const QString &token, int id = 0)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = id;
    req[QStringLiteral("method")] = QStringLiteral("rpc.auth");
    req[QStringLiteral("params")] = QJsonObject{ { QStringLiteral("token"), token } };
    return QJsonDocument(req).toJson(QJsonDocument::Compact);
}

bool isPong170(const QJsonObject &resp, int id)
{
    return resp.value(QStringLiteral("id")).toInt() == id
            && resp.value(QStringLiteral("result")).toObject().value(QStringLiteral("pong")).toBool();
}

} // namespace

int runSuite170SchemaHeaderAndTcpPreAuth(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "[INFO] Running Suite 170: project header schema version and TCP limits before "
                 "rpc.auth...\n";
    g170Failures = 0;
    NonInteractiveGuard170 niGuard;

    QTemporaryDir tmp;
    CHECK_COND(tmp.isValid(), "170: temp dir creation failed");
    const QString prj = tmp.filePath(QStringLiteral("schema_170.sciprj"));
    const QString prjNoMarker = tmp.filePath(QStringLiteral("schema_170_nomarker.sciprj"));

    // ---- 170a: header of a saved project --------------------------------------------------
    CurveState170 saved;
    QString graph2d;
    double savedZoom = 0.0, savedRaw = 0.0;
    {
        CHECK170(SciDAVis::schemaFileVersion() >= 0x030001,
                 "170a: schemaFileVersion " << std::hex << SciDAVis::schemaFileVersion()
                                            << std::dec << " below 3.0.1");
        CHECK170(headerVersion170(SciDAVis::schemaVersion() + QStringLiteral(" project file"))
                         == SciDAVis::schemaFileVersion(),
                 "170a: schemaVersion '" << SciDAVis::schemaVersion().toStdString()
                                         << "' is not the schema file version");

        AppWinGuard170 w(new ApplicationWindow());
        CHECK_COND(w->pythonAutomationServer() != nullptr, "170a: pythonAutomationServer null");

        Table *t = w->newTable(QStringLiteral("T170"), 10, 2);
        CHECK_COND(t != nullptr, "170a: table creation failed");
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * r) / 3.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        CHECK_COND(ml && ml->activeGraph() && ml->activeGraph()->curves() > 0,
                   "170a: line+symbol plot failed");
        const QString g2d = ml->name();
        auto *c = dynamic_cast<PlotCurve *>(ml->activeGraph()->curve(0));
        CHECK_COND(c != nullptr, "170a: curve 0 is not a PlotCurve");
        QPen pen = c->pen();
        pen.setStyle(Qt::CustomDashLine);
        pen.setDashPattern(QVector<qreal>{ 6, 3, 1, 3 });
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::BevelJoin);
        c->setPen(pen);
        QwtSymbol sym = c->symbol();
        sym.setSize(13);
        c->setSymbol(sym);
        CHECK170(curveState170(w, g2d, &saved), "170a: 2D graph missing");

        // A 3D surface with a base zoom above 10 (X, Y 0..10, Z 0..14: 11.5) zoomed in 4.5 times:
        // read as an absolute zoom, the relative 4.5 would shrink the plot.
        QJsonArray data;
        for (int r = 0; r < 8; ++r) {
            QJsonArray row;
            for (int col = 0; col < 8; ++col)
                row.append(double(r + col));
            data.append(row);
        }
        const QJsonObject mc = rpc170(w, QStringLiteral("matrix.create"),
                                      QJsonObject{ { "rows", 8 },
                                                   { "cols", 8 },
                                                   { "name", "M170" },
                                                   { "x_min", 0.0 },
                                                   { "x_max", 10.0 },
                                                   { "y_min", 0.0 },
                                                   { "y_max", 10.0 } });
        const QJsonObject md = rpc170(w, QStringLiteral("matrix.set_data"),
                                      QJsonObject{ { "matrix", "M170" }, { "data", data } });
        const QJsonObject p3 = rpc170(w, QStringLiteral("plot.3d_matrix"),
                                      QJsonObject{ { "matrix", "M170" },
                                                   { "style", "surface" },
                                                   { "graph_name", "G170Z" } });
        CHECK_COND(!mc.contains(QStringLiteral("error")) && !md.contains(QStringLiteral("error"))
                           && !p3.contains(QStringLiteral("error")),
                   "170a: 3D matrix surface creation failed");
        auto *g3 = qobject_cast<Graph3D *>(findWindow170(w, QStringLiteral("G170Z")));
        CHECK_COND(g3 && g3->sp, "170a: G170Z missing");
        const double base = g3->sp->zoom();
        g3->sp->setZoom(4.5 * base);
        savedRaw = g3->sp->zoom();
        savedZoom = g3->zoom();
        CHECK170(base > 10.0 && near170(savedZoom, 4.5),
                 "170a: base zoom " << base << " (> 10 expected), zoom " << savedZoom);

        graph2d = g2d;
        CHECK_COND(w->saveFolder(w->projectFolder(), prj), "170a: saving the project failed");

        QFile f(prj);
        CHECK_COND(f.open(QIODevice::ReadOnly), "170a: saved project unreadable");
        const QByteArray all = f.readAll();
        f.close();
        const int nl = all.indexOf('\n');
        const QString header = QString::fromUtf8(all.left(nl < 0 ? all.size() : nl)).trimmed();
        const int hv = headerVersion170(header);
        std::cout << "[INFO] 170a: header '" << header.toStdString() << "'\n";
        CHECK170(hv >= 0x030001,
                 "170a: saved header '" << header.toStdString()
                                        << "' does not carry a schema version >= 3.0.1");
        CHECK170(hv == SciDAVis::schemaFileVersion(),
                 "170a: header version differs from schemaFileVersion");
        CHECK170(header.contains(QLatin1String("formula_log_base=\"10\"")),
                 "170a: header lost the formula_log_base marker");

        // The same file as a reader that ignores the ToriGraph marker sees it.
        QByteArray stripped = all;
        const QByteArray marker = " formula_log_base=\"10\"";
        const int mpos = stripped.indexOf(marker);
        CHECK_COND(mpos >= 0 && (nl < 0 || mpos < nl), "170a: marker not in the header line");
        stripped.remove(mpos, marker.size());
        QFile g(prjNoMarker);
        CHECK_COND(g.open(QIODevice::WriteOnly) && g.write(stripped) == stripped.size(),
                   "170a: writing the marker-less copy failed");
        g.close();
    }

    // ---- 170b: reopen (as saved, and without the formula_log_base marker) ------------------
    for (const QString &path : { prj, prjNoMarker }) {
        const std::string tag = path == prj ? "as saved" : "without marker";
        AppWinGuard170 rd(new ApplicationWindow());
        CHECK170(rd->loadProject(path), "170b (" << tag << "): reopening failed");
        QCoreApplication::processEvents();
        CurveState170 st;
        CHECK170(curveState170(rd, graph2d, &st),
                 "170b (" << tag << "): " << graph2d.toStdString() << " missing");
        CHECK170(st.cap == saved.cap && st.join == saved.join,
                 "170b (" << tag << "): cap/join " << saved.cap << "/" << saved.join << " -> "
                          << st.cap << "/" << st.join);
        CHECK170(st.style == saved.style && st.dash == saved.dash,
                 "170b (" << tag << "): line style " << saved.style << " dash '"
                          << dashStr170(saved.dash).toStdString() << "' -> " << st.style
                          << " '" << dashStr170(st.dash).toStdString() << "'");
        CHECK170(st.symbolSize == saved.symbolSize,
                 "170b (" << tag << "): symbol size " << saved.symbolSize << " -> "
                          << st.symbolSize << " (curve fields shifted)");
        auto *g3 = qobject_cast<Graph3D *>(findWindow170(rd, QStringLiteral("G170Z")));
        CHECK170(g3 && g3->sp, "170b (" << tag << "): G170Z missing");
        if (g3 && g3->sp) {
            std::cout << "[INFO] 170b (" << tag << "): 3D raw zoom " << g3->sp->zoom()
                      << ", zoom " << g3->zoom() << "\n";
            CHECK170(near170(g3->zoom(), savedZoom, 1e-4) && near170(g3->sp->zoom(), savedRaw, 1e-4),
                     "170b (" << tag << "): 3D zoom " << savedZoom << " (raw " << savedRaw
                              << ") -> " << g3->zoom() << " (raw " << g3->sp->zoom() << ")");
        }
    }

    // ---- 170c / 170d: TCP limits before rpc.auth -------------------------------------------
    {
        AppWinGuard170 w(new ApplicationWindow());
        PythonAutomationServer srv(w);
        CHECK_COND(srv.startTcp(0, QHostAddress::LocalHost), "170c: startTcp failed");
        const quint16 port = srv.tcpPort();
        const QString token = srv.tcpAuthToken();
        CHECK_COND(port > 0 && !token.isEmpty(), "170c: no TCP port / token");
        constexpr int kLine = PythonAutomationServer::kMaxTcpPreAuthLineBytes;
        constexpr int kPending = PythonAutomationServer::kMaxTcpPendingAuthConnections;

        // 170c-1: an over-long line without a newline (sent in pieces) closes the connection.
        {
            srv.setTcpAuthTimeoutMs(30000);
            auto s = connect170(port);
            CHECK170(s->state() == QAbstractSocket::ConnectedState, "170c-1: connect failed");
            const QByteArray chunk(1024, 'x');
            for (int i = 0; i < 3 * kLine / 1024 && s->state() == QAbstractSocket::ConnectedState;
                 ++i) {
                s->write(chunk);
                s->flush();
                pump170(5);
            }
            QTcpSocket *raw = s.get();
            const bool closed = waitFor170(
                    [raw]() { return raw->state() == QAbstractSocket::UnconnectedState; }, 5000);
            CHECK170(closed, "170c-1: connection with a " << 3 * kLine
                                                          << " byte pre-auth line stayed open");
            const QJsonObject err = QJsonDocument::fromJson(s->readAll().trimmed()).object();
            CHECK170(err.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                             == -32600,
                     "170c-1: no -32600 reply before the close");
            CHECK170(waitFor170([&srv]() { return srv.tcpConnectionCount() == 0; }, 3000),
                     "170c-1: server still tracks " << srv.tcpConnectionCount()
                                                    << " connection(s)");
        }

        // 170c-2: an over-long first line that does end in a newline is refused too.
        {
            auto s = connect170(port);
            CHECK170(s->state() == QAbstractSocket::ConnectedState, "170c-2: connect failed");
            QByteArray line = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"rpc.auth\",\"params\":{\"token\":\"";
            line += QByteArray(kLine + 16, 'a');
            line += "\"}}\n";
            s->write(line);
            s->flush();
            QTcpSocket *raw = s.get();
            CHECK170(waitFor170([raw]() { return raw->state() == QAbstractSocket::UnconnectedState; },
                                5000),
                     "170c-2: over-long pre-auth line with a newline did not close the connection");
            // refused for its length (-32600), not parsed as a wrong token (-32001)
            const QJsonObject err = QJsonDocument::fromJson(s->readAll().trimmed()).object();
            CHECK170(err.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                             == -32600,
                     "170c-2: over-long pre-auth line was not refused with -32600");
        }

        // 170c-3: a connection that never authenticates is closed after the auth timeout.
        {
            srv.setTcpAuthTimeoutMs(300);
            auto s = connect170(port);
            CHECK170(s->state() == QAbstractSocket::ConnectedState, "170c-3: connect failed");
            pump170(50);
            CHECK170(srv.tcpConnectionCount() == 1, "170c-3: connection not accepted");
            QTcpSocket *raw = s.get();
            CHECK170(waitFor170([raw]() { return raw->state() == QAbstractSocket::UnconnectedState; },
                                5000),
                     "170c-3: silent unauthenticated connection was not closed after the timeout");
            CHECK170(waitFor170([&srv]() { return srv.tcpConnectionCount() == 0; }, 3000),
                     "170c-3: server still tracks the timed-out connection");
        }

        // 170c-4: at most kPending unauthenticated connections are kept.
        {
            srv.setTcpAuthTimeoutMs(30000);
            std::vector<std::unique_ptr<QTcpSocket>> socks;
            for (int i = 0; i < kPending + 4; ++i)
                socks.push_back(connect170(port));
            pump170(300);
            int open = 0;
            for (auto &s : socks)
                open += s->state() == QAbstractSocket::ConnectedState ? 1 : 0;
            std::cout << "[INFO] 170c-4: " << socks.size() << " connections, server keeps "
                      << srv.tcpConnectionCount() << ", " << open << " still open\n";
            CHECK170(srv.tcpConnectionCount() == kPending,
                     "170c-4: server keeps " << srv.tcpConnectionCount()
                                             << " unauthenticated connections (want " << kPending
                                             << ")");
            CHECK170(open == kPending, "170c-4: " << open << " client sockets still open (want "
                                                  << kPending << ")");
            // An authenticated client still gets in once a slot is free.
            socks.front()->abort();
            CHECK170(waitFor170([&srv, kPending]() { return srv.tcpConnectionCount() < kPending; },
                                3000),
                     "170c-4: closing a client did not free its slot");
            auto a = connect170(port);
            a->write(authLine170(token, 7) + "\n");
            a->flush();
            const QJsonObject ar = readLine170(a.get());
            CHECK170(ar.value(QStringLiteral("result")).toObject().value(QStringLiteral("authenticated")).toBool(),
                     "170c-4: rpc.auth failed after a slot was freed");
            for (auto &s : socks)
                s->abort();
            a->abort();
            CHECK170(waitFor170([&srv]() { return srv.tcpConnectionCount() == 0; }, 3000),
                     "170c-4: server still tracks " << srv.tcpConnectionCount()
                                                    << " connection(s) after the clients closed");
        }

        // 170d: authenticated clients work as before.
        {
            srv.setTcpAuthTimeoutMs(300);
            auto s = connect170(port);
            CHECK170(s->state() == QAbstractSocket::ConnectedState, "170d: connect failed");
            // rpc.auth pipelined with a ping in one write
            s->write(authLine170(token, 0) + "\n"
                     + "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\",\"params\":{}}\n");
            s->flush();
            const QJsonObject ar = readLine170(s.get());
            CHECK170(ar.value(QStringLiteral("result")).toObject().value(QStringLiteral("authenticated")).toBool(),
                     "170d: rpc.auth failed");
            CHECK170(isPong170(readLine170(s.get()), 1), "170d: pipelined ping after rpc.auth failed");
            // the auth timeout does not close an authenticated connection
            pump170(700);
            CHECK170(s->state() == QAbstractSocket::ConnectedState,
                     "170d: authenticated connection closed by the auth timeout");
            // a request line far above the pre-auth limit is accepted after rpc.auth
            const QByteArray pad(32 * kLine, 'p');
            s->write("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\",\"params\":{\"pad\":\"" + pad
                     + "\"}}\n");
            s->flush();
            const QJsonObject big = readLine170(s.get());
            CHECK170(big.value(QStringLiteral("id")).toInt() == 2
                             && s->state() == QAbstractSocket::ConnectedState,
                     "170d: a " << pad.size() << " byte request after rpc.auth got no reply");
            s->write("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"ping\",\"params\":{}}\n");
            s->flush();
            CHECK170(isPong170(readLine170(s.get()), 3), "170d: ping after the large request failed");
            s->abort();
        }

        // A wrong token is still refused with -32001.
        {
            auto s = connect170(port);
            s->write(authLine170(QStringLiteral("0123"), 9) + "\n");
            s->flush();
            const QJsonObject r = readLine170(s.get());
            CHECK170(r.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                             == -32001,
                     "170d: wrong token not refused with -32001");
            s->abort();
        }
        srv.stop();
        pump170(25);
    }

    if (g170Failures > 0) {
        std::cerr << "[FAIL] Suite 170: " << g170Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 170 passed.\n";
    return 0;
}

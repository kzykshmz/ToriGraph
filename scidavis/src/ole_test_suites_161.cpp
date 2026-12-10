// Suite 161: regression checks from the 2026-11-28 review / debug campaign.
//   161a double -> int conversions clamp as double first (no UB float-cast-overflow):
//        graph.set_axis label_rotation 1e10 -> 90 (not -90), graph.add_shaded_band alpha 1e10
//        -> opaque and a string alpha is rejected, graph.set_curve_style alpha / symbol_size /
//        colour array 1e10 saturate at the top, plot.vectors / set_curve_style lw 1e10 -> 20,
//        graph.add_inset rel_x 1e10 ends at the right edge and keeps a sane normalized origin
//   161b graph.merge_graphs rejects the same graph named twice
//   161c app.batch rejects $steps[4294967296] instead of binding it to step 0
//   161d table.mask_rows rejects non-integer / out-of-range row entries
//   161e the TCP token file is 0600 inside a 0700 directory; a directory owned by another user
//        is refused (non-Windows)
#include "ole_test_common.h"
#include "PythonAutomationServer.h"
#include "VectorCurve.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <climits>
#include <cmath>
#include <limits>

#ifndef Q_OS_WIN
#include <QHostAddress>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

int g161Failures = 0;

#define CHECK161(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g161Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard161
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard161()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard161()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard161
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard161(ApplicationWindow *w = nullptr) : win(w)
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
    ~AppWinGuard161()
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
    AppWinGuard161(const AppWinGuard161 &) = delete;
    AppWinGuard161 &operator=(const AppWinGuard161 &) = delete;
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

struct Rpc161
{
    PythonAutomationServer *srv = nullptr;
    int id = 16100;
    QJsonObject call(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++id;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QCoreApplication::processEvents();
        return resp;
    }
    static bool ok(const QJsonObject &resp) { return !resp.contains(QStringLiteral("error")); }
    static QJsonObject result(const QJsonObject &resp)
    {
        return resp.value(QStringLiteral("result")).toObject();
    }
    // an RPC error, or a batch whose result reports ok=false
    static bool failed(const QJsonObject &resp)
    {
        return !ok(resp) || !result(resp).value(QStringLiteral("ok")).toBool(true);
    }
    static QString text(const QJsonObject &resp)
    {
        return QString::fromUtf8(QJsonDocument(resp).toJson(QJsonDocument::Compact));
    }
};

MultiLayer *findGraph161(ApplicationWindow *app, const QString &name)
{
    for (MyWidget *w : app->windowsList()) {
        if (w && w->inherits("MultiLayer") && w->name() == name)
            return static_cast<MultiLayer *>(w);
    }
    return nullptr;
}

Table *makeTable161(ApplicationWindow *app, const QString &name, int rows, int cols)
{
    Table *t = app->newTable(name, rows, cols);
    if (!t)
        return nullptr;
    for (int c = 0; c < cols; ++c)
        t->setColName(c, QStringLiteral("C%1").arg(c + 1));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c)
            t->setCell(r, c, double(r + 1) * double(c + 1));
    }
    return t;
}

// The ARGB colour of the first shaded band written by Graph::saveToString().
QString bandColor161(Graph *g)
{
    const QString s = g ? g->saveToString() : QString();
    const int at = s.indexOf(QStringLiteral("kind=\"band\" color=\""));
    if (at < 0)
        return QString();
    const int start = at + int(QStringLiteral("kind=\"band\" color=\"").size());
    return s.mid(start, s.indexOf(QLatin1Char('"'), start) - start).toLower();
}

// x of the normalized origin of the first <ToriInset line of a MultiLayer.
double insetNormX161(MultiLayer *ml)
{
    const QString saved = ml ? ml->saveToString(QString()) : QString();
    for (const QString &raw : saved.split(QLatin1Char('\n'))) {
        const QString ln = raw.trimmed();
        if (ln.startsWith(QStringLiteral("<ToriInset\t"))) {
            const QStringList parts = ln.split(QLatin1Char('\t'));
            if (parts.size() > 3)
                return parts[3].toDouble();
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace

int runSuite161RpcParamAndSdkHardening(ApplicationWindow *mw)
{
    std::cout << "[INFO] Suite 161: runSuite161RpcParamAndSdkHardening\n";
    (void)mw;
    g161Failures = 0;
    NonInteractiveGuard161 niGuard;

    {
        AppWinGuard161 app(new ApplicationWindow());
        PythonAutomationServer srv(app);
        Rpc161 rpc { &srv };

        Table *t = makeTable161(app, QStringLiteral("T161"), 8, 4);
        CHECK161(t != nullptr, "161: table");
        const QJsonObject plotResp = rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject { { "table", "T161" },
                              { "x_col", "C1" },
                              { "y_cols", QJsonArray { "C2" } },
                              { "graph_name", "G161" } });
        CHECK161(Rpc161::ok(plotResp), "161: plot.xy G161: " << Rpc161::text(plotResp).toStdString());
        MultiLayer *ml = findGraph161(app, QStringLiteral("G161"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK161(g != nullptr && g->curves() >= 1, "161: G161 graph/curve");

        // ---------------- 161a: clamp as double before converting to int ----------------
        if (g) {
            QJsonObject r = rpc.call(QStringLiteral("graph.set_axis"),
                                     QJsonObject { { "graph", "G161" },
                                                   { "axis", "x" },
                                                   { "label_rotation", 1e10 } });
            CHECK161(Rpc161::ok(r) && g->labelsRotation(QwtPlot::xBottom) == 90,
                     "161a: label_rotation 1e10 -> " << g->labelsRotation(QwtPlot::xBottom)
                                                    << " (want 90)");
            r = rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject { { "graph", "G161" }, { "axis", "x" }, { "rotation", -1e10 } });
            CHECK161(Rpc161::ok(r) && g->labelsRotation(QwtPlot::xBottom) == -90,
                     "161a: rotation -1e10 -> " << g->labelsRotation(QwtPlot::xBottom)
                                               << " (want -90)");
            r = rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject { { "graph", "G161" }, { "axis", "x" }, { "label_rotation", 45.4 } });
            CHECK161(Rpc161::ok(r) && g->labelsRotation(QwtPlot::xBottom) == 45,
                     "161a: label_rotation 45.4 -> " << g->labelsRotation(QwtPlot::xBottom));

            // shaded band alpha
            r = rpc.call(QStringLiteral("graph.add_shaded_band"),
                         QJsonObject { { "graph", "G161" },
                                       { "y_min", 2.0 },
                                       { "y_max", 4.0 },
                                       { "x_min", 1.0 },
                                       { "x_max", 3.0 },
                                       { "color", "#1e66b8" },
                                       { "alpha", 1e10 },
                                       { "label", "Band161" } });
            CHECK161(Rpc161::ok(r), "161a: add_shaded_band alpha 1e10: "
                                            << Rpc161::text(r).toStdString());
            CHECK161(bandColor161(g).startsWith(QStringLiteral("#ff")),
                     "161a: shaded band alpha 1e10 not opaque: " << bandColor161(g).toStdString());
            g->clearShadedBands();
            r = rpc.call(QStringLiteral("graph.add_shaded_band"),
                         QJsonObject { { "graph", "G161" },
                                       { "y_min", 2.0 },
                                       { "y_max", 4.0 },
                                       { "x_min", 1.0 },
                                       { "x_max", 3.0 },
                                       { "color", "#1e66b8" },
                                       { "alpha", -1e10 } });
            CHECK161(Rpc161::ok(r) && bandColor161(g).startsWith(QStringLiteral("#00")),
                     "161a: shaded band alpha -1e10 not transparent: "
                             << bandColor161(g).toStdString());
            g->clearShadedBands();
            r = rpc.call(QStringLiteral("graph.add_shaded_band"),
                         QJsonObject { { "graph", "G161" },
                                       { "y_min", 2.0 },
                                       { "y_max", 4.0 },
                                       { "x_min", 1.0 },
                                       { "x_max", 3.0 },
                                       { "alpha", "0.5" } });
            CHECK161(!Rpc161::ok(r), "161a: shaded band string alpha accepted");
            g->clearShadedBands();

            // inline curve style: alpha, symbol size, colour array
            r = rpc.call(QStringLiteral("graph.set_curve_style"),
                         QJsonObject { { "graph", "G161" },
                                       { "curve", 0 },
                                       { "color", "#0072b2" },
                                       { "alpha", 1e10 },
                                       { "marker", "o" },
                                       { "symbol_size", 1e300 } });
            QwtPlotCurve *c0 = g->curve(0);
            CHECK161(Rpc161::ok(r) && c0 && c0->pen().color().alpha() == 255,
                     "161a: curve alpha 1e10 -> " << (c0 ? c0->pen().color().alpha() : -1));
            CHECK161(c0 && c0->symbol().size().width() == 200,
                     "161a: symbol_size 1e300 -> " << (c0 ? c0->symbol().size().width() : -1));
            r = rpc.call(QStringLiteral("graph.set_curve_style"),
                         QJsonObject { { "graph", "G161" },
                                       { "curve", 0 },
                                       { "color", QJsonArray { 1e10, 0, -1e10 } } });
            c0 = g->curve(0);
            CHECK161(Rpc161::ok(r) && c0 && c0->pen().color().red() == 255
                             && c0->pen().color().blue() == 0,
                     "161a: colour [1e10, 0, -1e10] -> r="
                             << (c0 ? c0->pen().color().red() : -1)
                             << " b=" << (c0 ? c0->pen().color().blue() : -1));
        }

        // vectors line width
        {
            QJsonObject r = rpc.call(QStringLiteral("plot.vectors"),
                                     QJsonObject { { "table", "T161" },
                                                   { "x_col", "C1" },
                                                   { "y_col", "C2" },
                                                   { "u_col", "C3" },
                                                   { "v_col", "C4" },
                                                   { "lw", 1e10 },
                                                   { "graph_name", "V161" } });
            CHECK161(Rpc161::ok(r), "161a: plot.vectors lw 1e10: " << Rpc161::text(r).toStdString());
            MultiLayer *vml = findGraph161(app, QStringLiteral("V161"));
            Graph *vg = vml ? vml->activeGraph() : nullptr;
            VectorCurve *vc = (vg && vg->curves() > 0)
                    ? dynamic_cast<VectorCurve *>(vg->curve(vg->curves() - 1))
                    : nullptr;
            CHECK161(vc && vc->width() == 20, "161a: plot.vectors lw 1e10 -> "
                                                      << (vc ? vc->width() : -1) << " (want 20)");
            if (vc) {
                r = rpc.call(QStringLiteral("graph.set_curve_style"),
                             QJsonObject { { "graph", "V161" },
                                           { "curve", vg->curves() - 1 },
                                           { "lw", -1e10 } });
                CHECK161(Rpc161::ok(r) && vc->width() == 1,
                         "161a: set_curve_style vector lw -1e10 -> " << vc->width() << " (want 1)");
            }
        }

        // inset origin far outside the canvas
        {
            makeTable161(app, QStringLiteral("TI161"), 8, 2);
            auto mkGraph = [&](const QString &name) {
                return Rpc161::ok(rpc.call(QStringLiteral("plot.xy"),
                                           QJsonObject { { "table", "TI161" },
                                                         { "x_col", "C1" },
                                                         { "y_cols", QJsonArray { "C2" } },
                                                         { "graph_name", name } }));
            };
            CHECK161(mkGraph(QStringLiteral("IA161")) && mkGraph(QStringLiteral("IB161")),
                     "161a: inset source graphs");
            auto insetX = [&](const QString &name, double relX, double *normX) -> int {
                const QJsonObject r = rpc.call(QStringLiteral("graph.add_inset"),
                                               QJsonObject { { "graph", name },
                                                             { "rel_x", relX },
                                                             { "rel_y", 0.1 },
                                                             { "rel_w", 0.38 },
                                                             { "rel_h", 0.38 } });
                MultiLayer *iml = findGraph161(app, name);
                if (!Rpc161::ok(r) || !iml)
                    return INT_MIN;
                const int idx = Rpc161::result(r).value(QStringLiteral("inset_layer")).toInt(-1);
                const QList<Graph *> layers = iml->layersList();
                if (normX)
                    *normX = insetNormX161(iml);
                return (idx >= 0 && idx < layers.size()) ? layers[idx]->x() : INT_MIN;
            };
            double normFar = 0.0;
            const int xNear = insetX(QStringLiteral("IA161"), 0.9, nullptr);
            const int xFar = insetX(QStringLiteral("IB161"), 1e10, &normFar);
            CHECK161(xNear != INT_MIN && xFar != INT_MIN, "161a: add_inset failed");
            CHECK161(xFar >= xNear - 2,
                     "161a: inset rel_x 1e10 at x=" << xFar << ", left of rel_x 0.9 at x=" << xNear);
            CHECK161(std::isfinite(normFar) && normFar <= 3.0,
                     "161a: inset normalized origin kept unclamped: " << normFar);
        }

        // ---------------- 161b: merge_graphs de-duplicates its sources ----------------
        {
            QJsonObject r = rpc.call(QStringLiteral("graph.merge_graphs"),
                                     QJsonObject { { "graphs", QJsonArray { "G161", "G161" } } });
            CHECK161(!Rpc161::ok(r), "161b: merge_graphs accepted the same graph twice");
            r = rpc.call(QStringLiteral("graph.merge_graphs"),
                         QJsonObject { { "graphs", QJsonArray { "G161", "g161" } } });
            CHECK161(!Rpc161::ok(r), "161b: merge_graphs accepted G161 / g161");
        }

        // ---------------- 161c: $steps[N] overflowing int is rejected ----------------
        {
            QJsonArray cmds;
            cmds.append(QJsonObject { { "method", "table.set_cell" },
                                      { "params",
                                        QJsonObject { { "table", "T161" },
                                                      { "row", 0 },
                                                      { "col", "C2" },
                                                      { "value", 7.0 } } } });
            cmds.append(QJsonObject { { "method", "table.set_cell" },
                                      { "params",
                                        QJsonObject { { "table", "$steps[4294967296].table" },
                                                      { "row", 1 },
                                                      { "col", "C2" },
                                                      { "value", 8.0 } } } });
            const QJsonObject r = rpc.call(QStringLiteral("app.batch"),
                                           QJsonObject { { "commands", cmds },
                                                         { "atomic", true },
                                                         { "stop_on_error", true } });
            const QString txt = Rpc161::text(r);
            CHECK161(Rpc161::failed(r) && txt.contains(QStringLiteral("out-of-range")),
                     "161c: $steps[4294967296] not rejected: " << txt.toStdString());
        }

        // The atomic batch above failed and was rolled back by reloading the pre-batch
        // snapshot, which replaces every window: look the table up again.
        t = app->table(QStringLiteral("T161"));

        // ---------------- 161d: mask_rows validates every row entry ----------------
        {
            const QJsonValue bad[] = { QJsonValue(2.5), QJsonValue(QStringLiteral("3")),
                                       QJsonValue(1e12), QJsonValue(-1), QJsonValue(8) };
            for (const QJsonValue &b : bad) {
                const QJsonObject r = rpc.call(QStringLiteral("table.mask_rows"),
                                               QJsonObject { { "table", "T161" },
                                                              { "col", "C2" },
                                                              { "rows", QJsonArray { 1, b } } });
                CHECK161(!Rpc161::ok(r),
                         "161d: mask_rows accepted entry "
                                 << QString::fromUtf8(QJsonDocument(QJsonArray { b }).toJson(
                                                              QJsonDocument::Compact))
                                            .toStdString());
            }
            Column *c2 = t ? t->column(1) : nullptr;
            CHECK161(c2 && !c2->isMasked(1), "161d: a rejected mask_rows call masked row 1");
            const QJsonObject r = rpc.call(QStringLiteral("table.mask_rows"),
                                           QJsonObject { { "table", "T161" },
                                                         { "col", "C2" },
                                                         { "rows", QJsonArray { 1, 2 } } });
            CHECK161(Rpc161::ok(r) && c2 && c2->isMasked(1) && c2->isMasked(2),
                     "161d: valid mask_rows failed: " << Rpc161::text(r).toStdString());
            const QJsonObject rs = rpc.call(QStringLiteral("table.unmask_rows"),
                                            QJsonObject { { "table", "T161" },
                                                          { "col", "C2" },
                                                          { "start_row", 1.5 } });
            CHECK161(!Rpc161::ok(rs), "161d: unmask_rows start_row 1.5 accepted");
        }
    }

    // ---------------- 161e: owner-only TCP token file ----------------
#ifndef Q_OS_WIN
    {
        QTemporaryDir tmp(QDir::tempPath() + QStringLiteral("/torigraph_suite161_XXXXXX"));
        CHECK161(tmp.isValid(), "161e: temporary directory");
        const QByteArray prevLad = qgetenv("LOCALAPPDATA");
        const bool hadLad = qEnvironmentVariableIsSet("LOCALAPPDATA");
        const mode_t prevMask = ::umask(022);
        {
            qputenv("LOCALAPPDATA", QFile::encodeName(tmp.filePath(QStringLiteral("lad"))));
            AppWinGuard161 app(new ApplicationWindow());
            PythonAutomationServer srv(app);
            CHECK161(srv.startTcp(0, QHostAddress::LocalHost), "161e: startTcp");
            const QString rpcDir = tmp.filePath(QStringLiteral("lad/ToriGraph/rpc"));
            const QString tokPath =
                    QDir(rpcDir).filePath(QStringLiteral("tcp_%1.token").arg(srv.tcpPort()));
            struct stat st {};
            CHECK161(::stat(QFile::encodeName(tokPath).constData(), &st) == 0
                             && (st.st_mode & 0777) == 0600,
                     "161e: token file mode " << std::oct << (st.st_mode & 0777) << std::dec
                                              << " (want 0600)");
            QFile tf(tokPath);
            CHECK161(tf.open(QIODevice::ReadOnly)
                             && QString::fromUtf8(tf.readAll()) == srv.tcpAuthToken(),
                     "161e: token file content");
            struct stat dst {};
            CHECK161(::stat(QFile::encodeName(rpcDir).constData(), &dst) == 0
                             && (dst.st_mode & 0777) == 0700,
                     "161e: rpc dir mode " << std::oct << (dst.st_mode & 0777) << std::dec
                                           << " (want 0700)");
            srv.stop();
        }
        if (::geteuid() == 0) {
            // a pre-created rpc directory owned by another user is not used
            const QString foreign = tmp.filePath(QStringLiteral("foreign/ToriGraph/rpc"));
            QDir().mkpath(foreign);
            const QByteArray fb = QFile::encodeName(foreign);
            CHECK161(::chmod(fb.constData(), 0777) == 0 && ::chown(fb.constData(), 65534, 65534) == 0,
                     "161e: chown foreign dir");
            qputenv("LOCALAPPDATA", QFile::encodeName(tmp.filePath(QStringLiteral("foreign"))));
            AppWinGuard161 app(new ApplicationWindow());
            PythonAutomationServer srv(app);
            CHECK161(srv.startTcp(0, QHostAddress::LocalHost), "161e: startTcp (foreign dir)");
            const QString tokPath =
                    QDir(foreign).filePath(QStringLiteral("tcp_%1.token").arg(srv.tcpPort()));
            CHECK161(!QFile::exists(tokPath),
                     "161e: token written into a directory owned by another user");
            srv.stop();
        }
        ::umask(prevMask);
        if (hadLad)
            qputenv("LOCALAPPDATA", prevLad);
        else
            qunsetenv("LOCALAPPDATA");
    }
#endif

    if (g161Failures > 0) {
        std::cerr << "[FAIL] Suite 161: " << g161Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 161\n";
    return 0;
}

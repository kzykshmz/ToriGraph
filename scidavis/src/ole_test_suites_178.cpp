/***************************************************************************
    File                 : ole_test_suites_178.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 178: graph.export honours an explicit
                           'format' whatever the extension of 'path' (R8X-01).
 ***************************************************************************/

// R8X-01: graph.export with 'format' different from the extension of 'path' wrote another format
// and still answered ok. The temporary file kept the requested extension for pdf / svg / emf /
// eps, so MultiLayer::exportVector / exportToFile decided the format from ".png": format="pdf"
// left QPrinter in NativeFormat and wrote the default printer driver's spool (GDIC...DDST),
// format="emf" wrote a PNG. The Graph3D branch ignored 'format' altogether.
//
// 178a 2D graph, path "*.png" with format pdf / svg / emf, path "*.pdf" with format png: the file
//      at the requested path starts with the magic bytes of the requested format (%PDF, <?xml or
//      <svg, EMF header iType=1 + " EMF" signature at offset 40, \x89PNG).
// 178b 2D graph, format eps / ps on a "*.png" path: like a "*.eps" path in this Qt5 build the
//      output is PDF written next to the request ('path' + ".pdf", a warning and actual_path in
//      the result), or real PostScript; never anything at the requested path, and never ok for a
//      file in another format.
// 178c 3D graph (plot.3d_function), the same format / extension mismatches: pdf, svg, emf on a
//      "*.png" path, png on a "*.pdf" path, eps on a "*.png" path (PostScript or an error, never
//      a file in another format reported as ok).
// 178d No temporary ".tgrpc_*" files are left behind.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <iostream>
#include <string>

namespace {

int g178Failures = 0;

#define CHECK178(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 178" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g178Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive178
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive178()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive178()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner178
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner178(ApplicationWindow *w) : win(w)
    {
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppOwner178()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner178(const AppOwner178 &) = delete;
    AppOwner178 &operator=(const AppOwner178 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

struct Rpc178
{
    PythonAutomationServer *srv = nullptr;
    int id = 17800;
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
};

std::string compact178(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QByteArray head178(const QString &path, int n = 4096)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.read(n);
}

quint32 le32At178(const QByteArray &b, int off)
{
    if (b.size() < off + 4)
        return 0;
    const auto *u = reinterpret_cast<const unsigned char *>(b.constData() + off);
    return quint32(u[0]) | (quint32(u[1]) << 8) | (quint32(u[2]) << 16) | (quint32(u[3]) << 24);
}

// What the first bytes of the file say it is: pdf, svg, emf, ps, png, or "?" + a hex prefix.
std::string sniff178(const QString &path)
{
    const QByteArray b = head178(path);
    if (b.isEmpty())
        return "<missing/empty>";
    if (b.startsWith("%PDF"))
        return "pdf";
    if (b.startsWith("%!PS"))
        return "ps";
    if (b.startsWith("\x89PNG"))
        return "png";
    if (le32At178(b, 0) == 1u && b.mid(40, 4) == QByteArray(" EMF"))
        return "emf";
    const QByteArray trimmed = b.trimmed();
    if ((trimmed.startsWith("<?xml") || trimmed.startsWith("<svg")) && b.contains("<svg"))
        return "svg";
    return "?" + b.left(8).toHex().toStdString();
}

struct Export178
{
    bool ok = false;
    QString path;
    QString warning;
    QJsonObject resp;
};

Export178 exportAs178(Rpc178 &rpc, const QString &graph, const QString &path, const QString &fmt)
{
    QJsonObject p { { QStringLiteral("graph"), graph }, { QStringLiteral("path"), path } };
    if (!fmt.isEmpty())
        p[QStringLiteral("format")] = fmt;
    Export178 e;
    e.resp = rpc.call(QStringLiteral("graph.export"), p);
    const QJsonObject r = e.resp.value(QStringLiteral("result")).toObject();
    e.ok = !e.resp.contains(QStringLiteral("error")) && r.value(QStringLiteral("ok")).toBool();
    e.path = r.value(QStringLiteral("path")).toString();
    e.warning = r.value(QStringLiteral("warning")).toString();
    return e;
}

// Exact format at the requested path.
void expectExact178(Rpc178 &rpc, const char *part, const QString &graph, const QDir &dir,
                    const QString &leaf, const QString &fmt, const std::string &want)
{
    const QString path = dir.filePath(leaf);
    const Export178 e = exportAs178(rpc, graph, path, fmt);
    CHECK178(e.ok, part << ": format=" << fmt.toStdString() << " on " << leaf.toStdString()
                        << " failed: " << compact178(e.resp));
    if (!e.ok)
        return;
    CHECK178(QFileInfo(e.path) == QFileInfo(path),
             part << ": format=" << fmt.toStdString() << " wrote to '" << e.path.toStdString()
                  << "' instead of the requested path");
    const std::string got = sniff178(path);
    CHECK178(got == want, part << ": format=" << fmt.toStdString() << " on " << leaf.toStdString()
                               << " wrote '" << got << "', want '" << want << "'");
}

// eps / ps: Qt5 has no PostScript engine; accept the documented PDF fallback next to the request
// or real PostScript. With 'allowError' an error answer is also fine (3D gl2ps may be unavailable
// under a software OpenGL), but an ok answer must never point at a file of another format.
void expectPostScript178(Rpc178 &rpc, const char *part, const QString &graph, const QDir &dir,
                         const QString &leaf, const QString &fmt, bool allowError)
{
    const QString path = dir.filePath(leaf);
    const Export178 e = exportAs178(rpc, graph, path, fmt);
    std::cout << "[INFO] 178" << part << ": format=" << fmt.toStdString() << " on "
              << leaf.toStdString() << " -> "
              << (e.ok ? sniff178(e.path) + " at " + QFileInfo(e.path).fileName().toStdString()
                       : std::string("error"))
              << "\n";
    if (!e.ok) {
        CHECK178(allowError, part << ": format=" << fmt.toStdString() << " on "
                                  << leaf.toStdString() << " failed: " << compact178(e.resp));
        CHECK178(!QFileInfo::exists(path) || sniff178(path) == "ps",
                 part << ": format=" << fmt.toStdString() << " failed but left '"
                      << sniff178(path) << "' at the requested path");
        return;
    }
    const std::string got = sniff178(e.path);
    if (got == "pdf") {
        CHECK178(QFileInfo(e.path) != QFileInfo(path),
                 part << ": format=" << fmt.toStdString()
                      << " wrote PDF under the requested name '" << leaf.toStdString() << "'");
        CHECK178(!e.warning.isEmpty(),
                 part << ": format=" << fmt.toStdString() << " fell back to PDF without a warning");
        CHECK178(!QFileInfo::exists(path),
                 part << ": format=" << fmt.toStdString() << " also left '" << sniff178(path)
                      << "' at the requested path");
    } else {
        CHECK178(got == "ps", part << ": format=" << fmt.toStdString() << " on "
                                   << leaf.toStdString() << " wrote '" << got
                                   << "', want PostScript or the PDF fallback");
    }
}

QString make2DGraph178(Rpc178 &rpc, ApplicationWindow *app)
{
    Table *t = app->newTable(QStringLiteral("T178"), 8, 2);
    if (!t)
        return QString();
    t->setColPlotDesignation(0, SciDAVis::X);
    t->setColPlotDesignation(1, SciDAVis::Y);
    for (int r = 0; r < 8; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r) * 0.5 + 1.0);
    }
    const QJsonObject resp = rpc.call(
            QStringLiteral("plot.xy"),
            QJsonObject { { QStringLiteral("table"), t->name() },
                          { QStringLiteral("x_col"), 0 },
                          { QStringLiteral("y_cols"), QJsonArray { 1 } },
                          { QStringLiteral("style"), QStringLiteral("scatter") },
                          { QStringLiteral("graph_name"), QStringLiteral("G178") } });
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    QString g = r.value(QStringLiteral("graph")).toString();
    if (g.isEmpty())
        g = r.value(QStringLiteral("name")).toString();
    return g;
}

} // namespace

int runSuite178GraphExportFormatOverride(ApplicationWindow *mw)
{
    Q_UNUSED(mw)
    std::cout << "[INFO] Running Suite 178: graph.export honours 'format' over the path "
                 "extension, 2D and 3D (R8X-01)...\n";
    g178Failures = 0;
    NonInteractive178 nonInteractive;

    QTemporaryDir tmp;
    CHECK178(tmp.isValid(), ": temporary directory");
    if (!tmp.isValid())
        return 1;
    const QDir dir(tmp.path());

    {
        AppOwner178 w(new ApplicationWindow());
        Rpc178 rpc;
        rpc.srv = w->pythonAutomationServer();
        CHECK178(rpc.srv != nullptr, ": automation server");
        if (!rpc.srv)
            return 1;

        // ---- 178a: 2D, explicit format differs from the extension ---------------------------
        const QString g2 = make2DGraph178(rpc, w.win);
        CHECK178(!g2.isEmpty(), "a: plot.xy");
        if (!g2.isEmpty()) {
            // Sanity: the extension alone still decides when no format is given.
            expectExact178(rpc, "a", g2, dir, QStringLiteral("plain_2d.pdf"), QString(), "pdf");
            expectExact178(rpc, "a", g2, dir, QStringLiteral("f2d_pdf.png"),
                           QStringLiteral("pdf"), "pdf");
            expectExact178(rpc, "a", g2, dir, QStringLiteral("f2d_svg.png"),
                           QStringLiteral("svg"), "svg");
#ifdef Q_OS_WIN
            expectExact178(rpc, "a", g2, dir, QStringLiteral("f2d_emf.png"),
                           QStringLiteral("emf"), "emf");
#endif
            expectExact178(rpc, "a", g2, dir, QStringLiteral("f2d_png.pdf"),
                           QStringLiteral("png"), "png");
            // Upper-case format and an extension that already matches must work too.
            expectExact178(rpc, "a", g2, dir, QStringLiteral("f2d_upper.svg"),
                           QStringLiteral("SVG"), "svg");

            // ---- 178b: 2D eps / ps -------------------------------------------------------------
            expectPostScript178(rpc, "b", g2, dir, QStringLiteral("f2d_eps.png"),
                                QStringLiteral("eps"), false);
            expectPostScript178(rpc, "b", g2, dir, QStringLiteral("f2d_ps.png"),
                                QStringLiteral("ps"), false);
            // A *.eps path with format=pdf is plain PDF at the requested path.
            expectExact178(rpc, "b", g2, dir, QStringLiteral("f2d_pdf.eps"),
                           QStringLiteral("pdf"), "pdf");
        }

        // ---- 178c: 3D ----------------------------------------------------------------------
        const QJsonObject r3 = rpc.call(
                QStringLiteral("plot.3d_function"),
                QJsonObject { { QStringLiteral("formula"), QStringLiteral("sin(x)*cos(y)") },
                              { QStringLiteral("x_min"), -3 },
                              { QStringLiteral("x_max"), 3 },
                              { QStringLiteral("y_min"), -3 },
                              { QStringLiteral("y_max"), 3 },
                              { QStringLiteral("graph_name"), QStringLiteral("S178") } });
        CHECK178(!r3.contains(QStringLiteral("error")), "c: plot.3d_function: " << compact178(r3));
        if (!r3.contains(QStringLiteral("error"))) {
            const QString g3 = QStringLiteral("S178");
            expectExact178(rpc, "c", g3, dir, QStringLiteral("plain_3d.pdf"), QString(), "pdf");
            expectExact178(rpc, "c", g3, dir, QStringLiteral("f3d_pdf.png"),
                           QStringLiteral("pdf"), "pdf");
            expectExact178(rpc, "c", g3, dir, QStringLiteral("f3d_svg.png"),
                           QStringLiteral("svg"), "svg");
#ifdef Q_OS_WIN
            expectExact178(rpc, "c", g3, dir, QStringLiteral("f3d_emf.png"),
                           QStringLiteral("emf"), "emf");
#endif
            expectExact178(rpc, "c", g3, dir, QStringLiteral("f3d_png.pdf"),
                           QStringLiteral("png"), "png");
            expectPostScript178(rpc, "c", g3, dir, QStringLiteral("f3d_eps.png"),
                                QStringLiteral("eps"), true);
        }

        // ---- 178d: no temporaries left -----------------------------------------------------
        const QStringList left =
                dir.entryList(QStringList() << QStringLiteral(".tgrpc_*"),
                              QDir::Files | QDir::Hidden);
        CHECK178(left.isEmpty(), "d: temporary files left behind: "
                                         << left.join(QStringLiteral(", ")).toStdString());
    }

    if (g178Failures == 0)
        std::cout << "[PASS] Suite 178 passed.\n";
    else
        std::cerr << "[FAIL] Suite 178: " << g178Failures << " failure(s).\n";
    return g178Failures == 0 ? 0 : 1;
}

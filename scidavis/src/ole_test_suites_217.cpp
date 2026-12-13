/***************************************************************************
    File                 : ole_test_suites_217.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 217 (#948):
                           1) lab_slide_83mm all-4-edge CJK Double-Y Bode with
                              explicit set_legend(position="outside_right") and
                              short labels (Z_mag / Phase_deg) expands page width
                              under auto_layout() rather than collapsing canvas
                              to ~103 px; preserves >= 83.3 mm page height,
                              inspect.healthy == true, LayoutLint.isClean() == true,
                              0 border ink, and SVG <clipPath> >= 1.
                           2) LayoutLint::check() catches narrow squashed
                              AxisTitle clipping consistently with graph.inspect().
                           3) Control cases: default Bode without outside_right
                              and Bode with long outside_right legend labels.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <qwt_plot.h>
#include <qwt_plot_layout.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g217Failures = 0;

#define CHECK217(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 217" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g217Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump217(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppOwner217
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppOwner217(ApplicationWindow *w)
        : win(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (win) {
            win->setHeadlessMode(true);
            win->setAttribute(Qt::WA_DontShowOnScreen, true);
            win->applyUserSettings();
            win->switchToEnglish();
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
            win->resize(1600, 1100);
            win->show();
            pump217(25);
        }
    }
    ~AppOwner217()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    AppOwner217(const AppOwner217 &) = delete;
    AppOwner217 &operator=(const AppOwner217 &) = delete;
};

struct Rpc217
{
    PythonAutomationServer *srv = nullptr;
    int id = 21700;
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

std::string compact217(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QString graphName217(const QJsonObject &resp)
{
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const QString g = r.value(QStringLiteral("graph")).toString();
    return !g.isEmpty() ? g : r.value(QStringLiteral("name")).toString();
}

MultiLayer *findMultiLayer217(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

int countOuterBorderInkPixels217(const QImage &img)
{
    if (img.isNull() || img.width() < 4 || img.height() < 4)
        return -1;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    const int w = rgb.width();
    const int h = rgb.height();
    int ink = 0;
    auto isInk = [](QRgb px) {
        return qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245;
    };
    const QRgb *topRow = reinterpret_cast<const QRgb *>(rgb.constScanLine(0));
    const QRgb *botRow = reinterpret_cast<const QRgb *>(rgb.constScanLine(h - 1));
    for (int x = 0; x < w; ++x) {
        if (isInk(topRow[x]))
            ++ink;
        if (isInk(botRow[x]))
            ++ink;
    }
    for (int y = 1; y < h - 1; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        if (isInk(row[0]))
            ++ink;
        if (isInk(row[w - 1]))
            ++ink;
    }
    return ink;
}

int countNonWhitePixels217(const QImage &img)
{
    if (img.isNull() || img.width() <= 0 || img.height() <= 0)
        return 0;
    const QImage rgba = img.convertToFormat(QImage::Format_ARGB32);
    int count = 0;
    for (int y = 0; y < rgba.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(rgba.constScanLine(y));
        for (int x = 0; x < rgba.width(); ++x) {
            const QRgb px = line[x];
            if (qAlpha(px) > 16 && (qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245))
                ++count;
        }
    }
    return count;
}

bool hasWarningCode217(const QJsonArray &warnings, const QString &code)
{
    for (const QJsonValue &wv : warnings) {
        if (wv.toObject().value(QStringLiteral("code")).toString() == code)
            return true;
    }
    return false;
}

Table *createBodeTable217(ApplicationWindow *win, const QString &name, const QString &y1ColName,
                          const QString &y2ColName)
{
    Table *t = win->newTable(name, 20, 3);
    if (!t)
        return nullptr;
    t->setColName(0, QStringLiteral("Freq"));
    t->setColName(1, y1ColName);
    t->setColName(2, y2ColName);
    for (int i = 0; i < 20; ++i) {
        const double f = 0.3 * std::pow(10.0, double(i) / 3.0);
        const double z = 1000.0 / std::sqrt(1.0 + std::pow(f / 100.0, 2.0)) + 10.0;
        const double ph = -std::atan(f / 100.0) * 180.0 / 3.14159265358979323846;
        t->setCell(i, 0, f);
        t->setCell(i, 1, z);
        t->setCell(i, 2, ph);
    }
    return t;
}

void runBodeSlideCase217(Rpc217 &rpc, ApplicationWindow *win, const QDir &dir, const char *tag,
                         const QString &tblName, const QString &y1Col, const QString &y2Col,
                         bool forceOutsideRight, bool verifyPreCollapseCatch)
{
    Table *t = createBodeTable217(win, tblName, y1Col, y2Col);
    CHECK217(t != nullptr, tag << ": table creation failed");
    if (!t)
        return;

    const QString gName = graphName217(rpc.call(
            QStringLiteral("plot.double_y"),
            QJsonObject{ { QStringLiteral("table"), t->name() },
                         { QStringLiteral("x_col"), QStringLiteral("Freq") },
                         { QStringLiteral("y1_col"), y1Col },
                         { QStringLiteral("y2_col"), y2Col } }));
    CHECK217(!gName.isEmpty(), tag << ": plot.double_y failed");

    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("x") },
                          { QStringLiteral("scale"), QStringLiteral("log10") },
                          { QStringLiteral("title"),
                            QStringLiteral("交流周波数 <i>f</i> / Hz (対数スケール全辺余白検証)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("y") },
                          { QStringLiteral("scale"), QStringLiteral("log10") },
                          { QStringLiteral("title"),
                            QStringLiteral("インピーダンス絶対値 |Z| / Ω (左軸外縁クリアランス)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("right") },
                          { QStringLiteral("title"),
                            QStringLiteral("位相角 <i>θ</i> / deg (右軸+90°回転タイトル外縁検証)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("top") },
                          { QStringLiteral("title"),
                            QStringLiteral("上部補助軸の長い日本語タイトル配置クリアランス検証") } });
    rpc.call(QStringLiteral("graph.set_title"),
             QJsonObject{
                     { QStringLiteral("graph"), gName },
                     { QStringLiteral("title"),
                       QStringLiteral("電気化学インピーダンス分光 (EIS) ボード線図:\n複数行日本語グラフタイトルおよび全辺軸タイトル検証") } });
    rpc.call(QStringLiteral("graph.apply_style_preset"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });

    if (forceOutsideRight) {
        const QJsonObject legResp = rpc.call(
                QStringLiteral("graph.set_legend"),
                QJsonObject{ { QStringLiteral("graph"), gName },
                             { QStringLiteral("position"), QStringLiteral("outside_right") } });
        CHECK217(!legResp.contains(QStringLiteral("error")),
                 tag << ": set_legend(outside_right) failed: " << compact217(legResp));
    }

    MultiLayer *ml = findMultiLayer217(win, gName);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK217(ml && g && g->plotWidget(), tag << ": MultiLayer/Graph missing");
    if (!ml || !g || !g->plotWidget())
        return;

    if (verifyPreCollapseCatch) {
        const QJsonObject preInsp = rpc.call(QStringLiteral("graph.inspect"),
                                             QJsonObject{ { QStringLiteral("graph"), gName } })
                                            .value(QStringLiteral("result"))
                                            .toObject();
        const LayoutLint::Report preLint = LayoutLint::check(ml);
        const bool inspFlagged = !preInsp.value(QStringLiteral("healthy")).toBool(true)
                && (hasWarningCode217(preInsp.value(QStringLiteral("warnings")).toArray(),
                                      QStringLiteral("AXIS_TITLE_CLIPPED"))
                    || hasWarningCode217(preInsp.value(QStringLiteral("warnings")).toArray(),
                                         QStringLiteral("LEGEND_CLIPPED")));
        CHECK217(inspFlagged,
                 tag << ": expected pre-auto_layout graph.inspect to flag clipping: "
                     << compact217(preInsp));
        CHECK217(!preLint.isClean(),
                 tag << ": LayoutLint::check() returned clean on squeezed pre-auto_layout graph "
                        "while graph.inspect() flagged warnings");
    }

    const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                    QJsonObject{ { QStringLiteral("graph"), gName } });
    CHECK217(!al.contains(QStringLiteral("error")),
             tag << ": auto_layout error: " << compact217(al));

    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    CHECK217(insp.value(QStringLiteral("healthy")).toBool(false),
             tag << ": post-auto_layout graph.inspect not healthy: " << compact217(insp));

    const LayoutLint::Report postLint = LayoutLint::check(ml);
    CHECK217(postLint.isClean(),
             tag << ": post-auto_layout LayoutLint not clean: "
                 << postLint.logLines().join(QStringLiteral(" | ")).toStdString());

    // Preserve >= 83.3 mm page height and keep inner plot canvas balanced
    const double pageHMm = ml->pageHeightPhysical()
            * ((ml->pageUnit() == MultiLayer::UnitInch)
                       ? 25.4
                       : ((ml->pageUnit() == MultiLayer::UnitCm) ? 10.0 : 1.0));
    CHECK217(pageHMm >= 83.2, tag << ": page height shrunk below 83.3 mm (" << pageHMm << ")");

    g->plotWidget()->updateLayout();
    const QRect cr = g->plotWidget()->plotLayout()
            ? g->plotWidget()->plotLayout()->canvasRect()
            : QRect();
    const double z = std::max(0.25, ml->pageZoom());
    CHECK217(cr.width() >= qRound(120.0 * std::max(1.0, z))
                     && cr.height() >= qRound(90.0 * std::max(1.0, z))
                     && double(cr.width()) >= 0.70 * double(cr.height()),
             tag << ": collapsed/unbalanced canvasRect " << cr.width() << "x" << cr.height()
                 << " (zoom=" << z << ")");
    if (forceOutsideRight) {
        CHECK217(g->plotWidget()->property("_outsideRightMargin").toInt() > 0,
                 tag << ": explicit outside_right legend was dropped during auto_layout");
    }

    const QString png300 = dir.filePath(QStringLiteral("217_%1_300.png").arg(QLatin1String(tag)));
    const QString svgPath = dir.filePath(QStringLiteral("217_%1.svg").arg(QLatin1String(tag)));
    const QString pdfPath = dir.filePath(QStringLiteral("217_%1.pdf").arg(QLatin1String(tag)));
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), png300 },
                          { QStringLiteral("dpi"), 300 } });
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), svgPath } });
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), pdfPath } });

    const QImage img(png300);
    CHECK217(!img.isNull() && countNonWhitePixels217(img) > 1500,
             tag << ": 300dpi PNG missing or blank");
    CHECK217(countOuterBorderInkPixels217(img) == 0,
             tag << ": 300dpi PNG outer border ink != 0");

    QFile svgFile(svgPath);
    CHECK217(svgFile.open(QIODevice::ReadOnly), tag << ": SVG open failed");
    if (svgFile.isOpen()) {
        const QByteArray svgBytes = svgFile.readAll();
        CHECK217(svgBytes.contains("<clipPath"),
                 tag << ": exported SVG missing <clipPath> elements");
    }

    QFile pdfFile(pdfPath);
    CHECK217(pdfFile.open(QIODevice::ReadOnly) && pdfFile.size() > 1024,
             tag << ": PDF export failed/empty");
    if (pdfFile.isOpen()) {
        const QByteArray pdfBytes = pdfFile.readAll();
        CHECK217(pdfBytes.contains("/ToUnicode"), tag << ": PDF missing /ToUnicode CMap");
    }
}

} // namespace

int runSuite217BodeOutsideRightExpansion(ApplicationWindow * /*mw*/)
{
    g217Failures = 0;
    QTemporaryDir tmpDir;
    CHECK217(tmpDir.isValid(), ": QTemporaryDir creation failed");
    const QDir dir(tmpDir.path());

    AppOwner217 app(new ApplicationWindow());
    PythonAutomationServer srv(app.win);
    Rpc217 rpc{ &srv };

    // 217a: Exact #948 repro - lab_slide_83mm + all-edge CJK Double-Y Bode + outside_right w/ short labels
    runBodeSlideCase217(rpc, app.win, dir, "a_short_outr", QStringLiteral("Bode217a"),
                        QStringLiteral("Z_mag"), QStringLiteral("Phase_deg"), true, true);

    // 217b: Control - default Bode without outside_right
    runBodeSlideCase217(rpc, app.win, dir, "b_default", QStringLiteral("Bode217b"),
                        QStringLiteral("Z_mag"), QStringLiteral("Phase_deg"), false, false);

    // 217c: Control - Bode with long outside_right legend labels
    runBodeSlideCase217(rpc, app.win, dir, "c_long_outr", QStringLiteral("Bode217c"),
                        QStringLiteral("Impedance_Magnitude_Ohm"),
                        QStringLiteral("Phase_Angle_Degrees_Lag"), true, false);

    if (g217Failures == 0)
        std::cout << "[PASS] Suite 217 passed.\n";
    return (g217Failures == 0) ? 0 : 1;
}

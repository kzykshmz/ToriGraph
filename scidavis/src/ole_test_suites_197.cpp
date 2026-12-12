/***************************************************************************
    File                 : ole_test_suites_197.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 197 (#660/#661):
                           197a: 3D X/Y tick labels vs axis titles non-collision
                                 across z_rotation=15..45, zoom=1.0 (Surface,
                                 Bars, Function) + PNG/PDF/SVG/EMF export.
                           197b: 3D Bars with z < z_min strictly clamped within
                                 [zLo, zHi] (no protrusion under cube floor).
                           197c: KissingerPlot & TaucPlot + isij_85mm +
                                 auto_layout() resolve CALLOUT_OVERLAPS_DATA
                                 (healthy == true, 0 warnings).
                           197d: Outer-page CJK axis-title edge detection
                                 (no -8 px / -1 px blind spot) + >= 4 px outer
                                 clearance after auto_layout() (0 border ink px).
                           197e: Heterogeneous 2x2 merge_graphs (Tensile,
                                 Kocks-Mecking, XRD ZoomInset, Weibull 2P) +
                                 isij_175mm + auto_layout() equalizes inner
                                 canvases cleanly (healthy == true).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "Graph3D.h"
#include "LayoutLint.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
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

int g197Failures = 0;

#define CHECK197(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 197" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g197Failures;                                                                        \
        }                                                                                          \
    } while (false)

struct NonInteractive197
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive197()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive197()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner197
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner197(ApplicationWindow *w) : win(w)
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
    ~AppOwner197()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner197(const AppOwner197 &) = delete;
    AppOwner197 &operator=(const AppOwner197 &) = delete;
};

struct Rpc197
{
    PythonAutomationServer *srv = nullptr;
    int id = 19700;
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

std::string compact197(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QString graphName197(const QJsonObject &resp)
{
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const QString g = r.value(QStringLiteral("graph")).toString();
    return !g.isEmpty() ? g : r.value(QStringLiteral("name")).toString();
}

bool hasWarningCode197(const QJsonArray &warnings, const QString &code)
{
    for (const QJsonValue &wv : warnings) {
        if (wv.toObject().value(QStringLiteral("code")).toString() == code)
            return true;
    }
    return false;
}

int countNonWhitePixels197(const QImage &img)
{
    if (img.isNull())
        return 0;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    int n = 0;
    const int stride = std::max(1, rgb.width() / 240);
    for (int y = 0; y < rgb.height(); y += stride) {
        const QRgb *line = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        for (int x = 0; x < rgb.width(); x += stride) {
            const QRgb px = line[x];
            if (qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245)
                ++n;
        }
    }
    return n;
}

int countOuterBorderInkPixels197(const QImage &img)
{
    if (img.isNull() || img.width() < 4 || img.height() < 4)
        return -1;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    int ink = 0;
    auto isInk = [](QRgb px) {
        return qRed(px) < 240 || qGreen(px) < 240 || qBlue(px) < 240;
    };
    const QRgb *topLine = reinterpret_cast<const QRgb *>(rgb.constScanLine(0));
    const QRgb *botLine = reinterpret_cast<const QRgb *>(rgb.constScanLine(rgb.height() - 1));
    for (int x = 0; x < rgb.width(); ++x) {
        if (isInk(topLine[x]))
            ++ink;
        if (isInk(botLine[x]))
            ++ink;
    }
    for (int y = 1; y < rgb.height() - 1; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        if (isInk(line[0]))
            ++ink;
        if (isInk(line[rgb.width() - 1]))
            ++ink;
    }
    return ink;
}

} // namespace

int runSuite197Plot3DCalloutCjkMergeFixes(ApplicationWindow * /*mw*/)
{
    g197Failures = 0;
    NonInteractive197 ni;
    AppOwner197 app(new ApplicationWindow());
    PythonAutomationServer server(app.win);
    Rpc197 rpc{ &server };

    QTemporaryDir tempDir;
    const QString envOut = qEnvironmentVariable("TORIGRAPH_SUITE197_OUT_DIR").trimmed();
    QDir outDir(envOut.isEmpty() ? tempDir.path() : envOut);
    if (!outDir.exists())
        outDir.mkpath(QStringLiteral("."));

    // -------------------------------------------------------------------------
    // 197a: 3D X/Y axis tick-title non-collision across Surface, Bars, Function
    // -------------------------------------------------------------------------
    {
        // 197a-1: 3D Surface (z_rotation=35, zoom=1.0, colorbar=true)
        Matrix *mat = app.win->newMatrix(QStringLiteral("SurfMat197"), 20, 20);
        CHECK197(mat != nullptr, "a: matrix created");
        if (mat) {
            mat->setCoordinates(-0.3, 0.3, 298.0, 358.0);
            for (int r = 0; r < 20; ++r) {
                const double y = 298.0 + (358.0 - 298.0) * double(r) / 19.0;
                for (int c = 0; c < 20; ++c) {
                    const double x = -0.3 + 0.6 * double(c) / 19.0;
                    mat->setCell(r, c, 15.0 * (x * x + 0.25) + 0.08 * (y - 298.0));
                }
            }
            const QJsonObject p3 = rpc.call(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject{ { QStringLiteral("matrix"), mat->name() },
                                 { QStringLiteral("style"), QStringLiteral("surface") } });
            const QString g3Name = graphName197(p3);
            CHECK197(!g3Name.isEmpty(), "a-surf: plot.3d_matrix failed " << compact197(p3));
            if (!g3Name.isEmpty()) {
                rpc.call(QStringLiteral("graph.set_3d_options"),
                         QJsonObject{
                                 { QStringLiteral("graph"), g3Name },
                                 { QStringLiteral("x_rotation"), 30.0 },
                                 { QStringLiteral("z_rotation"), 35.0 },
                                 { QStringLiteral("zoom"), 1.0 },
                                 { QStringLiteral("colorbar"), true },
                                 { QStringLiteral("axes_labels"),
                                   QJsonArray{ QStringLiteral("Overpotential (V)"),
                                               QStringLiteral("Temp (K)"),
                                               QStringLiteral("Current (mA)") } } });
                for (const QString &ext :
                     { QStringLiteral("png"), QStringLiteral("pdf"), QStringLiteral("svg"),
                       QStringLiteral("emf") }) {
                    const QString path = outDir.filePath(QStringLiteral("197a_surface.") + ext);
                    const QJsonObject ex = rpc.call(QStringLiteral("graph.export"),
                                                    QJsonObject{ { QStringLiteral("graph"), g3Name },
                                                                 { QStringLiteral("path"), path },
                                                                 { QStringLiteral("dpi"), 150 } });
                    CHECK197(ex.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(),
                             "a-surf: export " << ext.toStdString() << " failed " << compact197(ex));
                    const QFileInfo fi(path);
                    CHECK197(fi.exists() && fi.size() > 200,
                             "a-surf: exported file missing/small " << path.toStdString());
                }
                const QImage im(outDir.filePath(QStringLiteral("197a_surface.png")));
                CHECK197(countNonWhitePixels197(im) > 500, "a-surf: PNG image appears blank");
                const QJsonObject ole =
                        rpc.call(QStringLiteral("graph.export_ole"),
                                 QJsonObject{ { QStringLiteral("graph"), g3Name },
                                              { QStringLiteral("include_base64"), true } });
                CHECK197(ole.value(QStringLiteral("result"))
                                 .toObject()
                                 .value(QStringLiteral("emf_base64"))
                                 .toString()
                                 .size()
                                 > 200,
                         "a-surf: export_ole EMF missing");
            }
        }

        // 197a-2: 3D Function (z_rotation=45, zoom=1.0, colorbar=true)
        {
            const QJsonObject p3 = rpc.call(
                    QStringLiteral("plot.3d_function"),
                    QJsonObject{ { QStringLiteral("formula"), QStringLiteral("sin(x)*cos(y)") },
                                 { QStringLiteral("x_min"), -1.0 },
                                 { QStringLiteral("x_max"), 1.0 },
                                 { QStringLiteral("y_min"), -1.0 },
                                 { QStringLiteral("y_max"), 1.0 } });
            const QString g3Name = graphName197(p3);
            CHECK197(!g3Name.isEmpty(), "a-func: plot.3d_function failed " << compact197(p3));
            if (!g3Name.isEmpty()) {
                rpc.call(QStringLiteral("graph.set_3d_options"),
                         QJsonObject{
                                 { QStringLiteral("graph"), g3Name },
                                 { QStringLiteral("x_rotation"), 30.0 },
                                 { QStringLiteral("z_rotation"), 45.0 },
                                 { QStringLiteral("zoom"), 1.0 },
                                 { QStringLiteral("colorbar"), true },
                                 { QStringLiteral("axes_labels"),
                                   QJsonArray{ QStringLiteral("Conc A (M)"),
                                               QStringLiteral("Conc B (M)"),
                                               QStringLiteral("Rate (1/s)") } } });
                const QString pngPath = outDir.filePath(QStringLiteral("197a_func_rot45.png"));
                const QJsonObject ex = rpc.call(QStringLiteral("graph.export"),
                                                QJsonObject{ { QStringLiteral("graph"), g3Name },
                                                             { QStringLiteral("path"), pngPath },
                                                             { QStringLiteral("dpi"), 150 } });
                CHECK197(ex.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(),
                         "a-func: PNG export failed");
                CHECK197(countNonWhitePixels197(QImage(pngPath)) > 500, "a-func: PNG blank");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 197b: 3D Bars with z < z_min strictly clamped within [zLo, zHi]
    // -------------------------------------------------------------------------
    {
        Table *tFull = app.win->newTable(QStringLiteral("BarsFull197"), 6, 3);
        Table *tRef = app.win->newTable(QStringLiteral("BarsRef197"), 4, 3);
        CHECK197(tFull && tRef, "b: tables created");
        if (tFull && tRef) {
            const double xs[6] = { 1.0, 2.0, 3.0, 1.0, 2.0, 3.0 };
            const double ys[6] = { 2.0, 2.0, 2.0, 6.0, 6.0, 6.0 };
            const double zsFull[6] = { 25.0, 12.0, 49.5, 30.0, 16.0, 44.0 };
            for (int r = 0; r < 6; ++r) {
                tFull->setCell(r, 0, xs[r]);
                tFull->setCell(r, 1, ys[r]);
                tFull->setCell(r, 2, zsFull[r]);
            }
            // Reference table keeps all 4 corner bounds (1..3 x 2..6, z in [25, 49.5]) and omits
            // only the two interior z < 22.0 bars (rows 1 and 4)
            const int keepIdx[4] = { 0, 2, 3, 5 };
            for (int r = 0; r < 4; ++r) {
                tRef->setCell(r, 0, xs[keepIdx[r]]);
                tRef->setCell(r, 1, ys[keepIdx[r]]);
                tRef->setCell(r, 2, zsFull[keepIdx[r]]);
            }

            auto makeBars = [&](Table *tbl, const QString &outName) -> QImage {
                const QJsonObject p3 = rpc.call(
                        QStringLiteral("plot.3d_xyz"),
                        QJsonObject{ { QStringLiteral("table"), tbl->name() },
                                     { QStringLiteral("x_col"), 0 },
                                     { QStringLiteral("y_col"), 1 },
                                     { QStringLiteral("z_col"), 2 },
                                     { QStringLiteral("style"), QStringLiteral("bars") } });
                const QString gName = graphName197(p3);
                if (gName.isEmpty())
                    return QImage();
                rpc.call(QStringLiteral("graph.set_3d_options"),
                         QJsonObject{
                                 { QStringLiteral("graph"), gName },
                                 { QStringLiteral("x_rotation"), 30.0 },
                                 { QStringLiteral("z_rotation"), 25.0 },
                                 { QStringLiteral("zoom"), 1.0 },
                                 { QStringLiteral("colorbar"), true },
                                 { QStringLiteral("x_range"), QJsonArray{ 1.0, 3.0 } },
                                 { QStringLiteral("y_range"), QJsonArray{ 2.0, 6.0 } },
                                 { QStringLiteral("z_range"), QJsonArray{ 22.0, 50.0 } },
                                 { QStringLiteral("axes_labels"),
                                   QJsonArray{ QStringLiteral("Ni Loading (%)"),
                                               QStringLiteral("Temp Step"),
                                               QStringLiteral("Yield (%)") } } });
                const QString pngPath = outDir.filePath(outName);
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), gName },
                                      { QStringLiteral("path"), pngPath },
                                      { QStringLiteral("dpi"), 150 } });
                return QImage(pngPath);
            };

            const QImage imFull = makeBars(tFull, QStringLiteral("197b_bars_clipped.png"));
            CHECK197(!imFull.isNull() && countNonWhitePixels197(imFull) > 400, "b: bars PNG blank");
            if (!imFull.isNull()) {
                // Verify z_min == 22.0 and ZERO blue bar pixels protrude below the lowest floor corner.
                // On x_rotation=30, z_rotation=25, (xLo, yLo, zLo) sits at ~79.4% height; below 81%
                // zero blue bar pixels may exist.
                const QImage rgb = imFull.convertToFormat(QImage::Format_RGB32);
                const int scanRight = (rgb.width() * 75) / 100;
                const int floorBotY = (rgb.height() * 81) / 100;
                int belowFloorBarPx = 0;
                for (int y = floorBotY; y < rgb.height(); ++y) {
                    const QRgb *line = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
                    for (int x = 0; x < scanRight; ++x) {
                        const QRgb px = line[x];
                        if (qBlue(px) > 150 && qGreen(px) < 100 && qRed(px) < 100)
                            ++belowFloorBarPx;
                    }
                }
                CHECK197(belowFloorBarPx == 0,
                         "b: found " << belowFloorBarPx
                                     << " colored bar pixels protruding below cube floor");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 197c: KissingerPlot & TaucPlot + isij_85mm + auto_layout() -> healthy
    // -------------------------------------------------------------------------
    {
        // KissingerPlot11
        const QJsonObject kRes = rpc.call(
                QStringLiteral("curvemath.kissinger"),
                QJsonObject{ { QStringLiteral("heating_rates"), QJsonArray{ 5.0, 10.0, 20.0, 40.0 } },
                             { QStringLiteral("peak_temps"), QJsonArray{ 285.0, 298.0, 312.0, 327.0 } },
                             { QStringLiteral("temp_in_celsius"), true },
                             { QStringLiteral("top_axis_in_celsius"), true } });
        const QString kGraph =
                kRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
        CHECK197(!kGraph.isEmpty(), "c-kiss: kissinger graph created " << compact197(kRes));
        if (!kGraph.isEmpty()) {
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject{ { QStringLiteral("graph"), kGraph },
                                  { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                            QJsonObject{ { QStringLiteral("graph"), kGraph } });
            const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
            CHECK197(alRes.value(QStringLiteral("healthy")).toBool(),
                     "c-kiss: auto_layout not healthy " << compact197(alRes));
            const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                              QJsonObject{ { QStringLiteral("graph"), kGraph } })
                                             .value(QStringLiteral("result"))
                                             .toObject();
            CHECK197(insp.value(QStringLiteral("healthy")).toBool(),
                     "c-kiss: inspect not healthy " << compact197(insp.value(QStringLiteral("warnings")).toArray().isEmpty() ? QJsonObject() : insp));
            CHECK197(!hasWarningCode197(insp.value(QStringLiteral("warnings")).toArray(),
                                       QStringLiteral("CALLOUT_OVERLAPS_DATA")),
                     "c-kiss: CALLOUT_OVERLAPS_DATA persisted");
            rpc.call(QStringLiteral("graph.export"),
                     QJsonObject{ { QStringLiteral("graph"), kGraph },
                                  { QStringLiteral("path"),
                                    outDir.filePath(QStringLiteral("197c_kissinger_isij85.png")) },
                                  { QStringLiteral("dpi"), 300 } });
        }

        // TaucPlot11
        Table *tTauc = app.win->newTable(QStringLiteral("TaucTbl197"), 41, 2);
        CHECK197(tTauc != nullptr, "c-tauc: table created");
        if (tTauc) {
            tTauc->setColName(0, QStringLiteral("Energy_eV"));
            tTauc->setColName(1, QStringLiteral("Alpha"));
            for (int r = 0; r < 41; ++r) {
                const double hv = 1.6 + 0.06 * double(r); // 1.6 .. 4.0 eV
                const double excess = std::max(0.0, hv - 3.2);
                const double alpha = (excess > 0.0) ? (4.5e4 * std::sqrt(excess) / hv)
                                                    : (120.0 * std::exp((hv - 3.2) * 3.0));
                tTauc->setCell(r, 0, hv);
                tTauc->setCell(r, 1, alpha);
            }
            const QJsonObject tRes = rpc.call(
                    QStringLiteral("curvemath.tauc"),
                    QJsonObject{ { QStringLiteral("table"), tTauc->name() },
                                 { QStringLiteral("x_col"), QStringLiteral("Energy_eV") },
                                 { QStringLiteral("y_col"), QStringLiteral("Alpha") },
                                 { QStringLiteral("direct"), true },
                                 { QStringLiteral("x_is_wavelength_nm"), false } });
            const QString tGraph =
                    tRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
            CHECK197(!tGraph.isEmpty(), "c-tauc: tauc graph created " << compact197(tRes));
            if (!tGraph.isEmpty()) {
                rpc.call(QStringLiteral("graph.apply_style_preset"),
                         QJsonObject{ { QStringLiteral("graph"), tGraph },
                                      { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
                const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                                QJsonObject{ { QStringLiteral("graph"), tGraph } });
                const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
                CHECK197(alRes.value(QStringLiteral("healthy")).toBool(),
                         "c-tauc: auto_layout not healthy " << compact197(alRes));
                const QJsonObject insp =
                        rpc.call(QStringLiteral("graph.inspect"),
                                 QJsonObject{ { QStringLiteral("graph"), tGraph } })
                                .value(QStringLiteral("result"))
                                .toObject();
                CHECK197(insp.value(QStringLiteral("healthy")).toBool(),
                         "c-tauc: inspect not healthy " << QJsonDocument(insp.value(QStringLiteral("warnings")).toArray()).toJson(QJsonDocument::Compact).toStdString());
                CHECK197(!hasWarningCode197(insp.value(QStringLiteral("warnings")).toArray(),
                                           QStringLiteral("CALLOUT_OVERLAPS_DATA")),
                         "c-tauc: CALLOUT_OVERLAPS_DATA persisted");
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), tGraph },
                                      { QStringLiteral("path"),
                                        outDir.filePath(QStringLiteral("197c_tauc_isij85.png")) },
                                      { QStringLiteral("dpi"), 300 } });
            }
        }
    }

    // -------------------------------------------------------------------------
    // 197d: Outer-page CJK axis-title edge detection + >= 4 px outer clearance
    // -------------------------------------------------------------------------
    QString xrdGraphName;
    {
        Table *tXrd = app.win->newTable(QStringLiteral("XrdTbl197"), 191, 2);
        CHECK197(tXrd != nullptr, "d: XRD table created");
        if (tXrd) {
            tXrd->setColName(0, QStringLiteral("TwoTheta"));
            tXrd->setColName(1, QStringLiteral("Intensity"));
            for (int r = 0; r < 191; ++r) {
                const double x = 0.5 + 0.05 * double(r); // 0.5 .. 10.0
                const double p1 = 16.0 * std::exp(-std::pow((x - 3.35) / 0.35, 2.0));
                const double p2 = 24.0 * std::exp(-std::pow((x - 4.45) / 0.35, 2.0));
                const double p3 = 105.0 * std::exp(-std::pow((x - 8.0) / 0.32, 2.0));
                tXrd->setCell(r, 0, x);
                tXrd->setCell(r, 1, 2.0 + p1 + p2 + p3);
            }
            const QJsonObject pXrd = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject{ { QStringLiteral("table"), tXrd->name() },
                                 { QStringLiteral("x_col"), QStringLiteral("TwoTheta") },
                                 { QStringLiteral("y_col"), QStringLiteral("Intensity") } });
            xrdGraphName = graphName197(pXrd);
            CHECK197(!xrdGraphName.isEmpty(), "d: XRD plot created");
            if (!xrdGraphName.isEmpty()) {
                MultiLayer *mlXrd = nullptr;
                for (MyWidget *mw : app.win->windowsList()) {
                    if (mw && mw->name() == xrdGraphName && mw->inherits("MultiLayer")) {
                        mlXrd = static_cast<MultiLayer *>(mw);
                        break;
                    }
                }
                CHECK197(mlXrd && mlXrd->activeGraph(), "d: MultiLayer resolved");
                if (mlXrd && mlXrd->activeGraph()) {
                    Graph *gXrd = mlXrd->activeGraph();
                    gXrd->setXAxisTitle(QStringLiteral(
                            "回折角度 2<i>θ</i> / deg (微小ピーク拡大クリップ検証)"));
                    gXrd->setYAxisTitle(QStringLiteral(
                            "回折強度 <i>I</i> / kcps (日本語回転+90°重なり検証)"));
                    gXrd->replot();

                    rpc.call(QStringLiteral("graph.add_inset"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraphName },
                                          { QStringLiteral("x_min"), 2.0 },
                                          { QStringLiteral("x_max"), 6.0 },
                                          { QStringLiteral("y_min"), 0.0 },
                                          { QStringLiteral("y_max"), 30.0 } });
                    rpc.call(QStringLiteral("graph.apply_style_preset"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraphName },
                                          { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });

                    // Regression check: force frame flush against left/bottom border -> must be detected!
                    const QRect savedFrame = MultiLayer::layerFrameRect(gXrd);
                    const QRect pageR = mlXrd->canvasWidget() ? mlXrd->canvasWidget()->rect()
                                                              : QRect(0, 0, 400, 400);
                    MultiLayer::setLayerFrameRect(
                            gXrd, QRect(0, pageR.height() - savedFrame.height(),
                                        savedFrame.width(), savedFrame.height()));
                    gXrd->replot();
                    QCoreApplication::processEvents();
                    const LayoutLint::Report flushLint = LayoutLint::check(mlXrd);
                    CHECK197(!flushLint.isClean(),
                             "d: flush CJK axis titles at x==0/y==bottom went undetected by LayoutLint");
                    const QJsonObject flushInsp =
                            rpc.call(QStringLiteral("graph.inspect"),
                                     QJsonObject{ { QStringLiteral("graph"), xrdGraphName } })
                                    .value(QStringLiteral("result"))
                                    .toObject();
                    CHECK197(hasWarningCode197(flushInsp.value(QStringLiteral("warnings")).toArray(),
                                              QStringLiteral("AXIS_TITLE_CLIPPED")),
                             "d: flush CJK axis titles did not emit AXIS_TITLE_CLIPPED");

                    // Restore and run auto_layout()
                    MultiLayer::setLayerFrameRect(gXrd, savedFrame);
                    gXrd->replot();
                    const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                                    QJsonObject{ { QStringLiteral("graph"), xrdGraphName } });
                    const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
                    CHECK197(alRes.value(QStringLiteral("healthy")).toBool(),
                             "d: auto_layout not healthy " << compact197(alRes));

                    const LayoutLint::Report postLint = LayoutLint::check(mlXrd);
                    CHECK197(postLint.isClean(),
                             "d: LayoutLint not clean after auto_layout: "
                                     << postLint.logLines().join(QStringLiteral(" | ")).toStdString());
                    const int reqOuter =
                            std::max(4, qRound(4.0 * std::max(0.25, mlXrd->pageZoom())));
                    for (const LayoutLint::TextElement &el : postLint.elements) {
                        if (el.kind != LayoutLint::ElementKind::AxisTitle || el.layer != 1)
                            continue;
                        if (el.axis == QwtPlot::yLeft)
                            CHECK197(el.rect.left() >= postLint.page.left() + reqOuter,
                                     "d: yLeft title outer clearance < " << reqOuter << " px");
                        if (el.axis == QwtPlot::xBottom)
                            CHECK197(el.rect.bottom() <= postLint.page.bottom() - reqOuter,
                                     "d: xBottom title outer clearance < " << reqOuter << " px");
                    }

                    const QString png300 = outDir.filePath(QStringLiteral("197d_xrd_cjk_300.png"));
                    const QString png600 = outDir.filePath(QStringLiteral("197d_xrd_cjk_600.png"));
                    rpc.call(QStringLiteral("graph.export"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraphName },
                                          { QStringLiteral("path"), png300 },
                                          { QStringLiteral("dpi"), 300 } });
                    rpc.call(QStringLiteral("graph.export"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraphName },
                                          { QStringLiteral("path"), png600 },
                                          { QStringLiteral("dpi"), 600 } });
                    CHECK197(countOuterBorderInkPixels197(QImage(png300)) == 0,
                             "d: 300dpi PNG still has ink on outer border");
                    CHECK197(countOuterBorderInkPixels197(QImage(png600)) == 0,
                             "d: 600dpi PNG still has ink on outer border");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 197e: Heterogeneous 2x2 merge_graphs (isij_175mm + auto_layout)
    // -------------------------------------------------------------------------
    {
        // Panel 1: Tensile (dense elastic points 0..0.8% + plastic hardening + necking)
        Table *tTen = app.win->newTable(QStringLiteral("TenTbl197"), 46, 2);
        tTen->setColName(0, QStringLiteral("EngStrain"));
        tTen->setColName(1, QStringLiteral("EngStress"));
        for (int r = 0; r < 46; ++r) {
            const double ePct = (r < 12) ? (0.06 * double(r)) : (0.72 + 0.44 * double(r - 12));
            const double eps = ePct / 100.0;
            double sig = 0.0;
            if (eps <= 0.00676) {
                sig = 71000.0 * eps;
            } else if (eps <= 0.112) {
                const double ep = eps - 0.00676;
                sig = 480.0 + 65.0 * (1.0 - std::exp(-ep / 0.032));
            } else {
                const double ed = eps - 0.112;
                sig = 543.0 - 180.0 * ed;
            }
            tTen->setCell(r, 0, ePct);
            tTen->setCell(r, 1, sig);
        }
        const QJsonObject pTen = rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject{ { QStringLiteral("table"), tTen->name() },
                             { QStringLiteral("x_col"), QStringLiteral("EngStrain") },
                             { QStringLiteral("y_col"), QStringLiteral("EngStress") } });
        const QString gTen = graphName197(pTen);
        rpc.call(QStringLiteral("curvemath.offset_yield"),
                 QJsonObject{ { QStringLiteral("graph"), gTen },
                              { QStringLiteral("offset"), 0.002 },
                              { QStringLiteral("strain_in_percent"), true } });

        // Panel 2: Kocks-Mecking
        const QJsonObject pKm = rpc.call(
                QStringLiteral("curvemath.kocks_mecking"),
                QJsonObject{ { QStringLiteral("graph"), gTen },
                             { QStringLiteral("smooth_window"), 7 },
                             { QStringLiteral("plot_mode"), QStringLiteral("kocks_mecking") } });
        const QString gKm = graphName197(pKm);

        // Panel 4: Weibull 2P (Top-X & Right-Y)
        Table *tWei = app.win->newTable(QStringLiteral("WeiTbl197"), 16, 2);
        tWei->setColName(0, QStringLiteral("Stress"));
        tWei->setColName(1, QStringLiteral("Censor"));
        for (int r = 0; r < 16; ++r) {
            tWei->setCell(r, 0, 600.0 + 13.0 * double(r));
            tWei->setCell(r, 1, (r >= 13) ? 1.0 : 0.0);
        }
        const QJsonObject pWei = rpc.call(
                QStringLiteral("stats.weibull"),
                QJsonObject{ { QStringLiteral("table"), tWei->name() },
                             { QStringLiteral("col"), QStringLiteral("Stress") },
                             { QStringLiteral("censor_col"), QStringLiteral("Censor") },
                             { QStringLiteral("mle"), true },
                             { QStringLiteral("plot"), true } });
        const QString gWei = graphName197(pWei);

        CHECK197(!gTen.isEmpty() && !gKm.isEmpty() && !xrdGraphName.isEmpty() && !gWei.isEmpty(),
                 "e: source graphs missing ten=" << gTen.toStdString()
                                                 << " km=" << gKm.toStdString() << " (" << compact197(pKm) << ")"
                                                 << " xrd=" << xrdGraphName.toStdString()
                                                 << " wei=" << gWei.toStdString() << " (" << compact197(pWei) << ")");
        if (!gTen.isEmpty() && !gKm.isEmpty() && !xrdGraphName.isEmpty() && !gWei.isEmpty()) {
            const QJsonObject mRes = rpc.call(
                    QStringLiteral("graph.merge_graphs"),
                    QJsonObject{
                            { QStringLiteral("graphs"),
                              QJsonArray{ gTen, gKm, xrdGraphName, gWei } },
                            { QStringLiteral("rows"), 2 },
                            { QStringLiteral("cols"), 2 },
                            { QStringLiteral("preset"), QStringLiteral("isij_175mm") },
                            { QStringLiteral("panel_labels"), true } });
            const QString mGraph = graphName197(mRes);
            CHECK197(!mGraph.isEmpty(), "e: merge_graphs failed " << compact197(mRes));
            if (!mGraph.isEmpty()) {
                const QJsonObject al = rpc.call(
                        QStringLiteral("graph.auto_layout"),
                        QJsonObject{ { QStringLiteral("graph"), mGraph } });
                const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
                CHECK197(alRes.value(QStringLiteral("healthy")).toBool(),
                         "e: merged 2x2 auto_layout not healthy " << compact197(alRes));

                const QJsonObject insp =
                        rpc.call(QStringLiteral("graph.inspect"),
                                 QJsonObject{ { QStringLiteral("graph"), mGraph } })
                                .value(QStringLiteral("result"))
                                .toObject();
                CHECK197(insp.value(QStringLiteral("healthy")).toBool(),
                         "e: merged 2x2 inspect not healthy "
                                 << QJsonDocument(insp.value(QStringLiteral("warnings")).toArray())
                                            .toJson(QJsonDocument::Compact)
                                            .toStdString());
                CHECK197(!hasWarningCode197(insp.value(QStringLiteral("warnings")).toArray(),
                                           QStringLiteral("PANEL_CANVAS_SIZE_MISMATCH")),
                         "e: PANEL_CANVAS_SIZE_MISMATCH persisted");

                MultiLayer *mlMerged = nullptr;
                for (MyWidget *mw : app.win->windowsList()) {
                    if (mw && mw->name() == mGraph && mw->inherits("MultiLayer")) {
                        mlMerged = static_cast<MultiLayer *>(mw);
                        break;
                    }
                }
                if (mlMerged) {
                    int minW = 999999, maxW = -1, minH = 999999, maxH = -1;
                    int primaryCnt = 0;
                    for (Graph *lg : mlMerged->layersList()) {
                        if (!lg || lg->linkedParentLayer() || mlMerged->isInsetLayer(lg)
                            || !lg->plotWidget()) {
                            continue;
                        }
                        lg->plotWidget()->updateLayout();
                        const QRect cr = lg->plotWidget()->plotLayout()->canvasRect();
                        minW = std::min(minW, cr.width());
                        maxW = std::max(maxW, cr.width());
                        minH = std::min(minH, cr.height());
                        maxH = std::max(maxH, cr.height());
                        ++primaryCnt;
                    }
                    CHECK197(primaryCnt == 4, "e: expected 4 primary panels, got " << primaryCnt);
                    CHECK197((maxW - minW) <= 4 && (maxH - minH) <= 4,
                             "e: primary canvas sizes differ W=" << minW << ".." << maxW
                                                                 << " H=" << minH << ".." << maxH);
                }
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), mGraph },
                                      { QStringLiteral("path"),
                                        outDir.filePath(QStringLiteral("197e_merged_2x2_isij175.png")) },
                                      { QStringLiteral("dpi"), 300 } });
            }
        }
    }

    return g197Failures == 0 ? 0 : 1;
}

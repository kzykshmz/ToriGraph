/***************************************************************************
    File                 : ole_test_suites_195.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 195 (#638):
                           195a: 8-row DateTime (yyyy-MM-dd HH:mm) auto_layout()
                                 resolves corner tick collision without 20pt vs
                                 7pt font mismatch (healthy & layout_lint clean).
                           195b: isij_85mm + add_inset(2, 6, 0, 30) + long CJK
                                 axis titles auto_layout() heals inset Y tick
                                 "30" clipping across all layers.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "ScaleDraw.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <qwt_plot.h>
#include <qwt_scale_div.h>

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g195Failures = 0;

#define CHECK195(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 195" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g195Failures;                                                                        \
        }                                                                                          \
    } while (false)

struct NonInteractive195
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive195()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive195()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner195
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner195(ApplicationWindow *w) : win(w)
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
    ~AppOwner195()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner195(const AppOwner195 &) = delete;
    AppOwner195 &operator=(const AppOwner195 &) = delete;
};

struct Rpc195
{
    PythonAutomationServer *srv = nullptr;
    int id = 19500;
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

std::string compact195(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

int countNonWhitePixels195(const QImage &img)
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

double tickFontPt195(Graph *g, int ax)
{
    if (!g)
        return 0.0;
    const QFont f = g->axisFont(ax);
    return (f.pointSizeF() > 0.0) ? f.pointSizeF() : double(f.pointSize());
}

} // namespace

int runSuite195DateTimeAndZoomInsetAutoLayout(ApplicationWindow * /*mw*/)
{
    g195Failures = 0;
    NonInteractive195 ni;
    AppOwner195 app(new ApplicationWindow());
    PythonAutomationServer server(app.win);
    Rpc195 rpc { &server };

    QTemporaryDir tempDir;
    const QString envOut = qEnvironmentVariable("TORIGRAPH_SUITE195_OUT_DIR").trimmed();
    QDir outDir(envOut.isEmpty() ? tempDir.path() : envOut);
    if (!outDir.exists())
        outDir.mkpath(QStringLiteral("."));

    // -------------------------------------------------------------------------
    // 195a: 8-row DateTime (yyyy-MM-dd HH:mm) with 20pt ticks & isij_85mm
    // -------------------------------------------------------------------------
    {
        const QJsonObject mkDt = rpc.call(
                QStringLiteral("table.create"),
                QJsonObject { { QStringLiteral("rows"), 8 },
                              { QStringLiteral("cols"), 2 },
                              { QStringLiteral("name"), QStringLiteral("T195_DateTime") } });
        CHECK195(!mkDt.contains(QStringLiteral("error")),
                 "a: table.create failed: " << compact195(mkDt));

        Table *tDt = app.win->table(QStringLiteral("T195_DateTime"));
        CHECK195(tDt != nullptr, "a: T195_DateTime missing");
        if (tDt) {
            tDt->setColName(0, QStringLiteral("Datetime"));
            tDt->setColName(1, QStringLiteral("Temp"));
            tDt->setColPlotDesignation(0, SciDAVis::X);
            tDt->setColPlotDesignation(1, SciDAVis::Y);

            const QJsonArray times {
                QStringLiteral("2025-12-31 21:00"), QStringLiteral("2026-01-01 21:00"),
                QStringLiteral("2026-01-02 21:00"), QStringLiteral("2026-01-03 21:00"),
                QStringLiteral("2026-01-04 15:00"), QStringLiteral("2026-01-06 09:00"),
                QStringLiteral("2026-01-07 15:00"), QStringLiteral("2026-01-08 15:00")
            };
            const QJsonArray temps { 25.1, 28.4, 31.2, 29.8, 33.5, 35.0, 32.1, 30.4 };

            CHECK195(!rpc.call(QStringLiteral("table.set_column_data"),
                               QJsonObject { { QStringLiteral("table"), tDt->name() },
                                             { QStringLiteral("col"), QStringLiteral("Datetime") },
                                             { QStringLiteral("data"), times },
                                             { QStringLiteral("mode"), QStringLiteral("datetime") },
                                             { QStringLiteral("format"),
                                               QStringLiteral("yyyy-MM-dd HH:mm") } })
                              .contains(QStringLiteral("error")),
                     "a: set_column_data Datetime failed");
            CHECK195(!rpc.call(QStringLiteral("table.set_column_data"),
                               QJsonObject { { QStringLiteral("table"), tDt->name() },
                                             { QStringLiteral("col"), QStringLiteral("Temp") },
                                             { QStringLiteral("data"), temps } })
                              .contains(QStringLiteral("error")),
                     "a: set_column_data Temp failed");

            const QJsonObject pDt = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject {
                            { QStringLiteral("table"), tDt->name() },
                            { QStringLiteral("x_col"), QStringLiteral("Datetime") },
                            { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Temp") } },
                            { QStringLiteral("x_title"),
                              QString::fromUtf8("\xE6\xB8\xAC\xE5\xAE\x9A\xE6\x97\xA5\xE6\x99\x82 (JST)") },
                            { QStringLiteral("y_title"),
                              QString::fromUtf8("\xE7\x82\x89\xE5\x86\x85\xE6\xB8\xA9\xE5\xBA\xA6 / \xC2\xB0" "C") },
                            { QStringLiteral("graph_name"), QStringLiteral("G195DateTime20pt") } });
            CHECK195(!pDt.contains(QStringLiteral("error")),
                     "a: plot.xy DateTime failed: " << compact195(pDt));

            MultiLayer *mlDt =
                    qobject_cast<MultiLayer *>(app.win->window(QStringLiteral("G195DateTime20pt")));
            Graph *gDt = mlDt ? mlDt->activeGraph() : nullptr;
            CHECK195(gDt != nullptr, "a: G195DateTime20pt missing");
            if (gDt) {
                QFont f20(QStringLiteral("Arial"), 20);
                f20.setHintingPreference(QFont::PreferNoHinting);
                gDt->setAxisFont(QwtPlot::xBottom, f20);
                gDt->setAxisFont(QwtPlot::yLeft, f20);
                gDt->setScale(QwtPlot::yLeft, 24.0, 36.0, 2.0, 7, 1, 0, false);
                gDt->setLabelsDateTimeFormat(
                        QwtPlot::xBottom, Graph::AxisType::DateTime,
                        gDt->axisFormatInfo(QwtPlot::xBottom).section(QLatin1Char(';'), 0, 0)
                                + QStringLiteral(";yyyy-MM-dd HH:mm"));
                const QwtScaleDiv *xsd0 = gDt->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
                if (xsd0) {
                    const double xLo0 = std::min(xsd0->lowerBound(), xsd0->upperBound());
                    const double xHi0 = std::max(xsd0->lowerBound(), xsd0->upperBound());
                    gDt->setScale(QwtPlot::xBottom, xLo0, xHi0, 0.0, 5, 1, 0, false);
                }
                gDt->replot();
            }

            const QJsonObject alDt = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTime20pt") } });
            CHECK195(!alDt.contains(QStringLiteral("error")),
                     "a: auto_layout DateTime failed: " << compact195(alDt));
            const QJsonObject alRes = alDt.value(QStringLiteral("result")).toObject();
            CHECK195(alRes.value(QStringLiteral("healthy")).toBool(false),
                     "a: DateTime auto_layout not healthy: " << compact195(alRes));

            const QJsonObject inspDt = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTime20pt") } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK195(inspDt.value(QStringLiteral("healthy")).toBool(false)
                             && inspDt.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "a: DateTime inspect has warnings: " << compact195(inspDt));

            const QJsonObject lintDt = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTime20pt") },
                                  { QStringLiteral("auto_adjust"), false } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK195(lintDt.value(QStringLiteral("clean")).toBool(false),
                     "a: DateTime layout_lint not clean: " << compact195(lintDt));

            if (gDt) {
                CHECK195(gDt->axesType().value(QwtPlot::xBottom) == Graph::AxisType::DateTime,
                         "a: X axis lost AxisType::DateTime");
                CHECK195(dynamic_cast<const DateTimeScaleDraw *>(
                                 gDt->plotWidget()->axisScaleDraw(QwtPlot::xBottom))
                                 != nullptr,
                         "a: X axis lost DateTimeScaleDraw");
                const double xPt = tickFontPt195(gDt, QwtPlot::xBottom);
                const double yPt = tickFontPt195(gDt, QwtPlot::yLeft);
                CHECK195(xPt >= 10.0 && std::abs(yPt - xPt) <= 2.5,
                         "a: DateTime tick fonts mismatched/crushed: xPt=" << xPt
                                                                           << " yPt=" << yPt);
            }

            const QString dtPng = outDir.filePath(QStringLiteral("suite195_datetime_20pt.png"));
            rpc.call(QStringLiteral("graph.export"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTime20pt") },
                                   { QStringLiteral("path"), dtPng },
                                   { QStringLiteral("dpi"), 300 } });
            CHECK195(countNonWhitePixels195(QImage(dtPng)) > 1000,
                     "a: DateTime PNG blank or missing");

            // Also verify DateTime (yyyy-MM-dd HH:mm) with isij_85mm preset
            const QJsonObject pDtIsij = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject {
                            { QStringLiteral("table"), tDt->name() },
                            { QStringLiteral("x_col"), QStringLiteral("Datetime") },
                            { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Temp") } },
                            { QStringLiteral("x_title"),
                              QString::fromUtf8("\xE6\xB8\xAC\xE5\xAE\x9A\xE6\x97\xA5\xE6\x99\x82 (JST)") },
                            { QStringLiteral("y_title"),
                              QString::fromUtf8("\xE7\x82\x89\xE5\x86\x85\xE6\xB8\xA9\xE5\xBA\xA6 / \xC2\xB0" "C") },
                            { QStringLiteral("graph_name"), QStringLiteral("G195DateTimeIsij") } });
            CHECK195(!pDtIsij.contains(QStringLiteral("error")),
                     "a2: plot.xy DateTime isij failed: " << compact195(pDtIsij));
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTimeIsij") },
                                   { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            if (auto *mlIs = qobject_cast<MultiLayer *>(
                        app.win->window(QStringLiteral("G195DateTimeIsij")))) {
                mlIs->setPageZoom(1.5);
                if (Graph *gIs = mlIs->activeGraph()) {
                    gIs->setScale(QwtPlot::yLeft, 24.0, 36.0, 2.0, 7, 1, 0, false);
                    gIs->setLabelsDateTimeFormat(
                            QwtPlot::xBottom, Graph::AxisType::DateTime,
                            gIs->axisFormatInfo(QwtPlot::xBottom).section(QLatin1Char(';'), 0, 0)
                                    + QStringLiteral(";yyyy-MM-dd HH:mm"));
                    gIs->replot();
                }
            }
            const QJsonObject alIs = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTimeIsij") } });
            CHECK195(alIs.value(QStringLiteral("result"))
                             .toObject()
                             .value(QStringLiteral("healthy"))
                             .toBool(false),
                     "a2: DateTime isij_85mm auto_layout not healthy: " << compact195(alIs));
            const QJsonObject lintIs = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTimeIsij") },
                                  { QStringLiteral("auto_adjust"), false } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK195(lintIs.value(QStringLiteral("clean")).toBool(false),
                     "a2: DateTime isij_85mm layout_lint not clean: " << compact195(lintIs));

            const QString dtIsijPng = outDir.filePath(QStringLiteral("suite195_datetime_isij.png"));
            rpc.call(QStringLiteral("graph.export"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195DateTimeIsij") },
                                   { QStringLiteral("path"), dtIsijPng },
                                   { QStringLiteral("dpi"), 600 } });
            CHECK195(countNonWhitePixels195(QImage(dtIsijPng)) > 1000,
                     "a2: DateTime isij_85mm PNG blank or missing");
        }
    }

    // -------------------------------------------------------------------------
    // 195b: isij_85mm + add_inset(2, 6, 0, 30) + long CJK axis titles -> auto_layout
    // -------------------------------------------------------------------------
    {
        const QJsonObject mkIn = rpc.call(
                QStringLiteral("table.create"),
                QJsonObject { { QStringLiteral("rows"), 21 },
                              { QStringLiteral("cols"), 2 },
                              { QStringLiteral("name"), QStringLiteral("T195_Inset") } });
        CHECK195(!mkIn.contains(QStringLiteral("error")),
                 "b: table.create failed: " << compact195(mkIn));

        Table *tIn = app.win->table(QStringLiteral("T195_Inset"));
        CHECK195(tIn != nullptr, "b: T195_Inset missing");
        if (tIn) {
            tIn->setColName(0, QStringLiteral("Time"));
            tIn->setColName(1, QStringLiteral("Stress"));
            tIn->setColPlotDesignation(0, SciDAVis::X);
            tIn->setColPlotDesignation(1, SciDAVis::Y);
            QJsonArray xArr, yArr;
            for (int r = 0; r < 21; ++r) {
                const double x = double(r - 5);
                const double y = x * x - 5.0;
                xArr.append(x);
                yArr.append(y);
            }
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tIn->name() },
                                   { QStringLiteral("col"), QStringLiteral("Time") },
                                   { QStringLiteral("data"), xArr } });
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tIn->name() },
                                   { QStringLiteral("col"), QStringLiteral("Stress") },
                                   { QStringLiteral("data"), yArr } });

            const QJsonObject pIn = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject {
                            { QStringLiteral("table"), tIn->name() },
                            { QStringLiteral("x_col"), QStringLiteral("Time") },
                            { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Stress") } },
                            { QStringLiteral("graph_name"), QStringLiteral("G195ZoomInset") } });
            CHECK195(!pIn.contains(QStringLiteral("error")),
                     "b: plot.xy Inset failed: " << compact195(pIn));

            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") },
                                   { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            MultiLayer *mlIn =
                    qobject_cast<MultiLayer *>(app.win->window(QStringLiteral("G195ZoomInset")));
            CHECK195(mlIn != nullptr, "b: G195ZoomInset missing");
            if (mlIn)
                mlIn->setPageZoom(1.6);

            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject {
                             { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") },
                             { QStringLiteral("axis"), QStringLiteral("x") },
                             { QStringLiteral("title"),
                               QString::fromUtf8(
                                       "\xE8\xA9\xA6\xE9\xA8\x93\xE6\x99\x82\xE9\x96\x93 t / s "
                                       "(\xE7\xAF\x84\xE5\x9B\xB2\xE5\xA4\x96\xE3\x82\xAF\xE3\x83\xAA\xE3\x83\x83\xE3\x83\x97\xE6\xA4\x9C\xE8\xA8\xBC)") } });
            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject {
                             { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") },
                             { QStringLiteral("axis"), QStringLiteral("y") },
                             { QStringLiteral("title"),
                               QString::fromUtf8(
                                       "\xE5\x85\xAC\xE7\xA7\xB0\xE5\xBF\x9C\xE5\x8A\x9B \xCF\x83 / MPa "
                                       "(\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE5\x9B\x9E\xE8\xBB\xA2+90\xC2\xB0\xE6\xA4\x9C\xE8\xA8\xBC)") } });

            const QJsonObject addIns = rpc.call(
                    QStringLiteral("graph.add_inset"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") },
                                  { QStringLiteral("x_min"), 2.0 },
                                  { QStringLiteral("x_max"), 6.0 },
                                  { QStringLiteral("y_min"), 0.0 },
                                  { QStringLiteral("y_max"), 30.0 },
                                  { QStringLiteral("show_connectors"), true } });
            CHECK195(!addIns.contains(QStringLiteral("error")),
                     "b: add_inset failed: " << compact195(addIns));

            const QJsonObject alIn = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") } });
            CHECK195(!alIn.contains(QStringLiteral("error")),
                     "b: auto_layout ZoomInset failed: " << compact195(alIn));
            const QJsonObject alInRes = alIn.value(QStringLiteral("result")).toObject();
            CHECK195(alInRes.value(QStringLiteral("healthy")).toBool(false),
                     "b: ZoomInset auto_layout not healthy: " << compact195(alInRes));

            const QJsonObject inspIn = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK195(inspIn.value(QStringLiteral("healthy")).toBool(false)
                             && inspIn.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "b: ZoomInset inspect has warnings across layers: " << compact195(inspIn));

            const QJsonObject lintIn = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") },
                                  { QStringLiteral("auto_adjust"), false } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK195(lintIn.value(QStringLiteral("clean")).toBool(false),
                     "b: ZoomInset layout_lint not clean: " << compact195(lintIn));

            if (mlIn && mlIn->layers() >= 2) {
                Graph *insetG = mlIn->layer(2);
                const double insetPt = tickFontPt195(insetG, QwtPlot::yLeft);
                CHECK195(insetPt >= 7.5,
                         "b: inset Y tick font shrunk too aggressively: " << insetPt);
                const QJsonArray insetLayers = inspIn.value(QStringLiteral("layers")).toArray();
                const QJsonArray insetYLbls = (insetLayers.size() >= 2)
                        ? insetLayers.at(1).toObject().value(QStringLiteral("axes")).toObject()
                                  .value(QStringLiteral("y")).toObject()
                                  .value(QStringLiteral("tick_labels")).toArray()
                        : QJsonArray();
                bool hasTop30 = false;
                for (const QJsonValue &lv : insetYLbls) {
                    if (lv.toString().trimmed() == QStringLiteral("30"))
                        hasTop30 = true;
                }
                CHECK195(hasTop30, "b: expected inset Y tick '30' to remain present");
            }

            const QString insetPng = outDir.filePath(QStringLiteral("suite195_zoom_inset.png"));
            rpc.call(QStringLiteral("graph.export"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G195ZoomInset") },
                                   { QStringLiteral("path"), insetPng },
                                   { QStringLiteral("dpi"), 600 } });
            CHECK195(countNonWhitePixels195(QImage(insetPng)) > 1000,
                     "b: ZoomInset PNG blank or missing");
        }
    }

    return (g195Failures == 0) ? 0 : 1;
}

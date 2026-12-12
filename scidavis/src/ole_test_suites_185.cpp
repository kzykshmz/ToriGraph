/***************************************************************************
    File                 : ole_test_suites_185.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 185: DateTime auto_layout,
                           lab_slide_83mm tick/title fit, and inspectGraphDetailed
                           zoomed-font / LayoutLint parity (#551).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "MultiLayer.h"
#include "Plot.h"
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

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g185Failures = 0;

#define CHECK185(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 185" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g185Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive185
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive185()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive185()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner185
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner185(ApplicationWindow *w) : win(w)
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
    ~AppOwner185()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner185(const AppOwner185 &) = delete;
    AppOwner185 &operator=(const AppOwner185 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

struct Rpc185
{
    PythonAutomationServer *srv = nullptr;
    int id = 18500;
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

std::string compact185(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

int countNonWhitePixels185(const QImage &img)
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

bool hasWarnCode185(const QJsonArray &warns, const QString &code)
{
    for (const QJsonValue &wv : warns) {
        if (wv.toObject().value(QStringLiteral("code")).toString() == code)
            return true;
    }
    return false;
}

} // namespace

int runSuite185LayoutAndInspectParity(ApplicationWindow * /*mw*/)
{
    g185Failures = 0;
    NonInteractive185 ni;
    QTemporaryDir tmpDir;
    CHECK185(tmpDir.isValid(), ": QTemporaryDir creation failed");
    const QDir dir(tmpDir.path());

    AppOwner185 app(new ApplicationWindow());
    PythonAutomationServer server(app.win);
    Rpc185 rpc { &server };

    // -------------------------------------------------------------------------
    // 185a: Standalone DateTime axis auto_layout() -> healthy & layout_lint clean
    // 185b: DateTime axis + isij_85mm + auto_layout() -> healthy & layout_lint clean
    // -------------------------------------------------------------------------
    {
        Table *tDt = app->newTable(QStringLiteral("T185_DateTime"), 10, 2);
        CHECK185(tDt != nullptr, "a: newTable failed");
        if (tDt) {
            tDt->setColName(0, QStringLiteral("Time"));
            tDt->setColName(1, QStringLiteral("Potential"));
            tDt->setColPlotDesignation(0, SciDAVis::X);
            tDt->setColPlotDesignation(1, SciDAVis::Y);
            const QJsonArray times {
                QStringLiteral("2026-12-01 00:00:00"), QStringLiteral("2026-12-01 08:00:00"),
                QStringLiteral("2026-12-01 16:00:00"), QStringLiteral("2026-12-02 00:00:00"),
                QStringLiteral("2026-12-02 08:00:00"), QStringLiteral("2026-12-02 16:00:00"),
                QStringLiteral("2026-12-03 00:00:00"), QStringLiteral("2026-12-03 08:00:00"),
                QStringLiteral("2026-12-03 16:00:00"), QStringLiteral("2026-12-04 00:00:00")
            };
            const QJsonArray pots { -0.62, -0.58, -0.55, -0.51, -0.49,
                                    -0.46, -0.44, -0.43, -0.42, -0.41 };
            CHECK185(!rpc.call(QStringLiteral("table.set_column_data"),
                               QJsonObject { { QStringLiteral("table"), tDt->name() },
                                             { QStringLiteral("col"), QStringLiteral("Time") },
                                             { QStringLiteral("data"), times },
                                             { QStringLiteral("mode"), QStringLiteral("datetime") } })
                              .contains(QStringLiteral("error")),
                     "a: set_column_data Time failed");
            CHECK185(!rpc.call(QStringLiteral("table.set_column_data"),
                               QJsonObject { { QStringLiteral("table"), tDt->name() },
                                             { QStringLiteral("col"), QStringLiteral("Potential") },
                                             { QStringLiteral("data"), pots } })
                              .contains(QStringLiteral("error")),
                     "a: set_column_data Potential failed");

            // 185a: Standalone DateTime plot + auto_layout
            const QJsonObject pSolo = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tDt->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("Time") },
                                  { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Potential") } },
                                  { QStringLiteral("x_title"), QStringLiteral("Exposure Time") },
                                  { QStringLiteral("y_title"), QStringLiteral("OCP vs SCE (V)") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G185DateSolo") } });
            CHECK185(!pSolo.contains(QStringLiteral("error")),
                     "a: plot.xy solo failed: " << compact185(pSolo));

            const QJsonObject alSolo = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateSolo") } });
            CHECK185(!alSolo.contains(QStringLiteral("error")),
                     "a: auto_layout solo failed: " << compact185(alSolo));
            const QJsonObject alSoloRes = alSolo.value(QStringLiteral("result")).toObject();
            CHECK185(alSoloRes.value(QStringLiteral("healthy")).toBool(false),
                     "a: solo DateTime auto_layout not healthy: " << compact185(alSoloRes));

            const QJsonObject inspSolo = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateSolo") } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject();
            CHECK185(inspSolo.value(QStringLiteral("healthy")).toBool(false)
                             && inspSolo.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "a: solo DateTime inspect has warnings: " << compact185(inspSolo));

            const QJsonObject xSolo = inspSolo.value(QStringLiteral("layers")).toArray().at(0)
                                              .toObject().value(QStringLiteral("axes")).toObject()
                                              .value(QStringLiteral("x")).toObject();
            const QJsonArray soloLbls = xSolo.value(QStringLiteral("tick_labels")).toArray();
            CHECK185(soloLbls.size() >= 2, "a: solo DateTime collapsed to < 2 ticks");
            for (const QJsonValue &lv : soloLbls) {
                const QString s = lv.toString();
                CHECK185(!s.contains(QStringLiteral("e+06")) && !s.endsWith(QStringLiteral(".000")),
                         "a: solo DateTime tick label unexpected format: " << s.toStdString());
            }

            const QJsonObject lintSolo = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateSolo") },
                                  { QStringLiteral("auto_adjust"), true } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject();
            CHECK185(lintSolo.value(QStringLiteral("clean")).toBool(false),
                     "a: solo DateTime layout_lint not clean: " << compact185(lintSolo));

            // 185b: DateTime + isij_85mm + auto_layout
            const QJsonObject pIsij = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tDt->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("Time") },
                                  { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Potential") } },
                                  { QStringLiteral("x_title"), QStringLiteral("Exposure Time") },
                                  { QStringLiteral("y_title"), QStringLiteral("OCP vs SCE (V)") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G185DateIsij") } });
            CHECK185(!pIsij.contains(QStringLiteral("error")),
                     "b: plot.xy isij failed: " << compact185(pIsij));
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateIsij") },
                                   { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            const QJsonObject alIsij = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateIsij") } });
            const QJsonObject alIsijRes = alIsij.value(QStringLiteral("result")).toObject();
            CHECK185(alIsijRes.value(QStringLiteral("healthy")).toBool(false),
                     "b: isij_85mm DateTime auto_layout not healthy: " << compact185(alIsijRes));

            const QJsonObject inspIsij = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateIsij") } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject();
            CHECK185(inspIsij.value(QStringLiteral("healthy")).toBool(false)
                             && inspIsij.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "b: isij_85mm DateTime inspect has warnings: " << compact185(inspIsij));

            const QJsonObject lintIsij = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateIsij") },
                                  { QStringLiteral("auto_adjust"), true } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject();
            CHECK185(lintIsij.value(QStringLiteral("clean")).toBool(false),
                     "b: isij_85mm DateTime layout_lint not clean: " << compact185(lintIsij));

            const QString dtIsijPng = dir.filePath(QStringLiteral("dt_isij.png"));
            rpc.call(QStringLiteral("graph.export"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185DateIsij") },
                                   { QStringLiteral("path"), dtIsijPng },
                                   { QStringLiteral("dpi"), 300 } });
            const QImage imDt(dtIsijPng);
            CHECK185(!imDt.isNull() && countNonWhitePixels185(imDt) > 1000,
                     "b: isij_85mm DateTime PNG blank or missing");
        }
    }

    // -------------------------------------------------------------------------
    // 185c: lab_slide_83mm AA7075 EngStrain/EngStress + inspectGraphDetailed
    //       zoomed-font & Y-title clipping detection
    // -------------------------------------------------------------------------
    {
        Table *tTs = app->newTable(QStringLiteral("T185_Tensile"), 15, 2);
        CHECK185(tTs != nullptr, "c: newTable Tensile failed");
        if (tTs) {
            tTs->setColName(0, QStringLiteral("EngStrain"));
            tTs->setColName(1, QStringLiteral("EngStress"));
            tTs->setColPlotDesignation(0, SciDAVis::X);
            tTs->setColPlotDesignation(1, SciDAVis::Y);
            for (int r = 0; r < 15; ++r) {
                const double eps = 0.01 * double(r);
                const double sig = (eps <= 0.0072) ? (71700.0 * eps)
                                                   : (515.0 + 50.0 * std::sin(eps * 11.0));
                tTs->setCell(r, 0, eps);
                tTs->setCell(r, 1, sig);
            }

            const QJsonObject pTs = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tTs->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("EngStrain") },
                                  { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("EngStress") } },
                                  { QStringLiteral("x_title"), QStringLiteral("Engineering Strain") },
                                  { QStringLiteral("y_title"), QStringLiteral("Engineering Stress (MPa)") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G185LabSlide") } });
            CHECK185(!pTs.contains(QStringLiteral("error")),
                     "c: plot.xy Tensile failed: " << compact185(pTs));

            const QJsonObject preTs = rpc.call(
                    QStringLiteral("graph.apply_style_preset"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlide") },
                                  { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });
            CHECK185(!preTs.contains(QStringLiteral("error")),
                     "c: apply_style_preset lab_slide_83mm failed: " << compact185(preTs));

            // Negative check: force zoomed 1.6x, dense 0.02 ticks, and a long/clipped Y-title
            // and verify inspectGraphDetailed catches BOTH TICK_LABEL_COLLISION and AXIS_TITLE_CLIPPED!
            MultiLayer *mlTs =
                    qobject_cast<MultiLayer *>(app->window(QStringLiteral("G185LabSlide")));
            CHECK185(mlTs != nullptr && mlTs->activeGraph() != nullptr,
                     "c: MultiLayer G185LabSlide missing");
            if (mlTs && mlTs->activeGraph()) {
                Graph *gTs = mlTs->activeGraph();
                const QString origYTitle = gTs->axisTitle(QwtPlot::yLeft);
                mlTs->setPageZoom(1.6);
                gTs->setScale(QwtPlot::xBottom, 0.0, 0.14, 0.02, 8, 1, 0, false);
                gTs->setAxisTitle(QwtPlot::yLeft,
                                  QStringLiteral("Very Long Engineering Flow Stress Response (MPa)"));
                gTs->replot();

                const QJsonObject badInsp = rpc.call(
                        QStringLiteral("graph.inspect"),
                        QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlide") } })
                                                    .value(QStringLiteral("result"))
                                                    .toObject();
                const QJsonArray badWarns = badInsp.value(QStringLiteral("warnings")).toArray();
                CHECK185(!badInsp.value(QStringLiteral("healthy")).toBool(true),
                         "c: inspectGraphDetailed missed zoomed collision/clipping");
                CHECK185(hasWarnCode185(badWarns, QStringLiteral("TICK_LABEL_COLLISION")),
                         "c: inspectGraphDetailed missed zoomed X-tick collision: "
                                 << compact185(badInsp));
                CHECK185(hasWarnCode185(badWarns, QStringLiteral("AXIS_TITLE_CLIPPED")),
                         "c: inspectGraphDetailed missed clipped Y-axis title: "
                                 << compact185(badInsp));

                // Restore standard Engineering Stress (MPa) and verify auto_layout + layout_lint
                gTs->setAxisTitle(QwtPlot::yLeft, origYTitle);
                gTs->replot();
            }

            const QJsonObject alTs = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlide") } });
            const QJsonObject alTsRes = alTs.value(QStringLiteral("result")).toObject();
            CHECK185(alTsRes.value(QStringLiteral("healthy")).toBool(false),
                     "c: lab_slide_83mm auto_layout not healthy: " << compact185(alTsRes));

            const QJsonObject inspTs = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlide") } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK185(inspTs.value(QStringLiteral("healthy")).toBool(false)
                             && inspTs.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "c: lab_slide_83mm inspect has warnings: " << compact185(inspTs));

            const QJsonObject lintTs = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlide") },
                                  { QStringLiteral("auto_adjust"), true } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK185(lintTs.value(QStringLiteral("clean")).toBool(false),
                     "c: lab_slide_83mm layout_lint not clean: " << compact185(lintTs));

            // Also verify direct lab_slide_style() without pre-sabotage is healthy & clean!
            const QJsonObject pTsClean = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tTs->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("EngStrain") },
                                  { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("EngStress") } },
                                  { QStringLiteral("x_title"), QStringLiteral("Engineering Strain") },
                                  { QStringLiteral("y_title"), QStringLiteral("Engineering Stress (MPa)") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G185LabSlideDirect") } });
            CHECK185(!pTsClean.contains(QStringLiteral("error")),
                     "c: plot.xy Direct failed: " << compact185(pTsClean));
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlideDirect") },
                                   { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });
            if (auto *mlDir = qobject_cast<MultiLayer *>(
                        app->window(QStringLiteral("G185LabSlideDirect")))) {
                mlDir->setPageZoom(1.6);
            }
            rpc.call(QStringLiteral("graph.auto_layout"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlideDirect") } });
            const QJsonObject inspDir = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlideDirect") } })
                                                .value(QStringLiteral("result"))
                                                .toObject();
            CHECK185(inspDir.value(QStringLiteral("healthy")).toBool(false)
                             && inspDir.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "c: Direct lab_slide_83mm (zoom 1.6) inspect not healthy: "
                             << compact185(inspDir));
            const QJsonObject lintDir = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlideDirect") },
                                  { QStringLiteral("auto_adjust"), true } })
                                                .value(QStringLiteral("result"))
                                                .toObject();
            CHECK185(lintDir.value(QStringLiteral("clean")).toBool(false),
                     "c: Direct lab_slide_83mm (zoom 1.6) layout_lint not clean: "
                             << compact185(lintDir));

            const QString labPng = dir.filePath(QStringLiteral("lab_slide_direct.png"));
            rpc.call(QStringLiteral("graph.export"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G185LabSlideDirect") },
                                   { QStringLiteral("path"), labPng },
                                   { QStringLiteral("dpi"), 300 } });
            const QImage imLab(labPng);
            CHECK185(!imLab.isNull() && countNonWhitePixels185(imLab) > 1000,
                     "c: Direct lab_slide_83mm PNG blank or missing");
        }
    }

    return (g185Failures == 0) ? 0 : 1;
}

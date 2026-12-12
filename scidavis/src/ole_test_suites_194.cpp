/***************************************************************************
    File                 : ole_test_suites_194.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 194 (#622 / #627):
                           applyWorksheetMetadataToGraph must not clobber an
                           explicit numeric/datetime X column on a curve with
                           an unrelated ColumnMode::Text firstXCol() on the
                           same worksheet, while explicit Text-X plots still
                           apply category labels properly.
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
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <qwt_plot.h>
#include <qwt_scale_div.h>

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g194Failures = 0;

#define CHECK194(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 194" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g194Failures;                                                                        \
        }                                                                                          \
    } while (false)

struct NonInteractive194
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive194()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive194()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner194
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner194(ApplicationWindow *w) : win(w)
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
    ~AppOwner194()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner194(const AppOwner194 &) = delete;
    AppOwner194 &operator=(const AppOwner194 &) = delete;
};

struct Rpc194
{
    PythonAutomationServer *srv = nullptr;
    int id = 19400;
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

std::string compact194(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

} // namespace

int runSuite194ExplicitXColumnMetadata(ApplicationWindow * /*mw*/)
{
    g194Failures = 0;
    NonInteractive194 ni;
    AppOwner194 app(new ApplicationWindow());
    PythonAutomationServer server(app.win);
    Rpc194 rpc { &server };

    // 1. Create a worksheet whose col 0 is Text (designated X) plus numeric columns
    const QJsonObject mkTbl = rpc.call(
            QStringLiteral("table.create"),
            QJsonObject { { QStringLiteral("rows"), 6 },
                          { QStringLiteral("cols"), 4 },
                          { QStringLiteral("name"), QStringLiteral("RawData194") } });
    CHECK194(!mkTbl.contains(QStringLiteral("error")), "a: table.create failed: " << compact194(mkTbl));

    const QString csv = QStringLiteral(
            "Sample,Temp_C,Stress_MPa,Strain\n"
            "S1,25,120.5,0.01\n"
            "S2,100,115.2,0.02\n"
            "S3,200,104.0,0.03\n"
            "S4,300,88.6,0.04\n"
            "S5,400,67.1,0.05\n"
            "S6,500,42.3,0.06\n");
    const QJsonObject pasteResp = rpc.call(
            QStringLiteral("table.paste_tsv"),
            QJsonObject { { QStringLiteral("table"), QStringLiteral("RawData194") },
                          { QStringLiteral("text"), csv },
                          { QStringLiteral("separator"), QStringLiteral(",") },
                          { QStringLiteral("header"), true } });
    CHECK194(!pasteResp.contains(QStringLiteral("error")),
             "a: table.paste_tsv failed: " << compact194(pasteResp));

    Table *tbl = app.win->table(QStringLiteral("RawData194"));
    CHECK194(tbl != nullptr, "a: RawData194 table missing");
    if (tbl) {
        CHECK194(tbl->firstXCol() == 0,
                 "a: expected col 0 (Sample) to be firstXCol(), got " << tbl->firstXCol());
        CHECK194(tbl->column(0) && tbl->column(0)->columnMode() == SciDAVis::ColumnMode::Text,
                 "a: expected col 0 (Sample) to be ColumnMode::Text");
    }

    // 2. Plot explicit numeric X ("Temp_C") vs "Stress_MPa" + fit_nonlinear
    const QJsonObject plotNumResp = rpc.call(
            QStringLiteral("plot.xy"),
            QJsonObject { { QStringLiteral("table"), QStringLiteral("RawData194") },
                          { QStringLiteral("x_col"), QStringLiteral("Temp_C") },
                          { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Stress_MPa") } },
                          { QStringLiteral("graph_name"), QStringLiteral("GD194") } });
    CHECK194(!plotNumResp.contains(QStringLiteral("error")),
             "b: plot.xy numeric failed: " << compact194(plotNumResp));

    MultiLayer *mlNum = qobject_cast<MultiLayer *>(app.win->window(QStringLiteral("GD194")));
    Graph *gNum = mlNum ? mlNum->activeGraph() : nullptr;
    CHECK194(gNum != nullptr, "b: GD194 activeGraph missing");
    if (gNum) {
        CHECK194(gNum->axesType()[QwtPlot::xBottom] == Graph::AxisType::Numeric,
                 "b: GD194 xBottom axis must be Numeric, got "
                         << static_cast<int>(gNum->axesType()[QwtPlot::xBottom]));
        const QwtScaleDiv *xsd = gNum->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
        CHECK194(xsd != nullptr, "b: GD194 xBottom scaleDiv null");
        if (xsd) {
            const double lo = std::min(xsd->lowerBound(), xsd->upperBound());
            const double hi = std::max(xsd->lowerBound(), xsd->upperBound());
            CHECK194(lo <= 25.0 && hi >= 500.0,
                     "b: GD194 xBottom scale [" << lo << ", " << hi
                                                << "] does not cover [25..500]");
        }
        const QString xTitle = gNum->axisTitle(QwtPlot::xBottom);
        CHECK194(xTitle.contains(QStringLiteral("Temp_C"))
                         && !xTitle.contains(QStringLiteral("Sample")),
                 "b: GD194 xTitle expected Temp_C, got '" << xTitle.toStdString() << "'");
    }

    const QJsonObject fitResp = rpc.call(
            QStringLiteral("analysis.fit_nonlinear"),
            QJsonObject {
                    { QStringLiteral("graph"), QStringLiteral("GD194") },
                    { QStringLiteral("formula"), QStringLiteral("y0 + a * x + b * x^2") },
                    { QStringLiteral("param_names"),
                      QJsonArray { QStringLiteral("y0"), QStringLiteral("a"), QStringLiteral("b") } },
                    { QStringLiteral("init_params"),
                      QJsonObject { { QStringLiteral("y0"), 122.0 },
                                    { QStringLiteral("a"), -0.05 },
                                    { QStringLiteral("b"), -0.0002 } } } });
    CHECK194(!fitResp.contains(QStringLiteral("error")),
             "b: fit_nonlinear failed: " << compact194(fitResp));
    CHECK194(fitResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(),
             "b: fit_nonlinear ok=false: " << compact194(fitResp));
    if (gNum)
        CHECK194(gNum->curves() >= 2, "b: expected fit curve on GD194, got " << gNum->curves());

    const QJsonObject inspNum = rpc.call(
            QStringLiteral("graph.inspect"),
            QJsonObject { { QStringLiteral("graph"), QStringLiteral("GD194") } });
    CHECK194(!inspNum.contains(QStringLiteral("error")),
             "b: graph.inspect GD194 failed: " << compact194(inspNum));
    const QJsonObject inspRes = inspNum.value(QStringLiteral("result")).toObject();
    CHECK194(inspRes.value(QStringLiteral("healthy")).toBool(false),
             "b: GD194 inspect expected healthy=true, got " << compact194(inspRes));
    const QJsonArray inspLayers = inspRes.value(QStringLiteral("layers")).toArray();
    CHECK194(!inspLayers.isEmpty(), "b: GD194 inspect layers empty");
    const QJsonArray inspCurves = inspLayers.isEmpty()
            ? QJsonArray()
            : inspLayers.at(0).toObject().value(QStringLiteral("curves")).toArray();
    CHECK194(inspCurves.size() >= 2, "b: GD194 inspect expected >= 2 curves");
    for (const QJsonValue &cv : inspCurves) {
        const double clipFrac =
                cv.toObject().value(QStringLiteral("clipped_fraction")).toDouble(-1.0);
        CHECK194(clipFrac == 0.0,
                 "b: GD194 curve clipped_fraction expected 0.0, got " << clipFrac);
    }

    // 3. Double-Y with explicit numeric X ("Temp_C") must also stay Numeric [25..500]
    const QJsonObject dyResp = rpc.call(
            QStringLiteral("plot.double_y"),
            QJsonObject { { QStringLiteral("table"), QStringLiteral("RawData194") },
                          { QStringLiteral("x_col"), QStringLiteral("Temp_C") },
                          { QStringLiteral("y_left_col"), QStringLiteral("Stress_MPa") },
                          { QStringLiteral("y_right_col"), QStringLiteral("Strain") },
                          { QStringLiteral("graph_name"), QStringLiteral("GDY194") } });
    CHECK194(!dyResp.contains(QStringLiteral("error")),
             "c: plot.double_y failed: " << compact194(dyResp));
    MultiLayer *mlDy = qobject_cast<MultiLayer *>(app.win->window(QStringLiteral("GDY194")));
    Graph *gDy = mlDy ? mlDy->activeGraph() : nullptr;
    CHECK194(gDy != nullptr, "c: GDY194 activeGraph missing");
    if (gDy) {
        CHECK194(gDy->axesType()[QwtPlot::xBottom] == Graph::AxisType::Numeric,
                 "c: GDY194 xBottom axis must be Numeric");
        const QwtScaleDiv *xsd = gDy->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
        CHECK194(xsd != nullptr
                         && std::min(xsd->lowerBound(), xsd->upperBound()) <= 25.0
                         && std::max(xsd->lowerBound(), xsd->upperBound()) >= 500.0,
                 "c: GDY194 xBottom scale does not cover [25..500]");
    }

    // 4. Explicit category plot using Text column "Sample" as X must STILL apply S1..S6 labels
    const QJsonObject plotCatResp = rpc.call(
            QStringLiteral("plot.xy"),
            QJsonObject { { QStringLiteral("table"), QStringLiteral("RawData194") },
                          { QStringLiteral("x_col"), QStringLiteral("Sample") },
                          { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Stress_MPa") } },
                          { QStringLiteral("graph_name"), QStringLiteral("GCat194") } });
    CHECK194(!plotCatResp.contains(QStringLiteral("error")),
             "d: plot.xy category failed: " << compact194(plotCatResp));

    MultiLayer *mlCat = qobject_cast<MultiLayer *>(app.win->window(QStringLiteral("GCat194")));
    Graph *gCat = mlCat ? mlCat->activeGraph() : nullptr;
    CHECK194(gCat != nullptr, "d: GCat194 activeGraph missing");
    if (gCat) {
        CHECK194(gCat->axesType()[QwtPlot::xBottom] == Graph::AxisType::Txt,
                 "d: GCat194 xBottom axis must be Txt, got "
                         << static_cast<int>(gCat->axesType()[QwtPlot::xBottom]));
        const QString xTitle = gCat->axisTitle(QwtPlot::xBottom);
        CHECK194(xTitle.contains(QStringLiteral("Sample")),
                 "d: GCat194 xTitle expected Sample, got '" << xTitle.toStdString() << "'");
        const ScaleDraw *sd =
                dynamic_cast<const ScaleDraw *>(gCat->plotWidget()->axisScaleDraw(QwtPlot::xBottom));
        CHECK194(sd != nullptr, "d: GCat194 xBottom ScaleDraw missing");
        if (sd) {
            CHECK194(sd->label(1.0).text() == QStringLiteral("S1"),
                     "d: label(1) expected 'S1', got '" << sd->label(1.0).text().toStdString()
                                                        << "'");
            CHECK194(sd->label(6.0).text() == QStringLiteral("S6"),
                     "d: label(6) expected 'S6', got '" << sd->label(6.0).text().toStdString()
                                                        << "'");
        }
    }

    if (g194Failures == 0)
        std::cout << "[PASS] Suite 194: explicit numeric X metadata & category X labels verified."
                  << std::endl;
    return (g194Failures == 0) ? 0 : 1;
}
